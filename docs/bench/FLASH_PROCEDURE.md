# Flashing the aircraft unit by cable (v1.70 layout)

The unit is flashed by cable only on the bench, out of the aircraft. Since v1.70 (D-089) it holds two programs: the
USB-drive updater in `factory` and the flight program in `ota_0`. In the field the flight program is updated from a USB
drive (README, "Updating by USB drive"); a cable flash is for the first v1.70 install, for a new updater or bootloader,
and for recovery. The flash, its settings partition (`nvs`) and its flight recorder (`flightlog`) are evidence, so the
whole flash is never erased.

## The v1.70 layout

From `firmware/esp32s3_lidaragl/partitions.csv`, shared by both projects:

| Partition | Offset | Size | Holds | Written by |
|---|---|---|---|---|
| (bootloader) | `0x0` | | the updater project's bootloader | cable only |
| (partition table) | `0x8000` | | this table | cable only |
| `nvs` | `0x9000` | `0x6000` | settings, learned ground reference (same offset as v1.69) | the flight program |
| `phy_init` | `0xF000` | `0x1000` | radio calibration (unused, radios off) | nothing |
| `factory` | `0x10000` | `0x90000` | the USB-drive updater | cable only |
| `ota_0` | `0xA0000` | `0x180000` | the flight program | cable, or the updater from a drive |
| `otadata` | `0x220000` | `0x2000` | which program boots, whether `ota_0` confirmed itself | cable (blank), the updater, the flight program |
| `flightlog` | `0x222000` | `0x1DE000` | the flight-recorder ring, to the end of flash | the flight program |

v1.69 had `factory` at `0x10000` (`0x1C0000`) for the flight program and `flightlog` at `0x1D0000` (`0x230000`).

## Before you start

- The release folder `docs/data/builds/2026-12-22_v1.70/`, made by `tools/release/make_release.py build` from the two
  builds and committed. It holds the five files below, `SHA256SUMS`, `flash_args`, `release.json` and
  `usb_drive/LIDARAGL/` (the drive copy of the flight program and its `.sha256`). Until that folder is in git,
  `flash_esp32.bat` stops at step 1; `flash_esp32.bat --build` builds and checks a set from the tree instead.
- The ESP-IDF 6.0.1 install (its Python has `esptool` and `pyserial`); `flash_esp32.bat` uses it directly.
- **The harness 5 V supply and the USB-C cable are never connected at the same time** (B-PWR-03): the Super Mini's
  `5V` pad is USB VBUS with no diode, so the harness supply would feed the PC's port. Unplug the cockpit cable first,
  then USB-C in.
- Power the unit as few times as possible before the backup: every power-up opens a new recorder session in the ring.

## 1. Find the port

The box's USB is VID `303A`, and COM numbers move between plug-ins. `flash_esp32.bat` lists the COM ports to pick
from; `flightlog.py` finds VID `303A` by itself when no port is given. On a v1.70 unit the port may drop for about a
second after a power-up while the updater has the USB port looking for a drive, then comes back with the flight
program (bench row B-USB-03).

If no port ever comes back (a box with no flight program that verifies waits for a drive with the USB port in host
mode), hold BOOT while plugging in: ROM download mode always answers, and esptool works from there.

## 2. Back up the whole flash

This saves the last flights and the saved settings before anything else touches the unit. `flash_esp32.bat` does it
as its first step after checking the set, and flashes nothing if it fails; by hand:

```
python tools/flightlog/flightlog.py backup --port COMx
```

It reads the whole flash in one esptool session (the unit reboots, harmless on the ground) into a new
`docs/data/flight_logs/<YYYY-MM-DD_HHMMSS>/` folder: `flash_full.bin` with its SHA-256, the unit's own partition table,
the firmware it held (either layout; on v1.70 the updater and the flight program), `config.txt` with the saved
settings, every recorder session decoded, and a README. Commit that folder. It decodes again any time, with no device:
`python tools/flightlog/flightlog.py backup --from-image <flash_full.bin> --out-root .tmp/redecode`.

## 3. Check the set and write the five regions

```
firmware\esp32s3_lidaragl\flash_esp32.bat COMx
```

In order: it checks the release folder with `make_release.py verify` (`SHA256SUMS` must list every file and every file
must match, `flash_args` must be the set below, the images are walked again), backs the unit up, checks the set once
more, then writes exactly these five files in one esptool session:

```
python -m esptool --chip esp32s3 -p COMx -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 4MB 0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 LidarAGL_updater.bin 0x220000 ota_data_initial.bin 0xA0000 LidarAGL.bin
```

| Offset | File | What |
|---|---|---|
| `0x0` | `bootloader.bin` | the updater project's bootloader: a power-on starts the updater, any other reset the normal choice |
| `0x8000` | `partition-table.bin` | the v1.70 table |
| `0x10000` | `LidarAGL_updater.bin` | `factory`: the updater |
| `0x220000` | `ota_data_initial.bin` | `otadata`, blank (all `0xFF`): the first boot selects `ota_0` |
| `0xA0000` | `LidarAGL.bin` | `ota_0`: the flight program |

`ota_data_initial.bin` must be written: before v1.70 that address was inside the flight recorder, and stale recorder
bytes there would be read as `otadata`.

Never run `erase-flash` or `idf.py erase-flash`: that wipes `nvs` (`0x9000`) and `flightlog` (`0x222000`). Never use
`idf.py flash` from the flight project on the aircraft unit either: it writes the flight project's own bootloader and
puts `LidarAGL.bin` in the first app slot, which in v1.70 is `factory`, over the updater.

**Upgrading a v1.69 unit.** The five regions land on the old layout's app slot and part of its recorder ring: the
updater and the start of `ota_0` replace the old flight program; `ota_0` reaches past `0x1D0000` into the old ring
only if `LidarAGL.bin` is longer than `0x130000` bytes; `otadata` (`0x220000` to `0x222000`) lies inside the old ring.
The old ring from `0x222000` on becomes the v1.70 recorder, still on 4 KiB sectors, so its old sectors stay readable.
Everything that is overwritten is in the step 2 backup, which is why the backup comes first.

## 4. Confirm the boot

esptool's reset after the write is a USB-Serial-JTAG reset (ROM reason 0x15), not a power-on, so the bootloader takes
its normal path, finds `otadata` blank and starts the updater; the updater sees its first boot after a cable flash,
selects `ota_0` and restarts into it. Open a serial monitor on the same port and check:

- the boot banner `LidarAGL boot — firmware <version>` shows the version in `release.json`;
- about 15 s later, `image confirmed (otadata VALID, write took <n> us)`: the flight program has confirmed itself;

then unplug USB-C before the harness supply goes back on. The full bench proof of the updater is
[USB_UPDATE_CHECKLIST.md](USB_UPDATE_CHECKLIST.md).

## If something goes wrong

- A failed write leaves part of the set written; nothing was erased, so `nvs` still holds the settings. Run
  `flash_esp32.bat` again: a complete write fixes it. If the box no longer shows a port, use ROM download mode (hold
  BOOT while plugging in).
- If the set check fails, re-copy the release folder from git; never flash a file that does not match.
- If the backup fails, nothing is flashed: fix the port or close the serial monitor and run again.
  `flash_esp32.bat --no-backup` (typed YES) is only for a blank new board.
