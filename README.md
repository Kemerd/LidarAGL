# LidarAGL — open source, by [Novabox.Works](https://novabox.works/)

Check out the [Live Website Demo](https://novabox.works/lidaragl/)

![3D Printed Design](banner.jpg)
![Banner](16_9_photo.png)

[STL files located here](https://novabox.works/open-source/#lidaragl)

**Configurable advisory AGL box for experimental aircraft — spoken height callouts,
an ascending flare tone, a variometer sink/climb cue, gear & positive-rate reminders,
all set from one cockpit button.**

An ESP32-S3 reads slant range from a belly-mounted **LightWare SF30/C** (default) or
**SF30/D** micro-lidar, converts it to height above ground (AGL) in feet, and drives
your aircraft audio panel through a line-level DAC with two simultaneous streams:

1. **Voice callouts** — spoken altitude numbers at discrete heights on the way down
   ("two hundred… one hundred… fifty… forty…").
2. **A continuous "presence" tone** — pitch *ascends* all the way down (100→0 ft) as a
   hands-off "ground coming up" cue right through the flare. The level only swells in
   over 100→50 ft (a gentle fade-in so it doesn't appear jarringly); from 50 ft to the
   ground the *perceived* loudness is held constant — urgency is carried by the rising
   pitch, never by getting louder.

**And it's a full system, not a two-trick beeper. No app, no laptop, no settings to
flash** — hold the cockpit button at power-on and tap through:

- **Audio mode** — stereo or mono; callouts + tone, callouts only, or tone only.
- **Callout start altitude** — cap the highest number that speaks.
- **Independent tone & voice volume trims** — previewed live by ear, ±6 dB.
- **"Check gear" reminder** — speaks an altitude *then "check gear"* on the way down.
- **"Positive rate" callout** — a *confirmed*-climb "positive rate" after every takeoff.
- **Vario blip** — chops the tone into blips that track your **sink (or climb) rate**,
  variometer-style, modelled on a real instrument.
- **Tone start altitude** — where the presence tone fades in (100 or 200 ft).

Every extra is **off by default**, stored in NVS, and kept across power cycles. On top of
that the box **auto-detects** the SF30/C or /D, **learns its own ground reference** at
every boot (zero calibration), and **recovers from an in-flight reboot** instead of waking
up thinking it's parked. See [Configuring the unit](#configuring-the-unit).

Designed around a Glasair III (fast experimental single, ~95 mph over the fence,
short flare window). WiFi/Bluetooth are **off by design** — no EMI into the avionics.

> ⚠️ **Advisory only. Not certified equipment. Never a substitute for visual flare
> judgment.** A wrong or late callout is worse than silence — the firmware
> prioritizes correct, on-time numbers over features. **Experimental/advisory use only,
> no warranty, use at your own risk — read the full
> [DISCLAIMER](DISCLAIMER.md) before you build, install, or fly it.**

> 🛒 **Novabox project.** Files and build kits available at
> **[novabox.works](https://novabox.works/)**. A complete unit (including the smart
> threaded housing with acrylic lens — see [Enclosure](#enclosure-3d-printed-housing))
> is available for purchase at **$599.95** (100 m / SF30/C) or **$699.95**
> (200 m / SF30/D).

---

## Running it in Nihil

The project runs in Nihil, the hardware-in-the-loop IDE, as an added way in: the
classic `idf.py` and `make`/gcc routes below still work exactly as written. Verified
on 2026-12-09, from the repo root:

| Command | What you get |
|---|---|
| `nihil firmware list` | the target `esp32s3_lidaragl` (ESP-IDF, ESP32-S3) |
| `nihil firmware test esp32s3_lidaragl` | builds and runs the 8 host test suites (690 checks) <!-- verified 2026-12-09 --> |
| `nihil build firmware esp32s3_lidaragl` | builds `LidarAGL.bin` out of tree |
| `nihil gate ci` | runs the project gates |

### The flight firmware on the PC

`sim/twin/plant/fwhost/` boots the unmodified flight firmware (every source in
`firmware/esp32s3_lidaragl/main/`, not one line changed) on Windows, on a
deterministic kernel with models of the chip's UART, I2S, flash, power management
and resets taken from the ESP-IDF driver sources. The same run gives the same
trace every time. A test drives it with sensor bytes, button presses and resets
and judges what it says and logs.

```
cd sim/twin/plant/fwhost
cmake -G Ninja -S . -B build -DCMAKE_MAKE_PROGRAM=<path to ninja.exe>
cmake --build build
ctest --test-dir build -V
```

It builds two variants of the firmware, light sleep off (as flown) and light
sleep on, and runs every test case against both.

Full details, including what is real and what is modelled, are in
[sim/twin/plant/fwhost/README.md](sim/twin/plant/fwhost/README.md).

### Simulated flights

`sim/twin/` flies the unmodified LidarAGL firmware on the deterministic firmware host through 38 named flights:
approaches, lost signal, UART garbage, brown-out reboots, taxi and others. It listens to what comes out of the
audio DAC and judges every callout against the true height. Every run gives the same trace, and a run can write
the audio the pilot hears as a WAV.

Run every scenario with:

```
python -I sim/twin/agl/tools/run_catalogue.py --build [--only <regex>] [--seeds 1,2,3] [--jobs 8] [--out <dir>]
```

Through CI it is `nihil gate ci --group twin_agl`. The latest results, firmware v1.69, are in
[docs/data/twin_catalogue/2026-12-17_v1.69/](docs/data/twin_catalogue/2026-12-17_v1.69/), and the
flights that fail there are kept as findings for the firmware and the bench, not hidden. Full details are in
[sim/twin/README.md](sim/twin/README.md).

The box's two boards are modelled 1:1 as boards, [pcb/esp32s3_supermini/](pcb/esp32s3_supermini/) and [pcb/gy_pcm5102/](pcb/gy_pcm5102/), with the flown buck module's outline in [pcb/buck_5v/](pcb/buck_5v/), and the system [pcb/lidaragl_box/](pcb/lidaragl_box/) joins them with the cockpit harness of [interfaces/WIRING.md](interfaces/WIRING.md). Still open: the harness lengths and the box dimensions wait on the bench session ([docs/bench/BENCH_SESSION.md](docs/bench/BENCH_SESSION.md)), so the cabling gate has not judged the harness yet.

---

## Table of contents
- [Running it in Nihil](#running-it-in-nihil)
- [What you need (Bill of Materials)](#what-you-need-bill-of-materials)
- [GPIO pinout & wiring](#gpio-pinout--wiring)
- [Power](#power)
- [Sensor profiles — SF30/C vs SF30/D](#sensor-profiles--sf30c-vs-sf30d)
- [Configuring the unit](#configuring-the-unit)
- [Software setup & flashing](#software-setup--flashing)
- [Updating by USB drive](#updating-by-usb-drive)
- [Voice clips](#voice-clips)
- [How it works](#how-it-works)
- [Enclosure (3D-printed housing)](#enclosure-3d-printed-housing)
- [Project layout](#project-layout)
- [Tests](#tests)
- [Web emulator (no hardware)](#web-emulator-no-hardware)
- [License & disclaimer](#license--disclaimer)

---

## What you need (Bill of Materials)

| # | Component | Role | Notes |
|---|-----------|------|-------|
| 1 | **ESP32-S3 Super Mini** (ESP32-S3FH4R2: 4 MB flash, 2 MB PSRAM in package) | The MCU / brain | The fitted and supported board. `firmware/esp32s3_lidaragl/partitions.csv` and the sdkconfig are 4 MB. Native USB (USB-Serial-JTAG) used for flashing + logging; since v1.70 the same port also reads a USB drive (see [Updating by USB drive](#updating-by-usb-drive)). |
| 2 | **LightWare SF30/C** (100 m) **or SF30/D** (200 m) micro-lidar | Slant-range rangefinder | SF30/C is the default. The box auto-detects which is fitted. |
| 3 | **PCM5102A** I2S DAC breakout | Digital audio → **line level** (stereo) | The common purple/black breakout. **SCK jumper must go to GND** (internal PLL). Output goes straight to the panel — it's line level, so the panel sets volume (no trim pot needed). |
| 4 | **Momentary push button** | Config button (set audio modes + re-learn ground) | Hold at power-on for the config menu; wipes the learned ground + saved config. Active-low, internal pull-up. Mount in the cockpit on a harness conductor. |
| 5 | **Clean regulated 5 V supply** | Supply | A single clean 5 V rail feeds the S3, the DAC, **and** the SF30. See [Power](#power). |
| 6 | **Multi-conductor shielded cable** (≥6 cores) | Cockpit harness | Carries +, −, L, R, panel audio-LO reference, and the config button. See [Cockpit harness](#cockpit-harness-6-conductor-shielded). |
| 7 | **Acrylic lens disc** (55 mm ideal, or 2″ + gasket) + Novabox threaded housing | Enclosure | One 2.5″ hole, no screws — compression fit. See [Enclosure](#enclosure-3d-printed-housing). Available at Novabox.Works. |

**Interfaces used:** UART (sensor), I2S (DAC, **stereo**), one GPIO (config button),
USB (flash/log). All sensor & DAC logic is 3.3 V.

---

## GPIO pinout & wiring

> All GPIO numbers are **defaults defined in [`firmware/esp32s3_lidaragl/main/config.h`](firmware/esp32s3_lidaragl/main/config.h)** — if
> they conflict on your specific devkit, change them there (not in the wiring). A
> standalone copy of this map with extra notes is in **[WIRING.md](interfaces/WIRING.md)**.

### Block diagram

```
  SF30/C or SF30/D ──UART (3.3V TTL)──► ESP32-S3 ──I2S──► PCM5102A ── L / R / LO ──►
   (belly lidar)                         (MCU)             (DAC)                     │
                                                                                     ▼
                                                                       GMA 245 audio panel
                                                                       (stereo MUSIC input)
```

### 1) SF30 lidar → ESP32-S3 — UART1, 460800 8N1

| SF30 pin | wire to | ESP32-S3 GPIO | `config.h` |
|----------|:-------:|---------------|------------|
| **TX**   |  →      | **GPIO 8** (UART RX) | `PIN_SF30C_RX` |
| **RX**   |  →      | **GPIO 9** (UART TX) | `PIN_SF30C_TX` |
| **GND**  |  →      | common GND            | — |
| **V+**   |  →      | the shared clean 5 V rail | — |

> Note the crossover: sensor **TX** → S3 **RX**, sensor **RX** → S3 **TX**.
>
> ⚠️ **Use the pads numbered `8` and `9`, NOT the pins marked `TX`/`RX`.** Those
> `TX`/`RX` labels are the S3's UART0 (GPIO 43/44) — a *different* UART the firmware
> doesn't read the sensor on. (They are not the USB console either: that is
> USB-Serial-JTAG, on the USB-C socket.) Wire the SF30 there and GPIO 8 floats →
> `raw UART1 drain: n=0` and only noise. Yellow → pad **8**, Orange → pad **9**.
> In an aircraft you'll run everything from one regulated 5 V rail (a separate
> sensor rail isn't practical in the panel). The SF30 draws real current and is
> noisy on its supply, so feed it through a small **local LC/ferrite + bulk cap**
> right at the sensor to keep its switching hash off the shared rail.

#### One-time sensor setup in LightWare Studio

The SF30/C ships configured for **USB output** and a **115200 baud** serial port (the
maker's factory default, per LightWare's product guide) — the firmware needs neither
as shipped: it reads **460800** baud, **Distance over Serial**. You must point it at the serial port
**once** with the free [LightWare Studio](https://lightwarelidar.com/) app (connect
the sensor to a PC over micro-USB → **Parameters**). These settings persist in the
sensor's own memory, so it's a per-sensor, one-time job.

> **Why not LWNX binary?** This SF30/C only offers *"Distance over Serial"* (the
> legacy 2-byte high/low stream) — its Output-type list has **no "Full
> communication mode."** So the firmware reads the 2-byte protocol (`SF30C_MODE =
> SF30C_ASCII`) and, on every boot, sends the ASCII `#` commands a host controller
> is allowed to issue to start the laser and pin the rate. Output type + baud are
> the only things that *can't* be set over serial, hence this one Studio step.

| Studio parameter | Set to | Why |
|------------------|--------|-----|
| **Serial port baud rate** | **460800** (factory default 115200) | Must equal `SF30C_BAUD` in `firmware/esp32s3_lidaragl/main/config.h` — **460800 as shipped**. This is a SENSOR-side setting stored in the SF30's own memory: the legacy `#` command set has **no baud command**, so the firmware genuinely cannot set or fix it over the wire — Studio is the only place. A mismatch yields `n=0` (huge mismatch) or a `CE`-heavy garbage stream decoding to ~328 ft (~2× mismatch). Want a different rate for cable margin? Change BOTH sides together (Studio + `SF30C_BAUD`) and rebuild. |
| **Output type** | **Distance over Serial** | The only mode that streams on the UART pins. Factory default *"Distance over USB"* puts nothing on the serial port. |
| **Exposure time** | **12793 µs (78 / sec)** | Long exposure = best precision; staying **under 500 / sec keeps the rated ±5 cm** (above it the spec drops to ±10 cm). |
| **Serial port output rate** | **78 / sec** | Matches the sampling rate; ~156 B/s at 460800 — trivial load for the ESP32, plenty fresh for flare callouts. |
| **Return mode** | **Last** (`#S1:`) | The firmware sends `#S1:` (last return) to the sensor on every boot. First return would be the nearest surface, so the two disagree and the bench check is open. |
| **Lost signal confirmations** | **3** | A few confirms stop a single dropped reading flagging "lost"; the firmware also holds last-good across dropouts. |
| **Zero offset** | **0** | Leave it — the firmware learns the mount/ground offset itself at boot, so any offset here would double-correct. |

> **Rates are belt-and-suspenders.** The firmware re-asserts `#R8`/`#U8` (78 / sec)
> on every boot, so even if Studio's rate fields drift, the device lands at 78 / sec.
> The two rows that genuinely *require* Studio are **baud** and **Output type**.
>
> **Max accuracy vs. responsiveness:** 78 / sec is the sweet spot (the guide
> explicitly advises slower rates for altimetry). Drop to **39 / sec** for the
> longest exposure / best precision if you find that fast enough near the ground;
> never exceed **312 / sec** or you cross the ±5 cm → ±10 cm accuracy line.
>
> **Got the two Studio rows wrong?** The unit can't hear the sensor at all —
> and since **v1.60** that state announces itself instead of failing silent: the
> boot ground-fill comes up empty, the box plays a warning **chirp** and logs
> `SENSOR SILENT at boot`, and the console repeats `no sensor data yet (LiDAR
> silent / miswired?)` about once a second until data appears. If you hear that
> chirp on a bench boot, check **baud** and **Output type** in Studio first.

### 2) PCM5102A DAC → ESP32-S3 — I2S

| PCM5102A pin | wire to | ESP32-S3 GPIO | `config.h` |
|--------------|:-------:|---------------|------------|
| **BCK**      |  →      | **GPIO 5**    | `PIN_I2S_BCK` |
| **LRCK** (WS/LCK) | →  | **GPIO 6**    | `PIN_I2S_LRCK` |
| **DIN**      |  →      | **GPIO 7** (I2S DOUT from S3) | `PIN_I2S_DIN` |
| **SCK**      |  →      | **GND**       | — (forces internal PLL; no MCLK) |
| **VIN**      |  →      | 3V3           | — |
| **GND**      |  →      | common GND    | — |

> **SCK → GND is required.** It forces the PCM5102A to run from its internal PLL, so
> the S3 emits **no MCLK** (firmware sets `mclk = I2S_GPIO_UNUSED`). Leave the onboard
> jumpers FLT / DEMP / XSMT / FMT at their board defaults (I2S format, normal latency).

### 3) Config button → ESP32-S3

| Button | wire to | ESP32-S3 GPIO | `config.h` |
|--------|:-------:|---------------|------------|
| one leg  | →     | **GPIO 4**    | `PIN_CONFIG_BTN` |
| other leg| →     | GND           | — |

> Active-low with the S3's internal pull-up (no external resistor). **Held at
> power-on** → the box enters the **config menu**: it wipes the stored ground
> readings *and* the saved audio config, then lets you tap to pick the audio mode
> and callout start altitude (see [Configuring the unit](#configuring-the-unit)).
> Use it on install / re-install so the ground reference re-learns fresh. In the
> aircraft install this button lives in the **cockpit**, reached over harness
> conductor 6 (see [Cockpit harness](#cockpit-harness-6-conductor-shielded)).

### 4) Analog output → audio panel (GMA 245)

The reference install feeds a **Garmin GMA 245**'s stereo **MUSIC input** (MUSIC 1 or 2).
That input is built to take a consumer/line-level stereo source directly and
provides its own **audio LO** (signal-ground reference), so the standalone
600:600 Ω isolation transformer of the original bench design is **not required** —
the panel's input stage does the level/impedance work, and referencing both audio
channels to the panel's LO keeps the audio return off the noisy power ground.

```
PCM5102A LROUT (left out) ─┐
PCM5102A ROUT ─────────────┼─► GMA 245 MUSIC  (L, R, audio-LO ref)
   panel LO  ◄──────────────┘
```

- **Line level — no trim pot.** The DAC output is line level and goes **straight to
  the panel**; the GMA 245 sets the volume, so there's no master-level pot in the
  chain. The firmware only shapes the *perceptual* dB ramp.
- **Stereo by default.** The firmware emits L/R and gently pans the streams to
  opposite sides (voice right, tone left — see [How it works](#presence-tone-perceptual)).
  Mono and stereo are a **runtime** choice — pick it from the
  [config menu](#configuring-the-unit); the I2S hardware
  always drives both channels, so mono just sends the same signal to L and R
  (safe even if the panel is wired stereo). `DEFAULT_AUDIO_MODE` in `config.h` sets
  the post-wipe default.
- **Audio LO is the reference, not power ground.** Land L and R against the GMA's
  **audio LO** conductor — that's what isolates the audio return from the supply.

#### Cockpit harness (6-conductor, shielded)

Run a single shielded multi-core from the box to the cockpit. Six cores cover
power, stereo audio + its reference, and the remote button:

| # | Conductor | From → to |
|---|-----------|-----------|
| 1 | **+** (5 V) | clean 5 V rail → box supply |
| 2 | **−** (GND) | power ground → box ground |
| 3 | **L** | DAC LROUT → GMA 245 MUSIC **L** (line level) |
| 4 | **R** | DAC ROUT → GMA 245 MUSIC **R** (line level) |
| 5 | **LO** | GMA 245 **audio-LO** reference ← box audio return |
| 6 | **BTN** | cockpit config button → **GPIO 4** (`PIN_CONFIG_BTN`) |

> **Shield:** bond the cable shield to chassis at **one end only — the panel
> side** — so it drains noise without forming a ground loop. Never bond both ends.
>
> **Config button:** the §3 config button, relocated into the cockpit on
> conductor 6 (active-low to the box's GND via the S3's internal pull-up). Held at
> power-on it opens the config menu (wipes ground + saved config, then tap/double-
> tap to set the audio mode + start altitude — see
> [Configuring the unit](#configuring-the-unit)).
>
> **Ground-loop fallback:** a GMA music input + single-end shield is normally quiet.
> If you ever hear supply-correlated whine (alternator buzz / switching hash) in
> the channel, drop a small **inline aux ground-loop isolator** (a compact dual
> 1:1 transformer barrel) into the L/R lines — same fix as the old transformer,
> far smaller.

### ⚠️ GPIO cautions
- **Mini-board pin budget.** The reference build targets a **mini ESP32-S3** whose
  castellated edge pads carry **GPIO 1–13** (plus 5 V, GND, 3V3, and the UART0 TX/RX pads); further
  GPIOs (14–18, 21, 33–42, 45–48) exist only as small test pads on the back of the HW-747 board.
  Every default pin lives on the edge pads: UART **8/9**, I2S **5/6/7**, config button **4**.
- Avoid the **strapping pins (0, 3, 45, 46)** and the **native-USB pins (19, 20)** — the
  console logs over USB-Serial-JTAG.
- Any other free GPIOs work for UART/I2S/button; if you remap, do it in `config.h`.

---

## Power

- One **clean regulated 5 V rail** feeds the whole box — the S3, the DAC, and the
  SF30 — over harness conductors **+ / −**. A separate sensor rail isn't practical
  in an aircraft panel, so instead of isolating supplies, isolate *noise*:
  - A **low-noise LDO** off the 5 V for the DAC analog rail.
  - A **local LC/ferrite + bulk cap** at the SF30 so its switching draw and supply
    noise stay local instead of riding back onto the shared rail.
  - Keep the **audio return on the panel's audio LO**, not power ground (see
    [Analog output](#4-analog-output--audio-panel-gma-245)), so supply hash can't
    couple into the audio.
- The firmware assumes it may **brown out / reboot in flight**. That's handled by the
  in-flight-reboot recovery (it reconstructs roughly where you are instead of waking
  up thinking it's parked — see [How it works](#how-it-works)).

---

## Sensor profiles — SF30/C vs SF30/D

The box **auto-detects** the fitted sensor at boot (it asks the unit its product name
over the LWNX binary protocol) and loads the matching profile. If it can't positively
identify the unit, it **falls back to SF30/C** (`DEFAULT_SENSOR_MODEL` in `config.h`).

| | **SF30/C** (default) | **SF30/D** |
|---|---|---|
| Usable range | ~100 m / **328 ft** | ~200 m / **656 ft** |
| Callout ladder (ft AGL) | **300**, 200, 100, 50, 40, 30, 20, 10 | **600, 500, 400, 300**, 200, 100, 50, 40, 30, 20, 10 |
| Low-power cruise cutover | **318 ft** | **605 ft** |

**Why the SF30/C ladder tops at 300, not 328:** the SF30/C tops out near 328 ft, so a
callout right at the ceiling would sit inside the sensor's noisy upper margin and be too
erroneous. Topping the ladder at 300 gives the sensor headroom to breathe and keeps every
spoken number trustworthy. The SF30/D, with twice the range, adds the **600 / 500 / 400**
high-altitude callouts on top of the same set.

Callout ladders, cruise altitude, and max range live in
[`firmware/esp32s3_lidaragl/main/sensor_profile.c`](firmware/esp32s3_lidaragl/main/sensor_profile.c); everything else (pins, dB levels,
tone band, timing) is in [`firmware/esp32s3_lidaragl/main/config.h`](firmware/esp32s3_lidaragl/main/config.h).

---

## Configuring the unit

There are **no settings to flash and no app** — everything is set from the
cockpit **config button** (the single button on harness conductor 6). All audio
behaviour is chosen here at boot, stored in NVS, and kept across power cycles
until you change it again.

### Defaults (out of the box / after a wipe)
| Setting | Default | Notes |
|---|---|---|
| **Audio mode** | **Stereo, Callouts & Tone** | `DEFAULT_AUDIO_MODE` in `config.h` |
| **Callout start altitude** | **Profile top** — 300 ft (SF30/C) / 600 ft (SF30/D) | the highest number that speaks |
| **Tone volume** | **0 dB** (no change) | trim on the presence tone, ±6 dB |
| **Voice volume** | **0 dB** (no cut) | cut-only trim on the callouts, 0…−6 dB |
| **Check-gear altitude** | **OFF** | descent "check gear" reminder; off until you set it |
| **Positive rate** | **OFF** | takeoff climb callout; off until you enable it |
| **Vario blip** | **OFF** | vario-style tone chopping by vertical rate (sink **or** climb); off until you pick a direction |
| **Tone start altitude** | **100 ft** | where the presence tone begins its fade-in (100 or 200 ft) |
| Ground reference | learned at every boot | not a menu item — see [Ground reference](#ground-reference-no-manual-calibration) |

### Entering config mode
**Hold the config button while powering the unit on.** You'll hear a **chirp**,
then *"Config mode, memory cleared."* Entering config mode **always wipes** the
learned ground reference **and** the saved audio/start-altitude config first — so
a hold-at-boot is also your clean-slate / re-install reset.

> Do this **on the ground**, on the install surface, so the ground reference
> re-learns fresh when it reboots.

### The config menu
The button has two gestures: a **single tap** to cycle, a **double-tap** to
confirm (or just **wait ~5 s** to confirm the current choice). You walk the levels
in order; each confirm advances to the next.

**Level 1 — Audio mode.** Each option is spoken as you tap to it:

| Taps to | Spoken | What you get |
|---|---|---|
| 1 | "Mono · Callouts and Tone" | both streams, same signal to L+R |
| 2 | "Stereo · Callouts and Tone" | both streams, voice→right / tone→left |
| 3 | "Mono · Callouts Only" | numbers only, no tone |
| 4 | "Mono · Tone Only" | tone only, no numbers |

Double-tap (or wait) to confirm → **chirp**.

**Level 2 — Callout start altitude.** *Skipped automatically if you picked
Tone Only* (no callouts to gate). Otherwise you'll hear *"Callout start
altitude"* then the current value. Tap to step **down** the ladder; it's the
**highest number that will speak** — everything above it is silenced (the tone is
unaffected):

- **SF30/C:** 300 → 200 → 100 → 50 → 40 → 30 → 20 → 10 (wraps back to 300)
- **SF30/D:** 600 → 500 → 400 → 300 → 200 → 100 → 50 → 40 → 30 → 20 → 10

Double-tap (or wait) to confirm → **chirp**.

> **Example:** pick *Stereo, Callouts & Tone*, then set start altitude to **100** on
> an SF30/C → you'll hear "one hundred, fifty, forty…" down to ten, but never
> "two hundred", with the stereo presence tone the whole way down.

**Level 3 — Tone volume.** Always runs (the tone sounds in every mode). You'll hear
*"Volume Adjustment · Tone Only"*, then each tap steps the tone trim and **previews it
live** as a short "mini-flare" (the real presence tone sweeping 20→10 ft with the "20"
and "10" callouts ducking it). It cuts **or** boosts in 2 dB steps and wraps around:
`0 → −2 → −4 → −6 → +6 → +4 → +2 → 0 …`. Double-tap (or wait) to confirm → **chirp**.

**Level 4 — Voice volume.** *Skipped in Tone Only* (no callouts to trim). You'll hear
*"Volume Adjustment · Callouts Only"*; each tap previews the same mini-flare with the
voice at the chosen level. Cut-only, in 2 dB steps, wrapping back to no-cut:
`0 → −2 → −4 → −6 → 0 …`. Double-tap (or wait) to confirm → **chirp**.

Levels 5 and 6 are **optional callouts**, both **off by default** and both
*skipped in Tone Only* (they are spoken callouts).

**Level 5 — "Check Gear" altitude.** *Off by default.* You'll hear *"check gear"* then the
current value. Tap to cycle **OFF → highest → … → lowest → OFF**; double-tap (or wait)
to confirm. When set, the box speaks the altitude number **then "check gear"** as you
descend through it — e.g. *"two hundred … check gear"* — and the reminder always
speaks even if it sits above your start-altitude cap (it's a deliberate, independent
call):

- **SF30/C:** OFF → 200 → 100
- **SF30/D:** OFF → 500 → 400 → 300 → 200 → 100

**Level 6 — "Positive Rate" callout.** *Off by default.* A takeoff "positive rate of climb"
reminder. You'll hear *"positive rate"* then the current setting; tap to toggle
**ON / OFF**, double-tap (or wait) to confirm. When ON, the box says *"positive rate"*
once after each takeoff (and touch-and-go) — but only after a **confirmed** climb: it
arms once the aircraft has settled in the flare region (held below 10 ft long enough
for the tone's fade-out to finish, so a bounce never arms it), then fires after the
climb rate holds **≥ 100 fpm for a continuous 2 s** above 10 ft. That confirmation
window is what rejects a bounce, a flare balloon, or sensor jitter.

The last two levels are **tone** settings, so unlike Levels 5–6 they **run in every
mode** (including Tone Only).

**Level 7 — Vario "blip" rate.** *Off by default.* A variometer-style cue layered on
the presence tone: it **chops the tone into blips whose rate tracks your vertical
speed**, so you hear how fast you're sinking (or climbing) by ear. It's a single
3-way choice — tap to cycle, each spoken as you reach it:

| Taps to | Spoken | What you get |
|---|---|---|
| — (start) | "Off" | steady tone (no chopping) |
| 1 | "Sink rate" | tone blips **faster the faster you descend**; a steady tone when level or climbing |
| 2 | "Climb rate" | the inverse — blips on the way **up**, steady tone when level or sinking |

Double-tap (or wait) to confirm → **chirp**. The cadence is modelled on the
open-source **BlueFlyVario**: below **~40 fpm** the tone is steady, then the blip rate
rises in proportion to vertical speed up to a **~600 bpm (10 Hz) cap at 1000 fpm**.
The **pitch is unaffected** — it still tracks altitude only; the vario adds only the
rhythm. Tune the curve via `VARIO_*` in [`config.h`](firmware/esp32s3_lidaragl/main/config.h).

**Level 8 — Tone start altitude.** Sets where the presence tone begins its fade-in.
You'll hear *"Tone Only"* then the current altitude; a tap toggles **100 ft ↔ 200 ft**
(the higher option gives an earlier, gentler swell on a long final). Double-tap (or
wait) to confirm → **chirp**.

After confirming this last level the unit **reboots** into normal operation.

### Wiring for stereo
Mono vs stereo is a runtime choice and the DAC **always drives both channels**, so
the unit works either way — but to actually *hear* stereo separation you must run
**both** audio conductors to a stereo input:

| Want | Wire |
|---|---|
| **Stereo** (separation) | DAC **LROUT → L**, **ROUT → R**, both referenced to the panel **audio LO** (a stereo music input, e.g. GMA 245 MUSIC 1/2) |
| **Mono** | tie **LROUT + ROUT** together (or use one), into one input + LO |

See [Analog output → audio panel (GMA 245)](#4-analog-output--audio-panel-gma-245)
and the [cockpit harness](#cockpit-harness-6-conductor-shielded). In *Mono* mode
the firmware sends the identical signal to both pins, so a stereo-wired unit set
to mono still works perfectly — the lean just isn't there.

---

## Software setup & flashing

### Prerequisites

- **ESP-IDF v6.x** (developed against **v6.0.1**) — the Espressif toolchain. (v5 won't
  configure: the project lists the v6-era split per-peripheral driver components.)
  Install via the [ESP-IDF installer / VS Code extension](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/get-started/)
  or the offline EIM, then activate its environment so `idf.py` is on your PATH
  (`export.sh` / `export.ps1`, or the EIM-generated PowerShell profile on Windows).
- **Target chip: ESP32-S3.** Set once with `idf.py set-target esp32s3` (below).
- **A USB cable + driver** for the board's native **USB-Serial-JTAG** (the S3 enumerates
  as a generic USB serial device — no extra driver on Win 11; identify its COM port by
  USB VID `303A` if several serial devices are present).
- **Python 3** — pulled in by ESP-IDF itself, and also used standalone for the voice-clip
  tools below.

```sh
# 0. Clone, then from the project root:

# 1. Generate the voice clips (see the next section). Either convert your own WAVs:
python tools/wav_to_pcm.py firmware/esp32s3_lidaragl/assets/original_audio/*.wav     # -> firmware/esp32s3_lidaragl/assets/clips/*.pcm
#    ...or synthesize them with TTS:
python tools/gen_clips.py                                  # needs: pip install pyttsx3

# 2. Build & flash (a bench board of your own; for the aircraft unit see below).
cd firmware/esp32s3_lidaragl
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

On the v1.70 partition table `idf.py flash` from the flight project puts the flight program in the first app slot,
`factory`, with the flight project's own bootloader and no updater: fine for a bench board, but it cannot update from
a USB drive. The full layout (updater plus flight program) is installed with `flash_esp32.bat`, below.

### Flashing the aircraft unit (back up first)

Since v1.70 the unit holds two programs (D-089): the USB-drive updater in `factory` (`0x10000`) and the flight program
in `ota_0` (`0xA0000`). A cable flash is for the first v1.70 install, a new updater or bootloader, and recovery; flight
program updates after that come from a USB drive (next section). The full procedure is
[docs/bench/FLASH_PROCEDURE.md](docs/bench/FLASH_PROCEDURE.md).

The unit's flash holds evidence: the flight recorder (`flightlog`, `0x222000` since v1.70, `0x1D0000` before) and the
saved settings (`nvs`, `0x9000`: audio mode, volumes, callout start altitude, positive rate, the learned ground
reference). It is read off whole before anything is written, and it is never erased.

1. Power the unit as few times as possible before the pull: every power-up opens a new recorder session in the ring,
   and enough of them overwrite the oldest flights.
2. Unplug the cockpit cable first. The Super Mini's `5V` pad is USB VBUS with no diode, so a USB host plugged in
   while the harness supply is on back-feeds it (bench row B-PWR-03).
3. Plug in USB-C and run `firmware\esp32s3_lidaragl\flash_esp32.bat` (pick the port, or pass it: `flash_esp32.bat
   COM7`). It checks the release folder `docs/data/builds/2026-12-22_v1.70/` against its `SHA256SUMS`, then runs
   `python tools/flightlog/flightlog.py backup --port <PORT>`: one esptool session reads the whole 4 MB into
   `docs/data/flight_logs/<YYYY-MM-DD_HHMMSS>/` with the unit's own partition table, the firmware it held,
   `config.txt` (its settings) and every recorder session decoded. If the backup fails, nothing is flashed. Then it
   checks the set again and writes exactly five regions: `0x0` bootloader (the updater project's), `0x8000` partition
   table, `0x10000` updater, `0x220000` `ota_data_initial.bin`, `0xA0000` flight program.
4. Commit the new `docs/data/flight_logs/<stamp>/` folder; the script prints its path.

`flash_esp32.bat --build` backs up the same way, but first builds both programs from this tree (the flight program
from the v1.70 release sdkconfig `docs/data/flown_config/2026-12-22_v1.70/sdkconfig.v1.70`, DEMO_MODE and sleep off;
the updater from its `sdkconfig.defaults`) and checks them with `tools/release/make_release.py` like a release.
`flash_esp32.bat --no-backup` skips the backup after you type YES, and is only for a blank new board. A saved image
decodes again with no device: `python tools/flightlog/flightlog.py backup --from-image <flash_full.bin> --out-root
.tmp/redecode`.

**Sensor protocol:** the fitted SF30/C only speaks the legacy 2-byte "Distance over
Serial" stream, so `config.h` ships `#define SF30C_MODE SF30C_ASCII` and that is what
the real sensor is read with. The bench simulator stays on the binary LWNX protocol.
Sensor auto-detect is compiled only for `SF30C_BINARY`, so it does not run in the
ASCII build.

---

## Updating by USB drive

Since v1.70 the box updates itself from a USB drive: no PC, no cable, no radio (D-089; the contract is
[firmware/esp32s3_lidaragl_updater/DESIGN.md](firmware/esp32s3_lidaragl_updater/DESIGN.md)). Plug a drive into the
box's USB-C port, power up, and the box first copies its logs to the drive, then installs the flight program from it
if one is there and every check passes.

**Power, twice over:**

- **The harness 5 V and a PC's USB must never be connected together** (bench row B-PWR-03). The Super Mini's `5V` pad
  is USB VBUS with no diode, so the harness supply feeds whatever is on the USB-C port, a PC included. A drive goes in
  instead of a PC, never beside one: no hub, no Y-cable.
- **The drive is powered by the box.** That same path puts the box's 5 V rail on the drive, so the drive is live
  whenever the box is on. Plug it in with the box off.

**The drive.** FAT32 (FAT16 also works; exFAT and NTFS do not, and the box never formats a drive). Copy the release's
`usb_drive/LIDARAGL/` folder to the root, so the drive holds:

```
LIDARAGL/LidarAGL.bin           the flight program, exactly as released (do not rename it)
LIDARAGL/LidarAGL.bin.sha256    its SHA-256: 64 hex digits, then anything (sha256sum output works)
```

To make the `.sha256` yourself: `sha256sum LidarAGL.bin > LidarAGL.bin.sha256`, or in PowerShell
`(Get-FileHash LidarAGL.bin -Algorithm SHA256).Hash | Set-Content -Encoding ascii -NoNewline LidarAGL.bin.sha256`
(a UTF-16 file is refused). A drive with no `LidarAGL.bin` just collects the logs.

**What the box does at power-up:**

1. Looks for a drive. A USB device must connect within 1 s of power reaching it (USB 2.0 §7.1.7.3 with the Connect
   Timing ECN), so with no drive the look ends about 1.1 s after power-on and the flight program starts: a restart in
   the air costs about that plus one more boot (bench row B-USB-02).
2. Copies the logs first: the whole flight recorder and the settings partition, into
   `LIDARAGL/LOGS/<unit>_S<session>/` (`flightlog.bin`, `nvs.bin`, `checksums.sha256`), and reads every file back.
   `<unit>` is the last three bytes of the chip's MAC, `<session>` the newest recorder session. Nothing on the drive is
   ever written over: a folder that exists gets `_2`, `_3`, ... About 2 MB per power-up.
3. Only if the logs read back equal, judges the firmware file: it must have its `.sha256` and match it, and be a
   complete ESP32-S3 program image of the LidarAGL flight program that fits the slot, with its checksum and its
   built-in SHA-256 intact. Then it writes it, verifies it in flash, reads it back, and selects it. An image that is
   already installed and confirmed is left alone.
4. Writes `result.txt` in the log folder: what it found, what it did and why, one fact per line.
5. Starts the flight program, with the drive still in. The new program confirms itself after it has run 15 s with its
   sensor, logic and audio tasks alive.

**What it never does:** write the updater, the bootloader, the partition table or the settings; write anything before
the logs are safe; write the flight program more than once per power-up; stay in the updater while a flight program that
verifies is installed. A power cut at any moment, during the write included, leaves a box that recovers with a power
cycle: if the cut left the flight-program slot half-written, the box waits (silent) for a drive and installs from it.

**Read the result** on the PC: `LIDARAGL/LOGS/<unit>_S<session>/result.txt`, and check and decode the logs with

```
python tools/flightlog/flightlog.py drive <drive>:/LIDARAGL/LOGS/<unit>_S<session>
```

**Limits, plainly:**

- Take the drive out before flight. A drive left in makes every power-up, an in-flight restart included, copy the
  logs again before the flight program starts.
- The box accepts any complete, correctly hashed LidarAGL flight image, older ones too: there is no version check.
  Never put an image older than v1.70 on a drive: it does not confirm itself.
- None of this has run on the real unit yet. The bench proves it: [docs/bench/USB_UPDATE_CHECKLIST.md](docs/bench/USB_UPDATE_CHECKLIST.md),
  with register rows B-USB-01 (the port powering and enumerating a drive), B-USB-02 (the no-drive boot delay) and
  B-USB-03 (the PC's serial port returning after the hand-over).

---

## Voice clips

The spoken clips are raw **16 kHz mono signed-16-bit-LE PCM** (headerless `.pcm`) in
`firmware/esp32s3_lidaragl/assets/clips/`. The build **globs that folder and embeds whatever exists**; any missing
clip is skipped gracefully by the firmware (the tone keeps running).

**Config-menu clips.** Beyond the altitude numbers + `calibration_error.pcm`, the
[config menu](#configuring-the-unit) uses these files (drop them in `firmware/esp32s3_lidaragl/assets/clips/` —
the build picks them up automatically). To save flash the spoken options are
**composed from pieces** (a channel piece + a stream piece) rather than one clip per
phrase, and the start-altitude reuses the existing number clips:

| File | Spoken phrase |
|------|---------------|
| `chirp.pcm` | short chirp (entry / each confirm) |
| `config_mode.pcm` | "Config mode, memory cleared" |
| `mono.pcm` / `stereo.pcm` | "Mono" / "Stereo" (channel piece) |
| `callouts_and_tone.pcm` | "Callouts and Tone" (stream piece) |
| `callouts_only.pcm` | "Callouts Only" (stream piece) |
| `tone_only.pcm` | "Tone Only" (stream piece) |
| `callout_start_altitude.pcm` | "Callout Start Altitude" |
| `volume_adjustment.pcm` | "Volume Adjustment" |
| `check_gear.pcm` | "Check gear" (descent reminder + its menu title) |
| `positive_rate.pcm` | "Positive rate" (climb callout + its menu title) |
| `sink_rate.pcm` | "Sink rate" (vario-blip menu — sink direction) |
| `climb_rate.pcm` | "Climb rate" (vario-blip menu — climb direction) |
| `off.pcm` / `on.pcm` | "Off" / "On" (the choices in the toggle menus) |

The converter sniffs the header, so a `.pcm` file that is secretly a renamed WAV
still converts — you can pass `firmware/esp32s3_lidaragl/assets/original_audio/*.pcm` alongside the WAVs.

You have two ways to make them:

**A) Convert your own / AI-generated WAVs (recommended):**
```sh
python tools/wav_to_pcm.py firmware/esp32s3_lidaragl/assets/original_audio/*.wav
```
`wav_to_pcm.py` resamples to 16 kHz, downmixes to mono, **trims leading/trailing
silence** (with a small pad + click-free fades), normalizes the level, and strips the
header. Filenames map to the firmware clip names — the table above is the exact
phrase→filename list.

**B) Synthesize with offline Windows SAPI5 TTS:**
```sh
pip install pyttsx3
python tools/gen_clips.py                 # real speech
python tools/gen_clips.py --list-voices   # pick a voice, then --voice N
python tools/gen_clips.py --placeholder-tones   # bench BEEPS, clearly labelled
```

A distinctive **calibration-error chirp** (`calibration_error.pcm`) is also generated and
plays at boot if the box can't establish a ground reference.

---

## How it works

### Ground reference (no manual calibration)
The box has no calibration knobs. It **learns** its ground/mount offset from the last
~10 on-ground readings (captured over ~1 s at boot) and stores them in NVS — **one write
per boot**, so flash wear is negligible. `AGL = measured_range − ground_avg`.

- A boot reading more than **10 ft** above the learned ground is treated as **airborne**
  (a lidar doesn't drift that far on the ground): the box keeps the stored reference and
  computes AGL from the live reading. This is how it recovers gracefully from an
  **in-flight reboot** instead of waking up thinking it's parked.
- When the sensor answers only **"no return"** during the boot fill, the ground is beyond
  its reach, so the box must be in the air: it boots **armed and quiet** — no chirp, no
  voice, the callout ladder armed (decision D-076).
- No usable reference: a box that hears nothing at all from the sensor during the boot
  fill (a dead or miswired line, or a sensor still starting up) plays the sensor-fault
  **chirp**, says nothing, and boots armed because its height is unknown. The voice
  "please reset unit on the ground" plays only when the box has readings that disagree
  with the stored ground.
- The **config button** (held at power-on) opens config mode, which wipes the learned
  ground (see [Configuring the unit](#configuring-the-unit)).

### When the sensor goes quiet
- In the air, sensor data that stops while the tone is off plays the sensor-fault **chirp**.
- On the ground (parked or taxiing), lost data is written to the flight recorder and not
  chirped (D-075).
- A climb that takes the ground out of the sensor's reach is **not a fault**. The track
  lost high, at 70% of the sensor's ceiling or above while the sensor keeps answering,
  holds the alert. A line that goes silent, a line sending garbage, or a track lost low
  still chirps.

### State machine & callouts
- **Silent climb-out:** no takeoff callouts. Descent callouts arm only after climbing
  through **100 ft** (`ARM_FT`).
- Each callout is a one-shot **edge-trigger on the way down**. It re-arms only after
  climbing **20 ft above** that height (`REARM_MARGIN_FT`) — so hovering near a threshold
  doesn't machine-gun, and a **go-around** re-enables the numbers.
- A callout fires only on a genuine **downward crossing**, so an in-flight reboot never
  blurts every number at once.
- Climb/descent direction comes from the smoothed range trend (no IMU/baro) with a
  dead-band so noise can't flip it.

### Presence tone (perceptual)
- **Pitch ascends** as AGL falls (~600 Hz at 100 ft → ~1800 Hz near the ground), clamped
  to 500–3000 Hz (cuts cockpit noise, survives ANR headsets).
- **Volume scheduled in dB**, not linear amplitude: silent above 100 ft, then a gentle
  fade-in from a barely-audible floor at 100 ft up to full presence by 50 ft — the
  fade-in is purely so the tone doesn't appear jarringly. Below 50 ft the level is held
  **perceptually constant** all the way to the ground; it deliberately does **not** get
  louder near the ground (that would be an extra stress cue). Urgency is carried by the
  rising **pitch**, not by loudness.
- **Equal-loudness correction (ISO 226).** The ear is more sensitive to higher pitches,
  so as the tone sweeps up it would *sound* louder even at a constant electrical level.
  The firmware applies a frequency-dependent correction (from the ISO 226 ~60 phon
  equal-loudness contour) that flattens this tilt, so the perceived loudness stays steady
  through the flare while the pitch keeps climbing. Toggle with `EQUAL_LOUDNESS_CORRECTION`
  in `config.h` to A/B it on the bench.
- The tone **ducks ~4 dB** while a number plays, so numbers are never masked. No alerting
  chirp before the numbers (it slows pilot response).
- Every gain change and tone start/stop is raised-cosine ramped — no clicks, no startle.
- **Gentle stereo separation (default on).** Into a stereo panel (e.g. the GMA 245 MUSIC input)
  the firmware pans the two streams to opposite sides by a small, **equal-power** amount
  (`STEREO_PAN`, ~15% — most of each stream stays centered). The **voice leans right**
  and the **tone leans left**: the right ear has a documented advantage for processing
  speech (right ear → left, language-dominant hemisphere), so the spoken numbers get the
  speech-favoured ear while the tone takes the other — easier to parse the two at once
  without either dominating. The pan never changes a stream's loudness, and it's purely a
  separation cue (no inter-channel time delay, so callout onset stays crisp). Mono is a
  runtime option in the [config menu](#configuring-the-unit).
- **Vario "blip" (optional, off by default).** When armed in the
  [config menu](#configuring-the-unit) (Level 7, **Sink** *or* **Climb**), the tone is
  **chopped into blips whose rate tracks your vertical speed** — a variometer cue for
  the ear. The cadence is modelled 1:1 on the open-source **BlueFlyVario** (blip rate
  *proportional* to rate), flipped to descent and stretched for a landing aid: below
  **~40 fpm** the tone stays steady, then the rate ramps up to a **~600 bpm (10 Hz) cap
  at 1000 fpm**. Only the **rhythm** changes — pitch and level still track altitude
  exactly as above. The live rate is lightly smoothed (so a sudden change eases in over
  a few blips, not a lurch), and each beep always finishes before the cadence updates.
  All of it tunes from the `VARIO_*` block in `config.h`, and it works in every audio
  mode (it acts on the tone, so even *Tone Only* can use it).

### Power
- WiFi/BT compiled out. In GROUND/CRUISE the tone is silent, the I2S channel is paused,
  and the MCU drops into automatic light-sleep between slow watch-polls. The instant a
  reading at/below cruise altitude appears, it spins back up to fast polling and resumes
  audio.

---

## Enclosure (3D-printed housing)

> 🚧 **Placeholder — full housing guide coming.**

The production unit ships in a **Novabox smart threaded housing**: the body has an
integral thread so it acts as its own compression fitting — you thread the housing down
to clamp it into place (no separate hardware, clean optical window for the lidar).

### Mounting — one hole, no screws
The housing is **belly- or wing-mountable** and installs with **zero fasteners**:

- **Drill a single 2.5″ hole** in the skin at your chosen mount point.
- Drop the unit in and thread it down — the **integral thread acts as a compression
  fitting**, clamping the housing to the skin against its built-in flange/lens.
- **Overall height: ~70 mm**, so confirm you have that much clearance behind the
  skin (and a clear, unobstructed view of the ground for the lidar).

That's the whole install: **one 2.5″ hole, hand-tighten, done** — no screw holes to
drill, no backing plate, no separate hardware.

### Acrylic lens
- **Ideal: a 55 mm acrylic disc** — sized to seat cleanly in the threaded housing.
- **Alternative: a standard 2″ (50.8 mm) disc** works too, sealed with a **gasket**
  to take up the difference and keep the optical window weather-tight.

This section will be filled in with:
- [ ] STL / STEP files and print settings (material, walls, infill, orientation)
- [ ] Acrylic lens spec (thickness, cut template) — 55 mm ideal / 2″ + gasket
- [ ] Exact thread pitch / torque + gasket/o-ring spec
- [ ] Mounting guidance (belly vs wing location, sensor aim, strain relief)

Print files and ready-made units are at **[Novabox.Works](https://novabox.works/)**
(complete unit **$599.95** for 100 m / SF30/C, **$699.95** for 200 m / SF30/D).

---

## Project layout

```
firmware/esp32s3_lidaragl/main/
  config.h          all profile-independent tunables (pins, dB, tone band, timing)
  sensor_profile.*  the SF30/C & SF30/D profiles (callout ladders, cruise, range)
  lwnx.*            LightWare LWNX binary protocol (build/parse + hand-rolled CRC)
  sf30c.*           UART driver, ASCII+binary parse, autodetect, sensor task
  range_filter.*    per-sample Kalman range tracker: validity gates, innovation gate,
                    M-of-N candidate tracks, SEARCH/TRACK/COAST/LOST, track breaks (pure)
  flightlog*        flight recorder (flash ring) + its pure record codec
  robust.*          median/MAD outlier filter (pure)
  boot_buffer.*     NVS ground-reference + audio-config store, in-flight-reboot recovery, reset/config button
  state_machine.*   states, arming, edge-trigger callouts, hysteresis, poll profile (pure)
  audio_math.*      pitch map, dB schedule, gain, envelopes (pure)
  audio.*           i2s_std engine: NCO tone, dB volume, ducking, clip mixing, runtime mono/stereo pan, vario blip, suspend/resume
  callouts.*        callout enum + embedded-clip manifest (graceful on missing clips); config-menu clips
  app_main.c        boot sequence (incl. the hold-at-boot config menu), task spawning, the logic loop
firmware/esp32s3_lidaragl/assets/
  clips/            generated raw PCM voice clips (+ calib chirp) — embedded by the build
  original_audio/   source WAV masters (re-convert with tools/wav_to_pcm.py)
tools/
  wav_to_pcm.py     WAV → 16k mono PCM, with silence trim + normalize
  gen_clips.py      offline SAPI5 TTS clip generator
firmware/esp32s3_lidaragl/host_tests/  host unit tests (no hardware) for the pure modules
firmware/esp32s3_lidaragl_updater/  the USB-drive updater (factory partition): main/ the updater,
                    bootloader_components/ the bootloader override (who boots), shared/ the boot record,
                    DESIGN.md the contract
tools/release/make_release.py  assembles and checks a release folder (five files, SHA256SUMS, drive copy)
interfaces/WIRING.md standalone wiring reference
```

---

## Tests

The safety-relevant logic (outlier filter, the whole callout/arming/hysteresis state
machine over **both** profiles, the perceptual audio math, and the LWNX framing/CRC) is
exercised on the host — no hardware required:

```sh
cd firmware/esp32s3_lidaragl/host_tests
make            # builds + runs all eight suites

# No 'make'? Run one suite directly, e.g.:
gcc -I../main -DUNIT_TEST ../main/robust.c ../main/sensor_profile.c \
    ../main/state_machine.c ../main/audio_math.c ../main/lwnx.c \
    test_state_machine.c -lm -o run_sm && ./run_sm
```

The pure modules include no `esp_*` / `driver/*` / `freertos/*` headers, which is why
they build and run on a desktop compiler.

---

## Web emulator (no hardware)

The same pure logic modules also compile to **WebAssembly**, so you can fly the *real*
firmware callouts, tone, and state machine in a browser — no ESP32, no SF30, no flashing.
See [`emulator/README.md`](emulator/README.md) for the full write-up.

### Prerequisites
- **Emscripten SDK** (`emcc`) — the C→WASM compiler. One-time install (the build script
  auto-sources it from `L:\Dev\emsdk` if it isn't already on PATH):
  ```powershell
  git clone https://github.com/emscripten-core/emsdk.git L:\Dev\emsdk
  cd L:\Dev\emsdk; ./emsdk install latest; ./emsdk activate latest
  ```
- **Python 3** — only to serve the files over http for local testing.

### Run it (one click)
From the repo root, double-click **[`emulator/run_emulator.bat`](emulator/run_emulator.bat)** (or run it
from a terminal). It builds the WASM via `emulator/build_wasm.ps1`, serves the repo root
on `http://localhost:8000`, and opens the emulator page in your browser:

```powershell
.\emulator\run_emulator.bat
```

> Serving from the **repo root** (not `emulator/`) is deliberate — both `emulator/` and
> the `firmware/esp32s3_lidaragl/assets/` voice clips must be reachable over http. Ctrl+C in the window stops the
> server.

---

## License & disclaimer

LidarAGL is released under the **[PolyForm Noncommercial License 1.0.0](LICENSE.md)** —
free for any *noncommercial* purpose (personal, hobby, study, research, non-profit,
public-safety). **Commercial use requires a separate license** — contact
**[Novabox.Works](https://novabox.works/)**. See **[LICENSE.md](LICENSE.md)** for the
full terms.

> ⚠️ **Read [DISCLAIMER.md](DISCLAIMER.md) before building, installing, or flying.**
> LidarAGL is an **experimental, advisory aid** for experimental aircraft. It is **not
> certified**, carries **no warranty**, and is **never** a substitute for proper flight
> instruments and pilot judgment. **Use entirely at your own risk.** A non-commercial
> license does not shield you, or anyone, from the risks of an advisory device on an
> aircraft — the [full disclaimer](DISCLAIMER.md) governs your use.

---

*LidarAGL is an open-source project by [Novabox.Works](https://novabox.works/). Advisory
use only — see the [License](LICENSE.md) and [Disclaimer](DISCLAIMER.md).*
