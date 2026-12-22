# USB-drive updater: design contract (D-089, v1.70)

The owner plugs a FAT32 USB drive into the box's USB-C port and powers up. The box copies its logs to the drive, then
installs `LIDARAGL/LidarAGL.bin` if one is there and its checks pass. No cable, no PC, no radio.

## Rules that never bend

1. Logs first. Nothing is written to `ota_0` until the recorder and settings are on the drive and read back equal.
2. The updater (`factory`), bootloader, partition table and `nvs` are never written in the field.
3. A box with a flight program that verifies always ends up running it. Waiting for ever is allowed only when `ota_0`
   does not verify. There is one flight slot, so there is no older program to fall back to.
4. A power cut at any instant leaves a box that recovers with a power cycle, with or without a drive.
5. No drive present must cost as little boot time as possible: the box may be restarting in flight.

## Flash layout

`firmware/esp32s3_lidaragl/partitions.csv`, used by both projects: updater in `factory` 0x10000 (0x90000), flight
program in `ota_0` 0xA0000 (0x180000), `otadata` 0x220000 (0x2000), `flightlog` 0x222000 (0x1DE000).
A cable install writes: bootloader 0x0, table 0x8000, updater 0x10000, `ota_data_initial.bin` 0x220000, flight program
0xA0000.

## Who boots

| Reset | Bootloader starts |
|---|---|
| chip power-on or EN pin (ROM reason 0x01) | `factory`, without touching `otadata` |
| anything else | the IDF's normal choice: `ota_0` per `otadata` with rollback, else `factory` |

The bootloader that is flashed is the updater project's (an override of the IDF's `bootloader_start.c`). App rollback is
enabled (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`).

## What the updater does

- Power-on: look for a drive. A USB device must signal attach within 1 s of VBUS (USB 2.0 7.1.7.3), so with nothing
  attached the look ends about 1.1 s after reset. Then hand over to `ota_0`.
- Hand over: if `ota_0` verifies and its state is not VALID (NEW, PENDING, ABORTED, INVALID, UNDEFINED or no entry), select
  it again (`esp_ota_set_boot_partition`), then restart. PENDING on a power-on means power was cut before the flight
  program confirmed itself; that is not a failure and must never strand the box.
- Not a power-on (the bootloader fell back here):
  - no `otadata` entry and `ota_0` verifies: first install, select it and restart at once;
  - state ABORTED/INVALID/PENDING and `ota_0` verifies: it restarted before confirming (a crash, a brownout, a config-menu
    restart). Brownout or software restart: select it again at once. Panic or watchdog: look for a drive for 10 s, then
    select it again. Never stay;
  - `ota_0` does not verify: wait for a drive for as long as it takes.
- After an install or a refusal: write `result.txt`, unmount, then hand over even with the drive still in.
- Before every restart: uninstall the USB host and give the internal PHY back to USB-Serial-JTAG explicitly (its select
  bits are in the RTC domain and outlive a software reset), or the PC loses the box's serial port.
- The original reset reason is handed to the flight program (it otherwise sees only a software restart), so the recorder's
  boot event stays true.

## What the flight program does

- Confirms itself (`esp_ota_mark_app_valid_cancel_rollback`) once it has run 15 s with its three flight tasks alive, and
  before any restart it asks for itself (config menu). A silent sensor is not a firmware fault and does not block it.
- Confirming erases a flash sector, which stalls the cache: do it only while audio is quiet, like the recorder's erases.
- An already confirmed program writes nothing.

## On the drive

`LIDARAGL/LidarAGL.bin` and `LIDARAGL/LidarAGL.bin.sha256` in; `LIDARAGL/LOGS/<unit>_S<session>/` out, holding
`flightlog.bin`, `nvs.bin`, `checksums.sha256` and `result.txt`. FAT16/FAT32 only (IDF 6.0.1 has no exFAT).
