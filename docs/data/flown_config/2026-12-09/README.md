# Flown configuration evidence: LidarAGL v1.65 (2026-12-09)

**State: CURRENT**

| | |
|---|---|
| Date | 2026-12-09 |
| Branch | `swarm/firmware` (worktree `.claude/worktrees/firmware`) |
| Flight sources | every file the ESP-IDF build reads (`CMakeLists.txt`, `main/`, `partitions.csv`, `sdkconfig.defaults`, `assets/clips/`) is blob-identical to `dev` = `main` = `a2e380a` (v1.65), now under `firmware/esp32s3_lidaragl/` |
| Build commit | clean build at `bf4d940`; SLEEP_MODE_ENABLE=0 variant at `b9cddc5` (no file the IDF build reads differs between them) |

## Why this folder exists

The v1.65 image on the aircraft was built in the main checkout from the
git-ignored `L:/Dev/LidarAGL/sdkconfig`, which overrides `sdkconfig.defaults`.
Nihil builds out of tree, where the sdkconfig is generated from
`sdkconfig.defaults` alone. This folder keeps the flown sdkconfig and records
every place where the two disagree, so a silent configuration change cannot
ride in with the port. Nothing here changes `sdkconfig.defaults`; whether to
align it is the lead's decision.

## Files

| File | What it is |
|---|---|
| `sdkconfig.flown_v1.65` | Unmodified copy of `L:/Dev/LidarAGL/sdkconfig` (last written 2026-07-25 15:22 -0700, 90,593 bytes as CRLF, SHA-256 `6bc46014528f463ae32e62f2a13d3157f963df6d4a99be9d6d035143e4b56e76`; git stores it LF-normalised). Header: ESP-IDF 6.0.1. No credentials (WiFi/BT never started; no SSID, password, key or token entries). |
| `README.md` | This record. |

## Provenance of the flown image (read-only evidence, `L:/Dev/LidarAGL/build/`)

| Item | Value |
|---|---|
| `LidarAGL.bin` | 1,097,680 bytes, written 2026-10-12 13:13 -0700, SHA-256 `a772102e39f19caa9a8410e3a752e4daec18c6addfa2242c21cc3e90cc6fc549`, contains `v1.65` |
| ESP-IDF | `C:/esp/v6.0.1/esp-idf`, git revision `v6.0.1` (`project_description.json`) |
| Toolchain | `xtensa-esp-elf` `esp-15.2.0_20251204` (`C:/Espressif/tools`) |
| CMake cache `DEMO_MODE` | `0` (flight build) |
| CMake cache `SLEEP_MODE_ENABLE` | **`0`: light-sleep DISABLED in the flown image** |
| CMake cache `project_version` | `9861703` (stale since the build folder's last configure; the image itself says v1.65) |

## Commands run

ESP-IDF 6.0.3 at `L:/Tools/esp-idf`; Python env
`L:/Tools/esp-idf-tools/python_env/idf6.0_py3.10_env`; cmake 4.0.3 and ninja
1.12.1 from `L:/Tools/esp-idf-tools/tools`; `xtensa-esp-elf`
`esp-15.2.0_20251204` from `C:/Espressif/tools` (the exact version 6.0.3's
`tools.json` names; `L:/Tools/esp-idf-tools` holds only the RISC-V compiler).
Environment: `IDF_PATH`, `IDF_TOOLS_PATH`, `IDF_PYTHON_ENV_PATH` set to those
folders, `ESP_IDF_VERSION=6.0`, the tool folders prepended to `PATH`. Each
build ran as a Nihil job from a build folder with no `CMakeCache.txt`.

`nihil build firmware esp32s3_lidaragl` was tried first and refused
("unknown target"): no Nihil project file exists yet, so it only knew the
shipped example targets.

```
cd firmware/esp32s3_lidaragl
idf.py -B <worktree>/.tmp/build/esp32s3_lidaragl -D SDKCONFIG=<worktree>/.tmp/build/esp32s3_lidaragl/sdkconfig build
idf.py -B <worktree>/.tmp/build/esp32s3_lidaragl_sleep0 -D SDKCONFIG=<worktree>/.tmp/build/esp32s3_lidaragl_sleep0/sdkconfig -D SLEEP_MODE_ENABLE=0 build
```

The second build only adds the flown cache variable, to separate its effect
on the image from the IDF version's. Its generated sdkconfig is byte-identical
to the first build's (SHA-256 `812fde591eba4154b8a82f0793d65c845140fa9168c7d798100cbe163676e02b`, 91,109 bytes, header ESP-IDF 6.0.3).
Configure printed `LidarAGL: FLIGHT build (DEMO_MODE off)` for both, then
`light-sleep enabled (default)` and `light-sleep DISABLED (SLEEP_MODE_ENABLE=0)`
respectively. Both builds embedded all 28 clips in `assets/clips/`.

## Image size

| Image | `LidarAGL.bin` bytes | vs flown |
|---|---:|---:|
| Flown v1.65 (IDF 6.0.1, flown sdkconfig, `SLEEP_MODE_ENABLE=0`) | 1,097,680 | 0 |
| New, clean (IDF 6.0.3, `sdkconfig.defaults` only, sleep enabled) | 1,099,616 | +1,936 |
| New, `-D SLEEP_MODE_ENABLE=0` (IDF 6.0.3, `sdkconfig.defaults` only) | 1,099,504 | +1,824 |

## sdkconfig differences: flown vs generated

Every `CONFIG_` line is compared, both `CONFIG_X=value` and
`# CONFIG_X is not set`; only the other comment lines (banner, section titles)
are ignored. 1,623 keys in the flown file, 1,628 in the generated one,
**18 differ**. "(absent)" means the key does not appear in that file.

| # | Key | Flown v1.65 (IDF 6.0.1) | Generated (IDF 6.0.3, sdkconfig.defaults only) |
|---|-----|-------------------------|-----------------------------------------------|
| 1 | `CONFIG_IDF_INIT_VERSION` | `"6.0.1"` | `"6.0.3"` |
| 2 | `CONFIG_BT_BLE_LOG_UHCI_OUT_ENABLED` | `is not set` | (absent) |
| 3 | `CONFIG_ESP_TLS_USE_SECURE_ELEMENT` | `is not set` | (absent) |
| 4 | `CONFIG_ESP_HTTPS_SERVER_EVENT_POST_TIMEOUT` | `2000` | (absent) |
| 5 | `CONFIG_MBEDTLS_X509_TRUSTED_CERT_CALLBACK` | `is not set` | `y` |
| 6 | `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY` | `is not set` | `y` |
| 7 | `CONFIG_MBEDTLS_TLS_DISABLED` | `is not set` | (absent) |
| 8 | `CONFIG_MBEDTLS_BIGNUM_C` | `y` | (absent) |
| 9 | `CONFIG_SOC_USB_FSLS_PHY_NUM` | (absent) | `1` |
| 10 | `CONFIG_SECURE_BOOT_IMAGE_DIGEST_LEN` | (absent) | `32` |
| 11 | `CONFIG_SECURE_BOOT_ROM_FAST_WAKE_RESERVE_SIZE` | (absent) | `0` |
| 12 | `CONFIG_BT_LOG_CRITICAL_ONLY` | (absent) | `is not set` |
| 13 | `CONFIG_ESP_HTTP_CLIENT_STRICT_HEADER_BUFFER` | (absent) | `y` |
| 14 | `CONFIG_HTTPD_ENABLE_EVENTS` | (absent) | `y` |
| 15 | `CONFIG_ESP_PHY_ENABLE_VERSION_PRINT` | (absent) | `y` |
| 16 | `CONFIG_MBEDTLS_PSA_ITS_CUSTOM_STORAGE_BACKEND` | (absent) | `is not set` |
| 17 | `CONFIG_MBEDTLS_CONSTANT_TIME_PRIME_GEN` | (absent) | `is not set` |
| 18 | `CONFIG_MBEDTLS_SECURE_ELEMENT_DRIVER_ENABLED` | (absent) | `is not set` |

## Reading

- None of the 18 is a setting `sdkconfig.defaults` names or that the firmware
  reads: they are the Kconfig options ESP-IDF itself added, removed or
  re-defaulted between 6.0.1 and 6.0.3 (init version, TLS/mbedTLS, HTTP
  server/client, BT logging, secure-boot and PHY bookkeeping). Every option
  the project sets (target, partition table, 4 MB flash, radios, power
  management, tickless idle, DFS, USB-Serial-JTAG console, log level, main
  stack, task watchdog, `-O2` performance optimisation) has the same value in
  both files.
- The difference that does change the flight image is **not in sdkconfig**:
  the flown build folder's CMake cache held `SLEEP_MODE_ENABLE=0`, so v1.65
  flew with light-sleep disabled. A fresh build (Nihil, or `flash_esp32.bat`
  in a new build folder, which passes only `-DDEMO_MODE=0`) produces an image
  with light-sleep **enabled**. Which one the port should ship is the lead's
  decision.
- Both files resolve `CONFIG_ESP_WIFI_ENABLED=y` even though
  `sdkconfig.defaults` writes `=n` (the option is not user-settable on this
  IDF); `CONFIG_BT_ENABLED` is unset in both. The two agree, so this is not a
  port difference.
