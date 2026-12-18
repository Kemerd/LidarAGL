# Build evidence: LidarAGL v1.68 (2026-12-17)

This is the image built for the aircraft unit from the commit below. It replaced v1.67 as the image to flash, and is
itself SUPERSEDED by v1.69 (`docs/data/builds/2026-12-17_v1.69/`, card FW5): under steady line garbage v1.68 condemned
every drain at its slow poll and went blind for the flight. Do not flash this image.

## Source and configuration

| Item | Value |
|---|---|
| Commit | `e91553293ee3fdb9ab99ba3656475348c0e040a2` (`swarm/fw4`, "v1.68: no tone from a stuck pattern, sleep that sleeps, silence on resume, awake on a suspect line") |
| Version string in the image | `v1.68` |
| Toolchain | ESP-IDF 6.0.1 at `C:/esp/v6.0.1/esp-idf`, its own Xtensa GCC |
| Configuration | the flown sdkconfig, `docs/data/flown_config/2026-12-09/sdkconfig.flown_v1.65`, SHA-256 `6bc46014528f463ae32e62f2a13d3157f963df6d4a99be9d6d035143e4b56e76`, copied in as the build's own sdkconfig; the build left it byte-identical (same SHA-256 after the build) |
| Light sleep | off, `SLEEP_MODE_ENABLE=0` (decision D-070); configure printed `LidarAGL: light-sleep DISABLED (SLEEP_MODE_ENABLE=0)` |
| Build | out of tree (`.tmp/build_v168`), Nihil job `20261217-220849-657fb7d6`, exit 0, 0 warnings |
| Why not `nihil build firmware` | the ESP-IDF install Nihil activates has no Xtensa toolchain (bug BR-0967d4b1291c); this build is a workaround on the owner's own IDF 6.0.1, as v1.67's was |

## Files

| File | Flash offset | Bytes | SHA-256 |
|---|---|---:|---|
| `bootloader.bin` | `0x0` | 21,088 | `2ac13cf6c11aa4dc819407c20cffe358138820aae10cd8a8a19c90d08e96c07e` |
| `partition-table.bin` | `0x8000` | 3,072 | `4f192d2e455194c8fc1e978cdb7d284d4b31417ebf8b8bbb595fc34b83779bb1` |
| `LidarAGL.bin` | `0x10000` | 1,103,584 | `d5d466ba85fc5c69defe615a8af69a7ab4f31b46715bda068bd4ed1d4b40d243` |

The three files and `flash_args` are in this folder, copied from the project archive
`.archive/builds/2026-12-17_v1.68/` after each SHA-256 above was checked against the copy; `LidarAGL.elf` and the
sdkconfig used stay in the archive (not in git). `flash_args` is kept as the build wrote it, so its paths name the
build tree (`bootloader/bootloader.bin`, `partition_table/partition-table.bin`); the files here sit side by side.
`firmware/esp32s3_lidaragl/flash_esp32.bat` checks these hashes and writes exactly these files, after it has backed
up the unit. The partition table is byte-identical to v1.67's.

## Size

| Image | `LidarAGL.bin` bytes | vs flown |
|---|---:|---:|
| Flown v1.65 | 1,097,680 | 0 |
| v1.67 | 1,102,160 | +4,480 |
| v1.68 | 1,103,584 | +5,904 |

The app partition is 0x1c0000 bytes and 40% of it is still free.

## Flash settings

From `flash_args`, unchanged from v1.67:

```
--flash-mode dio --flash-freq 80m --flash-size 4MB
0x0 bootloader/bootloader.bin
0x8000 partition_table/partition-table.bin
0x10000 LidarAGL.bin
```

Never erase the whole flash: the NVS settings and the flight-recorder partition on the unit are evidence; write only
these three regions.

## What changed since v1.67

- A stuck sensor pattern no longer becomes a height: one frozen wire value never breaks the track (T2 finding 5).
- With light sleep on, the box now actually sleeps, and plays silence, not old audio, when sound resumes (T2
  findings 6 and 7, F2). Sleep stays off in this image (D-070).
- The box stays awake while the UART is throwing drains away, so a wake-edge glitch cannot blind it for a flight.

Proof: host tests 8/8; the twin catalogue 113/114 (sleep off 57/57) against v1.67's 57/114, no run that passed on
v1.67 failing; the sortie unchanged at 10/24 (`docs/data/twin_catalogue/2026-12-17_v1.68/`).
