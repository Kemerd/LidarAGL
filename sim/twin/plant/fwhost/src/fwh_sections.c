/**
 * @file    fwh_sections.c
 * @brief   Markers that bracket the firmware's writable data and its RTC
 *          no-init data in the linked host image.
 *
 * @details COFF grouped sections: the linker merges `.fwd$a`, `.fwd$m` and
 *          `.fwd$z` into one `.fwd` section, sorted by the text after `$`.
 *          shim/fwh_force.h places all firmware statics in `.fwd$m`, and
 *          shim/esp_attr.h places RTC_NOINIT_ATTR variables in `.fwr$m`, so
 *          the bytes from a `$a` marker to its `$z` marker are exactly the
 *          firmware's data (plus the two one-byte markers and any padding).
 *          This file is host code and is NOT compiled with fwh_force.h.
 */

__attribute__((section(".fwd$a"))) char fwh_fwd_start = 1;   /**< firmware .data begins */
__attribute__((section(".fwd$z"))) char fwh_fwd_end   = 1;   /**< firmware .data ends   */
__attribute__((section(".fwr$a"))) char fwh_fwr_start = 1;   /**< RTC no-init begins    */
__attribute__((section(".fwr$z"))) char fwh_fwr_end   = 1;   /**< RTC no-init ends      */
