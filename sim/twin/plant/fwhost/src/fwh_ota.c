/**
 * @file    fwh_ota.c
 * @brief   v1.70: the OTA calls the flight program makes, and the boot chain
 *          in front of it (bootloader, USB-drive updater, boot record).
 *
 * @details THE OTA CALLS (shim/esp_ota_ops.h). Modelled on the `otadata` bytes
 *          of the modelled flash after ESP-IDF 6.0.1:
 *            - components/app_update/esp_ota_ops.c: read_otadata,
 *              esp_ota_get_app_partition_count, esp_ota_get_state_partition,
 *              esp_ota_current_ota_is_workable (= mark valid), rewrite_ota_seq,
 *              esp_rewrite_ota_data (the updater's select);
 *            - components/bootloader_support/src/bootloader_common_loader.c:
 *              the entry CRC (esp_rom_crc32_le over ota_seq, seeded
 *              UINT32_MAX), ota_select_invalid/valid, get_active_otadata,
 *              select_otadata.
 *          The firmware's own writes go through esp_partition_erase_range /
 *          esp_partition_write, so an injected flash failure
 *          (fwhost_flash_fail) reaches it exactly where the IDF would return
 *          the error. read_otadata maps the partition on the chip; here it
 *          reads the same bytes.
 *
 *          THE BOOT CHAIN. On v1.70's partition table (an `otadata` partition,
 *          FWH_UPDATER_LAYOUT) every reset goes through:
 *            1. the bootloader (firmware/esp32s3_lidaragl_updater/DESIGN.md,
 *               "Who boots"): a chip power-on (ROM reason 0x01) starts the
 *               updater in `factory` without touching otadata; any other reset
 *               takes the IDF's normal choice with rollback
 *               (bootloader_utility.c bootloader_utility_get_selected_boot_partition:
 *               every PENDING_VERIFY entry becomes ABORTED, both entries
 *               invalid -> factory, else the active slot, NEW -> PENDING_VERIFY).
 *               It also rewrites the boot record (boot_handoff_next()).
 *            2. if it chose `factory`, the updater, modelled by its own decision
 *               code (firmware/esp32s3_lidaragl_updater/main/upd_logic.c:
 *               upd_boot_mode, upd_handoff_action) with no drive attached: it
 *               runs for a time set by fwhost_set_boot_chain(), then selects
 *               ota_0 again when it is not VALID (esp_rewrite_ota_data), writes
 *               the handover record (boot_handoff_handover()) and restarts
 *               (esp_restart, ROM reason CPU0_SW);
 *            3. the bootloader again (record carried forward, VIA_UPDATER; the
 *               normal choice boots ota_0), then the flight program.
 *          The flight program therefore starts later by the updater's time and
 *          sees ESP_RST_SW, while the world's on_reset callback and the boot
 *          record carry the reset that started the chain. The boot record and
 *          the updater's decisions are the shipped code, not a copy.
 *
 *          ROM reasons per reset kind (ESP-IDF 6.0.1, ESP32-S3):
 *            - power-on: RESET_REASON_CHIP_POWER_ON 0x01;
 *            - brown-out: the detector's ISR (CONFIG_ESP_BROWNOUT_USE_INTR=y in
 *              the flown configuration) sets the BROWNOUT hint and calls
 *              esp_rom_software_reset_system() (esp_hw_support/power_supply/
 *              brownout.c): RESET_REASON_CORE_SW 0x03;
 *            - esp_restart, panic, task watchdog: esp_restart_noos() resets the
 *              CPUs with esp_rom_software_reset_cpu() (esp_system/port/soc/
 *              esp32s3/system_internal.c): RESET_REASON_CPU0_SW 0x0C.
 *
 *          On v1.65's table (no otadata) none of this exists: every reset boots
 *          the flight program in `factory` at once, as before.
 */
#include <stdlib.h>
#include <string.h>

#include "fwh_internal.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_partition.h"
#include "esp_ota_ops.h"
#include "esp_image_format.h"
#include "soc/reset_reasons.h"

#if FWH_UPDATER_LAYOUT
#include "boot_handoff.h"   /* the pure record functions, shared with the chip  */
#include "upd_logic.h"      /* the updater's own decisions                       */
#endif

static const char *TAG = "esp_ota_ops";   /* esp_ota_ops.c's own log tag */

/* ==========================================================================
 *  State (host-owned: survives the firmware data restore)
 * ========================================================================== */

/** The app partition the flight program runs from this boot. */
static const esp_partition_t *s_running;

/** The reserved RTC FAST area (rtc_retain_mem_t), kept across every reset but
 *  a power-on, like the RTC FAST memory at 0x600fffe0 it stands for.        */
static rtc_retain_mem_t s_retain;

/** Boot-chain timing (fwhost_set_boot_chain) and its statistics. */
static fwhost_boot_chain_t s_chain;
static fwhost_boot_stats_t s_stats;

/** The updater's pending handover: its time, the reason it saw, its ROM reason. */
static uint64_t s_handover_at = FWH_NEVER;
static uint64_t s_chain_start_us;
#if FWH_UPDATER_LAYOUT
static int      s_upd_reason;
static uint8_t  s_upd_rom;
#endif

/* ==========================================================================
 *  otadata helpers (bootloader_common_loader.c / esp_ota_ops.c)
 * ========================================================================== */

/** @brief  esp_rom_crc32_le(): reflected CRC-32 (0xEDB88320), ~crc in and out. */
static uint32_t rom_crc32_le(uint32_t crc, const uint8_t *buf, size_t len)
{
    uint32_t c = ~crc;
    for (size_t i = 0; i < len; ++i) {
        c ^= buf[i];
        for (int k = 0; k < 8; ++k) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

/** @brief  bootloader_common_ota_select_crc(): CRC32 of ota_seq only. */
static uint32_t select_crc(const esp_ota_select_entry_t *s)
{
    uint8_t seq[4];
    memcpy(seq, &s->ota_seq, sizeof seq);   /* little-endian on chip and host */
    return rom_crc32_le(UINT32_MAX, seq, sizeof seq);
}

/** @brief  bootloader_common_ota_select_invalid(). */
static bool select_invalid(const esp_ota_select_entry_t *s)
{
    return s->ota_seq == UINT32_MAX || s->ota_state == ESP_OTA_IMG_INVALID ||
           s->ota_state == ESP_OTA_IMG_ABORTED;
}

/** @brief  bootloader_common_ota_select_valid(). */
static bool select_valid(const esp_ota_select_entry_t *s)
{
    return !select_invalid(s) && s->crc == select_crc(s);
}

/** @brief  bootloader_common_select_otadata() with max = true. */
static int active_otadata(const esp_ota_select_entry_t two[2])
{
    bool v0 = select_valid(&two[0]);
    bool v1 = select_valid(&two[1]);
    if (v0 && v1) {
        return (two[0].ota_seq >= two[1].ota_seq) ? 0 : 1;   /* MAX: ties pick [0] */
    }
    if (v0) {
        return 0;
    }
    if (v1) {
        return 1;
    }
    return -1;
}

/** @brief  esp_ota_get_app_partition_count(): consecutive ota_N from ota_0. */
static uint8_t app_partition_count(void)
{
    uint8_t n = 0;
    while (n < 16u && esp_partition_find_first(ESP_PARTITION_TYPE_APP,
                                               (esp_partition_subtype_t)(ESP_PARTITION_SUBTYPE_APP_OTA_MIN + n),
                                               NULL) != NULL) {
        n++;
    }
    return n;
}

/** @brief  read_otadata(): both entries and the partition, or NULL. */
static const esp_partition_t *read_otadata(esp_ota_select_entry_t two[2], bool log)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                                        ESP_PARTITION_SUBTYPE_DATA_OTA, NULL);
    uint8_t *bytes = (p != NULL) ? fwh_part_bytes(p) : NULL;
    if (p == NULL || bytes == NULL || p->size < 2u * p->erase_size) {
        if (log) {
            ESP_LOGE(TAG, "not found otadata");
        }
        return NULL;
    }
    /* The two copies sit at the start of the two sectors. */
    memcpy(&two[0], bytes, sizeof two[0]);
    memcpy(&two[1], bytes + p->erase_size, sizeof two[1]);
    return p;
}

#if FWH_UPDATER_LAYOUT
/**
 * @brief  Rewrite one entry the way the bootloader and the updater do (an
 *         erase and a program of the sector), straight on the bytes: the
 *         injected flash fault models the flight program's calls only.
 */
static void raw_write_entry(const esp_partition_t *p, int sec, const esp_ota_select_entry_t *e)
{
    uint8_t *bytes = fwh_part_bytes(p);
    if (bytes == NULL || sec < 0 || sec > 1) {
        fwh_fatal("otadata write: no backed otadata or bad sector %d", sec);
    }
    uint8_t *at = bytes + (size_t)sec * p->erase_size;
    memset(at, 0xFF, p->erase_size);
    const uint8_t *src = (const uint8_t *)e;
    for (size_t i = 0; i < sizeof *e; ++i) {
        at[i] &= src[i];
    }
    s_stats.otadata_writes++;
}
#endif /* FWH_UPDATER_LAYOUT: only the bootloader and the updater use it */

/* ==========================================================================
 *  The OTA calls (esp_ota_ops.h)
 * ========================================================================== */

const esp_partition_t *esp_ota_get_running_partition(void)
{
    /* The chip finds the partition holding this very function; the host knows
     * which one the (modelled) bootloader started. Never NULL after a boot.   */
    if (s_running == NULL) {
        fwh_fatal("esp_ota_get_running_partition() before any boot");
    }
    return s_running;
}

esp_err_t esp_ota_get_state_partition(const esp_partition_t *partition, esp_ota_img_states_t *ota_state)
{
    if (partition == NULL || ota_state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    /* is_ota_partition(): APP type, subtype in [OTA_MIN, OTA_MAX). */
    if (partition->type != ESP_PARTITION_TYPE_APP ||
        partition->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN ||
        partition->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    esp_ota_select_entry_t two[2];
    int count = app_partition_count();
    if (read_otadata(two, true) == NULL || count == 0) {
        return ESP_ERR_NOT_FOUND;
    }
    /* The first entry whose slot matches and whose CRC is right. */
    int req = (int)partition->subtype - (int)ESP_PARTITION_SUBTYPE_APP_OTA_MIN;
    for (int i = 0; i < 2; ++i) {
        int slot = (int)((two[i].ota_seq - 1u) % (uint32_t)count);
        if (slot == req && two[i].crc == select_crc(&two[i])) {
            *ota_state = (esp_ota_img_states_t)two[i].ota_state;
            return ESP_OK;
        }
    }
    return ESP_ERR_NOT_FOUND;
}

esp_err_t esp_ota_mark_app_valid_cancel_rollback(void)
{
    /* esp_ota_current_ota_is_workable(true). */
    esp_ota_select_entry_t two[2];
    const esp_partition_t *p = read_otadata(two, true);
    if (p == NULL) {
        return ESP_ERR_NOT_FOUND;
    }
    int active = active_otadata(two);
    if (active == -1 || app_partition_count() == 0) {
        ESP_LOGE(TAG, "Running firmware is factory");
        return ESP_FAIL;
    }
    if (two[active].ota_state == ESP_OTA_IMG_VALID) {
        return ESP_OK;                       /* already valid: nothing written */
    }
    /* rewrite_ota_seq(): new state, same seq, fresh CRC; erase, then program. */
    two[active].ota_state = ESP_OTA_IMG_VALID;
    two[active].crc       = select_crc(&two[active]);
    esp_err_t err = esp_partition_erase_range(p, (size_t)active * p->erase_size, p->erase_size);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_partition_write(p, (size_t)active * p->erase_size, &two[active], sizeof two[active]);
    if (err == ESP_OK) {
        s_stats.otadata_writes++;
        s_stats.confirms++;
    }
    return err;
}

/* ==========================================================================
 *  Field state of otadata (fwhost_ota_set_state / get)
 * ========================================================================== */

/** @brief  The otadata state of ota_0 as the updater reads it, or NO_ENTRY. */
static uint32_t slot0_state(void)
{
    const esp_partition_t *ota0 = esp_partition_find_first(ESP_PARTITION_TYPE_APP,
                                                           ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    esp_ota_select_entry_t two[2];
    if (ota0 == NULL || read_otadata(two, false) == NULL) {
        return FWHOST_OTA_NO_ENTRY;
    }
    esp_ota_img_states_t st;
    return (esp_ota_get_state_partition(ota0, &st) == ESP_OK) ? (uint32_t)st : FWHOST_OTA_NO_ENTRY;
}

int fwh_ota_set_state(uint32_t state)
{
    esp_ota_select_entry_t two[2];
    const esp_partition_t *p = read_otadata(two, false);
    if (p == NULL) {
        return -1;                            /* v1.65's table: no otadata */
    }
    bool known = state == ESP_OTA_IMG_NEW || state == ESP_OTA_IMG_PENDING_VERIFY ||
                 state == ESP_OTA_IMG_VALID || state == ESP_OTA_IMG_INVALID ||
                 state == ESP_OTA_IMG_ABORTED || state == ESP_OTA_IMG_UNDEFINED ||
                 state == FWHOST_OTA_NO_ENTRY;
    if (!known) {
        return -2;
    }
    uint8_t *bytes = fwh_part_bytes(p);
    memset(bytes, 0xFF, p->size);             /* both sectors blank (cable flash) */
    if (state != FWHOST_OTA_NO_ENTRY) {
        /* What esp_rewrite_ota_data() writes on a blank otadata: entry 0, seq
         * OTA_SLOT(ota_0) + 1 = 1; then the state the scenario asks for.      */
        esp_ota_select_entry_t e;
        memset(&e, 0xFF, sizeof e);
        e.ota_seq   = 1u;
        e.ota_state = state;
        e.crc       = select_crc(&e);
        const uint8_t *src = (const uint8_t *)&e;
        for (size_t i = 0; i < sizeof e; ++i) {
            bytes[i] &= src[i];
        }
    }
    return 0;
}

int fwh_ota_get_state(uint32_t *state)
{
    esp_ota_select_entry_t two[2];
    if (state == NULL || read_otadata(two, false) == NULL) {
        return -1;
    }
    *state = slot0_state();
    return 0;
}

/* ==========================================================================
 *  The boot chain
 * ========================================================================== */

bool fwh_updater_layout(void)
{
#if FWH_UPDATER_LAYOUT
    return true;
#else
    return false;
#endif
}

rtc_retain_mem_t *bootloader_common_get_rtc_retain_mem(void)
{
    return &s_retain;
}

void fwh_ota_init(void)
{
    /* Defaults: the contract's nominal times (upd_logic.h, DESIGN.md). */
    memset(&s_stats, 0, sizeof s_stats);
    memset(&s_retain, 0, sizeof s_retain);
    s_running        = NULL;
    s_handover_at    = FWH_NEVER;
    s_chain_start_us = 0;
#if FWH_UPDATER_LAYOUT
    s_chain.poweron_us    = (uint64_t)UPD_ATTACH_WINDOW_MS * 1000u;   /* "about 1.1 s after reset" */
    s_chain.select_us     = 0u;                                       /* "select it again at once" */
    s_chain.crash_look_us = (uint64_t)UPD_CRASH_LOOK_MS * 1000u;      /* "look for a drive for 10 s" */
    /* A unit in the field: ota_0 installed and confirmed. */
    if (fwh_ota_set_state(ESP_OTA_IMG_VALID) != 0) {
        fwh_fatal("boot chain: the updater layout has no usable otadata partition");
    }
#else
    memset(&s_chain, 0, sizeof s_chain);
#endif
}

int fwh_set_boot_chain(const fwhost_boot_chain_t *c)
{
    if (c == NULL || c->poweron_us > 600000000ull || c->select_us > 600000000ull ||
        c->crash_look_us > 600000000ull) {
        return -1;                            /* NULL or above 10 minutes: garbage */
    }
    s_chain = *c;
    return 0;
}

void fwh_get_boot_chain(fwhost_boot_chain_t *c)
{
    if (c != NULL) {
        *c = s_chain;
    }
}

void fwh_get_boot_stats(fwhost_boot_stats_t *s)
{
    if (s != NULL) {
        *s = s_stats;
        s->ota_state = slot0_state();
    }
}

void fwh_ota_power_on_fill(uint32_t poweron_count)
{
    /* RTC FAST memory after power is applied: undefined bytes (deterministic). */
    uint32_t x = 0xB007C4A1u ^ (poweron_count * 0x9E3779B9u);
    uint8_t *p = (uint8_t *)&s_retain;
    for (size_t i = 0; i < sizeof s_retain; ++i) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        p[i] = (uint8_t)(x & 0xFFu);
    }
}

#if FWH_UPDATER_LAYOUT

/** @brief  The partition the bootloader starts, by role. */
static const esp_partition_t *part_factory(void)
{
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
}
static const esp_partition_t *part_ota0(void)
{
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
}

/** @brief  The record held in the custom bytes of the retain area. */
static boot_handoff_t *record(void)
{
    return (boot_handoff_t *)(void *)s_retain.custom;
}

/** @brief  Name of an otadata state, for the host's console lines. */
static const char *state_name(uint32_t st)
{
    switch (st) {
    case ESP_OTA_IMG_NEW:            return "NEW";
    case ESP_OTA_IMG_PENDING_VERIFY: return "PENDING_VERIFY";
    case ESP_OTA_IMG_VALID:          return "VALID";
    case ESP_OTA_IMG_INVALID:        return "INVALID";
    case ESP_OTA_IMG_ABORTED:        return "ABORTED";
    case ESP_OTA_IMG_UNDEFINED:      return "UNDEFINED";
    case FWHOST_OTA_NO_ENTRY:        return "no entry";
    default:                         return "?";
    }
}

/**
 * @brief  The bootloader's pass: rewrite the boot record, choose the app.
 * @param  rom  ROM reset reason of this boot
 * @return the partition it starts (factory or ota_0)
 */
static const esp_partition_t *bootloader_pass(uint8_t rom)
{
    /* The record for THIS boot (boot_handoff.h rule 1-4), written first. */
    boot_handoff_t prev = *record();
    boot_handoff_next(&prev, rom, record());

    /* DESIGN.md "Who boots": a chip power-on starts the updater, otadata untouched. */
    if (rom == BOOT_HANDOFF_ROM_POWER_ON) {
        fwh_console_printf("[fwhost] bootloader (model): chip power-on -> factory (updater)\n");
        return part_factory();
    }

    /* Otherwise the IDF's normal choice, rollback enabled. */
    esp_ota_select_entry_t two[2];
    const esp_partition_t *p = read_otadata(two, false);
    if (p == NULL) {
        fwh_fatal("boot chain: otadata unreadable on the updater layout");
    }
    for (int i = 0; i < 2; ++i) {
        if (two[i].ota_state == ESP_OTA_IMG_PENDING_VERIFY) {
            two[i].ota_state = ESP_OTA_IMG_ABORTED;     /* never confirmed: rolled back */
            raw_write_entry(p, i, &two[i]);
            s_stats.aborted_marks++;
            fwh_console_printf("[fwhost] bootloader (model): otadata[%d] PENDING_VERIFY -> ABORTED\n", i);
        }
    }
    if (select_invalid(&two[0]) && select_invalid(&two[1])) {
        fwh_console_printf("[fwhost] bootloader (model): no valid otadata entry -> factory (updater)\n");
        return part_factory();
    }
    int active = active_otadata(two);
    if (active == -1) {
        fwh_console_printf("[fwhost] bootloader (model): otadata invalid -> factory (updater)\n");
        return part_factory();
    }
    if (two[active].ota_state == ESP_OTA_IMG_NEW) {
        two[active].ota_state = ESP_OTA_IMG_PENDING_VERIFY;   /* first boot of a new image */
        raw_write_entry(p, active, &two[active]);
        fwh_console_printf("[fwhost] bootloader (model): otadata[%d] NEW -> PENDING_VERIFY\n", active);
    }
    /* One OTA slot: the active entry always maps to ota_0; the image verifies. */
    return part_ota0();
}

/** @brief  esp_reset_reason_t -> the updater's reset kind (upd_logic.h comments). */
static upd_reset_kind_t upd_kind_of(int reason)
{
    switch (reason) {
    case ESP_RST_POWERON:  return UPD_RESET_POWER_ON;
    case ESP_RST_SW:       return UPD_RESET_SOFTWARE;
    case ESP_RST_BROWNOUT: return UPD_RESET_BROWNOUT;
    case ESP_RST_PANIC:    return UPD_RESET_PANIC;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return UPD_RESET_WATCHDOG;
    default:               return UPD_RESET_OTHER;
    }
}

/** @brief  otadata state -> the updater's slot state (upd_slot_state_t). */
static upd_slot_state_t upd_slot_of(uint32_t st)
{
    switch (st) {
    case ESP_OTA_IMG_NEW:            return UPD_SLOT_NEW;
    case ESP_OTA_IMG_PENDING_VERIFY: return UPD_SLOT_PENDING;
    case ESP_OTA_IMG_VALID:          return UPD_SLOT_VALID;
    case ESP_OTA_IMG_INVALID:        return UPD_SLOT_INVALID;
    case ESP_OTA_IMG_ABORTED:        return UPD_SLOT_ABORTED;
    case ESP_OTA_IMG_UNDEFINED:      return UPD_SLOT_UNDEFINED;
    default:                         return UPD_SLOT_NO_ENTRY;
    }
}

#endif /* FWH_UPDATER_LAYOUT */

bool fwh_boot_route(fwhost_reset_kind_t kind, int reason)
{
    /* A reset ends any updater run that was still under way. */
    s_handover_at = FWH_NEVER;
#if !FWH_UPDATER_LAYOUT
    (void)kind;
    (void)reason;
    /* v1.65's table: the bootloader starts the one app in factory at once. */
    s_running = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (s_running == NULL) {
        fwh_fatal("boot chain: the partition table has no factory app");
    }
    return false;
#else
    /* The ROM reason this reset leaves (see the file comment). */
    uint8_t rom = (kind == FWHOST_RESET_POWERON)  ? (uint8_t)RESET_REASON_CHIP_POWER_ON
                : (kind == FWHOST_RESET_BROWNOUT) ? (uint8_t)RESET_REASON_CORE_SW
                                                  : (uint8_t)RESET_REASON_CPU0_SW;
    const esp_partition_t *start = bootloader_pass(rom);
    if (start == part_ota0()) {
        s_running = start;                     /* straight into the flight program */
        s_stats.direct_boots++;
        s_stats.last_boot_delay_us = 0u;
        return false;
    }

    /* The updater: its own decision on the reason IT sees (hint included). */
    uint32_t st = slot0_state();
    upd_mode_t mode = upd_boot_mode(upd_kind_of(reason), upd_slot_of(st), true);
    uint64_t delay;
    switch (mode) {
    case UPD_MODE_SESSION_THEN_HANDOFF: delay = s_chain.poweron_us;                     break;
    case UPD_MODE_FIRST_INSTALL:
    case UPD_MODE_HANDOFF_NOW:          delay = s_chain.select_us;                      break;
    case UPD_MODE_LOOK_THEN_HANDOFF:    delay = s_chain.crash_look_us + s_chain.select_us; break;
    case UPD_MODE_NO_FLIGHT_PROGRAM:
    default:
        /* Unreachable with an image that verifies (the twin's ota_0 always does). */
        fwh_fatal("boot chain: updater mode %d with a verifying ota_0", (int)mode);
    }
    fwh_console_printf("[fwhost] updater (model): %s; ota_0 %s; %s; hands over in %.3f s\n",
                       upd_reset_kind_text(upd_kind_of(reason)), state_name(st), upd_mode_text(mode),
                       (double)delay / 1e6);
    s_running        = NULL;                   /* no flight program until handover */
    s_upd_reason     = reason;
    s_upd_rom        = rom;
    s_chain_start_us = fwh_now_us();
    s_handover_at    = fwh_now_us() + delay;
    s_stats.updater_runs++;
    /* A zero delay hands over at this same instant, through the event loop. */
    return true;
#endif
}

void fwh_boot_power_off(void)
{
    /* An updater run that power cuts short is time spent in the updater too,
     * but it never hands over: the next power-on starts the chain again.    */
    if (s_handover_at != FWH_NEVER) {
        s_stats.updater_us += fwh_now_us() - s_chain_start_us;
        fwh_console_printf("[fwhost] updater (model): power lost before its hand-over\n");
    }
    s_handover_at = FWH_NEVER;
    s_running     = NULL;              /* no program runs without power */
}

uint64_t fwh_boot_next_event_us(void)
{
    return s_handover_at;
}

bool fwh_boot_in_updater(void)
{
    return s_handover_at != FWH_NEVER;
}

void fwh_boot_handover(void)
{
#if FWH_UPDATER_LAYOUT
    if (s_handover_at == FWH_NEVER) {
        return;
    }
    s_handover_at = FWH_NEVER;
    /* upd_handoff_action(): select ota_0 again unless it is VALID. */
    uint32_t st = slot0_state();
    upd_handoff_t act = upd_handoff_action(upd_slot_of(st), true);
    if (act == UPD_HANDOFF_SELECT_AND_RESTART) {
        /* esp_rewrite_ota_data(ota_0): same slot -> same entry and seq, else
         * entry 0 with seq 1 on a blank otadata; state NEW (rollback on).    */
        esp_ota_select_entry_t two[2];
        const esp_partition_t *p = read_otadata(two, false);
        if (p == NULL) {
            fwh_fatal("boot chain: otadata unreadable at the updater's select");
        }
        int active = active_otadata(two);
        int next   = (active != -1) ? active : 0;
        uint32_t seq = (active != -1) ? two[active].ota_seq : 1u;
        two[next].ota_state = ESP_OTA_IMG_NEW;
        two[next].ota_seq   = seq;
        two[next].crc       = select_crc(&two[next]);
        raw_write_entry(p, next, &two[next]);
        s_stats.selects++;
    } else if (act != UPD_HANDOFF_RESTART) {
        fwh_fatal("boot chain: updater hand-over %d with a verifying ota_0", (int)act);
    }
    fwh_console_printf("[fwhost] updater (model): %s; esp_restart\n", upd_handoff_text(act));
    /* The handover record, then the updater's esp_restart (CPU0 software reset). */
    boot_handoff_t cur = *record();
    boot_handoff_handover(&cur, s_upd_rom, (uint32_t)s_upd_reason, false, record());
    const esp_partition_t *start = bootloader_pass((uint8_t)RESET_REASON_CPU0_SW);
    if (start != part_ota0()) {
        fwh_fatal("boot chain: the bootloader did not start ota_0 after the updater's hand-over");
    }
    s_running = start;
    s_stats.updater_us += fwh_now_us() - s_chain_start_us;
    s_stats.last_boot_delay_us = fwh_now_us() - s_chain_start_us;
#endif
}
