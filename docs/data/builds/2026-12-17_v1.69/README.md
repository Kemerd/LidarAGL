# Build evidence: LidarAGL v1.69 (2026-12-17)

This is the image built for the aircraft unit from the commit below. It replaces v1.68 as the image to flash. Check
the file against the hashes before flashing.

## Source and configuration

| Item | Value |
|---|---|
| Commit | `90369b3` (`swarm/fw5`, "v1.69: a line the UART keeps condemning is polled short, so line garbage no longer blinds the box"); the firmware tree was clean at that commit when it was built |
| Version string in the image | `v1.69` |
| Toolchain | ESP-IDF 6.0.1 at `C:/esp/v6.0.1/esp-idf`, its own Xtensa GCC |
| Configuration | the flown sdkconfig, `docs/data/flown_config/2026-12-09/sdkconfig.flown_v1.65`, SHA-256 `6bc46014528f463ae32e62f2a13d3157f963df6d4a99be9d6d035143e4b56e76`, copied in as the build's own sdkconfig; the build left it byte-identical (same SHA-256 after the build) |
| Light sleep | off, `SLEEP_MODE_ENABLE=0` (decision D-070); configure printed `LidarAGL: light-sleep DISABLED (SLEEP_MODE_ENABLE=0)` |
| Build | out of tree (`.tmp/build_v169`, the same script as v1.68's with the names changed), Nihil job `20261218-070405-12796ecb`, exit 0, 0 warnings |
| Why not `nihil build firmware` | the ESP-IDF install Nihil activates has no Xtensa toolchain (bug BR-0967d4b1291c); this build is a workaround on the owner's own IDF 6.0.1, as v1.67's and v1.68's were |

## Files

| File | Flash offset | Bytes | SHA-256 |
|---|---|---:|---|
| `bootloader.bin` | `0x0` | 21,088 | `530c328cc1df2b741dcb3b72ad8f207eb85014b3ce231942aecd6732b6836c19` |
| `partition-table.bin` | `0x8000` | 3,072 | `4f192d2e455194c8fc1e978cdb7d284d4b31417ebf8b8bbb595fc34b83779bb1` |
| `LidarAGL.bin` | `0x10000` | 1,103,744 | `da60535b4ba1d4a6936ddea3474e81c3a3397a0bbb36903fab63fe82d37c726f` |

The three files and `flash_args` are in this folder, copied from the project archive
`.archive/builds/2026-12-17_v1.69/` after each SHA-256 above was checked against the copy; `LidarAGL.elf` (SHA-256
`ce663c289c98e3a4c82698f3d89df70e6d1f36516baf20f407088bb564946e77`) and the sdkconfig used stay in the archive (not in
git). `flash_args` is kept as the build wrote it, so its paths name the build tree (`bootloader/bootloader.bin`,
`partition_table/partition-table.bin`); the files here sit side by side. `firmware/esp32s3_lidaragl/flash_esp32.bat`
checks these hashes and writes exactly these files, after it has backed up the unit. The partition table is
byte-identical to v1.68's. The bootloader differs from v1.68's in 39 bytes only: its build time stamp (offsets 85-92,
`Dec 17 2026 23:07:56`) and the image's trailing SHA-256 digest.

## Size

| Image | `LidarAGL.bin` bytes | vs flown |
|---|---:|---:|
| Flown v1.65 | 1,097,680 | 0 |
| v1.67 | 1,102,160 | +4,480 |
| v1.68 | 1,103,584 | +5,904 |
| v1.69 | 1,103,744 | +6,064 |

The app partition is 0x1c0000 bytes and 40% of it is still free.

## Flash settings

From `flash_args`, unchanged from v1.68:

```
--flash-mode dio --flash-freq 80m --flash-size 4MB
0x0 bootloader/bootloader.bin
0x8000 partition_table/partition-table.bin
0x10000 LidarAGL.bin
```

Never erase the whole flash: the NVS settings and the flight-recorder partition on the unit are evidence; write only
these three regions.

## What changed since v1.68

- Garbage on the sensor line can no longer blind the box for a flight. v1.68 threw away every drain that held one
  corrupt byte and, seeing nothing, polled slowly, so each drain was long enough to be thrown away too (twin
  `why_garbage_pattern` seed 3: three approaches silent). A line that keeps condemning drains is now polled every
  20 ms, where about half the drains get through, and the box stays awake until the line has been clean for 4 s.
  Everything v1.68 fixed stays fixed (no tone from a stuck pattern).

Proof: host tests 8/8 (a new test fails without the change); the twin catalogue 113/114 with no run that passed on
v1.68 failing; the sortie identical at 10/24; `why/`: only `why_garbage_pattern` changed, silent approaches 3/9 -> 0/9;
`realistic/` identical (`docs/data/twin_catalogue/2026-12-17_v1.69/`).
