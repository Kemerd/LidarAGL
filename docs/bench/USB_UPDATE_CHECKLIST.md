# USB-drive update: bench checklist (v1.70, D-089)

What the owner does at the bench to prove the USB-drive updater on the real unit, in order, with the pass mark for each
step. The contract is `firmware/esp32s3_lidaragl_updater/DESIGN.md`. Every name, offset, file name and line of text
below is taken from the code (`upd_logic.h`/`.c`, `upd_session.c`, `upd_fw.c`, `upd_logs.c`, `upd_usb.c`,
`updater_main.c`, `bootloader_start.c`, `boot_confirm.c`, `app_main.c`). Nothing here has been run on hardware yet:
the host tests and the twin prove the decisions, only this bench proves the port, the drive, the timing and the PC
serial port. Three of those are bench-register rows: B-USB-01, B-USB-02 and B-USB-03 in
[BENCH_REGISTER.md](BENCH_REGISTER.md).

Date: ______  Unit (last 3 MAC bytes, from the log folder name): ______  Who: ______

## Two rules that come before everything

- **The harness 5 V and a PC's USB are never connected at the same time (B-PWR-03).** The Super Mini's `5V` pad is
  USB VBUS with no diode, so the harness supply on the pad feeds anything plugged into the USB-C port, a PC included.
  Unplug the cockpit cable (or switch the bench supply off and disconnect it) before a PC cable goes in, and unplug the
  PC before the harness supply goes back on. Never use a hub or a Y-cable to put a PC and a drive on the port together.
- **The drive is powered by the box.** The same no-diode path puts the box's 5 V rail on the drive's VBUS, so the drive
  is live whenever the box is. With a drive in, the box runs from the harness supply only. Plug the drive in with the
  box off, unless a step says to plug it into a running box.

## What you need

- A bench supply set to 5.0 V with a current readout, wired to the harness `+` / `-` (or straight to the Super Mini's
  `5V` / `GND` pads), and a switch or output-enable so power comes on in one step.
- The PC with the ESP-IDF 6.0.1 install (`flash_esp32.bat` uses its Python, which has `esptool` and `pyserial`).
- At least two USB drives formatted FAT32 (FAT16 also works; exFAT and NTFS do not: IDF 6.0.1 has no exFAT, and the
  updater never formats a drive). One with a USB-C plug, and one USB-A drive in a USB-C OTG adapter. Each needs about
  2 MB free per power-up: every power-up with a drive in copies the whole recorder.
- The release folder `docs/data/builds/2026-12-22_v1.70/` (or a `flash_esp32.bat --build` set, see
  [FLASH_PROCEDURE.md](FLASH_PROCEDURE.md)), whose `usb_drive/LIDARAGL/` folder holds `LidarAGL.bin` and
  `LidarAGL.bin.sha256`.
- For the register rows: an oscilloscope, two channels, 10:1 probes; a DMM; a USB-C breakout to reach VBUS.

## How to prepare a drive

Copy the release's `usb_drive/LIDARAGL/` folder to the root of the drive, so the drive holds
`LIDARAGL/LidarAGL.bin` and `LIDARAGL/LidarAGL.bin.sha256`. Do not rename the file.

To make the `.sha256` file yourself, either of these works (the updater reads the first 64 hex digits, either case,
and ignores what follows):

```
sha256sum LidarAGL.bin > LidarAGL.bin.sha256
```
```
(Get-FileHash LidarAGL.bin -Algorithm SHA256).Hash | Set-Content -Encoding ascii -NoNewline LidarAGL.bin.sha256
```

Keep the `-Encoding ascii`: a UTF-16 file (Windows PowerShell's default for `>`) is refused.

## How to read what happened

After a power-up with a drive in, power the box off, plug the drive into the PC and open
`LIDARAGL/LOGS/<unit>_S<session>/`. `<unit>` is the last three bytes of the chip's factory MAC in hex, `<session>`
the newest flight-recorder session, five digits; a folder that already exists gets `_2`, `_3`, ... added, so nothing
on the drive is written over. The folder holds `flightlog.bin` (1 957 888 bytes, the whole `flightlog` partition),
`nvs.bin` (24 576 bytes, the whole `nvs` partition), `checksums.sha256` and `result.txt`. Check and decode it with

```
python tools/flightlog/flightlog.py drive <drive>:/LIDARAGL/LOGS/<unit>_S<session>
```

`result.txt` is one fact per line. The lines the pass marks quote:

| Line | Says |
|---|---|
| `reset power-on (ROM 0x01, esp_reset_reason 1)` | what started the updater |
| `job power-on: look for a drive, then start the flight program` | which of its jobs it did |
| `flight program before: <state>, image <verifies / does NOT verify>, version <v>` | `ota_0` before the session |
| `logs SAVED and read back equal in <folder>` or `logs NOT SAVED: <why>` | the log copy |
| `firmware <FLASH / NOTHING / ALREADY INSTALLED / REFUSED>: <why>` | the firmware decision |
| `  image check: <result>, version <v>` | the image walk, when a file was there |
| `  write OK: written, verified in flash, read back equal, selected` | an install |
| `flight program after: <state>, image <...>` and `next <hand-over>` | what the box did next |
| `uptime <n> ms` | when the session ended, counted from the updater's start |

If `result.txt` could not go in a log folder it is written beside the firmware, as `LIDARAGL/result.txt`.

When the box ran with no drive, the evidence is the flight recorder: the next drive's copy, or
`python tools/flightlog/flightlog.py backup` over the PC. A power-up that went through the updater shows the console
line `reset reason 1 (this program saw 3)` (1 is `ESP_RST_POWERON`, 3 is `ESP_RST_SW`: the flight program itself was
started by the updater's restart). A flight program that confirmed itself logs
`image confirmed (otadata VALID, write took <n> us)`.

## 0. Before the install: the v1.69 baseline

While the unit still holds v1.69, take B-USB-02's ten v1.69 captures (5 V applied to the first byte the flight
program sends the SF30 on GPIO 9). They cannot be taken after step 1.

Pass: ten captures saved under `docs/data/bench/B-USB-02/<date>/`.

## 1. Install by cable

Follow [FLASH_PROCEDURE.md](FLASH_PROCEDURE.md). `flash_esp32.bat` checks the set, backs up the whole flash, then
writes five regions. esptool's reset afterwards is a USB-Serial-JTAG reset (ROM 0x15, a Core Reset), not a power-on,
so the bootloader takes its normal path, finds `otadata` blank and starts the updater, which selects the flight program
and restarts into it.

Pass:
- the script prints `==== esptool exited with code 0 ====` and `Installed.`;
- a serial monitor on the box's port shows the banner `LidarAGL boot — firmware v1.70`;
- about 15 s later it shows `image confirmed (otadata VALID, write took <n> us)` (the flight program confirms after
  15 s with its sensor, logic and audio tasks alive; a silent sensor does not block it);
- unplug USB-C before the harness supply goes on.

## 2. No-drive boot

Harness supply, PC unplugged, no drive. Power on. Then take B-USB-02's ten v1.70 captures the same way as step 0.

Pass:
- every one of the ten power-ups reaches the flight program (its first SF30 command appears on GPIO 9);
- the added delay against step 0 is inside B-USB-02's pass range (the design expects about 1.1 s plus one more boot);
- the recorder sessions of these power-ups (read in step 3) each show `reset reason 1 (this program saw 3)`.

## 3. Drive with logs only

A drive with no `LIDARAGL/LidarAGL.bin` (an empty drive, or one with only `LIDARAGL/LOGS/`). Box off, drive in,
power on, wait 60 s, power off, drive to the PC. Do it three times, then once more pressing the board's RST button
instead of cycling the supply.

Pass:
- each power-up made a new `LIDARAGL/LOGS/<unit>_S<session>/` folder with the four files, sizes as above;
- `result.txt`: `reset power-on (ROM 0x01, esp_reset_reason 1)`, `logs SAVED and read back equal in <folder>`,
  `firmware NOTHING: no LIDARAGL/LidarAGL.bin on the drive`, `flight program before: valid (confirmed), image
  verifies, version v1.70`, `next restart into the confirmed flight program`;
- `flightlog.py drive` checks `checksums.sha256` and decodes the copy, and the decoded sessions include step 2's
  power-ups;
- the RST press gives the same `reset power-on (ROM 0x01, ...)` line (the design treats the EN pin as a power-on;
  this is where it is proven);
- write down each `uptime`: it is how long a drive holds the box before the flight program starts.

## 4. Good update

A drive with a `LidarAGL.bin` that differs from the installed one (for example the release image on a unit installed
from a `flash_esp32.bat --build` set) and its correct `.sha256`. Box off, drive in, power on, wait 90 s, power off.
Then power on with a logs-only drive, wait 30 s, power off.

Pass:
- `result.txt` of the update: `logs SAVED ...`, `firmware FLASH: -`, the `file ... sha256` and `given sha256` lines
  equal, `image check: image OK, version v1.70`, `write OK: written, verified in flash, read back equal, selected`,
  `flight program after: new (not yet booted), image verifies`, `next select the flight program again, then restart`;
- the logs folder was written before the firmware (its files are complete even though a write followed);
- the logs-only drive afterwards shows `flight program before: valid (confirmed), image verifies` with the new version.

If the drive's image is the one already installed and confirmed, the result is `firmware ALREADY INSTALLED: this exact
image is already installed and confirmed` and nothing is written: that is step 9's pass, not a failure.

## 5. Bad hash

The step 4 drive with one hex digit of `LidarAGL.bin.sha256` changed. Box off, drive in, power on, 60 s, power off.
Repeat with the `.sha256` saved as UTF-16, and with no `.sha256` at all.

Pass, for each: `logs SAVED ...`, then in turn
- `firmware REFUSED: the firmware's SHA-256 differs from LidarAGL.bin.sha256`;
- `firmware REFUSED: LidarAGL.bin.sha256 does not start with a 64-digit SHA-256`;
- `firmware REFUSED: no LIDARAGL/LidarAGL.bin.sha256 beside the firmware`;

and every time `flight program after:` shows the same state and version as `before:`, and `next restart into the
confirmed flight program`. Nothing was written to `ota_0`.

## 6. Wrong file

Three drives (or one drive three times), each with a matching `.sha256` made for the file it carries:
1. the updater image `LidarAGL_updater.bin` from the release folder, renamed `LidarAGL.bin`;
2. the first 500 000 bytes of the release `LidarAGL.bin` (a truncated copy);
3. any non-program file renamed `LidarAGL.bin` (a text file or a photo).

Pass: `firmware REFUSED: the firmware file is not a good LidarAGL image`, with the image check line, in turn,
`not the LidarAGL flight program (project name differs)`, `file ends before the image does (truncated)` and
`not an ESP32 program image (first byte is not 0xE9)`; `flight program after:` unchanged; the box runs the flight
program afterwards.

Known limit, stated plainly: the updater accepts any complete, correctly hashed LidarAGL image for the ESP32-S3,
older ones included. It has no version check. An image older than v1.70 does not confirm itself, so every restart
after it would go through the updater. Never put a pre-v1.70 image on a drive.

## 7. Power pulled during the write

The step 4 drive (an image that differs from the installed one). Box off, drive in, power on, and pull the supply part
way through the session: use step 4's `uptime` U and cut at about U - 2 s, U - 4 s and U - 6 s on three tries (the
write is the last part of the session, after the logs). After each cut, remove the drive and power on with no drive.

Pass:
- after every cut the box either runs the flight program (the cut fell before `ota_0` was erased, or after it was
  done), or, only when `ota_0` was left part-written, waits for a drive with no flight program running (no SF30
  commands on GPIO 9);
- at least one of the three cuts left the box waiting; if none did, try other cut times until one does;
- a waiting box, given the drive while it is powered, installs the image and then runs the flight program: its
  `result.txt` shows `flight program before: <state>, image does NOT verify`, `write OK: ...`, `flight program after:
  new (not yet booted), image verifies`;
- a waiting box that is power-cycled with the drive in also installs (the one-write-per-power-up flag does not survive
  a power-on);
- the logs copied before each cut are complete and pass `flightlog.py drive`.

## 8. Power pulled within 15 s of the first boot

The step 4 drive with an image that differs from the installed one. Box off, drive in, power on. The flight program
starts about one boot after the session ends, so cut the supply at U + 6 s (U from step 4). Then power on with a
logs-only drive, wait 30 s, power off. Then do the whole step three times in a row without ever letting the new image
run 15 s.

Pass:
- the logs-only drive's `result.txt` after the cut shows `flight program before: pending verify (booted, not
  confirmed), image verifies` and `next select the flight program again, then restart`: a power cut before the
  confirmation is not treated as a failure;
- after three cuts in a row the box still starts the flight program on the next power-up;
- once it has run 30 s, a logs-only drive shows `flight program before: valid (confirmed), image verifies`.

With the update drive still in at the re-power, the image is written again (`firmware FLASH`, `write OK`): it is not
yet confirmed, and the one-write flag is cleared by a power-on. That is expected and harmless.

## 9. Drive left in

After step 4 (new image confirmed), leave the drive in. Power-cycle three times, 30 s each.

Pass:
- each power-up adds a new log folder;
- `firmware ALREADY INSTALLED: this exact image is already installed and confirmed`, nothing written;
- `next restart into the confirmed flight program`, and the box runs it with the drive still in (the hand-over does
  not wait for the drive to be pulled);
- each `uptime` is recorded: a drive left in delays every power-up, an in-flight restart included, by that long. Never
  fly with a drive in.

## 10. PC serial still works

Harness supply off and disconnected. Plug the box into the PC's USB (the PC powers it). This is B-USB-03.

Pass:
- the box's port (USB VID `303A`) appears and stays listed after the updater's hand-over; the PC may see it go and
  come back once while the updater looks for a drive;
- a serial monitor opened on it shows `LidarAGL boot — firmware v1.70` and `reset reason 1 (this program saw 3)`;
- `python tools/flightlog/flightlog.py backup` reads the whole flash (an esptool session works);
- the same holds right after a drive session: run step 3 once, then go straight to the PC.

If the port never comes back: the internal USB PHY was left on the USB host. Its select bits live in the RTC domain
and survive a software reset, but not a power-on; hold BOOT while plugging in to reach ROM download mode, which
always works, and report it as a B-USB-03 failure.

## What the design rests on, and the sources

| Fact | Source |
|---|---|
| A powered-up USB device, a bus-powered one included, must connect (pull D+ or D- up) within 1 s of VBUS crossing VSESS_VLD. The original USB 2.0 text set 100 ms (TSIGATT); the Connect Timing ECN replaced it with TSVLD_CON_PWD, 1 s. The updater's 1.1 s window (`UPD_ATTACH_WINDOW_MS`) rests on the 1 s rule. A drive that is slower is outside USB 2.0 and is not seen at power-on. | [REF-034] USB 2.0 §7.1.7.3 p150, Table 7-14 p188; Connect Timing ECN p4-6 |
| A high-power port supplies 4.75 to 5.25 V; an unconfigured device draws up to 100 mA, a configured high-power device up to 500 mA; a device may put up to 10 µF across VBUS. | [REF-034] USB 2.0 Table 7-7 p178, §7.2.4.1 p177 |
| ROM reset reason 0x01 is a Chip Reset, triggered by chip power-on, the brown-out detector or the Super Watchdog. The bootloader sends 0x01 to the updater and every other reason down the normal path. | [REF-006] TRM Table 7.1-1 p528; [REF-035] `soc/esp32s3/include/soc/reset_reasons.h` |
| CHIP_PU (the EN pin, the board's RST button) low powers the chip down; releasing it is a power-up. That an EN press reads 0x01 is inferred from this and proven in step 3. | [REF-019] datasheet p28 Table 2-10, p30 §2.5.3 |
| A software restart is a Core Reset (0x03) or CPU Reset (0x0C); a Core Reset leaves the RTC domain alone. ESP-IDF reports both as `ESP_RST_SW` unless a panic, watchdog or brown-out hint was stored. | [REF-006] TRM p527 §7.1.3, p528 Table 7.1-1; [REF-035] `esp_system/port/soc/esp32s3/reset_reason.c` |
| The chip has one internal USB PHY, shared by USB-OTG and USB-Serial-JTAG. `RTC_CNTL_SW_HW_USB_PHY_SEL` hands the choice to software and `RTC_CNTL_SW_USB_PHY_SEL` then picks USB-OTG (1) or USB-Serial-JTAG (0). They sit in `RTC_CNTL_USB_CONF_REG` (bits 20 and 19; the TRM names it `RTC_CNTL_RTC_USB_CONF_REG`, offset 0x0120), an RTC register, so a software restart keeps them: the updater must set them back before it restarts or the PC loses the box's port. | [REF-006] TRM p626-627 Register 10.56, p1229 §32, p1244 §33.3.1, p1252 §33.4.1; [REF-035] `soc/esp32s3/register/soc/rtc_cntl_reg.h`, `esp_hal_usb/esp32s3/include/hal/usb_serial_jtag_ll.h` |

## After the session

Copy every `result.txt`, the register readings and the scope captures into `docs/data/bench/<id>/<date>/` and
`docs/data/flight_logs/`, write the measured values into the B-USB rows, and commit. A step that failed is reported
with its `result.txt`; the design is reopened, never the pass mark loosened.
