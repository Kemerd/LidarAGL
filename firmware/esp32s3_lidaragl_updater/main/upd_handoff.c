/**
 * @file    upd_handoff.c
 * @brief   LidarAGL updater: slot state, image check, boot record, hand-over.
 *          See upd_handoff.h.
 */
#include "upd_handoff.h"

#include <string.h>

#include "esp_log.h"
#include "esp_system.h"
#include "esp_rom_sys.h"
#include "esp_ota_ops.h"
#include "esp_image_format.h"
#include "esp_flash_partitions.h"
#include "bootloader_common.h"
#include "upd_usb.h"

static const char *TAG = "upd";

const esp_partition_t *upd_ota0(void)
{
    /* Looked up once; the table never changes while the updater runs. */
    static const esp_partition_t *s_ota0;
    if (s_ota0 == NULL) {
        s_ota0 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    }
    return s_ota0;
}

/**
 * @brief Map an esp_ota_img_states_t to the pure logic's slot state.
 * @details Values from bootloader_support/include/esp_flash_partitions.h. A
 *          value outside the enum is treated like UNDEFINED, which is how the
 *          bootloader treats it too (bootloader_common_ota_select_valid()
 *          rejects only INVALID and ABORTED).
 */
static upd_slot_state_t map_state(uint32_t s)
{
    switch (s) {
    case ESP_OTA_IMG_NEW:            return UPD_SLOT_NEW;
    case ESP_OTA_IMG_PENDING_VERIFY: return UPD_SLOT_PENDING;
    case ESP_OTA_IMG_VALID:          return UPD_SLOT_VALID;
    case ESP_OTA_IMG_INVALID:        return UPD_SLOT_INVALID;
    case ESP_OTA_IMG_ABORTED:        return UPD_SLOT_ABORTED;
    default:                         return UPD_SLOT_UNDEFINED;
    }
}

upd_slot_state_t upd_slot_state(void)
{
    const esp_partition_t *otadata =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, NULL);
    if (otadata == NULL || otadata->erase_size == 0u || otadata->size < 2u * otadata->erase_size) {
        return UPD_SLOT_NO_ENTRY;
    }

    /* Two entries, one per sector, as esp_ota_ops.c read_otadata() lays them. */
    esp_ota_select_entry_t e[2];
    bool                   ok[2] = { false, false };
    for (unsigned i = 0; i < 2u; ++i) {
        if (esp_partition_read(otadata, i * otadata->erase_size, &e[i], sizeof e[i]) != ESP_OK) {
            continue;
        }
        /* Blank (0xFFFFFFFF) or torn entries do not count. */
        ok[i] = (e[i].ota_seq != UINT32_MAX) && (e[i].crc == bootloader_common_ota_select_crc(&e[i]));
    }

    /* With one OTA slot every valid entry names ota_0; the newest one is what
     * the bootloader acts on.                                                */
    int pick = -1;
    for (int i = 0; i < 2; ++i) {
        if (ok[i] && (pick < 0 || e[i].ota_seq > e[pick].ota_seq)) {
            pick = i;
        }
    }
    return (pick < 0) ? UPD_SLOT_NO_ENTRY : map_state(e[pick].ota_state);
}

bool upd_slot_verify(uint32_t *image_len)
{
    if (image_len != NULL) {
        *image_len = 0u;
    }
    const esp_partition_t *p = upd_ota0();
    if (p == NULL) {
        return false;
    }
    /* The same check the bootloader and esp_ota_set_boot_partition() make:
     * header, segments, checksum and the appended SHA-256.                  */
    esp_image_metadata_t meta;
    memset(&meta, 0, sizeof meta);
    const esp_partition_pos_t pos = { .offset = p->address, .size = p->size };
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) != ESP_OK) {
        return false;
    }
    if (image_len != NULL) {
        *image_len = meta.image_len;
    }
    return true;
}

upd_reset_kind_t upd_reset_kind(const boot_handoff_t *rec)
{
    const esp_reset_reason_t r = esp_reset_reason();
    /* The record says the updater had USB running when this reset came. */
    const bool usb_was_active = boot_handoff_valid(rec) &&
                                (boot_handoff_flags(rec->value) & BOOT_HANDOFF_F_USB_ACTIVE) != 0u;
    switch (r) {
    case ESP_RST_POWERON:
        return UPD_RESET_POWER_ON;
    case ESP_RST_SW:
        return UPD_RESET_SOFTWARE;
    case ESP_RST_BROWNOUT:
        return UPD_RESET_BROWNOUT;
    case ESP_RST_PANIC:
        return usb_was_active ? UPD_RESET_UPDATER_FAULT : UPD_RESET_PANIC;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
        return usb_was_active ? UPD_RESET_UPDATER_FAULT : UPD_RESET_WATCHDOG;
    default:
        return UPD_RESET_OTHER;
    }
}

bool upd_record_flags(uint8_t set, uint8_t clear)
{
    boot_handoff_t cur;
    boot_handoff_t next;
    /* Keep the bootloader's reason and the detail word as they are. */
    const bool ok = boot_handoff_read(&cur);
    boot_handoff_update_flags(&cur, (uint8_t)esp_rom_get_reset_reason(0),
                              ok ? cur.detail : 0u, set, clear, &next);
    return boot_handoff_write(&next);
}

bool upd_record_installed(void)
{
    boot_handoff_t cur;
    return boot_handoff_read(&cur) &&
           (boot_handoff_flags(cur.value) & BOOT_HANDOFF_F_INSTALLED) != 0u;
}

bool upd_handover(upd_handoff_t action, bool installed)
{
    if (action == UPD_HANDOFF_WAIT_FOR_DRIVE) {
        return false;
    }
    /* Select again when the slot is not confirmed: a fresh NEW entry, so the
     * bootloader boots it with rollback (esp_ota_set_boot_partition verifies
     * the image itself before it writes otadata).                            */
    if (action == UPD_HANDOFF_SELECT_AND_RESTART) {
        const esp_partition_t *p = upd_ota0();
        const esp_err_t err = (p != NULL) ? esp_ota_set_boot_partition(p) : ESP_ERR_NOT_FOUND;
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "select ota_0: %s", esp_err_to_name(err));
            return false;
        }
    }

    /* USB host down, PHY back to USB-Serial-JTAG (DESIGN.md: before every
     * restart).                                                              */
    upd_usb_stop();

    /* Tell the bootloader the coming software reset is this chain's hand-over,
     * and the flight program what really started it.                         */
    boot_handoff_t cur;
    boot_handoff_t next;
    (void)boot_handoff_read(&cur);
    boot_handoff_handover(&cur, (uint8_t)esp_rom_get_reset_reason(0),
                          (uint32_t)esp_reset_reason(), installed, &next);
    if (!boot_handoff_write(&next)) {
        ESP_LOGW(TAG, "boot record write did not read back");
    }

    ESP_LOGI(TAG, "hand over: %s", upd_handoff_text(action));
    esp_restart();
    return false; /* not reached */
}
