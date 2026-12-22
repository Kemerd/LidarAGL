# Build configuration: LidarAGL v1.70 (USB-drive updater, D-089), 2026-12-22

**State: CURRENT for v1.70. Not flown.**

v1.70 is built from `sdkconfig.v1.70` in this folder: the flown v1.65 configuration
(`../2026-12-09/sdkconfig.flown_v1.65`) with only the lines the new flash layout, app rollback and the boot record
need. Every other line is the flown one. `sdkconfig.v1.70.diff` is the exact difference (`diff -u`, line endings
ignored: git stores both files LF, the working tree checks them out CRLF).

## Files

| File | What it is |
|---|---|
| `sdkconfig.v1.70` | The configuration v1.70 is built from, as the ESP-IDF 6.0.1 build rewrites it (kconfgen output; a build started from it leaves it byte-identical). SHA-256 `27aa065536e7105d4a415e6aa61c238da43243e2e75f4e013d53a7fea28193a4` as checked out (CRLF), `f3a6032f2d0116a50fc17861aa9a610c884727e72bec1670fee21711d5232ba3` with LF line endings. |
| `sdkconfig.v1.70.diff` | `diff -u` of the flown file against it. |
| `README.md` | This record. |

## How it was made

The flown file plus the four lines a person sets, then one build to let the IDF settle what those lines imply:

```
CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y
CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC=y
CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE=0x10
# CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_IN_CRC is not set
```

The build's own rewrite of that input is what is stored here. A second build started from the stored file left it
unchanged (the earlier agents' `.tmp/build_v170b` and this lane's `.tmp/build_v170c`).

## Every line that differs from the flown configuration, and why

| Line (sdkconfig.v1.70) | Flown | v1.70 | Set by | Why |
|---|---|---|---|---|
| 696 `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` | not set | `y` | hand | `firmware/esp32s3_lidaragl_updater/DESIGN.md` "Who boots": the IDF's normal boot choice runs with app rollback, so a new image boots `PENDING_VERIFY` and must confirm itself (`main/boot_confirm.c`); an image that resets unconfirmed is marked `ABORTED` and the updater selects it again. |
| 698 `# CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK is not set` | (absent) | not set | build | Kconfig `bootloader/Kconfig.projbuild`: the anti-rollback option depends on app rollback, so it becomes visible and is written with its default, off. Nothing changes: no eFuse secure version is used. |
| 789 `CONFIG_BOOTLOADER_RESERVE_RTC_SIZE` | `0` | `0x10` | build | Kconfig: `default 0x10 if BOOTLOADER_RESERVE_RTC_MEM`. This is the IDF's own part of `rtc_retain_mem_t` (partition, reboot counter, flags, CRC); the IDF uses it only for fast deep-sleep wake and the factory-reset GPIO, both unused here. |
| 790 `CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC` | not set | `y` | hand | The boot record of `firmware/esp32s3_lidaragl_updater/shared/boot_handoff.h` lives in the `custom` bytes of `rtc_retain_mem_t`: RTC FAST memory at the same fixed address in the bootloader and both apps, outside the heap (the flown file has `CONFIG_ESP_SYSTEM_ALLOW_RTC_FAST_MEM_AS_HEAP=y`, so without this the top of RTC FAST memory is heap). It carries the reset that started the chain (power-on, brownout, panic) to the flight program, which after the updater's hand-over sees only a software restart. |
| 791 `# CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_IN_CRC is not set` | (absent) | not set | hand | Must stay out of the IDF's CRC, or every write of the record would make the bootloader wipe the whole area (`bootloader_common_loader.c` `rtc_retain_mem_size()`); `boot_handoff.h` refuses to build otherwise. |
| 792 `CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE` | (absent) | `0x10` | hand | `sizeof(boot_handoff_t)`, 16 bytes; `boot_handoff.h` refuses any other value. The same three CUSTOM lines must be in the updater's and the bootloader's configuration, or the record's address moves. |
| 794 `CONFIG_BOOTLOADER_RESERVE_RTC_MEM` | (absent) | `y` | build | Kconfig: `BOOTLOADER_CUSTOM_RESERVE_RTC` selects it. Takes the 32-byte `rtc_retain_mem_t` (`.rtc_reserved`) out of RTC FAST memory's other uses. |
| 3599 `CONFIG_APP_ROLLBACK_ENABLE` | not set | `y` | build | The deprecated alias the IDF keeps in sync (`bootloader/sdkconfig.rename`: `CONFIG_APP_ROLLBACK_ENABLE` -> `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`). |
| 3600 `# CONFIG_APP_ANTI_ROLLBACK is not set` | (absent) | not set | build | Alias of line 698. |

Nothing else differs. In particular these stay as flown:

- `CONFIG_PARTITION_TABLE_CUSTOM=y`, `CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"`,
  `CONFIG_PARTITION_TABLE_OFFSET=0x8000`, `CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y`: the new layout (updater in `factory`
  0x10000, flight program in `ota_0` 0xA0000 size 0x180000, `otadata` 0x220000, `flightlog` 0x222000) comes in
  through `firmware/esp32s3_lidaragl/partitions.csv`, not through the configuration.
- The CPU, power management, brown-out (`CONFIG_ESP_BROWNOUT_DET_LVL=7`, `CONFIG_ESP_BROWNOUT_USE_INTR=y`), watchdog,
  console, log and radio settings.

## Build command

Out of tree, as v1.69 was (`.claude/worktrees/fw5/.tmp/build_v169.ps1`), with the sdkconfig copied into the build
folder as its own:

```
idf.py -B <build> -D SDKCONFIG=<build>/sdkconfig -D SLEEP_MODE_ENABLE=0 -D DEMO_MODE=0 build
```

ESP-IDF 6.0.1 at `C:/esp/v6.0.1/esp-idf`, tools `C:/Espressif/tools`, Python venv
`C:/Espressif/tools/python/v6.0.1/venv`. The lane's script is `.tmp/build_v170.ps1` (worktree `usbup`); the results
(image size against the `ota_0` slot, warning count) are in the lane report.

One line in every build of this layout is the IDF's generic size check, not a compiler or linker warning:
`Warning: 1/2 app partitions are too small for binary LidarAGL.bin ... Part 'factory' ... (overflow ...)`.
`tools/cmake/post_build_validation.cmake` checks the image against every `app` partition with no subtype filter, and
the flight program does not fit the updater's `factory` slot, which it never goes into. Checked against `ota_0`
alone (`check_sizes.py --type app --subtype ota_0`) it fits.
