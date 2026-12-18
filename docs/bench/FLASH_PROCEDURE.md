# Flashing the aircraft unit

The unit is flashed only on the bench, out of the aircraft. The flash and the settings partition (`nvs`) and the flight recorder (`flightlog`) on it are evidence, so the whole flash is never erased.

## Before you start

- The image's evidence page and its files, both in git: `docs/data/builds/<date>_<version>/` (the current one is `docs/data/builds/2026-12-17_v1.69/`).
- The ESP-IDF 6.0.1 install (its Python has `esptool` and `pyserial`); `flash_esp32.bat` uses it directly.
- The harness 5 V supply and the USB-C cable are never connected at the same time: unplug the cockpit cable first, then USB-C in (B-PWR-03).
- Power the unit as few times as possible before the backup: every power-up opens a new recorder session in the ring.

## 1. Find the port

The box's USB is VID `303A`, and COM numbers move between plug-ins. `flash_esp32.bat` lists the COM ports to pick from; `flightlog.py` finds VID `303A` by itself when no port is given.

## 2. Back up the whole flash

This saves the last flights and the saved settings before anything else touches the unit. `flash_esp32.bat` does it as its first step and flashes nothing if it fails; by hand:

```
python tools/flightlog/flightlog.py backup --port COMx
```

It reads the whole flash in one esptool session (the unit reboots, harmless on the ground) into a new `docs/data/flight_logs/<YYYY-MM-DD_HHMMSS>/` folder: `flash_full.bin` with its SHA-256, the unit's own partition table, the firmware it held, `config.txt` with the saved settings, every recorder session decoded, and a README. Commit that folder. It decodes again any time, with no device: `python tools/flightlog/flightlog.py backup --from-image <flash_full.bin> --out-root .tmp/redecode`.

## 3. Check the image and flash the three regions

```
firmware\esp32s3_lidaragl\flash_esp32.bat COMx
```

After the backup it hashes `bootloader.bin`, `partition-table.bin` and `LidarAGL.bin` in `docs/data/builds/2026-12-17_v1.69/` against the evidence page, stops on any mismatch, and writes exactly those files:

```
python -m esptool --chip esp32s3 -p COMx -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 4MB 0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 LidarAGL.bin
```

Never run `erase-flash` or `idf.py erase-flash`, because that wipes `nvs` (the stored ground reference and settings, at `0x9000`) and `flightlog` (at `0x1D0000`).

## 4. Confirm the boot

Open a serial monitor on the same port and check that the boot banner shows the version on the evidence page; then unplug USB-C before the harness supply goes back on.

## If something goes wrong

- A failed write leaves the old image or no image, never touches `nvs` or `flightlog`, and is simply run again.
- If the hash check fails, re-copy the image from git, never flash a file that does not match.
- If the backup fails, nothing is flashed: fix the port or close the serial monitor and run again. `flash_esp32.bat --no-backup` (typed YES) is only for a blank new board.