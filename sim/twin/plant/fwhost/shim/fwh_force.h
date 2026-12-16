/**
 * @file    fwh_force.h
 * @brief   Force-included (clang `-include`) into every FIRMWARE translation
 *          unit, never into host code. It changes no firmware source line.
 *
 * @details Chip-like reset needs every firmware static (file scope AND
 *          function-local) to return to its load-time value, exactly as the
 *          ROM bootloader re-copies .data and zeroes .bss on every reset.
 *
 *          The pragmas below put all writable data the firmware TU defines
 *          into ONE grouped COFF section, `.fwd$m`. The host defines two
 *          one-byte markers in `.fwd$a` and `.fwd$z` (src/fwh_sections.c); the
 *          linker sorts grouped sections by the text after `$`, so everything
 *          the firmware owns lies between the two markers. The host snapshots
 *          that span once, before any firmware code has run, and copies it back
 *          on every chip reset.
 *
 *          The firmware TUs are also compiled with `-fno-zero-initialized-in-bss`
 *          so zero-initialised statics are emitted as initialised data and land
 *          in the same section rather than in an anonymous .bss.
 *
 *          `RTC_NOINIT_ATTR` (shim/esp_attr.h) uses an explicit section
 *          attribute, `.fwr$m`, which wins over the pragma, so RTC no-init data
 *          sits in its own span with its own rules (README, "Reset model").
 *
 *          Const data is left in .rdata: it never changes, so it needs no
 *          restore.
 */
#ifndef FWHOST_FWH_FORCE_H
#define FWHOST_FWH_FORCE_H

#pragma data_seg(".fwd$m")
#pragma bss_seg(".fwd$m")
#pragma const_seg()

#endif /* FWHOST_FWH_FORCE_H */
