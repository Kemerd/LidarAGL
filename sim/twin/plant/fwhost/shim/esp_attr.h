/**
 * @file    esp_attr.h
 * @brief   Host shim of ESP-IDF 6.0.3 `components/esp_common/include/esp_attr.h`.
 *
 * @details Only the attribute the firmware uses is provided. On the chip
 *          RTC_NOINIT_ATTR places a variable in `.rtc_noinit`, which the startup
 *          code neither copies nor zeroes, so it "keeps its value after restart
 *          or during a deep sleep / wake cycle" (esp_attr.h comment) and loses it
 *          on power-on (docs/en/api-guides/memory-types.rst line 157;
 *          docs/en/api-reference/system/system_time.rst line 11: the RTC domain
 *          persists across all resets except power-on).
 *
 *          On the host the variable goes to the grouped COFF section `.fwr$m`,
 *          bracketed by markers in src/fwh_sections.c. The host leaves that span
 *          alone on SW, panic, TWDT and brown-out resets and refills it with a
 *          deterministic pattern on power-on (README, "Reset model").
 *
 *          `used` is there for the host compiler only. Without it clang's
 *          GlobalOpt sees that app_main.c's `s_sim_cfg_boot_flag` is only ever
 *          0 (its C initial value) or SIM_CFG_BOOT_MAGIC and shrinks it to a
 *          one-byte boolean, so a power-on garbage byte with bit 0 set reads as
 *          "magic present" and the bench config menu opens on its own. The
 *          flown GCC image keeps the full word (build/LidarAGL.map line 19087:
 *          `.rtc_noinit.0 0x50000000 0x4 ... app_main.c.obj`). Listing the
 *          variable in llvm.used stops the shrink and keeps the 4-byte layout.
 */
#ifndef FWHOST_ESP_ATTR_H
#define FWHOST_ESP_ATTR_H

#define RTC_NOINIT_ATTR __attribute__((section(".fwr$m"), used))

#endif /* FWHOST_ESP_ATTR_H */
