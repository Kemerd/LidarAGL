# Flashing the aircraft unit

The unit is flashed only on the bench, out of the aircraft. The flash and the settings partition (`nvs`) and the flight recorder (`flightlog`) on it are evidence, so the whole flash is never erased.

## Before you start

- The image's evidence page, `docs/data/builds/<date>_<version>/README.md` (the current one is `docs/data/builds/2026-12-17_v1.68/README.md`), and its files from `.archive/builds/<date>_<version>/`.
- A shell with the ESP-IDF Python environment active, which has `esptool` and `pyserial`.
- The harness 5 V supply and the USB-C cable are never connected at the same time: harness supply off first, then USB-C in (B-PWR-03).

## 1. Find the port

The box's USB is VID `303A`, and COM numbers move between plug-ins; `flightlog.py` finds it by VID by itself, so for `esptool` use the port it printed.

## 2. Pull the recorder first

This saves the last flight before anything else touches the unit.

```
python tools/flightlog/flightlog.py pull --sessions 0 --out flightlog_before_flash.bin
```

Keep the `.bin` and copy it to `.archive/flightlogs/<date>/` before going on; it decodes again any time with `python tools/flightlog/flightlog.py decode <file> --sessions 0`.

## 3. Check the image

On Windows, hash each file with `certutil -hashfile <file> SHA256` and compare it to the evidence page: every hash must equal the evidence page's, or stop.

```
certutil -hashfile LidarAGL.bin SHA256
certutil -hashfile bootloader.bin SHA256
certutil -hashfile partition-table.bin SHA256
```

## 4. Flash the three regions

Run from the folder holding the three files:

```
python -m esptool --chip esp32s3 -p COMx -b 460800 --before default-reset --after hard-reset write-flash --flash-mode dio --flash-freq 80m --flash-size 4MB 0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 LidarAGL.bin
```

Replace `COMx` with the port from step 1. Never run `erase-flash` or `idf.py erase-flash`, because that wipes `nvs` (the stored ground reference and settings, at `0x9000`) and `flightlog` (at `0x1D0000`).

## 5. Confirm the boot

Open a serial monitor on the same port and check that the boot banner shows the version on the evidence page; then unplug USB-C before the harness supply goes back on.

## If something goes wrong

- A failed write leaves the old image or no image, never touches `nvs` or `flightlog`, and is simply run again.
- If the hash check fails, rebuild or re-copy the image, never flash a file that does not match.