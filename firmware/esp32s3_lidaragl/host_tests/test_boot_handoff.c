/**
 * @file    test_boot_handoff.c
 * @brief   Host unit tests for the boot record the bootloader, the USB-drive
 *          updater and the flight program share
 *          (firmware/esp32s3_lidaragl_updater/shared/boot_handoff.h, pure part).
 *
 * @details DESIGN.md asks two things of this record:
 *
 *            - "The original reset reason is handed to the flight program (it
 *              otherwise sees only a software restart), so the recorder's boot
 *              event stays true." On a power-on the chain is bootloader ->
 *              updater -> software restart -> bootloader -> flight program; the
 *              flight program must read the power-on, not the restart.
 *            - one write per power-up (upd_logic.h gate 7, "a power cycle allows
 *              one retry"): the INSTALLED mark lives through every reset but a
 *              chip power-on.
 *
 *          RTC FAST memory holds random bits after power is applied, so a record
 *          must never be believed unless it is one this layout sealed. The
 *          tests walk the real chains a box goes through, step by step, with the
 *          ROM reset codes of components/soc/esp32s3/include/soc/reset_reasons.h
 *          and the esp_reset_reason_t values of
 *          components/esp_system/include/esp_system.h (IDF 6.0.1).
 */

#include "test_util.h"
#include "boot_handoff.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

TEST_GLOBALS

/* ESP32-S3 ROM reset reasons (soc/esp32s3/include/soc/reset_reasons.h). */
#define ROM_POWER_ON   0x01u   /* also chip brownout and super watchdog        */
#define ROM_CORE_SW    0x03u   /* RTC_CNTL_SW_SYS_RST: esp_restart()           */
#define ROM_MWDT0      0x07u   /* main watchdog 0 resets the digital core      */
#define ROM_CPU0_SW    0x0Cu   /* RTC_CNTL_SW_PROCPU_RST                       */
#define ROM_SYS_BROWN  0x0Fu   /* brownout resets the digital core             */

/* esp_reset_reason_t (esp_system/include/esp_system.h). */
#define RST_POWERON    1u
#define RST_SW         3u
#define RST_PANIC      4u
#define RST_TASK_WDT   6u
#define RST_BROWNOUT   9u

static char g_msg[256];

/* Deterministic pseudo-random words for the garbage-memory test. */
static uint32_t g_lcg = 0xC0FFEEu;
static uint32_t lcg32(void)
{
    /* Two LCG steps give a full 32-bit word (the top bits are the good ones). */
    g_lcg = g_lcg * 1664525u + 1013904223u;
    uint32_t hi = g_lcg >> 16;
    g_lcg = g_lcg * 1664525u + 1013904223u;
    return (hi << 16) | (g_lcg >> 16);
}

/** @brief One record's reason, flags and detail as a readable line. */
static void describe(const boot_handoff_t *h, char *out, size_t n)
{
    snprintf(out, n, "valid %d, reason 0x%02X, flags 0x%02X, detail %lu", (int)boot_handoff_valid(h),
             (unsigned)boot_handoff_rom_reason(h->value), (unsigned)boot_handoff_flags(h->value),
             (unsigned long)h->detail);
}

/** @brief True when @p h is valid and holds exactly these fields. */
static bool holds(const boot_handoff_t *h, uint8_t reason, uint8_t flags, uint32_t detail)
{
    return boot_handoff_valid(h) && boot_handoff_rom_reason(h->value) == reason &&
           boot_handoff_flags(h->value) == flags && h->detail == detail;
}

/* ===========================================================================
 *  The seal and its check
 * ===========================================================================*/
static void test_seal_and_check(void)
{
    printf("\n-- seal, pack and validity --\n");
    boot_handoff_t h;
    boot_handoff_seal(&h, ROM_POWER_ON, BOOT_HANDOFF_F_INSTALLED, RST_PANIC);
    ASSERT_TRUE(boot_handoff_valid(&h), "a sealed record is valid");
    ASSERT_TRUE(holds(&h, ROM_POWER_ON, BOOT_HANDOFF_F_INSTALLED, RST_PANIC), "it holds what was sealed");
    ASSERT_TRUE(sizeof(boot_handoff_t) == BOOT_HANDOFF_RESERVE_SIZE && BOOT_HANDOFF_RESERVE_SIZE == 16u,
                "the record is 16 bytes, the reserved RTC size");

    /* Pack and unpack round-trip for every reason and flag byte. */
    bool rt = true;
    for (unsigned r = 0; r < 256u; ++r) {
        for (unsigned f = 0; f < 256u; f += 17u) {
            uint32_t v = boot_handoff_pack((uint8_t)r, (uint8_t)f);
            rt = rt && boot_handoff_rom_reason(v) == r && boot_handoff_flags(v) == f &&
                 (v >> 24) == BOOT_HANDOFF_VERSION && ((v >> 16) & 0xFFu) == 0u;
        }
    }
    ASSERT_TRUE(rt, "pack/unpack round-trips every reason and flag byte, version on top");

    /* Every single-bit flip of a sealed record is refused (128 flips). */
    unsigned passed = 0;
    for (unsigned word = 0; word < 4u; ++word) {
        for (unsigned bit = 0; bit < 32u; ++bit) {
            boot_handoff_t c = h;
            uint32_t *w = (word == 0) ? &c.magic : (word == 1) ? &c.value : (word == 2) ? &c.detail : &c.check;
            *w ^= (1u << bit);
            if (boot_handoff_valid(&c)) {
                ++passed;
            }
        }
    }
    snprintf(g_msg, sizeof g_msg, "every one-bit flip of a sealed record is refused (%u of 128 pass)", passed);
    ASSERT_TRUE(passed == 0, g_msg);

    /* Value and detail swapped must not pass (the detail is rotated). */
    {
        /* The detail is itself a well-formed value word, so the swapped
         * record passes the layout checks and only the check word can tell. */
        boot_handoff_t c;
        boot_handoff_seal(&c, 0x12, 0x00, boot_handoff_pack(ROM_CORE_SW, BOOT_HANDOFF_F_INSTALLED));
        uint32_t t = c.value;
        c.value = c.detail;
        c.detail = t;
        ASSERT_TRUE(!boot_handoff_valid(&c), "value and detail swapped is refused");
    }

    /* Power-up memory: all zeros, all ones, and random words. */
    boot_handoff_t z;
    memset(&z, 0, sizeof z);
    ASSERT_TRUE(!boot_handoff_valid(&z), "an all-zero record is refused");
    memset(&z, 0xFF, sizeof z);
    ASSERT_TRUE(!boot_handoff_valid(&z), "an all-ones record is refused");
    unsigned random_pass = 0;
    for (unsigned i = 0; i < 200000u; ++i) {
        z.magic = lcg32();
        z.value = lcg32();
        z.detail = lcg32();
        z.check = lcg32();
        random_pass += boot_handoff_valid(&z) ? 1u : 0u;
        /* Right magic, random rest: the check word alone must hold the line. */
        z.magic = BOOT_HANDOFF_MAGIC;
        random_pass += boot_handoff_valid(&z) ? 1u : 0u;
    }
    snprintf(g_msg, sizeof g_msg, "400,000 random records (half with the right magic): %u believed", random_pass);
    ASSERT_TRUE(random_pass == 0, g_msg);

    /* A sealed record with a wrong version or a non-zero spare byte is refused
     * even with a matching check word (another layout wrote it).              */
    {
        boot_handoff_t c = h;
        c.value = (c.value & 0x00FFFFFFu) | (2u << 24);
        c.check = boot_handoff_check(c.value, c.detail);
        ASSERT_TRUE(!boot_handoff_valid(&c), "layout version 2 is refused");
        c = h;
        c.value |= 0x00010000u;
        c.check = boot_handoff_check(c.value, c.detail);
        ASSERT_TRUE(!boot_handoff_valid(&c), "a non-zero spare byte is refused");
    }

    /* NULLs never crash and never count as valid. */
    boot_handoff_seal(NULL, 1, 0, 0);
    boot_handoff_next(&h, ROM_POWER_ON, NULL);
    boot_handoff_handover(&h, ROM_POWER_ON, RST_POWERON, false, NULL);
    ASSERT_TRUE(!boot_handoff_valid(NULL), "NULL is not a valid record; NULL outputs are ignored");
}

/* ===========================================================================
 *  The chains a box really goes through
 * ===========================================================================*/
static void test_power_on_chain(void)
{
    printf("\n-- power-on: bootloader -> updater -> restart -> flight program --\n");
    boot_handoff_t rtc, next;
    char d[128];
    /* Power applied: RTC memory is noise. */
    rtc.magic = 0x1234ABCDu; rtc.value = 0xDEADBEEFu; rtc.detail = 7u; rtc.check = 0u;

    /* 1. Bootloader, ROM power-on: records the power-on, no flags. */
    boot_handoff_next(&rtc, ROM_POWER_ON, &next);
    describe(&next, d, sizeof d);
    snprintf(g_msg, sizeof g_msg, "bootloader at power-on records 0x01, no flags (%s)", d);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, 0u, 0u), g_msg);
    rtc = next;

    /* 2. Updater, no drive, hands over: HANDOVER set, its esp_reset_reason kept. */
    boot_handoff_handover(&rtc, ROM_POWER_ON, RST_POWERON, false, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_HANDOVER, RST_POWERON),
                "updater hand-over: reason 0x01 kept, HANDOVER set, detail ESP_RST_POWERON");
    rtc = next;

    /* 3. esp_restart(): the ROM sees a software reset. Both software codes. */
    {
        const uint8_t sw[] = { ROM_CORE_SW, ROM_CPU0_SW };
        for (size_t i = 0; i < 2; ++i) {
            boot_handoff_next(&rtc, sw[i], &next);
            describe(&next, d, sizeof d);
            snprintf(g_msg, sizeof g_msg,
                     "bootloader after the hand-over restart (ROM 0x%02X): the flight program reads the POWER-ON, "
                     "VIA_UPDATER, detail ESP_RST_POWERON (%s)", sw[i], d);
            ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_VIA_UPDATER, RST_POWERON), g_msg);
        }
    }
    rtc = next;

    /* 4. The flight program's own config-menu restart is a real software
     *    restart: the old power-on must not be carried again.                  */
    boot_handoff_next(&rtc, ROM_CORE_SW, &next);
    ASSERT_TRUE(holds(&next, ROM_CORE_SW, 0u, 0u),
                "the flight program's own restart records a software reset, not the old power-on");
}

static void test_one_write_per_power_up(void)
{
    printf("\n-- one write per power-up: INSTALLED --\n");
    boot_handoff_t rtc, next;
    boot_handoff_seal(&rtc, ROM_POWER_ON, 0u, 0u);

    /* The updater wrote an image and hands over. */
    boot_handoff_handover(&rtc, ROM_POWER_ON, RST_POWERON, true, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_HANDOVER | BOOT_HANDOFF_F_INSTALLED, RST_POWERON),
                "after an install the hand-over carries INSTALLED");
    rtc = next;
    boot_handoff_next(&rtc, ROM_CORE_SW, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_VIA_UPDATER | BOOT_HANDOFF_F_INSTALLED, RST_POWERON),
                "the new flight program boots with INSTALLED still set");
    rtc = next;

    /* The new image crashes: panic restarts by software, a watchdog resets the
     * core, a brownout resets the system. INSTALLED lives through all three.  */
    {
        const struct { uint8_t rom; const char *name; } r[] = {
            { ROM_CORE_SW, "software reset (panic)" }, { ROM_MWDT0, "watchdog" },
            { ROM_SYS_BROWN, "system brownout" },
        };
        for (size_t i = 0; i < 3; ++i) {
            boot_handoff_next(&rtc, r[i].rom, &next);
            snprintf(g_msg, sizeof g_msg, "INSTALLED survives a %s", r[i].name);
            ASSERT_TRUE(boot_handoff_valid(&next) &&
                        (boot_handoff_flags(next.value) & BOOT_HANDOFF_F_INSTALLED) != 0u &&
                        boot_handoff_rom_reason(next.value) == r[i].rom, g_msg);
            rtc = next;
        }
    }

    /* The updater runs again (rolled back) without installing: the mark stays,
     * so the same drive cannot write the same crashing image again.           */
    boot_handoff_handover(&rtc, ROM_SYS_BROWN, RST_BROWNOUT, false, &next);
    ASSERT_TRUE((boot_handoff_flags(next.value) & BOOT_HANDOFF_F_INSTALLED) != 0u,
                "an updater run that writes nothing keeps INSTALLED");
    rtc = next;

    /* Only a chip power-on clears it. */
    boot_handoff_next(&rtc, ROM_POWER_ON, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, 0u, 0u), "a power-on clears INSTALLED (a power cycle allows one retry)");
}

static void test_odd_orders(void)
{
    printf("\n-- odd orders --\n");
    boot_handoff_t rtc, next;

    /* HANDOVER set, but the next reset is a watchdog (the updater hung before
     * its restart): that is no hand-over; record the watchdog itself.         */
    boot_handoff_seal(&rtc, ROM_POWER_ON, BOOT_HANDOFF_F_HANDOVER | BOOT_HANDOFF_F_INSTALLED, RST_POWERON);
    boot_handoff_next(&rtc, ROM_MWDT0, &next);
    ASSERT_TRUE(holds(&next, ROM_MWDT0, BOOT_HANDOFF_F_INSTALLED, 0u),
                "HANDOVER followed by a watchdog records the watchdog, keeps INSTALLED");

    /* HANDOVER set and then power is cut: power-on wins, nothing carried. */
    boot_handoff_next(&rtc, ROM_POWER_ON, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, 0u, 0u), "HANDOVER followed by a power-on carries nothing");

    /* The updater finds no valid record (a bootloader without the step): it
     * falls back to its own ROM reading and still sets HANDOVER.             */
    memset(&rtc, 0, sizeof rtc);
    boot_handoff_handover(&rtc, ROM_MWDT0, RST_TASK_WDT, false, &next);
    ASSERT_TRUE(holds(&next, ROM_MWDT0, BOOT_HANDOFF_F_HANDOVER, RST_TASK_WDT),
                "hand-over with no valid record uses the updater's own ROM reason");
    boot_handoff_handover(NULL, ROM_POWER_ON, RST_POWERON, true, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_HANDOVER | BOOT_HANDOFF_F_INSTALLED, RST_POWERON),
                "hand-over with a NULL record works from its own readings");

    /* A garbage record never contributes a flag. */
    rtc.magic = BOOT_HANDOFF_MAGIC;
    rtc.value = boot_handoff_pack(ROM_POWER_ON, 0xFFu);
    rtc.detail = 0u;
    rtc.check = 0u;   /* wrong */
    boot_handoff_next(&rtc, ROM_CORE_SW, &next);
    ASSERT_TRUE(holds(&next, ROM_CORE_SW, 0u, 0u), "a record with a bad check passes on no flags");

    /* VIA_UPDATER and HANDOVER are not sticky: a second software reset after
     * the hand-over boot records itself.                                      */
    boot_handoff_seal(&rtc, ROM_POWER_ON, BOOT_HANDOFF_F_VIA_UPDATER, RST_POWERON);
    boot_handoff_next(&rtc, ROM_CPU0_SW, &next);
    ASSERT_TRUE(holds(&next, ROM_CPU0_SW, 0u, 0u), "VIA_UPDATER does not survive the next reset");
    /* The sticky set is exactly the two marks that must outlive a crash (the
     * one-write rule and the updater's own-fault mark); the per-boot hand-over
     * flags are never in it.                                                  */
    ASSERT_TRUE(BOOT_HANDOFF_STICKY_MASK == (BOOT_HANDOFF_F_INSTALLED | BOOT_HANDOFF_F_USB_ACTIVE) &&
                (BOOT_HANDOFF_STICKY_MASK & (BOOT_HANDOFF_F_HANDOVER | BOOT_HANDOFF_F_VIA_UPDATER)) == 0u,
                "INSTALLED and USB_ACTIVE are the sticky flags; HANDOVER and VIA_UPDATER are not");
    /* The four flags are four different bits. */
    ASSERT_TRUE((BOOT_HANDOFF_F_HANDOVER & BOOT_HANDOFF_F_VIA_UPDATER) == 0u &&
                (BOOT_HANDOFF_F_HANDOVER & BOOT_HANDOFF_F_INSTALLED) == 0u &&
                (BOOT_HANDOFF_F_HANDOVER & BOOT_HANDOFF_F_USB_ACTIVE) == 0u &&
                (BOOT_HANDOFF_F_VIA_UPDATER & BOOT_HANDOFF_F_INSTALLED) == 0u &&
                (BOOT_HANDOFF_F_VIA_UPDATER & BOOT_HANDOFF_F_USB_ACTIVE) == 0u &&
                (BOOT_HANDOFF_F_INSTALLED & BOOT_HANDOFF_F_USB_ACTIVE) == 0u,
                "the four flags are distinct bits");

    /* The hand-over never passes on a stale VIA_UPDATER or HANDOVER. */
    boot_handoff_seal(&rtc, ROM_POWER_ON, BOOT_HANDOFF_F_VIA_UPDATER | BOOT_HANDOFF_F_HANDOVER, 5u);
    boot_handoff_handover(&rtc, ROM_POWER_ON, RST_SW, false, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_HANDOVER, RST_SW),
                "hand-over keeps the reason, drops VIA_UPDATER, stores its own detail");
}

/* ===========================================================================
 *  USB_ACTIVE: the updater's own crash is told apart from the flight program's
 * ===========================================================================*/
static void test_usb_active(void)
{
    printf("\n-- USB_ACTIVE: the updater's own panic or watchdog --\n");
    boot_handoff_t rtc, next;

    /* Power-on: the bootloader records it, the updater starts its USB host and
     * marks that in the record, keeping the bootloader's reason.             */
    boot_handoff_seal(&rtc, ROM_POWER_ON, 0u, 0u);
    boot_handoff_update_flags(&rtc, ROM_POWER_ON, RST_POWERON, BOOT_HANDOFF_F_USB_ACTIVE, 0u, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_USB_ACTIVE, RST_POWERON),
                "the updater marks USB_ACTIVE, keeping the power-on reason");
    rtc = next;

    /* The updater panics (esp_restart_noos: a software reset of the core) or a
     * watchdog fires while the host runs: the mark lives through both, so the
     * next updater run knows the crash was its own.                           */
    {
        const struct { uint8_t rom; const char *name; } r[] = {
            { ROM_CORE_SW, "panic restart" }, { ROM_MWDT0, "main watchdog" }, { ROM_SYS_BROWN, "system brownout" },
        };
        for (size_t i = 0; i < 3; ++i) {
            boot_handoff_t c = rtc;
            boot_handoff_next(&c, r[i].rom, &next);
            snprintf(g_msg, sizeof g_msg, "USB_ACTIVE survives a %s, which records itself", r[i].name);
            ASSERT_TRUE(holds(&next, r[i].rom, BOOT_HANDOFF_F_USB_ACTIVE, 0u), g_msg);
        }
    }
    boot_handoff_next(&rtc, ROM_CORE_SW, &next);
    rtc = next;

    /* The next updater run hands over: the host is down, so the mark goes. */
    boot_handoff_handover(&rtc, ROM_CORE_SW, RST_PANIC, false, &next);
    ASSERT_TRUE(holds(&next, ROM_CORE_SW, BOOT_HANDOFF_F_HANDOVER, RST_PANIC),
                "the hand-over clears USB_ACTIVE and sets HANDOVER");

    /* With INSTALLED also set, the hand-over keeps INSTALLED and drops only
     * USB_ACTIVE.                                                             */
    boot_handoff_seal(&rtc, ROM_POWER_ON, BOOT_HANDOFF_F_USB_ACTIVE | BOOT_HANDOFF_F_INSTALLED, RST_POWERON);
    boot_handoff_handover(&rtc, ROM_POWER_ON, RST_POWERON, false, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_HANDOVER | BOOT_HANDOFF_F_INSTALLED, RST_POWERON),
                "hand-over with INSTALLED and USB_ACTIVE: INSTALLED stays, USB_ACTIVE goes");

    /* A chip power-on forgets it, like INSTALLED. */
    boot_handoff_seal(&rtc, ROM_CORE_SW, BOOT_HANDOFF_F_USB_ACTIVE, 0u);
    boot_handoff_next(&rtc, ROM_POWER_ON, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, 0u, 0u), "a power-on clears USB_ACTIVE");

    /* update_flags: clear first, then set; a bit named in both ends up set. */
    boot_handoff_seal(&rtc, ROM_POWER_ON, BOOT_HANDOFF_F_USB_ACTIVE, 9u);
    boot_handoff_update_flags(&rtc, ROM_MWDT0, 9u, 0u, BOOT_HANDOFF_F_USB_ACTIVE, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, 0u, 9u), "update_flags clears USB_ACTIVE, keeps reason and detail");
    boot_handoff_update_flags(&rtc, ROM_MWDT0, 9u, BOOT_HANDOFF_F_USB_ACTIVE, BOOT_HANDOFF_F_USB_ACTIVE, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_USB_ACTIVE, 9u),
                "a bit named in both set and clear ends up set");

    /* update_flags never carries a stale HANDOVER or VIA_UPDATER from the
     * record: only a set that names them asks for them.                       */
    boot_handoff_seal(&rtc, ROM_POWER_ON, BOOT_HANDOFF_F_HANDOVER | BOOT_HANDOFF_F_VIA_UPDATER, 1u);
    boot_handoff_update_flags(&rtc, ROM_POWER_ON, 1u, BOOT_HANDOFF_F_USB_ACTIVE, 0u, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, BOOT_HANDOFF_F_USB_ACTIVE, 1u),
                "update_flags drops HANDOVER and VIA_UPDATER found in the record");

    /* No valid record: the updater's own ROM reading and only the bits it sets. */
    memset(&rtc, 0xA5, sizeof rtc);
    boot_handoff_update_flags(&rtc, ROM_MWDT0, RST_TASK_WDT, BOOT_HANDOFF_F_USB_ACTIVE, 0u, &next);
    ASSERT_TRUE(holds(&next, ROM_MWDT0, BOOT_HANDOFF_F_USB_ACTIVE, RST_TASK_WDT),
                "update_flags on a garbage record starts from the updater's own reading");
    boot_handoff_update_flags(NULL, ROM_POWER_ON, RST_POWERON, 0u, 0u, &next);
    ASSERT_TRUE(holds(&next, ROM_POWER_ON, 0u, RST_POWERON), "update_flags on a NULL record works too");
    boot_handoff_update_flags(&rtc, ROM_POWER_ON, 0u, 0u, 0u, NULL);   /* NULL output: ignored */

    /* The pure step itself keeps the mark across a software reset after the
     * updater's crash (no HANDOVER, so the record describes the reset). When
     * the bootloader then starts anything but the updater, its own
     * forget_updater_usb_mark() (bootloader_start.c, ESP-only) reseals the
     * record without the bit; that reseal is the plain seal checked here.     */
    boot_handoff_seal(&rtc, ROM_CORE_SW, BOOT_HANDOFF_F_USB_ACTIVE | BOOT_HANDOFF_F_INSTALLED, 0u);
    boot_handoff_next(&rtc, ROM_CPU0_SW, &next);
    ASSERT_TRUE(holds(&next, ROM_CPU0_SW, BOOT_HANDOFF_F_USB_ACTIVE | BOOT_HANDOFF_F_INSTALLED, 0u),
                "boot_handoff_next keeps USB_ACTIVE across a software reset (the bootloader drops it later)");
    {
        boot_handoff_t c = next;
        uint8_t f = boot_handoff_flags(c.value);
        boot_handoff_seal(&c, boot_handoff_rom_reason(c.value), (uint8_t)(f & (uint8_t)~BOOT_HANDOFF_F_USB_ACTIVE),
                          c.detail);
        ASSERT_TRUE(holds(&c, ROM_CPU0_SW, BOOT_HANDOFF_F_INSTALLED, 0u),
                    "resealing without USB_ACTIVE keeps the reason, the detail and INSTALLED");
    }
}

int main(void)
{
    printf("== boot hand-over record (shared/boot_handoff.h) ==\n");
    test_seal_and_check();
    test_power_on_chain();
    test_one_write_per_power_up();
    test_odd_orders();
    test_usb_active();
    TEST_SUMMARY();
    return TEST_EXIT_CODE();
}
