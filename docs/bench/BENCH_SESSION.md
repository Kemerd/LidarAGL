# Bench session: the unit out of the aircraft

This sheet settles every OPEN row of the register in one session. Write each reading in its cell, then copy it into the register row as the register's "How to write a row" says.

Date: ______  Unit: ______  Who: ______

## Before it comes out: in the aircraft

Three readings need the installed unit, the panel and the engine, so take them before the unit is removed:
B-PWR-02's bus and converter voltages (engine off, running and starting), B-AUD-01's levels into the GMA 245, and
B-HAR-02's cockpit lengths and shield bonds as fitted. Their cells are below, under their rows.

## 0. First: back up the unit (flight recorder and settings)

Before any test touches the unit, follow [FLASH_PROCEDURE.md](FLASH_PROCEDURE.md) steps 1 and 2: unplug the cockpit cable, plug USB-C in, and back up the whole flash with `python tools/flightlog/flightlog.py backup` (or let `flash_esp32.bat` do it), so the last flight and the saved settings are kept first. Commit the new `docs/data/flight_logs/<stamp>/` folder. Until then, power the unit as few times as possible: every power-up opens a new recorder session in the ring.

## 1. Unpowered, box open

### B-PWR-02: Flown buck converter and bus voltage

Design value: none; both unknown (D-001).

Pass range: No design range: this supply is being replaced (D-065). Cut-out: the bus minimum during engine start below the converter's rated input minimum (from its sheet, once read), or its output below 4.5 V under the unit's load [REF-001 p8 Table 2].

| Quantity | Unit | Reading |
|---|---|---|
| Part number | — | ______ |
| Aircraft bus voltage at its input | V | ______ |

Method: Read and photograph the converter's markings and label; find its maker's sheet (input range, output current, output regulation). DMM (0.01 V resolution) at the converter input: engine off on the battery, engine running at cruise power, and the minimum during engine start captured with a scope (single shot, DC-coupled). Its output under the running unit, same three conditions, on the scope as in B-PWR-01. One run each. The voltage readings need the aircraft: take them before the unit comes out.

### B-PWR-03: USB back-feed

Design value: no diode (secondary source, not checked on the fitted HW-747 V0.0.2).

Pass range: A low resistance in both directions with no diode drop confirms the path [REF-011]. Then nothing may be plugged into the USB-C while the harness supply is on; the planned USB 5 V supply (D-065) must not be paralleled with a USB host either. Cut-out: none in flight (no USB plugged); on the bench a plugged host is a second supply that falsifies B-PWR-01.

| Quantity | Unit | Reading |
|---|---|---|
| Resistance, VBUS to `5V` pad | ohm | ______ |
| Resistance, `5V` pad to VBUS | ohm | ______ |
| Diode drop | V | ______ |

Method: Unit unpowered and unplugged: DMM resistance and diode test between USB-C VBUS (the connector's VBUS contact, or a USB-C breakout plugged in) and the `5V` pad, both polarities; read the markings of every two-terminal part between the connector and the regulator. Never test with a PC: if a live check is wanted, use a USB power meter between a USB charger and the board, harness supply on, and read the current direction. One run. The live check, if wanted, continues in phase 2.

### B-DAC-01: XSMT pad voltage and jumpers

Design value: XSMT held high by H3L bridged to H or a wire XSMT to A3V3; H1L (FLT), H2L (DEMP) and H4L (FMT) at L (WIRING §2) [REF-015] [REF-016]. Which way the fitted board does it is not recorded.

Pass range: XSMT at or above 0.7 x DVDD, 2.31 V at 3.3 V (*derived*), and at most DVDD + 0.3 V [REF-005 p7 §8.5, p30 §11.3]; H1L, H2L, H4L at L and H3L at H, or H3L open with the XSMT wire to A3V3 [REF-015] [REF-016]. Cut-out: an open H3L with no wire (the breakout draws no pull resistor, so the pin floats [REF-015]); XSMT below 0.3 x DVDD, 0.99 V (*derived*): muted; XSMT tied to A3V3 and dipping below 2.0 V min / 2.2 V typ: the under-voltage soft mute, analog mute at 1.2 V max [REF-005 p30 §11.3, p31 Table 13].

| Quantity | Unit | Reading |
|---|---|---|
| XSMT pad voltage | V | ______ |
| H1L state | H / L / open | ______ |
| H2L state | H / L / open | ______ |
| H3L state | H / L / open | ______ |
| H4L state | H / L / open | ______ |

Method: Photograph both faces of the DAC board under magnification and record each of H1L to H4L as H, L or open, and any wire on the XSMT pad. DMM (0.01 V resolution), XSMT pad and A3V3 pad to DAC `GND`, unit running: idle, during a callout, and at the lowest point of a B-PWR-01 dip if one can be provoked. Three readings each. The DMM readings continue in phase 2, unit running.

### B-DAC-02: DAC analog rail and DVDD

Design value: the README promises a low-noise LDO for the analog rail; the community schematic puts two ME6211C33 regulators on VIN [REF-015], which cannot regulate from 3.3 V [REF-018].

Pass range: AVDD 3.0 to 3.46 V (VCOM mode) and DVDD 3.1 to 3.46 V [REF-005 p6 §8.3]. Expect A3V3 at about VIN minus 120 mV at 100 mA, typical (*derived* from [REF-018 p11]). Cut-out: AVDD or DVDD below 2.8 V, where the DAC's power-on reset acts [REF-005 p32 §11.4]; with XSMT on A3V3, A3V3 below 2.0 V: soft mute [REF-005 p31 Table 13] (B-DAC-01).

| Quantity | Unit | Reading |
|---|---|---|
| Analog rail (A3V3) | V | ______ |
| DVDD | V | ______ |

Method: Read the markings of the two regulators on the DAC board (are they ME6211C33?). DMM DC at VIN and A3V3 to `GND`, idle and during a callout. Scope AC-coupled at A3V3 during a callout and during the SF30's start-up, peak-to-peak dip. Three repeats. The readings continue in phase 2, unit running.

### B-DAC-03: AGND to digital GND resistance

Design value: 0 ohm, one ground: the community drawing uses one ground symbol for AGND, DGND and CPGND [REF-015] (`pcb/gy_pcm5102/NOTES.md`), so the clone draws both AGND pads on `GND`. `interfaces/WIRING.md` §2 says the opposite: AGND is "a *separate net*" from the digital GND, and the audio LO must not be bridged to power ground.

Pass range: No design range: the reading decides which source is right. Below 1 ohm: AGND is the board's GND [REF-015]; conductor 5 (LO) and conductor 2 (−) meet inside the box, so the panel's audio LO is tied to power ground through the box, the loop WIRING §2's LO isolation is meant to avoid. Open (above 1 Mohm): WIRING is right, and the clone's J101 pins 2 and 4 take a net of their own. Cut-out: none expected; a low reading is a candidate cause of supply-correlated whine (WIRING §1), not of a cut-out.

| Quantity | Unit | Reading |
|---|---|---|
| AGND pad 2 to GND pad 5 | ohm | ______ |
| AGND pad 4 to GND pad 5 | ohm | ______ |
| AGND pad 2 to AGND pad 4 | ohm | ______ |

Method: DAC board unpowered, harness unplugged at both ends: DMM resistance (0.1 ohm resolution, leads nulled first) AGND pad 2 to GND pad 5, AGND pad 4 to GND pad 5, and pad 2 to pad 4. Then as fitted, harness connected, unit unpowered: conductor 5 (LO) to conductor 2 (−) at the panel end. Three readings each.

### B-HAR-02: Lead lengths and wire types

Design value: none; nothing is recorded. The planned harness's style is set by D-016 (shielded multi-conductor cable, PVC jacket, UL 2464 style, 80 degC, 300 V) and D-042 (AWG 22 signals, AWG 18 to 20 power); D-078 declares the planned cockpit cable as UL 2464 shielded with AWG 22 cores, and this row still reads the flown cable, the cockpit lead lengths and everything else listed.

Pass range: No pass range: it settles the harness model; each value goes into the generator citing this row. Cut-out: none directly. A cockpit lead longer than 3 m is a long run under the cabling policy (`long_run_mm`, 3000 by default) and must be shielded; an SF30 shield bonded nowhere breaks [REF-001 p21 §7.5].

| Quantity | Unit | Reading |
|---|---|---|
| SF30_LEAD length, contact to contact | m | ______ |
| SF30_LEAD wire (maker, part number, AWG, insulation, as printed) | as printed | ______ |
| SF30_LEAD shield construction | braid / foil / braid+foil / spiral | ______ |
| SF30_LEAD drain | — | ______ |
| SF30_LEAD pairs twisted | twisted / not twisted | ______ |
| SF30_LEAD shield bonded at | — | ______ |
| I2S_LINK length, contact to contact | m | ______ |
| I2S_LINK wire (maker, part number, AWG, insulation, as printed) | as printed | ______ |
| DAC_POWER length, contact to contact | m | ______ |
| DAC_POWER wire (maker, part number, AWG, insulation, as printed) | as printed | ______ |
| Cockpit cable length, box to panel-end breakout | m | ______ |
| Cockpit cable wire (maker, part number, AWG, insulation, as printed) | as printed | ______ |
| Cockpit cable shield construction | braid / foil / braid+foil / spiral | ______ |
| Cockpit cable drain | — | ______ |
| Cockpit cable pairs twisted | twisted / not twisted | ______ |
| Cockpit cable shield bonded at | — | ______ |
| Breakout leg to the supply, length | m | ______ |
| Breakout leg to the GMA 245, length | m | ______ |
| Breakout leg to the button, length | m | ______ |
| Button's other side: which conductor or ground carries its return | — | ______ |

Method: Unit unpowered. The cockpit cable, its legs and its shield bonds are measured in the aircraft, as fitted, before the unit comes out; the leads inside the box on the bench. Steel tape (1 mm resolution): each lead from contact to contact along its run as fitted, the cockpit cable from the box to its panel-end breakout and each leg on from there. Read and photograph the print on every jacket and insulation; where nothing is printed, measure a spare end's conductor with a digital caliper (0.01 mm) and count its strands. On a spare end of each cable: shield type, drain wire, twisted pairs or not. DMM continuity: each shield to the panel ground or backshell and to the box `GND` (which ends it is bonded at); the button's second terminal to conductor 2 and to airframe ground. One reading each; photographs in `docs/data/bench/B-HAR-02/<date>/`.

### B-MECH-01: ESP32-S3 Super Mini dimensions and mass

Design value: none drawn. Sources disagree on the length, 23.5 x 18 mm [REF-011] against about 22.5 x 18 mm [REF-012]; the community footprint gives 2.54 mm pitch, rows 15.24 mm apart, an 18 x 23.5 mm outline [REF-014]. No source gives the thickness, the heights or the mass.

Pass range: No cut-out reading: it settles the CAD body (`cad/bodies/BODY_BASIS.md`) and the housing fit. The length decides between [REF-011] and [REF-012]; a pitch other than 2.54 mm means [REF-014]'s pad grid is not this board's.

| Quantity | Unit | Reading |
|---|---|---|
| Length | mm | ______ |
| Width | mm | ______ |
| USB-C overhang | mm | ______ |
| Board thickness | mm | ______ |
| Tallest part above the board | mm | ______ |
| Tallest part below the board | mm | ______ |
| Edge-pad pitch | mm | ______ |
| Row spacing | mm | ______ |
| Corner radius | mm | ______ |
| Mass | g | ______ |

Method: Digital caliper (0.01 mm resolution): length with and without the USB-C overhang, width, board thickness at an edge, height of the tallest part on each face; pitch over the 8 pitches from the first to the last pad of each edge row, divided by 8; row spacing pad centre to pad centre; corner radius with a radius gauge. Three readings of each, on the fitted board or a spare of the same marking. Mass on a 0.01 g scale of an unwired spare only.

### B-MECH-02: GY-PCM5102 breakout dimensions and mass

Design value: none drawn. Only a distributor gives an outline, 32 x 14 mm [REF-017]; no source gives a pitch, a thickness, a height or a mass.

Pass range: No cut-out reading: it settles the CAD body and the housing fit, and confirms or replaces the 32 x 14 mm outline [REF-017].

| Quantity | Unit | Reading |
|---|---|---|
| Length | mm | ______ |
| Width | mm | ______ |
| Board thickness | mm | ______ |
| Jack height | mm | ______ |
| Jack overhang | mm | ______ |
| Tallest part on each face | mm | ______ |
| Pad pitch of both headers | mm | ______ |
| Header positions | mm | ______ |
| Mass | g | ______ |

Method: As B-MECH-01: digital caliper (0.01 mm), pitch over the full length of each header row divided by the number of pitches, first-pad position from two board edges, jack height and overhang; three readings each; mass on a 0.01 g scale of an unwired spare only.

## 2. Powered on the bench

### B-PWR-01: 5V rail minimum and ripple

Design value: 5 V nominal, one rail for the S3, the DAC and the SF30 (D-001, WIRING §3). The fitted supply's regulation is not recorded (B-PWR-02).

Pass range: 4.5 to 5.5 V at the pad at every instant, the SF30's supply range [REF-001 p8 Table 2]. Ripple: no source gives a limit; record it. Cut-out: the pad below 4.5 V (SF30 outside its supply range); the pad below 3.48 V (*derived*: 3.3 V plus the ME6217's 180 mV maximum dropout at 300 mA [REF-013 p4], so the 3V3 rail falls [REF-011]); 3V3 below 2.44 V, the flown build's brown-out level, an estimate [REF-009], or 2.7 V, the TRM's default [REF-006]: a brown-out reset.

| Quantity | Unit | Reading |
|---|---|---|
| 5V pad minimum | V | ______ |
| 5V pad ripple | V | ______ |

Method: Oscilloscope of 20 MHz bandwidth or more, 10:1 probe with a spring ground tip on the `5V` and `GND` pads of the Super Mini, a second channel on the `3V3` pad; USB-C unplugged (B-PWR-03). Record on the supply the unit runs from: today the flown buck converter (B-PWR-02), again on the filtered USB 5 V supply once fitted, and say which. Captures: (1) power-on, single shot; (2) SF30 running at 78/s, no audio, DC-coupled minimum over 10 min with a falling-edge trigger at 4.5 V; (3) during a callout and the tone (bench sim mode, `tools/bench_sim`), same trigger; (4) ripple, AC-coupled, peak to peak, 20 MHz bandwidth limit on. Three repeats of each.

### B-AUD-01: DAC line-out level into GMA 245

Design value: 2.1 Vrms DAC full scale [REF-005] into a 600 Ω differential music input [REF-010], below TI's 1 kΩ minimum load [REF-005]; firmware levels `TONE_FULL_DB` -16 dBFS, `TONE_FLOOR_DB` -40 dBFS, voice at `DEFAULT_VOICE_VOLUME_DB`.

Pass range: At most 3.0 Vrms into the panel; under 200 mVrms already gives full output at maximum music volume [REF-010 p16 Table 1-3]; no clipping. Cut-out: a level that collapses or clips only when the 600 Ω panel is connected, the DAC driving below its 1 kΩ minimum load [REF-005 p6 §8.3]; a level near zero with clocks present points to B-DAC-01.

| Quantity | Unit | Reading |
|---|---|---|
| Harness L level | Vrms | ______ |
| Harness R level | Vrms | ______ |

Method: In the aircraft, before the unit comes out. Record which GMA 245 pins the harness lands on (MUSIC 1 is J2402-23, -24, -25 [REF-010 p67 Table 4-11], or a mono receiver input). True-RMS DMM or scope at the harness L and R against LO, panel connected and powered: (1) the 1 kHz preview tone from the config menu; (2) the steady tone below 50 ft and (3) a callout, both in bench sim mode (`tools/bench_sim`). Repeat (1) with the panel unplugged to get the loading drop. Scope each for flat-topped (clipped) peaks. Three repeats.

### B-HAR-01: Resets and UART-error discards on flex

Design value: zero (no source; a sound joint does not change state when flexed).

Pass range: Zero BOOT events, zero aborted drains and no audible drop during any flex. Cut-out: any event at a flex names that joint. A brown-out that escalates to a chip reset reports code 0x01, the same as power-on, so a POWERON boot in the middle of a run is a reset, not a power-up [REF-009]; `ESP_RST_BROWNOUT` comes only from the brown-out interrupt [REF-009] [REF-007]; the console's "Brownout detector was triggered" may be cut short [REF-008]; a brown-out can trigger a chip reset [REF-006].

| Quantity | Unit | Reading |
|---|---|---|
| Resets (BOOT events) | counts | ______ |
| UART-error discards (aborted drains) | counts | ______ |

Method: Unit on the bench on its normal supply, SF30 aimed at a fixed target, audio into the panel or headphones. One lead at a time: SF30 yellow, orange, black, red at pads 8, 9, GND, 5V; I2S BCK, LRCK, DIN at pads 5, 6, 7 and at the DAC; DAC VIN and GND; the SCK bridge; the XSMT jumper or wire; LROUT, ROUT, AGND to harness conductors 3, 4, 5; conductors 1, 2 at 5V and GND; conductor 6 at GPIO4; the shield's drain at the panel end. Flex each by hand through about 90 degrees beside the joint, 20 times in 20 s, and write down the clock time. Then harness supply off first, USB-C in second (never both at once, B-PWR-03), `python tools/flightlog/flightlog.py pull --sessions 0`, and read the timeline: every BOOT with its reset reason, and every aborted drain, within 2 s of a flex (the last BOOT is the USB power-up for the pull itself). Listen for drops. For conductors 1 and 2 also keep the B-PWR-01 trigger armed.

## 3. Sensor on the PC

### B-LID-01: SF30/C firmware version and settings

Design value: Distance over Serial at 460800 baud (WIRING §2, `SF30C_BAUD`); the firmware sends `#Y`, `#R8`, `#U8`, `#Z0`, `#S1` at boot. Version not recorded.

Pass range: Output type Distance over Serial and serial baud 460800 (the factory default is 115200 [REF-001 p8 Table 2]; 460800 is the sample's [REF-003]); firmware 1.5.0 or later, below which the serial commands do not exist [REF-002 p10 §7 note]. Cut-out: firmware below 1.5.0 (every boot command ignored; the sensor runs as Studio left it); a baud other than 460800 reads as a dead sensor (WIRING §2).

| Quantity | Unit | Reading |
|---|---|---|
| Firmware version | — | ______ |
| Output type | — | ______ |
| Serial baud | baud | ______ |
| Update and output rates | — | ______ |
| Lost-signal confirmations | — | ______ |
| Return mode | — | ______ |

Method: LightWare Studio over the sensor's USB: screenshot the Info page (firmware version) and every settings page before changing anything; set nothing back until the screenshots are saved. One reading.

### B-LID-02: SF30/C no-return value

Design value: 16000 (`SF30_LOST_SIGNAL_CM`), from LightWare's sample code [REF-003]; the product guide says the sensor "outputs 230" [REF-001 p31].

Pass range: Every no-return sample decodes to exactly 16000. Cut-out: any other value; 230 cm is 7.5 ft (*derived*), a plausible height near touchdown that the firmware would take as a reading. Also note the readings sent just before the sentinel (the guide's lost-signal confirmations [REF-001 p16 Table 3]).

| Quantity | Unit | Reading |
|---|---|---|
| No-return value | cm | ______ |

Method: Settings as found in B-LID-01, Distance over Serial at 460800. Aim the sensor at open sky outdoors (no target within 100 m [REF-001 p8]), then sweep from a wall to the sky and back. Record the decoded raw values with the flight recorder (`raw.csv`, every raw sample in cm) or a logic analyser on the yellow TXD lead, 30 s each. Five sweeps.

## 4. Flash and confirm

Then follow [FLASH_PROCEDURE.md](FLASH_PROCEDURE.md) steps 3 and 4: `flash_esp32.bat` backs the unit up again (the bench tests above added sessions), checks the released set and writes its five regions (v1.70 layout: bootloader, partition table, updater, `otadata`, flight program); then confirm the boot. Take B-USB-02's ten v1.69 captures before this step, while the unit still holds v1.69.

### B-LID-03: Corrupt-drain discards on the SF30/C link

A spare Super Mini on the bench, not the aircraft unit; it can run any time in the session.

Design value: one discard per burst of framing errors, within 0.78 s; zero discards on a clean stream. Source: the PC host case T1g on firmware v1.66 (6 framing errors injected, 6 drains discarded, each within 0.776 s).

Pass range: Exactly one discard per burst, each within 0.78 s of the burst, with no callout and no chirp; zero discards over the 10 minutes of clean stream. Cut-out: zero discards during the bursts means the chip still does not report framing errors and corrupt drains reach the filter, as before v1.66; discards on the clean stream mean the interrupt fires on good data.

| Quantity | Unit | Reading |
|---|---|---|
| Corrupt-drain discards | counts | ______ |
| Delay from the bad frame to the discard | s | ______ |

Method: A bench ESP32-S3 Super Mini running v1.66, never the aircraft unit. Parked on the bench with its SF30 RX pin (pad 9) fed from a 3.3 V USB-UART adapter in place of the sensor, common ground. Send valid 2-byte Distance over Serial frames at 460800 8N1 at 78 frames per second; every 10 s send one frame at 230400 baud instead, which the chip receives as framing errors. Run 10 minutes with the bursts, then 10 minutes of clean stream only. Record the console over USB, then pull the flight recorder with `python tools/flightlog/flightlog.py pull --sessions 0` and count the aborted drains in `raw.csv`. One run.

## 5. USB-drive updater

After step 4, run [USB_UPDATE_CHECKLIST.md](USB_UPDATE_CHECKLIST.md) from its step 2 on. Its procedure, the design values and the pass ranges of the three rows below are in the checklist and the register; write the readings here.

### B-USB-01: The USB-C port powering and enumerating a drive

| Drive (maker, VID:PID, plug) | Seen 3 of 3 | `5V` pad minimum, V | VBUS at the drive, V | Current, drive idle / no drive, mA | Hot plug: dip, V; reset? |
|---|---|---|---|---|---|
| ______ | ______ | ______ | ______ | ______ | ______ |
| ______ | ______ | ______ | ______ | ______ | ______ |
| ______ | ______ | ______ | ______ | ______ | ______ |

### B-USB-02: Power-on to flight program with no drive

| Quantity | Unit | Reading |
|---|---|---|
| v1.69, 10 power-ups: mean / maximum | s | ______ |
| v1.70, 10 power-ups: mean / maximum | s | ______ |
| Added delay (v1.70 maximum minus v1.69 maximum) | s | ______ |
| v1.70 power-ups that did not reach the flight program | counts | ______ |

### B-USB-03: The PC's serial port after a hand-over

| Quantity | Unit | Reading |
|---|---|---|
| Port stable after hand-over, plug-ins (of 5) | counts | ______ |
| Port stable straight after a drive session (of 2) | counts | ______ |
| Time from plug-in to a stable port | s | ______ |
| Banner and backup read every time | yes/no | ______ |

## After the session

- Copy each reading into its register row and mark it MEASURED with the date, the rig and `docs/data/bench/<id>/<date>/`.
- A reading outside its pass range reopens the design as that row says; the range is never widened.