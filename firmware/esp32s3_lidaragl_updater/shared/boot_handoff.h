/**
 * @file    boot_handoff.h
 * @brief   The boot record shared by the bootloader, the USB-drive updater and
 *          the flight program (D-089, v1.70). Header-only, builds on a host.
 *
 * @details WHY IT EXISTS
 *          On a chip power-on the bootloader starts the updater (factory), which
 *          looks for a drive and then restarts into the flight program. The
 *          flight program therefore only ever sees a software restart. This
 *          record carries the reset that really started the chain, so the flight
 *          recorder's boot event stays true.
 *
 *          WHO WRITES WHAT
 *            - The bootloader rewrites the record on EVERY boot, before it loads
 *              an app (boot_handoff_next()): the ROM reset reason of this boot,
 *              unless this boot is the updater's own handover restart, in which
 *              case the original reason and detail are carried forward and
 *              BOOT_HANDOFF_F_VIA_UPDATER is set.
 *            - The updater, just before its handover restart, sets
 *              BOOT_HANDOFF_F_HANDOVER and stores the reset reason it saw
 *              (esp_reset_reason(), which also knows panic and watchdog hints)
 *              in `detail` (boot_handoff_handover()). After writing an image it
 *              sets BOOT_HANDOFF_F_INSTALLED, which the bootloader keeps across
 *              every reset except a chip power-on, so a crash-looping new image
 *              is not written again and again from the same drive. While its
 *              USB host runs it holds BOOT_HANDOFF_F_USB_ACTIVE, so a crash of
 *              the updater itself is told apart from a flight-program crash
 *              (boot_handoff_update_flags()).
 *            - The flight program only reads (boot_handoff_read()).
 *
 *          WHERE IT LIVES (and why there)
 *          In the `custom` bytes of ESP-IDF's rtc_retain_mem_t
 *          (components/bootloader_support/include/esp_image_format.h), enabled by
 *          CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC. That area:
 *            - is RTC FAST memory, which a software reset, a watchdog reset and
 *              a brownout system reset leave alone (only power loss clears it);
 *            - has the same fixed address in the bootloader and in every app
 *              built with the same option: the bootloader computes it as
 *              SOC_RTC_DRAM_HIGH - ALIGN_UP(sizeof(rtc_retain_mem_t), 8)
 *              (bootloader_common_loader.c), the app links it into the NOLOAD
 *              section .rtc_reserved at the top of rtc_reserved_seg
 *              (esp_system/ld/esp32s3/memory.ld.in, sections.ld.in);
 *            - is taken OUT of the heap and of every other linker section. That
 *              matters: the flown configuration has
 *              CONFIG_ESP_SYSTEM_ALLOW_RTC_FAST_MEM_AS_HEAP=y, so without the
 *              option the top of RTC FAST memory is ordinary heap in the app.
 *          Alternatives rejected after reading the IDF 6.0.1 source:
 *            - RTC_CNTL_STORE0..7_REG: STORE1..7 are used by the ROM and IDF
 *              (calibration, boot time, XTAL, wake stub, reset hint, CRC;
 *              esp_rom/esp32s3/include/esp32s3/rom/rtc.h) and STORE0 is marked
 *              "Reserved" by the ROM with no stated owner;
 *            - RTC_NOINIT_ATTR variables or the top of RTC SLOW memory: their
 *              address is chosen by each app's linker, so the bootloader, the
 *              updater and the flight program could not agree on it.
 *
 *          WHAT EVERY BUILD THAT INCLUDES THE ESP SECTION MUST SET
 *            CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC=y
 *            CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE=0x10
 *            CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_IN_CRC is not set
 *          (the bootloader and BOTH apps; a mismatch moves the address and the
 *          #error below stops the build). The custom bytes must stay outside
 *          the IDF's CRC, or every write here would make the bootloader wipe the
 *          whole area as corrupt.
 *
 *          The pure part (layout, check, transitions) has no ESP-IDF header and
 *          builds into the host tests. The accessor at the end is compiled only
 *          when ESP_PLATFORM is defined (bootloader and app builds).
 */
#ifndef LIDARAGL_BOOT_HANDOFF_H
#define LIDARAGL_BOOT_HANDOFF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ===========================================================================
 *  Layout
 * ===========================================================================*/

/** "LAH1": LidarAGL handoff, layout 1. Changes whenever the layout changes. */
#define BOOT_HANDOFF_MAGIC          0x4C414831u
/** Layout version kept in value bits 31..24 (a second guard beside the magic). */
#define BOOT_HANDOFF_VERSION        1u
/** Bytes the record occupies; must equal CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE. */
#define BOOT_HANDOFF_RESERVE_SIZE   16u

/*  Flags, value bits 15..8.                                                   */
/** Set by the updater right before it restarts into the flight program.     */
#define BOOT_HANDOFF_F_HANDOVER     0x01u
/** Set by the bootloader: this boot is the updater's handover, so rom_reason
 *  and detail describe the reset that started the chain, not this one.       */
#define BOOT_HANDOFF_F_VIA_UPDATER  0x02u
/** Set by the updater after it wrote an image to ota_0. Kept by the bootloader
 *  across every reset but a chip power-on (the "one try per power-up" rule). */
#define BOOT_HANDOFF_F_INSTALLED    0x04u
/** Set by the updater while it has the USB host running, cleared before its
 *  hand-over. A panic or watchdog reset with this still set was the
 *  updater's own fault, so the next updater run hands over without looking
 *  for a drive again (no crash loop with the drive left in). Kept by the
 *  bootloader across every reset but a chip power-on, and cleared by the
 *  bootloader when it starts anything but the updater (bootloader_start.c,
 *  forget_updater_usb_mark()), so it never outlives the updater run.        */
#define BOOT_HANDOFF_F_USB_ACTIVE   0x08u
/** Flags the bootloader carries across non-power-on resets.                 */
#define BOOT_HANDOFF_STICKY_MASK    (BOOT_HANDOFF_F_INSTALLED | BOOT_HANDOFF_F_USB_ACTIVE)

/*  ESP32-S3 ROM reset reasons this file needs, copied from
 *  components/soc/esp32s3/include/soc/reset_reasons.h (soc_reset_reason_t).
 *  The ESP section below checks them against that header at compile time.
 *  Note 0x01 is shared: RESET_REASON_CHIP_POWER_ON, RESET_REASON_CHIP_BROWN_OUT
 *  and RESET_REASON_CHIP_SUPER_WDT are all 0x01 on this chip.                */
#define BOOT_HANDOFF_ROM_POWER_ON   0x01u  /* RESET_REASON_CHIP_POWER_ON        */
#define BOOT_HANDOFF_ROM_CORE_SW    0x03u  /* RESET_REASON_CORE_SW (esp_restart) */
#define BOOT_HANDOFF_ROM_CPU0_SW    0x0Cu  /* RESET_REASON_CPU0_SW               */

/**
 * @brief The record, 16 bytes, all words little-endian native.
 *
 * value: bits 7..0 ROM reset reason, 15..8 flags, 23..16 zero, 31..24 version.
 * detail: the esp_reset_reason_t the updater saw at its own start (0, which is
 *         ESP_RST_UNKNOWN, when the updater did not hand over).
 * check: boot_handoff_check(value, detail).
 */
typedef struct {
    uint32_t magic;   /**< BOOT_HANDOFF_MAGIC                                  */
    uint32_t value;   /**< reason, flags, version (see above)                  */
    uint32_t detail;  /**< updater's esp_reset_reason_t, or 0                  */
    uint32_t check;   /**< boot_handoff_check(value, detail)                   */
} boot_handoff_t;

/* C11 and C++11 both have a static assertion under different names. */
#ifdef __cplusplus
#define BOOT_HANDOFF_STATIC_ASSERT(c, m) static_assert(c, m)
#else
#define BOOT_HANDOFF_STATIC_ASSERT(c, m) _Static_assert(c, m)
#endif

/* The struct size is the contract with the reserved RTC area. */
BOOT_HANDOFF_STATIC_ASSERT(sizeof(boot_handoff_t) == BOOT_HANDOFF_RESERVE_SIZE, "boot_handoff_t size");

/* ===========================================================================
 *  Pure helpers (host-testable)
 * ===========================================================================*/

/**
 * @brief The check word over value and detail.
 *
 * @details RTC FAST memory holds random bits after power is applied. A record
 *          is believed only when the magic AND this word match, so random
 *          content passes with odds near 2^-64. The detail word is rotated so a
 *          swap of value and detail does not cancel out.
 *
 * @param value  packed value word
 * @param detail detail word
 * @return the check word
 */
static inline uint32_t boot_handoff_check(uint32_t value, uint32_t detail)
{
    /* Rotate detail by 11 bits; the constant keeps an all-zero record invalid. */
    uint32_t rot = (detail << 11) | (detail >> 21);
    return ~(value ^ rot ^ 0x5AC3E71Du);
}

/**
 * @brief Pack the value word.
 * @param rom_reason ROM reset reason (soc_reset_reason_t, fits 8 bits)
 * @param flags      BOOT_HANDOFF_F_* bits
 * @return the value word with the layout version in bits 31..24
 */
static inline uint32_t boot_handoff_pack(uint8_t rom_reason, uint8_t flags)
{
    /* Version on top, flags next, the reason in the low byte. */
    return ((uint32_t)BOOT_HANDOFF_VERSION << 24) | ((uint32_t)flags << 8) | (uint32_t)rom_reason;
}

/** @brief ROM reset reason held in a value word. */
static inline uint8_t boot_handoff_rom_reason(uint32_t value)
{
    return (uint8_t)(value & 0xFFu);
}

/** @brief Flags held in a value word. */
static inline uint8_t boot_handoff_flags(uint32_t value)
{
    return (uint8_t)((value >> 8) & 0xFFu);
}

/**
 * @brief Fill and seal a record.
 * @param h          record to write (NULL is ignored)
 * @param rom_reason ROM reset reason
 * @param flags      BOOT_HANDOFF_F_* bits
 * @param detail     updater's esp_reset_reason_t, or 0
 */
static inline void boot_handoff_seal(boot_handoff_t *h, uint8_t rom_reason, uint8_t flags,
                                     uint32_t detail)
{
    if (h == NULL) {
        return;
    }
    /* All four words are set together; check last, so it covers the rest. */
    h->magic  = BOOT_HANDOFF_MAGIC;
    h->value  = boot_handoff_pack(rom_reason, flags);
    h->detail = detail;
    h->check  = boot_handoff_check(h->value, h->detail);
}

/**
 * @brief Is this a record this layout wrote?
 * @param h record (NULL is invalid)
 * @return true when magic, version, the zero byte and the check all agree
 */
static inline bool boot_handoff_valid(const boot_handoff_t *h)
{
    if (h == NULL) {
        return false;
    }
    /* Magic first (cheap), then the layout fields, then the check word. */
    if (h->magic != BOOT_HANDOFF_MAGIC) {
        return false;
    }
    if ((h->value >> 24) != BOOT_HANDOFF_VERSION || ((h->value >> 16) & 0xFFu) != 0u) {
        return false;
    }
    return h->check == boot_handoff_check(h->value, h->detail);
}

/**
 * @brief The bootloader's step: the record for THIS boot.
 *
 * @details Rules, in order:
 *            1. A record that is not valid counts as absent.
 *            2. Sticky flags survive every reset except a chip power-on
 *               (ROM 0x01, which also covers chip brownout and super watchdog).
 *            3. If the previous record asked for a handover and this reset is
 *               a software reset, this boot IS the handover: carry the original
 *               reason and detail forward and set VIA_UPDATER.
 *            4. Otherwise record this boot's own ROM reason, detail 0.
 *
 * @param prev       record found in RTC memory at this boot (may be garbage or NULL)
 * @param rom_reason_now esp_rom_get_reset_reason(0) of this boot
 * @param out        record to write back (NULL is ignored)
 */
static inline void boot_handoff_next(const boot_handoff_t *prev, uint8_t rom_reason_now,
                                     boot_handoff_t *out)
{
    if (out == NULL) {
        return;
    }
    /* Rule 1: copy the previous record locally only if it is real. */
    const bool    prev_ok    = boot_handoff_valid(prev);
    const uint8_t prev_flags = prev_ok ? boot_handoff_flags(prev->value) : 0u;
    /* Rule 2: sticky bits die with a power-on, live through everything else. */
    uint8_t sticky = 0u;
    if (prev_ok && rom_reason_now != BOOT_HANDOFF_ROM_POWER_ON) {
        sticky = (uint8_t)(prev_flags & BOOT_HANDOFF_STICKY_MASK);
    }
    /* Rule 3: the updater's own restart carries the original reset forward. */
    const bool sw_reset = (rom_reason_now == BOOT_HANDOFF_ROM_CORE_SW) ||
                          (rom_reason_now == BOOT_HANDOFF_ROM_CPU0_SW);
    if (prev_ok && (prev_flags & BOOT_HANDOFF_F_HANDOVER) != 0u && sw_reset) {
        boot_handoff_seal(out, boot_handoff_rom_reason(prev->value),
                          (uint8_t)(BOOT_HANDOFF_F_VIA_UPDATER | sticky), prev->detail);
        return;
    }
    /* Rule 4: an ordinary boot records itself. */
    boot_handoff_seal(out, rom_reason_now, sticky, 0u);
}

/**
 * @brief The updater's own change to the record of this boot.
 *
 * @details Keeps the reason and detail the bootloader recorded (or, if the
 *          record is not valid, starts one from the updater's own reading),
 *          keeps the sticky flags, then clears @p clear and sets @p set.
 *          HANDOVER and VIA_UPDATER are never carried over by this step: only
 *          a @p set that names HANDOVER asks for one.
 *
 * @param cur            record of this boot (may be invalid or NULL)
 * @param rom_reason_now the updater's own esp_rom_get_reset_reason(0), used
 *                       only when @p cur is not valid
 * @param detail         value for the detail word (esp_reset_reason_t)
 * @param set            BOOT_HANDOFF_F_* bits to set
 * @param clear          BOOT_HANDOFF_F_* bits to clear (applied before @p set)
 * @param out            record to write back (NULL is ignored)
 */
static inline void boot_handoff_update_flags(const boot_handoff_t *cur, uint8_t rom_reason_now,
                                             uint32_t detail, uint8_t set, uint8_t clear,
                                             boot_handoff_t *out)
{
    if (out == NULL) {
        return;
    }
    /* Keep what the bootloader recorded; fall back to our own reading. */
    const bool ok     = boot_handoff_valid(cur);
    uint8_t    reason = ok ? boot_handoff_rom_reason(cur->value) : rom_reason_now;
    uint8_t    flags  = ok ? (uint8_t)(boot_handoff_flags(cur->value) & BOOT_HANDOFF_STICKY_MASK) : 0u;
    /* Clear first, then set, so a bit named in both ends up set. */
    flags = (uint8_t)(flags & (uint8_t)~clear);
    flags = (uint8_t)(flags | set);
    boot_handoff_seal(out, reason, flags, detail);
}

/**
 * @brief The updater's step before its handover restart.
 *
 * @param cur            record of this boot (written by the bootloader; may be invalid)
 * @param rom_reason_now the updater's own esp_rom_get_reset_reason(0), used
 *                       only when @p cur is not valid
 * @param app_reason     the updater's esp_reset_reason() (an esp_reset_reason_t)
 * @param installed      true if this run wrote an image to ota_0
 * @param out            record to write back (NULL is ignored)
 */
static inline void boot_handoff_handover(const boot_handoff_t *cur, uint8_t rom_reason_now,
                                         uint32_t app_reason, bool installed,
                                         boot_handoff_t *out)
{
    /* HANDOVER asks the bootloader to treat the coming software reset as this
     * chain's continuation; the USB host is down by now, so USB_ACTIVE goes. */
    uint8_t set = BOOT_HANDOFF_F_HANDOVER;
    if (installed) {
        set = (uint8_t)(set | BOOT_HANDOFF_F_INSTALLED);
    }
    boot_handoff_update_flags(cur, rom_reason_now, app_reason, set, BOOT_HANDOFF_F_USB_ACTIVE, out);
}

/* ===========================================================================
 *  ESP-IDF accessor (bootloader and app builds only)
 * ===========================================================================*/
#if defined(ESP_PLATFORM)

#include "sdkconfig.h"
#include "bootloader_common.h"      /* bootloader_common_get_rtc_retain_mem() */
#include "esp_image_format.h"       /* rtc_retain_mem_t                        */
#include "soc/reset_reasons.h"      /* soc_reset_reason_t                      */

#if !defined(CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC) || !defined(CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE)
#error "boot_handoff.h needs CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC=y and CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE=0x10"
#elif CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE != 16
#error "CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE must be 0x10 (BOOT_HANDOFF_RESERVE_SIZE) in the bootloader and both apps"
#endif
#if defined(CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_IN_CRC)
#error "CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_IN_CRC must be off: the IDF would wipe the area on every handoff write"
#endif

/* The copied ROM codes must be the chip's. */
BOOT_HANDOFF_STATIC_ASSERT(BOOT_HANDOFF_ROM_POWER_ON == (unsigned)RESET_REASON_CHIP_POWER_ON, "ROM power-on code");
BOOT_HANDOFF_STATIC_ASSERT(BOOT_HANDOFF_ROM_CORE_SW == (unsigned)RESET_REASON_CORE_SW, "ROM core software reset code");
BOOT_HANDOFF_STATIC_ASSERT(BOOT_HANDOFF_ROM_CPU0_SW == (unsigned)RESET_REASON_CPU0_SW, "ROM CPU0 software reset code");
/* The record sits at the start of `custom`, which must be word aligned. */
BOOT_HANDOFF_STATIC_ASSERT((offsetof(rtc_retain_mem_t, custom) % 4u) == 0u, "custom bytes not word aligned");
BOOT_HANDOFF_STATIC_ASSERT(sizeof(((rtc_retain_mem_t *)0)->custom) == sizeof(boot_handoff_t), "custom size");

/**
 * @brief Address of the record in RTC FAST memory.
 * @return the record, or NULL if the IDF returns no retain area
 */
static inline volatile boot_handoff_t *boot_handoff_slot(void)
{
    /* Same fixed address in the bootloader and in both apps (see the file
     * comment); the IDF returns it from both builds.                         */
    rtc_retain_mem_t *m = bootloader_common_get_rtc_retain_mem();
    if (m == NULL) {
        return NULL;
    }
    return (volatile boot_handoff_t *)(void *)m->custom;
}

/**
 * @brief Copy the record out of RTC memory.
 * @param out copy (NULL is ignored)
 * @return true if the copy is a valid record
 */
static inline bool boot_handoff_read(boot_handoff_t *out)
{
    volatile boot_handoff_t *s = boot_handoff_slot();
    if (out == NULL) {
        return false;
    }
    if (s == NULL) {
        out->magic = 0u;
        return false;
    }
    /* Word reads through the volatile pointer: the memory outlives this app. */
    out->magic  = s->magic;
    out->value  = s->value;
    out->detail = s->detail;
    out->check  = s->check;
    return boot_handoff_valid(out);
}

/**
 * @brief Write a record into RTC memory.
 * @param in record (NULL is ignored)
 * @return true if it was written and reads back equal
 */
static inline bool boot_handoff_write(const boot_handoff_t *in)
{
    volatile boot_handoff_t *s = boot_handoff_slot();
    if (in == NULL || s == NULL) {
        return false;
    }
    /* Invalidate first, so a reset in the middle leaves no half record that
     * could pass (the check word covers the rest anyway).                     */
    s->magic  = 0u;
    s->value  = in->value;
    s->detail = in->detail;
    s->check  = in->check;
    s->magic  = in->magic;
    return s->magic == in->magic && s->value == in->value &&
           s->detail == in->detail && s->check == in->check;
}

#endif /* ESP_PLATFORM */

#ifdef __cplusplus
}
#endif

#endif /* LIDARAGL_BOOT_HANDOFF_H */
