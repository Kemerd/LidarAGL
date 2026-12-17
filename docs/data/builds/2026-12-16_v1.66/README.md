# Build evidence: LidarAGL v1.66 (2026-12-16)

This is the image built from the commit below for the aircraft unit; check the file against the hashes before flashing.

## Source and configuration

| Item | Value |
|---|---|
| Commit | `b28ebcb45792fc9fef2138b91da457e72c17f991` (dev, "FW2 v1.66" landing) |
| Version string in the image | `v1.66` |
| Toolchain | ESP-IDF 6.0.1 at `C:/esp/v6.0.1/esp-idf`, its own Xtensa GCC |
| Configuration | the flown sdkconfig, `docs/data/flown_config/2026-12-09/sdkconfig.flown_v1.65`, SHA-256 `6bc46014528f463ae32e62f2a13d3157f963df6d4a99be9d6d035143e4b56e76`; the build left it byte-identical |
| Light sleep | off, `SLEEP_MODE_ENABLE=0` (decision D-070); configure printed `LidarAGL: light-sleep DISABLED (SLEEP_MODE_ENABLE=0)` |
| Build | out of tree, Nihil job `20261216-225944-65487f48`, exit 0, 0 warnings |
| Why not `nihil build firmware` | the ESP-IDF install Nihil activates has no Xtensa toolchain (bug BR-0967d4b1291c); this build is a workaround on the owner's own IDF 6.0.1 |

## Files

| File | Flash offset | Bytes | SHA-256 |
|---|---|---|---|
| `bootloader.bin` | `0x0` | 21,088 | `ab546f6aa4e293f1a1e505ea69d268fa2e59a5cb4f779d9e21003674058a0425` |
| `partition-table.bin` | `0x8000` | 3,072 | `4f192d2e455194c8fc1e978cdb7d284d4b31417ebf8b8bbb595fc34b83779bb1` |
| `LidarAGL.bin` | `0x10000` | 1,100,304 | `dba1d8416168d830d9a0503cb3f9dffa489f1914779b98afdbec55abcc6dfaa2` |

The files, with `LidarAGL.elf`, `flash_args` and the sdkconfig used, are kept in the project archive at `.archive/builds/2026-12-16_v1.66/` (not in git).

## Size

| Image | LidarAGL.bin bytes | vs flown |
|---|---:|---:|
| flown v1.65 | 1,097,680 | 0 |
| v1.66 | 1,100,304 | +2,624 |

The app partition is 0x1c0000 bytes and 40% of it is still free.

## Flash settings

The `flash_args` of the build:

```
--flash-mode dio --flash-freq 80m --flash-size 4MB
0x0 bootloader/bootloader.bin
0x8000 partition_table/partition-table.bin
0x10000 LidarAGL.bin
```

Never erase the whole flash: the NVS settings and the flight-recorder partition on the unit are evidence; write only these three regions.

## What changed since v1.65

- The flight recorder keeps recording after an in-flight restart (F6).
- UART framing errors now reach the firmware and the drain is discarded (F1).
- Low rungs win: a number is skipped when saying it would make a lower rung late, and "ten" always plays (F5, D-069).
- Light sleep is off by default (F2, D-070).