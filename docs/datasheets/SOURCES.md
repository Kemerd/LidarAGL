# Hardware primary sources

Maker documents for the off-the-shelf parts in the LidarAGL unit, with the
facts later cards rely on. Every fact row has a page or section and a short
exact quote from a document fetched on 2026-12-09. A fact with no maker source
is marked `NOT FOUND`, and a fact from a non-maker copy is marked `secondary`.
A value marked *derived* is plain arithmetic on quoted values, never a new fact.

- **Page / section** gives the PDF page index (1-based) and, where the printed
  folio differs, the printed page in brackets.
- **Firmware assumes** is filled from `interfaces/WIRING.md`, `README.md`,
  `firmware/esp32s3_lidaragl/main/config.h`, `sensor_profile.c`, `sf30c.c`,
  `range_filter.c`, `audio.c`, `app_main.c`, `sdkconfig.defaults` and the flown
  `docs/data/flown_config/2026-12-09/sdkconfig.flown_v1.65` as of `swarm/firmware`
  45e8521. It is blank where the firmware says nothing. Quotes from repository
  files drop Markdown emphasis and line wraps.
  `MISMATCH` marks a disagreement.
- **Local copy**: downloads sit under `.tmp/research/<short-name>/` in this
  worktree. They are not committed: redistribution terms are quoted per
  document so the lead can decide.

---

## A. LightWare SF30/C (fitted lidar) and SF30/D

### A1. SF30/C microLiDAR sensor, Product guide

- Maker: LightWare Optoelectronics (Pty) Ltd (maker-published)
- Number / revision: Revision 10.3, 16 March 2026 (35 pages)
- URL: https://lightwarelidar.com/wp-content/uploads/2026/03/SF30C-Product-Guide-Rev-10.3-1.pdf
  (listed on https://lightwarelidar.com/resources-active-manuals-datasheets/, saved page SHA-256
  `454a891fb9919dba66e2a2573bce9c723b1ea82918f32f41063fde5e74615b10`)
- Fetched: 2026-12-09
- SHA-256: `d1e0a88c985e8e84ab98a2a88f7eafe18ada895db58d770e910467a3196b6938`
- Local copy (not committed): `.tmp/research/lw-sf30c-guide/SF30C-Product-Guide-Rev-10.3-1.pdf`
- Terms: p1 "Information found in this document is used entirely at the reader's own risk". Terms and
  conditions §16.1: LightWare owns "product guides, data sheets, or any material created by and for
  LightWare and that reproduction in part or whole is prohibited without written consent from an
  authorized representative of LightWare." (https://lightwarelidar.com/terms-and-conditions/, saved
  copy SHA-256 `965bd9951c54a99deb88345724173bf318cd425b88e881ebede9ca41f6a6150b`)

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Supply voltage | 4.5 to 5.5 V | p8 §3 Table 2 | "Power supply voltage 4.5 to 5.5 V" | WIRING §3: one clean regulated 5 V rail feeds the SF30 VIN (red). Agrees. |
| Supply current | 110 mA typical; < 250 mA at start-up | p8 §3 Table 2 | "Power supply current 110mA typical, <250mA on startup" | README: "The SF30 draws real current", no figure. |
| Power draw | 0.55 W | p5 §1 | "the power draw of only 0.55W" | |
| Start-up supply sizing | size the 5 V supply for start-up | p21 §7.5 note | "The 5-volt power supply should be sized appropriately for startup power." | |
| Start-up time (power-on to first reading) | NOT FOUND | looked: p8 Table 2, §5, §7.5, §9.1, §12 | — | |
| Serial electrical levels | 3.3 V TTL, 5 V tolerant | p8 Table 2; p21 note; p24 §9.1 | "Serial UART and Analogue (3.3 V TTL, 5 V tolerant)" | WIRING §2: "UART lines are 3.3 V TTL (5 V tolerant on the SF30 side)". Agrees. |
| Serial baud range | 9600 to 921600 bit/s (no list of discrete steps given) | p16 §6.1 Table 3 | "Select the serial UART interface baud rate, (in bps). 9 600 to 921600" | config.h `SF30C_BAUD 460800`: inside the range. |
| Factory default serial settings | 115200 bit/s, 8N1, no handshake | p8 Table 2 "Default settings"; p24 §9.1 | "Baud rate 115200, 8 data bits, 1 stop bit, no parity, no handshaking" | README §1: "The SF30/C ships configured for USB output at 921600 baud". **MISMATCH**: the guide's default serial baud is 115200, and it gives 921600 only as the top of the range. (The README §1 heading also says "UART1, 115200 8N1", while config.h and WIRING use 460800.) |
| Factory default update rate | 39 readings/s | p8 Table 2 "Default settings" | "Update rate 39 readings per second" | Firmware sends `#R8:`/`#U8:` (78/s) at every boot. |
| Factory default output type | NOT FOUND | looked: p8 Table 2 "Default settings", p16 Table 3 | — | README: factory default "Distance over USB". |
| Output types offered | Distance over USB; Distance and strength over USB; Distance over Serial; Analog voltage over USB; Full communication mode | p16 §6.1 Table 3 | "Controls the data output type. Primarily used for legacy compatibility." / "Distance over Serial, Analog voltage over USB, Full communication mode" | config.h: the SF30/C "has NO 'Full communication mode' (LWNX) option in LightWare Studio". **MISMATCH**: the guide lists it. The fitted unit's firmware version may differ; check it on the Studio Info page. |
| Legacy "Distance over Serial" byte format | 2 bytes, high byte first; bit 7 = 1 marks the high byte and bit 7 = 0 the low byte; 7 data bits each, 14-bit distance in centimetres | p24 §9.1; p25 Table 5 | "If the MSB is not set then you have received the low byte, if the MSB is set then you have received the high byte. The high byte is always sent first" / "combine to make a 14-bit distance reading in centimeters" | range_filter.c `sf30_ascii_feed`: bit 7 latches a high byte, then `(high << 7) \| (low & 0x7F)` cm, and an orphan low byte is dropped. Agrees. |
| Decoding formula | Reading = ((Byte_H & 0x7F) * 128) + (Byte_L & 0x7F) | p24 §9.1 | "Reading = ((Byte_H & 0x7F) * 128) + (Byte_L & 0x7F)" | Same as range_filter.c. Agrees. |
| Largest encodable reading | 16383 cm (*derived*: 2^14 − 1) | p24 §9.1 | "14-bit distance reading in centimeters" | config.h: a corrupted byte can decode to "any plausible distance in 0..537 ft" (16383 cm ≈ 537.5 ft). Agrees. |
| Resolution | 1 cm | p8 Table 2 | "Resolution 1 cm / 0.4 in" | |
| Accuracy | ±5 cm below 500 readings/s; ±10 cm above 500 readings/s | p8 Table 2 | "± 5 cm / ± 2 in for update rates lower than 500 readings/s" / "± 10 cm / ± 4 in for update rates higher than 500 readings/s" | config.h `RF_SIGMA_MEAS_FT` uses "the SF30's +/-5 cm"; sf30c.c: 78/s is "under the 500/s line the datasheet rates at +-5 cm". Agrees. |
| Update-rate codes (`#Rn:` sampling, `#Un:` serial output, `#Vn:` analog) | n = 0…9 → 20010, 10005, 5002, 2501, 1250, 625, 312, 156, 78, 39 readings/s | p27 §10 Table 6 | "#Rn: Update rate Controls the SF30's sampling update rate." / code "8 78" / "9 39" | app_main.c `SF30_RATE_CODE_ACTIVE 8u` "~= 78 readings/sec"; sf30c.c sends `#R8:` and `#U8:`. Agrees. (The guide's `#U` description wrongly says "through the Analog output", an editing slip on p27.) |
| Serial output rate range | 39 to 20010 readings/s, limited by exposure time | p16 Table 3 | "Controls the output rate of the serial port. Limited by exposure time. 39 to 20010" | |
| Exposure time range | 50 µs to 25587 µs (20010 to 39 readings/s) | p16 Table 3 | "50μs – 25587μs (20010 to 39 readings per second)" | README Studio table: "Exposure time 12793 µs (78 / sec)". The guide gives only the endpoints, so the 12793 µs ↔ 78/s pairing is NOT FOUND. |
| Documented ASCII command set | `#R`, `#U`, `#V`, `#A` (alarm distance), `#L` (latch), `#X` (latch clear), `#N` (laser stop), `#Y` (laser start); format `#Annnnn:` | p26 §10.1; p27–28 Table 6 | "A command string is formatted as "#Annnnn:"" | sf30c.c also sends `#Z0:` (zero offset) and `#S1:` (last return). **MISMATCH**: neither command is in Table 6. Both appear in LightWare's SF30 sample code (A3). |
| Lost-signal / out-of-range output | "230" with no unit stated | p31 §12 Table 13 row 2 | "Sensor outputs 230 • This is an out-of-range condition. There is no measurable object within the sensor's range." | config.h `SF30_LOST_SIGNAL_CM 16000`; range_filter.c treats `cm >= 16000` as no return. **MISMATCH** with this guide line. 16000 comes from LightWare's sample code (A3). 230 m = 23000 cm cannot fit the 14-bit stream (*derived*), so the guide line probably describes the Studio/USB readout. Unresolved. |
| Lost-signal confirmations | 1 to 250 failed readings before loss of signal is reported | p16 Table 3 | "The number of failed readings required before a loss of signal is reported, (whole number). 1 to 250" | README Studio table: 3 (in range). config.h: "the sensor emits erroneous distances before it reports lost signal". The guide neither confirms nor denies that. |
| Return mode | First or last pulse | p16 Table 3 | "Controls whether the output measurements are first or last pulse. First / Last" | README Studio table: "Return mode First"; sf30c.c sends `#S1:` = "LAST-return mode". The repo contradicts itself, and the guide documents no serial command for this setting (see the command-set row). |
| First/last separation | about 5 m or more between targets | p22 §8.1 | "objects must be separated by approximately five meters or more for separate return signals to be recognized" | sf30c.c: "Below ~5 m the window and ground returns merge". Agrees. |
| Window reflections | first/last selection "can usually mitigate" window reflections | p22 §8.1 | "The sensor's first and last pulse detection feature can usually mitigate this issue, depending on the type of glass used." | sf30c.c quotes this line. Agrees. |
| Mounting behind a window | not recommended; if used: non-reflective glass, flush-mounted, good 905 nm transmission, AR coating for 905 nm | p19 §7.3; p22 §8.1 | "If it is to be mounted behind glass, ensure use of non-reflective glass and mount the sensor flush with the glass" / "this type of mounting is not recommended" | README §Enclosure: the sensor looks through a 55 mm (or 2″ plus gasket) acrylic disc, with no 905 nm transmission or AR coating specified. **MISMATCH** with the maker's recommendation. |
| Laser wavelength / class | 905 nm, Class 1M, 20 kHz pulse frequency | p7 §2.3 Table 1 | "Laser wavelength 905 nm" / "Pulse frequency 20 kHz" | |
| Range | 0.2 to 100 m (70 % albedo, in sunlight, 10 km visibility, 0.9 × 0.9 m target) | p8 Table 2 | "Range 0.2 to 100m / 0.6 to 328ft" / "70% albedo in sunlight conditions, 10km visibility, 0.9 x 0.9 m target size)" | sensor_profile.c `max_range_ft = 328.0f /* 100 m */`. Agrees. |
| Range at other reflectivities | NOT FOUND in Rev 10.3 (Rev 9 gives natural vs reflective targets, see A2) | looked: p5, p8 | — | config.h names over-water and dark/wet runway as no-return cases (no maker figure). |
| Sunlight handling | receiver sensitivity offset, −30000 to 0 | p16 Table 3 | "Adjust the receiver sensitivity to ensure consistent reliability in excessive levels of direct sunlight." | |
| Minimum range | 0.2 m | p8 Table 2 | "Range 0.2 to 100m" | app_main.c lens floor = ground reference minus a margin, set at run time. No conflict. |
| Beam divergence | < 0.2° | p8 Table 2 | "Beam divergence < 0.2°" | |
| Optical aperture | 25.0 mm | p8 Table 2 | "Optical aperture 25.0 mm / 0.98 in" | |
| Operating temperature | −10 to 50 °C | p8 Table 2 | "Operating temperature -10 to 50°C / 14 to 122°F" | |
| Storage temperature | −40 to 80 °C | p8 Table 2 | "Storage temperature –40 to 80 °C" (the °F figure is misprinted "40 to 176 °F") | |
| Mass | 30 g, cables excluded | p8 Table 2 | "Weight 30 g / 1.06 oz (excluding cables)" | |
| Outline dimensions | 30 × 56 × 50 mm (table); drawing shows 56.5 wide × 50 long × 30 high, mounting holes Ø3.1 | p8 Table 2; p18 §7.1 Figure 14 | "Dimensions 30 mm x 56 mm x 50 mm" / Figure 14 labels "56.5", "50", "30", "Ø3.1 TYP" | |
| Ingress | whole unit IP40, front face IP67 | p8 Table 2 | "Full unit is IP40 & front face is IP67" | |
| Heat and EMI | the integrator provides heat sinking and EMI shielding | p18 §7.1 | "This sensor is an OEM module that requires the customer to provide appropriate heat sinking and EMI shielding." | WIRING §3 asks only for a local LC/ferrite plus bulk cap at the sensor. Shielding and heat sinking are not covered. |
| Cable | LW 000_135, shielded, 8-position receptacle; shield must be earthed | p21 §7.5 | "The cable is shielded and must be earthed to reduce electromagnetic interference (EMI)." | WIRING §2 describes the conductors but not how the SF30 cable shield is terminated. (The guide itself names the cable `CAB_195` on p8.) |
| Cable conductor colours and functions | 1 Green Alarm output; 2 White Sync output; 3 Yellow TXD; 4 Orange RXD; 5 Blue ANALOG; 6 Black GND; 7 Red VIN +5 V | p21 §7.5 Table 4 | "3 Yellow TXD, transmit data for serial connections" / "4 Orange RXD, receive data for serial connections" / "7 Red VIN, +5 V power supply positive" | WIRING §2 table: identical pins, colours and functions. Agrees. |

### A2. SF30 Laser altimeter, Product manual (superseded revision)

- Maker: LightWare Optoelectronics (Pty) Ltd. **secondary**: a maker document in a copy hosted by a
  third party (cdn.eicom.ru), not on lightwarelidar.com. Superseded by A1. Used only for facts A1 lacks.
- Number / revision: Revision 9 (PDF metadata "SF30 - Laser Altimeter Manual - Rev 9", created 2019-01-21)
- URL: https://cdn.eicom.ru/media/PDF/8112325.pdf
- Fetched: 2026-12-09
- SHA-256: `f4ada22f50ec715d3d6003e4755ae0aff74abbd905b5e9cf51f0cd9e80edc572`
- Local copy (not committed): `.tmp/research/lw-sf30-rev9-thirdparty/8112325.pdf`
- Terms: page footer "© LightWare Optoelectronics (Pty) Ltd, 2019". LightWare T&C §16.1 (quoted under A1) applies.

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Range against target type (SF30/C) | 0.2 to 100 m natural targets; 0.2 to 175 m reflective targets | p4 §2 | "0.2 … 100 meters (natural targets)" / "0.2 … 175 meters (reflective targets)" | config.h `RANGE_MAX_MARGIN_FT 15`: a return beyond ceiling + 15 ft counts as "physically impossible". This old revision allows up to 175 m on reflective targets. |
| Baud rate cannot be set by serial command | baud is a menu/Studio setting only | p10 §7 | "This cannot be changed using serial port commands." | README Studio table: "the legacy `#` command set has no baud command". Agrees. |
| Serial commands need firmware 1.5.0 or later | — | p10 §7 note | "The serial commands are only available for firmware version 1.5.0 and later." | sf30c.c relies on `#Y/#R/#U/#Z/#S` landing. The fitted unit's firmware version is unrecorded. |
| Supply (old revision) | 5.0 V ± 0.5 V; 250 mA maximum | p4 §2 | "5.0 V ± 0.5 V DC" / "250 mA (maximum)" | Consistent with A1. |

### A3. LightWare SampleLibrary: SF30 serial samples

- Maker: LightWare Optoelectronics (maker-published sample code, GitHub organisation `LightWare-Optoelectronics`)
- Number / revision: repository `SampleLibrary`, commit `962082da3980534b226a9f1fcc769e4eeef60a38` (branch `master`)
- URL: https://github.com/LightWare-Optoelectronics/SampleLibrary/blob/962082da3980534b226a9f1fcc769e4eeef60a38/sf30_raspberrypi_c_serial/main.c
  and `.../sf30_arduino_serial/sf30_arduino_serial.ino`
- Fetched: 2026-12-09
- SHA-256: `main.c` `e19ed170d0c121abf23cfac7b6ee3f41c488f15d622cf3ea9e33b962111f5769`;
  `sf30_arduino_serial.ino` `7cb15fc4dfd8ffeb9289d7294a3a5cf905f2afb97ce3b088c808e6f3837ed755`
- Local copy (not committed): `.tmp/research/lw-samplelib/rpi_main.c.txt`, `.tmp/research/lw-samplelib/arduino.ino.txt`
  (saved as `.txt`; read only, never built or run)
- Terms: README "## License **Unlicense (http://unlicense.org)** This is free and unencumbered software
  released into the public domain." (https://github.com/LightWare-Optoelectronics/SampleLibrary)

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Lost-signal sentinel on the 2-byte stream | 16000 (cm) | main.c line 135; .ino line 39 | "if (distance == 16000) {" / "printf("Lost signal\n");" | config.h `SF30_LOST_SIGNAL_CM 16000`. Agrees with the sample, but disagrees with A1 p31 ("230"). |
| Last-return command | `#S1:` | main.c lines 102–103 | "// Set the return mode to last return." / "portWriteStr(serial, "#S1:");" | sf30c.c sends `#S1:`. Agrees with the sample. Undocumented in A1. |
| Zero-offset command | `#Z0:` | main.c lines 105–106 | "// Set the zero offset to 0 m." | sf30c.c sends `#Z0:`. Agrees with the sample. Undocumented in A1. |
| Baud used by the Linux sample | 460800 | main.c lines 91–93 | "Make sure the SF30 has serial output enabled and baud rate configured to 460800." | config.h `SF30C_BAUD 460800`. Agrees. |
| Arduino sample settings | Output type Distance over serial; 115200 baud; serial output rate below 5000/s | .ino lines 8–11 | "Serial port output rate: Anything below 5000. We recommend starting out at 39 readings per second" | |
| Laser start | the sample sends no `#Y:` | main.c lines 96–106 | — | sf30c.c sends `#Y:` first (documented in A1 Table 6). No conflict. |

### A4. LightWare SF11/C, SF30/C & SF30/D housing: 3-D CAD (STEP)

- Maker: LightWare Optoelectronics (maker-published)
- Number / revision: listed "SF11/C, SF30/C & SF30/D housing | CAD | Step | 2025/01/06". The ZIP holds one file,
  `LightWare SF11_SF30 CAD.step` (24 526 759 bytes, dated 2025-01-06).
  A separate "mounting bracket" STEP ZIP is listed and was not downloaded.
- URL: https://lightwarelidar.com/wp-content/uploads/2025/01/LightWare-SF11_SF30-CAD.zip
  (listed on https://lightwarelidar.com/resources-2d-3d-cad-files/, saved page SHA-256
  `a08f33a5f5a14466394f057ffb630e892dd874b7ca24d2bea159090884cf476d`)
- Fetched: 2026-12-09
- SHA-256 (ZIP): `cf2b8fea2de0eb4e31d364384160573714a05a7fb8b03c43502a07801d525518`
- Local copy (not committed, not extracted): `.tmp/research/lw-sf30-cad/LightWare-SF11_SF30-CAD.zip`
- Terms: the CAD page itself shows no licence; its footer links "Terms & Conditions" and "EULA". T&C §16.1
  claims "product designs" and "any material created by and for LightWare" and says "reproduction in part or
  whole is prohibited without written consent". The EULA (https://lightwarelidar.com/eula/, saved copy SHA-256
  `bce83056b1dd070c51d50d1271b5f52f18208221a545da2a45024c649fae8593`) covers only "Software", defined as "any
  compiled software, software code, and/or firmware". No CAD-specific grant found. **Do not commit the STEP**
  without written consent.

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| A maker-published STEP model exists | yes, one housing model shared by SF11/C, SF30/C and SF30/D | CAD files page, table row | "SF11/C, SF30/C & SF30/D housing" / "Step" | README §Enclosure: STL/STEP "will be filled in". |

### A5. SF30/D microLiDAR sensor, Product guide (separate document)

The SF30/C guide does not cover the SF30/D, so the SF30/D has its own guide. This table keeps only the
facts that the firmware's SF30/D profile and autodetect depend on.

- Maker: LightWare Optoelectronics (Pty) Ltd (maker-published)
- Number / revision: Revision 3.3, 16 March 2026 (42 pages)
- URL: https://lightwarelidar.com/wp-content/uploads/2026/03/SF30D-Product-Guide-v3.3-1.pdf
- Fetched: 2026-12-09
- SHA-256: `69b76a636f9e467c155325f3c52683b2bb6e605e25b5bc457daa2f2f3e5e0803`
- Local copy (not committed): `.tmp/research/lw-sf30d-guide/SF30D-Product-Guide-v3.3-1.pdf`
- Terms: same as A1 (LightWare T&C §16.1).

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Range | 0.2 to 200 m (70 % albedo in sunlight, 10 km visibility, 0.9 × 0.9 m target) | p8 §3 Table 2 | "Range 0.2 to 200m / 0.6 to 656ft" | sensor_profile.c `max_range_ft = 656.0f /* 200 m */`. Agrees. |
| Supply | 4.5 to 5.5 V; 96 mA typical, < 220 mA at start-up | p8 Table 2 | "96mA typical, <220mA on startup" | |
| Interfaces | serial UART and I²C (3.3 V TTL, 5 V tolerant); default 115200 8N1 | p8 Table 2 | "Serial UART and I2C (3.3 V TTL, 5 V tolerant)" | |
| LWNX product name (command 0) | "Always SF30 followed by a null terminator" | p31 §10.1.6 Table 8 | "A 16-byte string indicating product model name. Always SF30 followed by a null terminator." | sensor_profile.c `sensor_profile_from_name` selects SF30/D only if the name contains "SF30/D" or "SF30D"; README: "it asks the unit its product name". **MISMATCH**: per the maker the name is "SF30", so this autodetect can never pick SF30/D. (The detect code is also compiled only for `SF30C_BINARY`, not the ASCII build.) |
| First command after power-up | gets no reply; send the product-name query twice | p26 §10 | "The sensor will not return a response to the first command." | sf30c.c retries the product-name query 3 times with a 300 ms wait each (binary build only). Compatible. |
| Out-of-range output | "-1 / 230" | p38 §12 troubleshooting row 2 | "Sensor outputs -1 / 230" / "This is an out-of-range condition." | config.h `SF30_LOST_SIGNAL_CM 16000` (see A1/A3). |
| Output type is legacy | Output type, USB rate and serial rate are grouped under "Legacy data output" | p16 Table 3 | "Output type (legacy)" | |

---

## B. Texas Instruments PCM5102A (DAC)

### B1. PCM510xA 2.1 VRMS, 112/106/100 dB Audio Stereo DAC with PLL and 32-bit, 384 kHz PCM Interface

- Maker: Texas Instruments (maker-published)
- Number / revision: SLAS859C, "MAY 2012–REVISED MAY 2015" (Rev. C, 44 pages). This is still the current revision.
- URL: https://www.ti.com/lit/ds/symlink/pcm5102a.pdf
- Fetched: 2026-12-09 (fresh copy); the repo already holds `docs/datasheets/pcm5102a.pdf`
- SHA-256: repo copy `d2c45343b76f8f6bbd430cedd499bd84485dccfbd5dccb5085a0cec17c47579b`; fresh copy
  `a522083606b8e994875883215046fbdb92fd362996ca97719d259fbe9df07a85`. The extracted text of the two is identical
  except the packaging-addendum dates and the notice-page copyright year (2025 vs 2026).
- Local copy (not committed): `.tmp/research/ti-pcm5102a/pcm5102a.pdf`
- Terms: p44 "IMPORTANT NOTICE AND DISCLAIMER": "TI grants you permission to use these resources only for
  development of an application that uses the TI products described in the resource. Other reproduction and
  display of these resources is prohibited." **Lead: `docs/datasheets/pcm5102a.pdf` is already committed to
  this public repository. Under this notice, that copy is "reproduction and display" that TI does not permit.**

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Full-scale output | 2.1 Vrms, single-ended, ground-centred | p4 §6; p9 §8.5 | "Full-scale single-ended output 2.1 VRMS (GND center)" / "Output voltage 2.1 VRMS" (typ) | WIRING §2: "the DAC puts out ~2.1 Vrms (TI datasheet typ.)". Agrees. |
| Minimum load | 1 kΩ minimum, 10 kΩ nominal | p6 §8.3; p9 §8.5 | "Stereo line output load resistance" MIN 1 NOM 10 kΩ / "Load impedance" MIN 1 kΩ | WIRING/README: DAC output goes "straight to the GMA 245 aux". **MISMATCH**: GMA 245 music/receiver input impedance is 600 Ω (D1), below TI's 1 kΩ minimum. |
| Ground rule | all grounds tied; no more than 0.2 V apart | p6 §8.3 note (1) | "All grounds on board are tied together; they must not differ in voltage by more than 0.2 V max, for any combination of ground signals." | WIRING §2: AGND "is a separate net from the digital GND / DGND", "do not jump AGND to the board's digital GND". **MISMATCH** (potential) with TI's rule. Whether the breakout ties AGND to GND is a board-level fact (section E). |
| XSMT pin function | pin 17: low = soft mute, high = soft un-mute; failsafe LVCMOS Schmitt-trigger input | p5 §7 | "Soft mute control(1): Soft mute (Low) / soft un-mute (High)" / "(1) Failsafe LVCMOS Schmitt trigger input" | WIRING §2: "XSMT is an active-low soft-mute". Agrees. |
| XSMT internal pull | none stated. Input current ≤ 10 µA at V_IN = V_DD, ≥ −10 µA at 0 V | p5 §7; p7 §8.5 | "IIH … VIN = VDD … 10 µA" (MAX) / "IIL … VIN = 0 V … –10" (MAX) | WIRING §2: "XSMT is an active-low soft-mute with an internal pull-DOWN". TI does not state any internal pull, so any pull-down must be on the breakout (see E). |
| XSMT logic thresholds (digital use, DVDD 3.3 V) | V_IH ≥ 0.7 × DVDD; V_IL ≤ 0.3 × DVDD (*derived* at 3.3 V: 2.31 V / 0.99 V) | p7 §8.5 | "VIH Input logic level 0.7×DVDD" / "VIL 0.3×DVDD" | WIRING: "XSMT should read ~3.3 V (a stuck ~0.5 V reading = still muted)". Agrees. |
| XSMT edge-rate requirement | rise and fall < 20 ns for a digital (soft) mute/un-mute | p11 §8.7; p16 §9.3.3 | "The PCM510xA requires tr and tf times of less than 20ns." | |
| XSMT tied high | allowed: connect directly to AVDD | p16 §9.3.3 | "In systems where XSMT is not required, it can be directly connected to AVDD." | WIRING §2: wire "XSMT … → A3V3" or bridge jumper 3 to H. Agrees, if A3V3 is AVDD (board-level). |
| Soft-mute / un-mute ramp | 1 dB per sample, 104 samples (*derived* at 16 kHz: 6.5 ms) | p16 §9.3.3 | "The soft attenuation ramp takes 104 samples." / "The un-mute takes 104 samples." | <!-- verified 2026-12-09 --> |
| XSMT-low to hard analog mute | 150 tS + 0.2 ms (*derived* at 16 kHz: 9.575 ms) | p28 §11.2 | "This process takes 150 sample times (ts) + 0.2 ms." | Firmware has no XSMT control (the pin is strapped high). |
| XSMT undervoltage-sense mode | a 1→0 transition taking ≥ 6 ms enters UVP mode: soft mute at 2 V, analog mute at 1.2 V; DVDD = 3.3 V only | p30 §11.3; p31 Table 13 | "When the XSMT pin level reaches 2 V, soft mute process begins." / "When the XSMT pin level reaches 1.2 V, analog mute engages" | |
| UVP thresholds | soft mute 2.0 V min / 2.2 V typ / 0.9 × DVDD max; hard mute 0.1 × DVDD min / 0.9 V typ / 1.2 V max | p31 Table 13 | "Soft Mute Threshold 2.0 V 2.2 V 0.9×DVDD" / "Hard Mute Threshold 0.1×DVDD 0.9 V 1.2 V" | |
| XSMT input range | −0.3 V to DVDD + 0.3 V | p30 §11.3 note | "The XSMT input pin voltage range is from –0.3 V to DVDD+0.3 V." | |
| SCK grounded, internal PLL | if BCK and LRCK start correctly with SCK at ground for 16 LRCK periods, the PLL generates SCK from BCK (*derived* at 16 kHz: 1 ms) | p25 §9.3.5.3 | "if BCK and LRCK start correctly while SCK remains at ground level for 16 successive LRCK periods, then the internal PLL starts" | WIRING/README: "SCK → GND … forces the PCM5102A to run from its internal PLL"; audio.c `mclk = I2S_GPIO_UNUSED`. Agrees. |
| BCK needed per sample rate in PLL mode | 16 kHz: 32 fS not supported, 64 fS = 1.024 MHz; 8 kHz: neither listed; 32 kHz: 1.024 / 2.048 MHz; 48 kHz: 1.536 / 3.072 MHz | p25 Table 11 | "Table 11. BCK Rates (MHz) by LRCK Sample Rate for PCM510xA PLL Operation" / row "16 – 1.024" | audio.c: 16 kHz, 32-bit slots, so BCK = 64 fS = 1.024 MHz ("datasheet Table 11 lists 16 kHz @ 32·fS as unsupported"). Agrees. |
| Supported sample rates | 8 kHz to 384 kHz (but PLL mode needs a Table 11 BCK rate) | p7 §8.5; p14 §9.1 | "Sampling frequency 8 384 kHz" | config.h `SAMPLE_RATE 16000`. Inside the range. |
| Data format | I2S (FMT low) or left-justified (FMT high); 16-bit words with BCK 32/48/64 fS; two's complement, MSB first | p5 §7; p15 Table 2; p15–16 Figures 13–14 | "Audio format selection : I2S (Low) / Left-justified (High)" / "Audio data word = 16-bit, BCK = 32, 48, 64fS" | audio.c: Philips I2S, 16-bit data in a 32-bit slot; WIRING: FMT low = I2S. Agrees. |
| FLT and DEMP pins | FLT low = normal latency, high = low latency; DEMP low = off, high = 44.1 kHz de-emphasis on | p5 §7 | "Filter select : Normal latency (Low) / Low latency (High)" / "De-emphasis control for 44.1-kHz sampling rate(1): Off (Low) / On (High)" | WIRING: FLT/DEMP "correct at their Low defaults". Agrees. |
| Filter latency | normal filter 20 tS; low-latency filter 3.5 tS (*derived* at 16 kHz: 1.25 ms / 0.22 ms) | p9 §8.5 | "Delay time 20tS" / "Delay time 3.5tS" | |
| Zero-data auto-mute | continuous zero data on both channels for 1024 LRCKs triggers a full analog mute (*derived* at 16 kHz: 64 ms) | p16 §9.3.2.3 | "The PCM510xA counts zero data over 1024 LRCKs (21ms @ 48kHz) before setting analog mute." | audio.c `auto_clear = true` feeds zeros on underrun. |
| Clock error (LRCK/BCK invalid) | after 4 LRCK periods of invalid LRCK/BCK, outputs forced to bipolar zero until resync | p15 §9.3.2.1 | "If the relationship between LRCK and BCK are invalid more than 4 LRCK periods, internal operation … is initialized within one sample period and analog outputs are forced to the bipolar zero level" | |
| Clock error / halt → standby | on clock error or halt the device enters standby, with the DAC and line driver powered down | p33 §11.5.2 | "When a clock error (SCK, BCK, and LRCK) or clock halt is detected, the PCM510xA device automatically enters standby mode." | audio.c `audio_suspend` stops the I2S channel in GROUND/CRUISE. |
| Clocks low > 1 s → power-down | BCK and LRCK low for more than 1 s → power-down (charge pump and bias off) | p33 §11.5.2 | "When BCK and LRCK remain at a low level for more than 1 second, the PCM510xA device automatically enters powerdown mode." | GROUND/CRUISE suspensions last longer than 1 s, so each resume starts the DAC from power-down. |
| Restart from standby/power-down | starts power-up automatically when clocks return (SCK grounded: after 16 LRCKs) | p33 §11.5.2 | "if BCK and LRCK start correctly while SCK remains at ground level for 16 successive LRCK periods, the device starts its powerup sequence automatically." | |
| Time from clock restart to audio after power-down | NOT FOUND (only the 16-LRCK PLL start and the 4 ms power-on-reset figure are given) | looked: p25 §9.3.5.3, p32 §11.4, p33 §11.5 | — | audio.c ramps the tone from silence on resume and assumes no DAC wake latency. |
| Power-on reset | POR is enabled once VDD > 2.8 V (DVDD 3.3 V); internal reset is released 4 ms after I2S clocks start; analog output ramps after valid data plus the filter group delay | p32 §11.4 Figure 41 | "With VDD > 2.8 V, the power-on reset function is enabled." / Figure 41 label "4 ms" / "Analog output will begin ramping after valid data has been passing through the device for the given group delay" | |
| Clock loss / power loss behaviour | switches to an internal oscillator, attenuates from the last known data, then hard-mutes the outputs to ground | p14 §9.1; p28 §11.2 | "When clock error is detected on the incoming data clock, the PCM510xA devices switch to an internal oscillator, and continue to the drive the output, while attenuating the data from the last known value." | |
| Pop-free shutdown | stop the I2S clocks 3 ms before power-down, or assert XSMT 150 tS + 0.2 ms before | p28–29 §11.2.1 | "2. Stop I2S clocks (SCK, BCK, LRCK) 3 ms before powerdown" | No sequencing on brown-out or power-off. |
| Supply voltages (operating conditions) | AVDD 3.0–3.46 V (VCOM mode) or 3.2–3.46 V (VREF mode); DVDD 3.1–3.46 V (3.3 V I/O) or 1.65–1.95 V; CPVDD 3.1–3.46 V | p6 §8.3 | "VCOM mode 3 3.3 3.46" / "3.3 V DVDD 3.1 3.3 3.46" | WIRING DAC pin table row: VIN → 3V3. Board-level regulation is covered in E. |
| Supply voltages (power-supply table) | AVDD, CPVDD, DVDD(3.3 V): 3.0 / 3.3 / 3.6 V | p9 §8.5 | "Digital supply voltage Target DVDD = 3.3 V 3 3.3 3.6" / "Analog supply voltage 3 3.3 3.6" | The two TI tables differ on the maximum (3.46 V vs 3.6 V). |
| Absolute maximum supply / digital input | −0.3 to 3.9 V | p6 §8.1 | "AVDD, CPVDD, DVDD –0.3 3.9" | |
| DVDD current at 3.3 V (fS 48 kHz) | 7 typ / 12 max mA (bipolar zero); 8 typ / 13 max mA (−1 dBFS); standby 0.5 typ / 0.8 max mA | p9 §8.5 | "DVDD supply current at 3.3 V(5) fS = 48 kHz 7 12" / "Standby 0.5 0.8" | |
| AVDD + CPVDD current (fS 48 kHz) | 11 typ / 16 max mA (bipolar zero); 22 typ / 32 max mA (−1 dBFS); power-down 0.2 typ / 0.4 max mA | p9–10 §8.5 | "AVDD / CPVDD supply current(5) fS = 48 kHz 11 16" / "(6) fS = 48 kHz 22 32" | |
| Power dissipation, DVDD 3.3 V (fS 48 kHz) | 60 typ / 92.4 max mW (bipolar zero); 99 typ / 148.5 max mW (−1 dBFS); power-down 2 typ / 4 max mW | p10 §8.5 | "Power dissipation, DVDD = 3.3 V(5) fS = 48 kHz 60 92.4" | |
| Recommended output filter | 470 Ω series, 2.2 nF shunt (load 10 kΩ in characterisation) | p8 §8.5 note (3); p26 Figure 33 | "Output load is 10 kΩ, with 470-Ω output resistor and a 2.2-nF shunt capacitor (see recommended output filter)." | |
| Operating junction temperature (read 2026-12-17, card H4) | −40 to 130 °C | p6 §8.1; p6 §8.3 | "Operating junction temperature range –40 130 °C" | pcb/gy_pcm5102 U101 thermal block (tj_max_c 130, margin 20 K per D-046) |
| Thermal information, PW 20 pins (read 2026-12-17, card H4) | RθJA 91.2 °C/W; RθJC(top) 25.3 °C/W; RθJB 42 °C/W; RθJC(bot) not given | p6 §8.4 | "RθJA Junction-to-ambient thermal resistance 91.2" / "RθJC(top) Junction-to-case (top) thermal resistance 25.3" | pcb/gy_pcm5102 U101 thermal block |
| AVDD / CPVDD split (read 2026-12-17, card H4) | NOT FOUND: the supply current is given for AVDD + CPVDD together only (11 / 16 mA bipolar zero, 22 / 32 mA −1 dBFS); the total dissipation 148.5 mW max equals 3.3 V × (13 + 32) mA (*derived*) | p9–10 §8.5 | "IDD AVDD / CPVDD supply current" | pcb/gy_pcm5102 loads: D3V3 (DVDD + CPVDD) 45 mA, A3V3 (AVDD) 32 mA, each the most its pins can draw |

---

## C. Espressif ESP32-S3

Board-level 3V3/5V limits are out of scope here (see E).

### C1. ESP32-S3 Series Datasheet

- Maker: Espressif Systems (maker-published)
- Number / revision: Version 2.2 (revision history "2026-03-05 | v2.2"), 87 pages
- URL: https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf
  (redirects to https://documentation.espressif.com/esp32-s3_datasheet_en.pdf)
- Fetched: 2026-12-09
- SHA-256: `2d5a7cb7fd559d8d972bd88db32669c0196d23f22d7afaafb0f63d099b589a3f`
- Local copy (not committed): `.tmp/research/esp32s3-datasheet/esp32-s3_datasheet_en.pdf`
- Terms: p87 Disclaimer and Copyright Notice: "No licenses express or implied, by estoppel or otherwise, to any
  intellectual property rights are granted herein. … Copyright © 2026 Espressif Systems (Shanghai) Co., Ltd.
  All rights reserved."

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| RTC FAST memory | 8 KB SRAM, retained in deep sleep | p38 §4.1.2.1 | "RTC FAST memory: 8 KB SRAM … It can retain data in Deep-sleep mode" | app_main.c: an `RTC_NOINIT_ATTR` flag "survives a software reboot". |
| RTC SLOW memory | 8 KB SRAM, retained in deep sleep | p39 §4.1.2.1 | "RTC SLOW Memory: 8 KB SRAM … It can retain data in Deep-sleep mode" | |
| Reset levels | CPU, Core, System, Chip | p41 §4.1.3.2 | "ESP32-S3 provides four reset levels, namely CPU Reset, Core Reset, System Reset, and Chip Reset." | |
| Reset scopes | Core keeps RTC; System resets RTC too; Chip resets everything | p41 §4.1.3.2 | "Core Reset: resets the whole digital system except RTC … System Reset: resets the whole digital system, including RTC. … Chip Reset: resets the whole chip." | |
| Light sleep | the CPU stops | p43 §4.1.3.5 | "Light-sleep mode – The CPU stops running, and can be optionally powered on." | config.h: automatic light sleep in GROUND/CRUISE. |
| UART clocking / wake | three divisible clock sources; UART can wake the chip | p51 §4.2.1.1 | "Three clock sources that can be divided" / "UART as wake-up source" | sf30c.c `UART_SCLK_XTAL`. |
| Brown-out threshold / behaviour | NOT FOUND in this datasheet | searched "brown", "BOD", "undervolt" in all 87 pages | — | |
| ESP32-S3FH4R2 memory (the fitted board's chip, see E1) | 4 MB in-package flash (Quad SPI); 2 MB in-package PSRAM (Quad SPI); ambient −40 to 85 °C; VDD_SPI 3.3 V | p13 §1.2 Table 1-1 | "ESP32-S3FH4R2" / "4 MB (Quad SPI)" / "2 MB (Quad SPI)" / "–40 ∼85 °C" | sdkconfig.defaults `CONFIG_ESPTOOLPY_FLASHSIZE_4MB`. Agrees. README BOM: "≥8 MB flash". **MISMATCH**. |
| Absolute maximum, power pins (read 2026-12-17, card H4) | −0.3 to 3.6 V; cumulative IO output current 1500 mA | p64 §5.1 Table 5-1 | "Input power pins1 Allowed input voltage ⚶0.3 3.6 V" | |
| Recommended supply (read 2026-12-17, card H4) | VDDA, VDD3P3, VDD3P3_RTC, VDD3P3_CPU 3.0 / 3.3 / 3.6 V; supply able to give 0.5 A or more | p64 §5.2 Table 5-2 | "VDDA, VDD3P3 Recommended input voltage 3.0 3.3 3.6 V" / "IV DD 4 Cumulative input current 0.5 — — A" | pcb/esp32s3_supermini net_limits 3V3 3.0..3.6 V |
| Power-up timing (read 2026-12-17, card H4) | tSTBL ≥ 50 µs (rails stable before CHIP_PU is pulled high); tRST ≥ 50 µs | p30 §2.5.3 Table 2-13 | "Time reserved for the power rails of VDDA, VDD3P3, VDD3P3_RTC, and VDD3P3_CPU to stabilize before the CHIP_PU pin is pulled high" … "50" | pcb/esp32s3_supermini scenarios (CHIP_PU checks) |
| CHIP_PU levels (read 2026-12-17, card H4) | VIH_nRST 0.75 × VDD min; VIL_nRST 0.25 × VDD max | p65 §5.4 Table 5-4 | "VIH_nRST Chip reset release voltage … 0.75 × VDD1" / "VIL_nRST Chip reset voltage … 0.25 × VDD1" | pcb/esp32s3_supermini scenarios |
| Current, Modem-sleep, 240 MHz (read 2026-12-17, card H4) | 107.9 mA typ, dual core 128-bit, all peripheral clocks on (the largest row); 47.6 mA WAITI; typical only, no maximum; PSRAM variants "might be higher" | p67–68 §5.6.2 Table 5-9 | "Dual core running 128-bit data access instructions 91.7 107.9" / "their current consumption might be higher" | pcb/esp32s3_supermini LOAD_U1 (r_src 3.3 V / 107.9 mA) |
| Chip thermal resistance / junction maximum (read 2026-12-17, card H4) | NOT FOUND (no θJA, no junction maximum; only ambient −40 to 85 °C and storage −40 to 150 °C) | searched "Thermal", §5, §7 | — | U1 carries no thermal block |
| CHIP_PU pin function (read 2026-12-22, lane USBUP) | high: chip on; low: chip off (powered down); it is the pin used for power-up and reset | p28 §2.4 Table 2-10 Analog Pins (pin 4); p30 §2.5.3 | "High: on, enables the chip (powered up). Low: off, disables the chip (powered down)." / "CHIP_PU – the pin used for power-up and reset – is pulled high to activate the chip" | USB-drive updater (D-089): the bootloader treats ROM reason 0x01 as "chip power-on or EN pin" (firmware/esp32s3_lidaragl_updater/DESIGN.md "Who boots"). The datasheet says EN low powers the chip down; that releasing it reads as 0x01 is inferred, and docs/bench/USB_UPDATE_CHECKLIST.md step 3 proves it. |

### C2. ESP32-S3 Technical Reference Manual

- Maker: Espressif Systems (maker-published)
- Number / revision: Version 1.8 (revision history printed as "2026-03–04 | v1.8"); PDF page = printed page
- URL: https://www.espressif.com/sites/default/files/documentation/esp32-s3_technical_reference_manual_en.pdf
  (redirects to https://documentation.espressif.com/esp32-s3_technical_reference_manual_en.pdf)
- Fetched: 2026-12-09
- SHA-256: `4484bf8a69035ec42a731c58c64ada6fbd1f1618c5559409f134d9ea083f444f`
- Local copy (not committed): `.tmp/research/esp32s3-trm/esp32-s3_technical_reference_manual_en.pdf`
- Terms: p1531 Disclaimer and Copyright Notice: same wording as C1 ("No licenses express or implied … All rights reserved.").

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Resets that keep internal memory | all levels except Chip Reset | p526 §7.1.1 | "All reset levels mentioned above (except Chip Reset) maintain the data stored in internal memory." | app_main.c: RTC memory "keeps its value across a restart, but NOT across a power cycle". Consistent. |
| Core Reset scope | the digital system except RTC | p527 §7.1.3 | "Core Reset: resets the whole digital system except RTC, including CPU0, CPU1, peripherals, Wi-Fi, Bluetooth® LE (BLE), and digital GPIOs." | |
| Chip Reset sources | power-on, brown-out detector, Super Watchdog | p528 Table 7.1-1 note 1 | "Chip Reset can be triggered by the following three sources: • Triggered by chip power-on; • Triggered by brown-out detector; • Triggered by Super Watchdog (SWD)." | README/WIRING: the box "may brown out / reboot in flight". A brown-out that escalates to a Chip Reset loses RTC_NOINIT data. Recovery state lives in NVS (boot_buffer), so it is not affected. |
| Brown-out reset code / level | 0x0F, Chip Reset or System Reset depending on configuration | p528 Table 7.1-1, note 2 | "0x0F \| Brown-out system reset \| Chip Reset or System Reset \| Triggered by brown-out detector" | |
| Other hardware reset codes | 0x01 chip reset; 0x03 software system reset (Core); 0x05 deep sleep (Core); 0x07/0x08 MWDT0/1 core (Core); 0x09 RWDT core (Core); 0x0B MWDT0 CPU (CPU); 0x0C software CPU (CPU); 0x0D RWDT CPU (CPU); 0x10 RWDT system (System); 0x11 MWDT1 CPU (CPU); 0x12 Super Watchdog (System); 0x13 glitch (System); 0x14 eFuse (Core); 0x15 USB-UART (Core); 0x16 USB-JTAG (Core) | p528 Table 7.1-1 | "0x03 \| Software system reset \| Core Reset \| Triggered by configuring RTC_CNTL_SW_SYS_RST" | flightlog.c logs `esp_reset_reason()` at boot (see C7, C9 for the mapping). |
| Brown-out monitored pins / default threshold | VDD3P3, VDD3P3_RTC, VDD3P3_CPU; "2.7 V by default" | p574 §10.3.4.4 | "If the voltage of these pins drops below the predefined threshold (2.7 V by default), the detector would trigger a signal to shut down some power-consuming blocks" | sdkconfig.defaults sets no `CONFIG_ESP_BROWNOUT_DET*`, so the IDF default applies (level 7 "2.44V", C9). **MISMATCH** between maker sources. |
| Brown-out modes | mode0: interrupt, then reset per `rst_sel`; mode1: direct system reset | p575 §10.3.4.4 | "mode0: triggers an interrupt when the counter counts to the thresholds … then resets the chip based on the rst_sel configuration." / "mode1: resets the system directly." | |
| `RST_SEL` encoding | §10.3.4.4: 0 = chip, 1 = system; Register 10.51: 1 = chip, 0 = system | p576 §10.3.4.4 vs p623 Register 10.51 | p576 "– 0: resets the chip – 1: resets the system" / p623 "1: Chip reset 0: System reset" | The TRM contradicts itself. IDF writes SYSTEM = 1, which agrees with p576. |
| XTAL frequency | 40 MHz | p529 §7.2.3 | "XTAL_CLK (40 MHz): external crystal clock" | sf30c.c: "The 40 MHz XTAL is immune to DFS". Consistent. |
| APB_CLK source | 80 MHz from PLL; equal to CPU_CLK when the CPU runs from XTAL | p533 Table 7.2-4 | "APB_CLK frequency is determined by the clock source of CPU_CLK" | sf30c.c: "APB clock is scaled 80->40 MHz by DFS". Consistent. |
| Peripherals in low-power mode | APB_CLK off | p533 §7.2.4.2 | "when the system is in low-power mode, most peripherals will be halted (APB_CLK is turned off)" | |
| UART core clock sources | APB_CLK, RC_FAST_CLK, XTAL_CLK | p926 §26.3 | "The UART Core has three clock sources: 80 MHz APB_CLK, RC_FAST_CLK and external crystal clock XTAL_CLK" | sf30c.c `.source_clk = UART_SCLK_XTAL`. Consistent. |
| `UART_SCLK_SEL` | 1 = APB, 2 = RC_FAST, 3 = XTAL (reset value 3) | p961 Register 26.18 | "Selects UART clock source. 1: APB_CLK; 2: RC_FAST_CLK; 3: XTAL_CLK." | |
| Clocks in light sleep | XTAL_CLK, PLL and RC_FAST_CLK all OFF | p579 Table 10.4-2 | row "Light-sleep": RC_FAST_CLK "OFF", XTAL_CLK "OFF", PLL "OFF" | config.h: "sleeping gates the UART clock". Consistent; the XTAL-clocked UART1 also stops while asleep. |
| UART0/UART1 as wake sources | light sleep only (not deep sleep) | p580 Table 10.4-3, note 5 | "A wakeup is triggered when the number of RX pulses received exceeds the setting in the threshold register." | Firmware enables no UART wake-up. |
| UART wake mechanism | counts rising edges on RXD against `UART_ACTIVE_THRESHOLD` + 3 | p933 §26.4.8 | "Wakeup_Ctrl counts up the rising edges of rxd_in, and when this count is equal to or greater than UART_ACTIVE_THRESHOLD + 3, a wake_up signal is generated" | |
| Clearing the UART wake signal | send data in Active mode or reset the UART, otherwise the next wake needs fewer edges | p933 §26.4.8 | "otherwise the number of rising edges required for the next wakeup will be reduced." | |
| `UART_ACTIVE_THRESHOLD` reset value | 0xF0 | p958 Register 26.12 | "UART is activated from Light-sleep mode when the input RXD edge changes more times than the value of this field plus 3." | |
| UART cannot reject sleep | the one wake source that cannot reject sleep | p580 Table 10.4-3 note 10 | "All wakeup sources can also be configured as the causes to reject sleep, except UART." | |
| One internal USB PHY (read 2026-12-22, lane USBUP) | shared by USB-OTG and USB-Serial-JTAG; either can use it | p1244 §33.3.1 | "The ESP32-S3 has an internal PHY, which is shared between the USB-OTG and the USB Serial/JTAG hardware." | Updater upd_usb.c: the USB host (USB-OTG) takes the PHY away from the console while it looks for a drive. |
| PHY select by eFuse or software (read 2026-12-22, lane USBUP) | by default the internal PHY is on USB-Serial-JTAG; with `RTC_CNTL_SW_HW_USB_PHY_SEL` set, `RTC_CNTL_SW_USB_PHY_SEL` decides in place of `EFUSE_USB_PHY_SEL` | p1229 §32; p1252 §33.4.1 | "In default, internal transceiver is connected to USB Serial/JTAG." / "if this bit is set, the USB PHY selection logic will use the value of the RTC_CNTL_SW_USB_PHY_SEL bit in place of that of EFUSE_USB_PHY_SEL." | Updater upd_usb.c `phy_rtc_select_serial_jtag()` sets SW_HW_USB_PHY_SEL and clears SW_USB_PHY_SEL before every restart. |
| PHY select bits (read 2026-12-22, lane USBUP) | in `RTC_CNTL_RTC_USB_CONF_REG` (0x0120), an RTC_CNTL register; SW_USB_PHY_SEL 1 = USB-OTG, 0 = USB-Serial-JTAG; reset value 0 | p626-627 Register 10.56 | "RTC_CNTL_SW_USB_PHY_SEL Set this bit to allow USB OTG to use the internal USB transceiver. Clear this bit to allow USB-Serial-JTAG to use the internal USB transceiver. This field is valid when RTC_CNTL_SW_HW_USB_PHY_SEL is set." | With the Core Reset scope row above (RTC is not reset by a software restart), the reason DESIGN.md requires the PHY to be given back explicitly. Bench row B-USB-03. |

### C3. ESP-IDF Programming Guide v6.0.3 (ESP32-S3): Power Management

- Maker: Espressif Systems (maker-published)
- Number / revision: ESP-IDF v6.0.3 documentation (the installed tree is v6.0.3; the effective `sdkconfig` was
  generated by 6.0.1, see C9)
- URL: https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/api-reference/system/power_management.html
- Fetched: 2026-12-09
- SHA-256 (saved page): `b7a3eded714dd597b4ce8b923f75a0e56be51f2627fa7e23abb84d5ce464ce14`
- Local copy (not committed): `.tmp/research/idf-power-management/power_management.html`
- Terms: page footer "© Copyright 2016 - 2026, Espressif Systems (Shanghai) Co., Ltd." The Copyrights page says "All
  original source code in this repository is Copyright (C) 2015-2023 Espressif Systems. This source code is licensed
  under the Apache License 2.0" (https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/COPYRIGHT.html, saved
  copy SHA-256 `ad52d4956aeb74252f51e857a29685e81fff30df080ee1e4ecb4fd4e00d2d155`). No separate licence for the
  documentation text is stated. The same terms apply to C4–C8.

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Peripherals in automatic light sleep | clock-gated; no peripheral interrupts | §Configuration, Note | "In Light-sleep, peripherals are clock gated, and interrupts (from GPIOs and internal peripherals) will not be generated." | config.h: "sleeping gates the UART clock". Consistent. |
| Tickless idle required | `esp_pm_configure()` fails without it | §Configuration, Note | "If automatic Light-sleep is requested while the option CONFIG_FREERTOS_USE_TICKLESS_IDLE is not enabled in menuconfig, esp_pm_configure() will return the error ESP_ERR_NOT_SUPPORTED." | sdkconfig.defaults: `CONFIG_PM_ENABLE=y`, `CONFIG_FREERTOS_USE_TICKLESS_IDLE=y`. Consistent. |
| CPU_FREQ_MAX values | 80, 160 or 240 MHz | §Power Management Locks | "For ESP32-S3, this value can be set to 80 MHz, 160 MHz, or 240 MHz." | `PM_MAX_FREQ_MHZ 240`. Consistent. |
| APB_FREQ_MAX | 80 MHz | §Power Management Locks | "Requests the APB frequency to be at the maximum supported value. For ESP32-S3, this is 80 MHz." | |
| Frequencies with no lock held | the minimum CPU and APB frequencies | §ESP32-S3 Power Management Algorithm | "None \| Min values for both frequencies set with esp_pm_configure()" | `PM_MIN_FREQ_MHZ 40`; sf30c.c: APB "80->40 MHz … whenever no PM lock is held". Consistent. |
| `PM_DFS_INIT_AUTO` minimum | XTAL frequency | §Configuration | "the minimum CPU frequency will be locked to the XTAL frequency." | |
| Extra interrupt latency under DFS | up to 40 µs | §Configuration | "Maximum extra latency is 40 us (when frequency scaling is enabled, and a switch from 40 MHz to 80 MHz is performed on interrupt entry)." | |
| Peripheral clock advice under DFS | use XTAL or RC_FAST, which do not follow APB | §Dynamic Frequency Scaling and Peripheral Drivers | "it is recommended to select one of these clocks as the peripheral clock source." | sf30c.c chooses XTAL. Consistent. |
| UART is not DFS-aware | the list names SPI master, I2C, I2S, SDMMC | same section | "the following peripheral drivers are aware of DFS and use the ESP_PM_APB_FREQ_MAX lock for the duration of the transaction:" | |

### C4. ESP-IDF Programming Guide v6.0.3 (ESP32-S3): Sleep Modes

- Maker: Espressif Systems (maker-published)
- Number / revision: ESP-IDF v6.0.3 documentation
- URL: https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/api-reference/system/sleep_modes.html
- Fetched: 2026-12-09
- SHA-256 (saved page): `d1cb6cd32e759839d77673387b73a5471babd82905d6022deda3aacaa149bafe`
- Local copy (not committed): `.tmp/research/idf-sleep-modes/sleep_modes.html`
- Terms: as C3

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Light sleep and peripheral state | clock-gated, state preserved | §Sleep Modes | "Upon exit from Light-sleep, the digital peripherals, RAM, and CPUs resume operation and their internal states are preserved." | |
| Keeping XTAL on in light sleep | a separate sub-mode (`ESP_PD_DOMAIN_XTAL`), not the default | §Sub Sleep Modes | "Keep the XTAL clock on: Keep the XTAL clock on during Light-sleep mode. Controlled by ESP_PD_DOMAIN_XTAL power domain." | Firmware never sets `ESP_PD_DOMAIN_XTAL`, so UART1 stops while asleep. |
| UART wake loses data | the waking character and any before it are not received | §UART Wakeup (Light-sleep Only) | "Note that the character which triggers wakeup (and any characters before it) will not be received by the UART after wakeup." | |

### C5. ESP-IDF Programming Guide v6.0.3 (ESP32-S3): UART API reference

- Maker: Espressif Systems (maker-published)
- Number / revision: ESP-IDF v6.0.3 documentation
- URL: https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/api-reference/peripherals/uart.html
- Fetched: 2026-12-09
- SHA-256 (saved page): `1f6c26b4295101dc9708a41bb40d3bf726e3960a462921236520a2a0a1588519`
- Local copy (not committed): `.tmp/research/idf-uart/uart.html`
- Terms: as C3

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Characters lost on UART wake | the waking character plus "a few" more, depending on baud | `uart_set_wakeup_threshold()` | "The character that triggers wakeup is not received by UART (i.e. it can not be obtained from UART FIFO). Depending on the baud rate, a few characters after that will also not be received." | sf30c.c drains and discards around wake edges. Espressif documents lost characters, not corrupted ones (see Open items). |
| Recommended UART clock across sleep | a fixed frequency that stays active during sleep | same | "it is necessary to select a source clock which has a fixed frequency and remains active during sleep." | sf30c.c picks XTAL: fixed frequency, but OFF in default light sleep (C2 Table 10.4-2). This matters only for a UART that must run while asleep, and the firmware does not ask that. |
| Wake threshold range | 3 to 0x3FF edges | same, Parameters | "wakeup_threshold -- number of RX edges for light sleep wakeup, value is 3 .. 0x3ff." | Not used. |

### C6. ESP-IDF Programming Guide v6.0.3 (ESP32-S3): Memory Types

- Maker: Espressif Systems (maker-published)
- Number / revision: ESP-IDF v6.0.3 documentation
- URL: https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/api-guides/memory-types.html
- Fetched: 2026-12-09
- SHA-256 (saved page): `b50d4a4753fdf95fce96d144bc38cb7b9d4ed02383148ccf1d6168e34ceb4740`
- Local copy (not committed): `.tmp/research/idf-memory-types/memory-types.html`
- Terms: as C3

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| `RTC_NOINIT_ATTR` retention (docs page) | kept across deep-sleep wake; this page says nothing about restart | §RTC Slow Memory | "The values placed into this section keep their value after waking from deep sleep." | app_main.c: "survives a software reboot". Restart retention is stated in `esp_attr.h` (C9). |
| `__NOINIT_ATTR` (DRAM) | kept across a software restart | §"noinit" DRAM | "should keep its value after software restart." | Not used. |

### C7. ESP-IDF Programming Guide v6.0.3 (ESP32-S3): Miscellaneous System APIs

- Maker: Espressif Systems (maker-published)
- Number / revision: ESP-IDF v6.0.3 documentation
- URL: https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/api-reference/system/misc_system_api.html
- Fetched: 2026-12-09
- SHA-256 (saved page): `c72236155e16565fb10d83ea23b1c1feae959a8f7f56da5f8f80f71059c520dc`
- Local copy (not committed): `.tmp/research/idf-misc-system-api/misc_system_api.html`
- Terms: as C3

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Reading the reset reason | `esp_reset_reason()` | §Reset Reason | "To get the last reset reason, call esp_reset_reason() function." | flightlog.c: `FLOG_EV_BOOT` a = `esp_reset_reason()`. |
| What `esp_restart()` resets | CPU reset; most peripherals keep their state | `esp_restart` | "After successful restart, CPU reset reason will be SW_CPU_RESET. Peripherals (except for Wi-Fi, BT, UART0, SPI1, and legacy timers) are not reset." | app_main.c uses `esp_restart()` for the bench config reboot. |
| `esp_reset_reason_t` meanings | UNKNOWN "can not be determined"; POWERON "power-on event"; EXT "external pin (not applicable for ESP32)"; SW "Software reset via esp_restart"; PANIC "exception/panic"; INT_WDT "(software or hardware) due to interrupt watchdog"; TASK_WDT "task watchdog"; WDT "other watchdogs"; DEEPSLEEP "after exiting deep sleep mode"; BROWNOUT "Brownout reset (software or hardware)"; SDIO "over SDIO"; USB "by USB peripheral"; JTAG "by JTAG"; EFUSE "efuse error"; PWR_GLITCH "power glitch detected"; CPU_LOCKUP "CPU lock up (double exception)" | enum `esp_reset_reason_t` | "enumerator ESP_RST_BROWNOUT Brownout reset (software or hardware)" | |

### C8. ESP-IDF Programming Guide v6.0.3 (ESP32-S3): Fatal Errors

- Maker: Espressif Systems (maker-published)
- Number / revision: ESP-IDF v6.0.3 documentation
- URL: https://docs.espressif.com/projects/esp-idf/en/v6.0.3/esp32s3/api-guides/fatal-errors.html
- Fetched: 2026-12-09
- SHA-256 (saved page): `242993ad6f3a607bd3706b88604703e8cec57cd1a4f7e24507b0ac8c7137dc8f`
- Local copy (not committed): `.tmp/research/idf-fatal-errors/fatal-errors.html`
- Terms: as C3

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Brown-out detector default | enabled; can cause a system reset | §Brownout | "ESP32-S3 has a built-in brownout detector, which is enabled by default. The brownout detector can trigger a system reset if the supply voltage goes below a safe level." | README/WIRING: in-flight brown-out or reboot expected. |
| Console trace of a brown-out | "Brownout detector was triggered"; may be cut short when the supply falls fast | §Brownout | "Note that if the supply voltage is dropping at a fast rate, only part of the message may be seen on the console." | The flight recorder captures console text. |

### C9. Installed ESP-IDF source tree (`L:\Tools\esp-idf`)

- Maker: Espressif Systems (maker-published source)
- Number / revision: `git describe --tags` = `v6.0.3`, HEAD `76f5dedd9950a3012fee8fb7d5586df21fc67802`, clean tree
- URL: local `L:/Tools/esp-idf` (upstream https://github.com/espressif/esp-idf, tag v6.0.3)
- Fetched: 2026-12-09 (read in place, no copy)
- SHA-256 of cited files:
  `components/esp_hw_support/power_supply/port/esp32s3/Kconfig.power` `d8843cb291d1fc2c5dc14c2a2fb1dc0e5e892243ca5f15a648a3f8720bf7495e`;
  `components/spi_flash/Kconfig` `059dfe6d8248f57fa42d1015e34642c861722e9c770b056f22c3116020f9ce8b`;
  `components/esp_hw_support/power_supply/brownout.c` `82b330dbfcbc061b57ad39d9f61932fa55fab67de3c40182966dfd666dab9d60`;
  `components/esp_hal_pmu/brownout_hal.c` `ac7a09be2ce39b2df2a16f9330906fbe91ede284e77575ab517e3a781293dbbe`;
  `components/hal/include/hal/psdet_types.h` `0aa1296c8683d636278ca9d8313f8b20cf42244b8a5614f7a6939ffed3937838`;
  `components/esp_system/include/esp_system.h` `6ef4c67298ecc8ce67f6818fb3bc6e4e97cf86273a7c458a769c8e69462dc9a5`;
  `components/esp_system/port/soc/esp32s3/reset_reason.c` `6797142e5a4dd05b5b6fa65cb2e2431fe762eda9f19c9543e09b6483aa8a714e`;
  `components/soc/esp32s3/include/soc/reset_reasons.h` `e774226a7400c6881157fbf5e938c2d012c8c9aa3b15d3c662166ac6ce17dd39`;
  `components/esp_common/include/esp_attr.h` `0824daaf9ae85576060c55c150ab7dbbf71c7c25c944dba17780f55ea0becf7b`;
  `components/soc/esp32s3/include/soc/clk_tree_defs.h` `0c68847c6ffd7b122f2d08c345a364a3ba2a80fccd8af553d110f6fc291a0c38`;
  `components/soc/esp32s3/include/soc/soc_caps.h` `4b893d6106876ed7b0333734f9b016ba85b2e11726263407deecbde41e375007`;
  `components/esp_driver_uart/src/uart.c` `d6c2116c0373c262ea131f07f50d468ec5b8eeea07a7a460cfcf02b831443452`;
  `components/esp_hw_support/include/esp_sleep.h` `23ad56ead17ec0b574c8e9fffb953c35ae9b1563292606e9212bcae914d719e4`;
  `components/esp_rom/include/esp_rom_sys.h` `d6dbf686c97d4c902b93628391dc275e408904b915c96623dc35746ba50d7762`;
  `LICENSE` `3ddf9be5c28fe27dad143a5dc76eea25222ad1dd68934a047064e56ed2fa40c5`
- Terms: `LICENSE` "Apache License Version 2.0, January 2004"; source headers carry "SPDX-License-Identifier: Apache-2.0".
- Effective build configuration (read only): the git-ignored `sdkconfig` in the main checkout, generated by ESP-IDF 6.0.1
  (SHA-256 `6bc46014528f463ae32e62f2a13d3157f963df6d4a99be9d6d035143e4b56e76`, byte-identical to the committed
  `docs/data/flown_config/2026-12-09/sdkconfig.flown_v1.65`), has `CONFIG_ESP_BROWNOUT_DET_LVL_SEL_7=y`,
  `CONFIG_ESP_BROWNOUT_DET_LVL=7`, `CONFIG_ESP_BROWNOUT_USE_INTR=y`, `CONFIG_SPI_FLASH_BROWNOUT_RESET=y`.

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Brown-out detector default | `ESP_BROWNOUT_DET` default y | Kconfig.power L5–12 | "If this happens, it will reset the chip in order to prevent unintended behaviour." | sdkconfig.defaults says nothing, so the detector is on. |
| Default brown-out level | level 7 = "2.44V"; values are estimates | Kconfig.power L17–26 | "default ESP_BROWNOUT_DET_LVL_SEL_7" / "#The voltage levels here are estimates" / "bool "2.44V"" | sdkconfig.defaults says nothing. TRM gives "2.7 V by default" (C2). **MISMATCH** between maker sources. |
| Selectable levels | levels 1…7 = 3.30, 3.19, 2.98, 2.84, 2.67, 2.56, 2.44 V | Kconfig.power L25–38 | "config ESP_BROWNOUT_DET_LVL_SEL_1 bool "3.30V"" | |
| Interrupt-mode brown-out | `SPI_FLASH_BROWNOUT_RESET` (default y) selects `ESP_BROWNOUT_USE_INTR` | spi_flash/Kconfig L16–19 | "config SPI_FLASH_BROWNOUT_RESET bool default y select ESP_BROWNOUT_USE_INTR" | Effective sdkconfig: `CONFIG_ESP_BROWNOUT_USE_INTR=y`. |
| What the brown-out ISR does | sets the reason hint to BROWNOUT, flushes the UART FIFOs, then a ROM software system reset | brownout.c L44–83 | "esp_reset_reason_set_hint(ESP_RST_BROWNOUT);" / "esp_rom_software_reset_system();" | |
| Hardware reset off in interrupt mode | `.reset_enabled = false` | brownout.c L89–95 | ".reset_enabled = false," | |
| Reset level in non-interrupt mode | SYSTEM (includes RTC) | brownout_hal.c L19; psdet_types.h L17–20 | "brownout_ll_reset_config(cfg->reset_enabled, 0x3ff, BROWNOUT_RESET_LEVEL_SYSTEM);" | |
| ROM software system reset scope | digital core including RTC | esp_rom_sys.h L20–26 | "@brief Software Reset digital core include RTC." | |
| `RTC_NOINIT_ATTR` retention | kept after restart and across deep sleep | esp_attr.h L101–104 | "Any variable marked with this attribute will keep its value after restart or during a deep sleep / wake cycle." | app_main.c: survives a software reboot, not a power cycle. Consistent. |
| Reset-reason hint storage | `RTC_CNTL_STORE6_REG` | reset_reason.c L75–95 | "Reset reason hint is stored in RTC_RESET_CAUSE_REG, a.k.a. RTC_CNTL_STORE6_REG" | |
| Chip-level reset codes collide | power-on, chip brown-out and chip Super WDT all report 0x01 | soc/reset_reasons.h L38–40 | "RESET_REASON_CHIP_POWER_ON = 0x01" / "RESET_REASON_CHIP_BROWN_OUT = 0x01" / "RESET_REASON_CHIP_SUPER_WDT = 0x01" | flightlog logs `esp_reset_reason()`. A brown-out that escalates to a Chip Reset logs as POWERON. |
| S3 hardware code → `esp_reset_reason_t` | 0x01 → POWERON; 0x03 or 0x0C plus hint → PANIC / BROWNOUT / TASK_WDT / INT_WDT, else SW; 0x0F → BROWNOUT; 0x07 → TASK_WDT; 0x08 → INT_WDT; 0x09/0x10/0x12/0x0D/0x0B/0x11 → WDT; 0x05 → DEEPSLEEP; 0x15/0x16 → USB; anything else → UNKNOWN | reset_reason.c L16–58 | "case RESET_REASON_CHIP_POWER_ON: return ESP_RST_POWERON;" / "default: return ESP_RST_UNKNOWN;" | |
| `esp_reset_reason_t` declaration | 16 values, UNKNOWN to CPU_LOCKUP | esp_system.h L24–41 | "ESP_RST_BROWNOUT, //!< Brownout reset (software or hardware)" | |
| UART clock enum (S3) | APB, RC_FAST, XTAL; default APB | clk_tree_defs.h L262–272 | "UART_SCLK_XTAL = SOC_MOD_CLK_XTAL, /*!< UART source clock is XTAL */" / "UART_SCLK_DEFAULT = SOC_MOD_CLK_APB" | sf30c.c overrides the default with XTAL. |
| UART driver PM lock covers TX only | APB_FREQ_MAX held for TX, not RX | uart.c L58, L1590–1595, L1630, L1977 | "esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "uart_driver"," | Supports the XTAL choice for RX. |
| UART power-down in light sleep (S3) | not supported (no `SOC_UART_SUPPORT_SLEEP_RETENTION` on S3) | uart.c L1063–1065; esp32s3 soc_caps.h | "not able to power down in light sleep" | |
| UART wake caveat | not every character is received | esp_sleep.h L514–520 | "Wakeup from light sleep takes some time, so not every character sent to the UART can be received by the application." | |
| UART handling at light sleep | suspended if powered, flushed/discarded if powered down | esp_sleep.h L149 | "For light sleep, suspend if UART remains powered, flush/discard if UART power domain is powered down." | |

### C10. Installed ESP-IDF source tree v6.0.1 (`C:/esp/v6.0.1/esp-idf`), the tree the v1.70 builds use

- Maker: Espressif Systems (maker-published source)
- Number / revision: `git describe --tags` = `v6.0.1`, HEAD `8c19b156084a0753687347cca1f5355782893533`
- URL: local `C:/esp/v6.0.1/esp-idf` (upstream https://github.com/espressif/esp-idf, tag v6.0.1)
- Fetched: 2026-12-22 (read in place, no copy; lane USBUP). CITATION.md REF-035.
- SHA-256 of cited files:
  `components/soc/esp32s3/include/soc/reset_reasons.h` `145dfe1b777844e685d57edc6a4ec507ce0d2e1269f0dc719f7de914c9fbcfaa`;
  `components/esp_system/port/soc/esp32s3/reset_reason.c` `ff52c1dc1b086dd9d1e029da75098d53942df1dec3e24e3bd08c523c648b9b92`;
  `components/esp_system/include/esp_system.h` `d29fb527ae8bfd21376799aacf33241fab8084caceca417529b8cffe9c6ce7b4`;
  `components/soc/esp32s3/register/soc/rtc_cntl_reg.h` `3d424e581aa7df773af29a2340171cab8da23f07f6e5043d8c2892d2efb2f47e`;
  `components/esp_hal_usb/esp32s3/include/hal/usb_serial_jtag_ll.h` `252be11c4cd7d9c050459a237f413fc312d27b3881817a877a45a1b78e9facf8`;
  `components/partition_table/parttool.py` `a2e3eb680b44807cdcb19c8ef784d32251530caa8453d37ab3f218eb4dee7af3`
- Terms: Apache License 2.0.

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Three reasons share 0x01 | chip power-on, chip brown-out and chip Super Watchdog are all 0x01 | reset_reasons.h L38–40 | "RESET_REASON_CHIP_POWER_ON   = 0x01, // Power on reset" / "RESET_REASON_CHIP_BROWN_OUT  = 0x01" / "RESET_REASON_CHIP_SUPER_WDT  = 0x01" | Updater bootloader_start.c: 0x01 starts the updater; a chip brown-out therefore also goes through the updater (DESIGN.md "Who boots"). shared/boot_handoff.h checks its copy of 0x01 against this header at compile time. |
| Software restart codes | CORE_SW 0x03, CPU0_SW 0x0C; USB-Serial-JTAG resets 0x15 / 0x16 | reset_reasons.h L41, L48, L59–60 | "RESET_REASON_CORE_SW         = 0x03" / "RESET_REASON_CPU0_SW         = 0x0C" / "RESET_REASON_CORE_USB_UART   = 0x15" | esptool's reset after a cable flash is 0x15, so the first boot takes the bootloader's normal path (docs/bench/FLASH_PROCEDURE.md step 4). |
| esp_reset_reason() mapping | 0x01 to ESP_RST_POWERON; 0x03 / 0x0C to ESP_RST_SW unless a panic, brown-out, task or interrupt watchdog hint was stored; 0x0F to ESP_RST_BROWNOUT; 0x15 / 0x16 to ESP_RST_USB | reset_reason.c L19–54 | "case RESET_REASON_CHIP_POWER_ON: return ESP_RST_POWERON;" / "if (reset_reason_hint == ESP_RST_PANIC \|\| ..." | Updater upd_handoff.c `upd_reset_kind()`. |
| esp_reset_reason_t values | ESP_RST_POWERON 1, ESP_RST_SW 3 | esp_system.h L25–28 | "ESP_RST_UNKNOWN," / "ESP_RST_POWERON," / "ESP_RST_EXT," / "ESP_RST_SW," | The flight program's console line `reset reason 1 (this program saw 3)` after a power-on through the updater (app_main.c). |
| PHY select register | `RTC_CNTL_USB_CONF_REG` = `DR_REG_RTCCNTL_BASE + 0x120`; SW_HW_USB_PHY_SEL bit 20, SW_USB_PHY_SEL bit 19, both reset 0 | rtc_cntl_reg.h L3071–3083 | "#define RTC_CNTL_SW_HW_USB_PHY_SEL    (BIT(20))" / "#define RTC_CNTL_SW_USB_PHY_SEL    (BIT(19))" | Updater upd_usb.c `phy_is_serial_jtag()`, `phy_rtc_select_serial_jtag()`. |
| IDF's own PHY routing | `usb_serial_jtag_ll_phy_enable_external(false)` leaves sw_hw_usb_phy_sel = 1 and sw_usb_phy_sel = 0 (internal PHY on USB-Serial-JTAG) | usb_serial_jtag_ll.h L209–219 | "RTCCNTL.usb_conf.sw_hw_usb_phy_sel = 1;" / "0 - Internal USB FSLS PHY is mapped to the USJ" | The state upd_usb.c restores by hand. |
| Default boot partition for `idf.py flash` | `factory` first, then `ota_0` .. `ota_15` | parttool.py L142 | "search = ['factory'] + [f'ota_{d}' for d in range(16)]" | On the v1.70 table `idf.py flash` from the flight project writes the flight program over the updater (README, docs/bench/FLASH_PROCEDURE.md). |

---

## D. Garmin GMA 245 / 245R audio panel

### D1. GMA 245/245R Audio Panel Installation Manual

- Maker: Garmin Ltd. or its subsidiaries (maker-published)
- Number / revision: 190-01879-11, Revision 14, March 2026 (86 pages)
- URL: https://static.garmin.com/pumac/190-01879-11_14.pdf
- Fetched: 2026-12-09
- SHA-256: `e6e42fb96f6ac64932e150261c45bccb8936c007b4718dafded736f32ab6f800`
- Local copy (not committed): `.tmp/research/garmin-gma245-im/190-01879-11_14.pdf`
- Terms: p2 (Page A): "Except as expressly provided herein, no part of this manual may be reproduced, copied,
  transmitted, disseminated, downloaded or stored in any storage medium, for any purpose without the express
  prior written consent of Garmin. Garmin hereby grants permission to download a single copy of this manual …
  any unauthorized commercial distribution of this manual or any revision hereto is strictly prohibited."
  The manual also carries an export-control notice (p3, Page i).

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Stereo inputs | 2 stereo "Music" inputs (MUSIC 1, MUSIC 2) | p16 (1-4) §1.3.2 Table 1-3 | "Music inputs (stereo): 2" | README §4: "a Garmin GMA 245's stereo unbalanced aux input"; WIRING: "GMA 245 aux L / aux R". On the GMA 245 the stereo inputs are MUSIC 1/2 (next rows); its AUX inputs are mono receiver inputs. **MISMATCH** in naming. |
| Music input impedance | 600 Ω, differential | p16 (1-4) Table 1-3 | "Music input impedance: 600 Ω (differential)" | README: "unbalanced" input. **MISMATCH**: Garmin specifies a differential input. Load conflict with TI's 1 kΩ minimum (B1). |
| Music input level | < 200 mVrms for full output at maximum music volume (typ.); 3.0 Vrms maximum | p16 (1-4) Table 1-3 | "Music input level:<200 mVrms for full power* output @ max music volume knob position (typ.)" / "3.0 Vrms max music input level" | WIRING/README: "Line level, no trim pot", with the DAC's ~2.1 Vrms full scale fed straight in. Below the 3.0 Vrms maximum, and about 20.4 dB above the full-power level (*derived*). |
| Music gain / bandwidth | +24 dB at maximum volume; 20 Hz to 20 kHz | p16 (1-4) Table 1-3 | "Music gain: +24dB @ max. volume" / "Music bandwidth: 20 Hz to 20 kHz @ full power output" | |
| MUSIC LO reference | a differential reference, not a ground; tying it to ground adds noise | p67 (4-10) §4.6.6; p78 (C-1) Figure C-1 note 19 | "The MUSIC LO signals are not the same reference as other ground connections." / "If the MUSIC LO signal is tied to a ground connection, the music will contain noise" | WIRING: land L/R "against the GMA's audio LO reference (not power ground)" and tie LO to both DAC AGND pins. Same intent, but see the B1 ground-rule row: if the breakout ties AGND to GND, MUSIC LO ends up tied to box ground. |
| Music input pins | MUSIC 1: J2402-23 left, -24 right, -25 LO; MUSIC 2: J2402-26, -27, -28 LO | p67 (4-10) Table 4-11 | "23 J2402 MUSIC 1 IN LEFT" / "25 J2402 MUSIC 1 IN LO Differential Reference for Music 1" | Harness conductors 3/4/5 go to "aux L / aux R / audio LO". No connector pins named. |
| Receiver (AUX 1–3, NAV) inputs | mono HI/LO pairs; 600 Ω; 100 Hz to 6.5 kHz; 5 Vrms maximum | p15 (1-3) Table 1-3; p66 (4-9) Table 4-9 | "Input impedance: 600 Ω" / "Alert/Receiver/Transceiver bandwidth: 100 Hz to 6.5 kHz" / "Max input 5 Vrms" / "RCVR 3 AUDIO IN HI (AUX 1)" | If "aux" means these inputs, they are mono and band-limited to 6.5 kHz, which does not fit "stereo by default". |
| Music input common-mode range | NOT FOUND | looked: Table 1-3, §4.6.6, Appendix C notes | — | |
| Shield termination | all shields terminated at the GMA 245 end only, to the backshell with ring terminals | p78 (C-1) Figure C-1 note 1; p53 (3-17) §3.5 | "UNLESS OTHERWISE INDICATED, ALL SHIELDS MUST BE TERMINATED AT THE GMA 245 END ONLY." / "the cable shield terminations should be tied to the backshell using ring terminals" | WIRING/README: "Bond the cable shield at one end only — the panel side". Agrees. |
| Example music wiring | each music input on its own shielded 3-conductor cable, shield grounded at the GMA end; the spare ground pin must not be used for music | p80 (C-3) Figure C-3 | "SPARE GROUND CAN BE USED FOR ANY GROUND RETURN EXCEPT POWER OR MUSIC." | WIRING: one 6-conductor shielded harness carries +5 V, GND, L, R, LO and the button under one shield. **MISMATCH** with Garmin's example wiring. |
| Jack isolation | music jacks electrically isolated from ground | p78 (C-1) Figure C-1 note 1 | "ALL HEADSET, MICROPHONE, AND MUSIC PHONE JACKS MUST BE ELECTRICALLY ISOLATED FROM GROUND." | |
| Noise / grounding guidance | ground loops; shields at one end; single-point grounding | p34 (2-16) §2.11 | "Terminating audio shields just at one end eliminates another potential ground loop injection point." / "Single-point grounding cannot be overstressed" | WIRING: optional inline ground-loop isolator on L/R if whine appears. |

---

## E. Dev board and DAC breakout

Fitted parts, identified by the owner from photos:

- **Dev board**: "ESP32-S3 Super Mini". Back silk "Super Mini / ESP32-S3 / HW-747 V0.0.2"; chip marked ESP32-S3 FH4R2;
  USB-C, BOOT and RST buttons, RGB LED marked 48, ceramic antenna, B+/B− battery pads and a BAT marking. Edge pads:
  TX, RX, 1–7 down one side; 5V, GND, 3V3, 13–8 down the other. Back test pads: 14–18, 21, 33–42, 45–48.
- **DAC breakout**: purple "GY" PCM5102 board with a 3.5 mm jack. Back silk: "GY" logo, PCM5100 / PCM5101 / PCM5102
  checkboxes, solder jumpers H1L–H4L. Long-edge pads: LROUT, AGND, ROUT, AGND, A3V3, FMT, XSMT, DEMP, FLT.
  Short-edge pads: SCK, BCK, DIN, LRCK, GND, VIN.

No maker-published schematic, dimension drawing or 3-D model was found for either board, and neither board's maker
could be identified. Everything below about the boards themselves is **secondary**. The regulator and diode
datasheets are maker documents for parts that only the secondary schematics put on these boards; confirm by reading
the part markings on the fitted units.

### E1. ESP32-S3 Super Mini schematic and pinout guide (fitted board: HW-747 V0.0.2)

- Maker: unidentified. **secondary: community**. The page says it reproduces "the original designer's one-sheet
  drawing" but does not name the designer.
- Number / revision: web article. The embedded schematic is "dated 2024-10-08, no revision letter", and its sheet title
  says ESP32-S3FN4R2 while the part is FH4R2. Nothing ties this drawing to HW-747 V0.0.2 specifically. The page itself
  warns: "The board maker sells this design, and many other sellers copy it. Copies can use a different regulator,
  charger or LED wiring."
- URL: https://deepbluembedded.com/esp32-s3-super-mini-pinout-datasheet-schematic/ (schematic images
  `https://deepbluembedded.com/wp-content/uploads/2026/11/esp32-s3-super-mini-schematic-{1..7}-*.webp`)
- Fetched: 2026-12-09
- SHA-256: page `ac364cf504579a886f56f38badba694914bab21cc38e0e6c75af0feec637e2f3`; schematic images 1–7
  `e51c103297fbaa66db83b220d9f6fcd80c374f52e45217656bc9000e5b7fcd7e`, `4928678f2a7df6d0b6cbf1553eb55696d10da08fa0ffaaaafca7711022a25cd0`,
  `2a6b11d0680c6c79902a06d81c50523e72c1fcc9d127972bb26dddfc68d0d602`, `19a2f090c2d8750c2d9dd54535038c01f967e8812827d23208828b466d85b9c2`,
  `3a440f6afab199e64be0ab3704e67bee136e8d6a6455655cae25aaa5aa16daa2`, `48a0c14eacbad6faf12bac5883cf6eacdf16b03920c5717e3d96c8bd5c257875`,
  `cf0087b2d1338b36683f70915c26d9ed79e5285775f2df9258af3763fc28a4de`
- Local copy (not committed): `.tmp/research/e1-deepblue-page/page.html`, `.tmp/research/e1-deepblue-sch/*.webp`
- Terms: page footer "Copyright © 2026 DeepBlueMbedded.com . All Rights Reserved." No licence is stated for the schematic.

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Chip and memory | ESP32-S3FH4R2: 4 MB flash, 2 MB PSRAM in package (maker confirmation in C1) | intro | "ESP32-S3FH4R2 … with 4MB flash and 2MB PSRAM inside the chip" | README BOM "≥8 MB flash". **MISMATCH**. sdkconfig.defaults 4MB agrees. |
| 3.3 V regulator | ME6217C33M5G (SOT-23-5); VIN = VBUS; CE tied to VIN; 1 µF in, 22 µF out | schematic POWER block (image 3) | "SOT23-5 ME6217C33M5G" / "SMD 0603 22uF 10V 20%" | |
| 5V pad to regulator | 5V pad = USB VBUS, straight to the LDO input; **no diode** in the USB path | Schematic section; Power Pins | "the connector's VBUS goes straight to the 5V pin and to the input of the ME6217C33 LDO (SOT-23-5), with no diode in the USB path" | WIRING/README: one 5 V rail feeds the S3's 5V pad. Works, but with USB plugged in the rail back-feeds the host: "5v on this pin with USB plugged in back-feeds your PC's USB port". |
| B+ to regulator | B+ feeds VBUS (and so the same LDO) through a BAT60B Schottky (PD1, SOD-323) | schematic image 2; text | "B+ reaches VBUS through a BAT60 Schottky diode (PD1)" / "SMD SOD323 BAT60B" | Battery pads unused. |
| Charger | TP4054 from VBUS charges B+; PROG 10 kΩ = 100 mA (300 mA with the BOOST jumper) | schematic image 5; text | "a TP4054 linear charger fed from VBUS charges the cell on B+ / B− . PR3 = 10kΩ sets 100mA" | With B+/B− empty, the charger still sits on the 5 V rail. Its own datasheet was not fetched (see Open items). |
| GPIO3 load | 100 kΩ / 100 kΩ divider from VBUS on net USB_IN, which the netlist ties to GPIO3 (a strapping pin) | schematic image 2; text | "the schematic's net list ties USB_IN to GPIO3" | config.h skips GPIO3 as a strapping pin. Consistent. |
| TX/RX pads | TX = GPIO43 through 499 Ω; RX = GPIO44 direct (UART0) | Left Edge table | "GPIO43 (TX) reaches its edge pad through a 499Ω resistor, and GPIO44 (RX) is wired directly" | WIRING: "UART0 / the USB-console (GPIO 43/44)"; config.h: "USB TX/RX". GPIO numbers agree. **MISMATCH** in wording: the console is USB-Serial-JTAG (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`), not these pads. |
| Edge pinout | one edge TX, RX, 1–7; the other 5V, GND, 3V3, 13, 12, 11, 10, 9, 8. Matches the owner's photo. | Pinout | "the right edge runs 5V, GND, 3V3, 13, 12, 11, 10, 9, 8" | UART 8/9, I2S 5/6/7, button 4 are all edge pads. Consistent. |
| Back pads | GPIO14–18, 21, 33–42, 45–48 plus B+/B−; the schematic lists one column in reverse order | Back pad table | "follow that print, because the pad names in the designer's schematic list one column in reverse order" | config.h: the board "only breaks out GPIO 1..13 (plus 5V, GND, 3V3 and the USB TX/RX)". **MISMATCH**: 20 more GPIO pads exist (also in the owner's photo). |
| Strapping pins | GPIO0 = BOOT button; GPIO3 on an edge; GPIO45/46 on back pads | Strapping section | "GPIO0 is the BOOT button, GPIO3 is on the left edge, and GPIO45/46 are back pads" | Firmware avoids 0, 3, 45, 46. Consistent. |
| LEDs | WS2812 RGB and a plain LED, both on GPIO48 | LED table | "The RGB LED (WS2812) and a plain LED share GPIO48" | |
| Outline | 23.5 × 18 mm (E1a gives 22.5 × 18 mm) | intro | "On a 23.5 × 18mm board" | |
| Pad pitch | 2.54 mm, castellated | Pinout | "The edge pads are castellated with a 2.54mm pitch" | |
| 3-D model | NOT FOUND on this page | whole page | — | |
| Power-path passive values (read 2026-12-17, card H4) | PC7 1 µF 10 V 20 %; PC3 22 µF 10 V 20 % (image 3); PR1 / PR2 100 kΩ 5 % (image 2); UC1 / UC2 100 nF 10 V 10 %, UC5 10 µF 10 V 20 %, UC12 1 µF 10 V 10 %, UC14 / UC16 1 µF 10 V 20 %, UC17 100 nF 16 V 10 %, L2 2.0 nH, R2 10 kΩ 5 %, C2 1 µF 16 V 10 % (image 4); PC2 10 µF 16 V 10 %, PR6 1 kΩ 5 % (image 5). No dielectric, no part numbers, no resistor power ratings | schematic images 2–5 | "SMD 0201 1uF 10V 20%" / "SMD 0603 22uF 10V 20%" / "SMD 0201 100K 5%" / "SMD 0201 100nF 10V 10%" / "SMD 0402 10uF 10V 20%" / "SMD 0201 2.0nH" / "SMD 0201 10K 5%" / "SMD 0201 1uF 16V 10%" / "SMD 0402 10UF 16V 10%" / "SMD 0201 1K 5%" | pcb/esp32s3_supermini circuit models |

### E1a. ESP32-S3 SuperMini pinout guide (esp32.co.uk)

- Maker: **secondary: community**
- Number / revision: web article, no revision
- URL: https://esp32.co.uk/esp32-s3-supermini-pinout-safe-gpios-usb-psram/
- Fetched: 2026-12-09
- SHA-256: `c056e4a22ac19ebc3240104340165ac0e91f5be8c09cc20f6d35329a8210bda1`
- Local copy (not committed): `.tmp/research/e1-esp32couk-page/page.html`
- Terms: footer "Copyright © 2026 - WordPress Theme by ESP32.co.uk". No other terms.

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| HW-747 identity | HW-747 is a SuperMini-style ESP32-S3FH4R2 board | intro | "the common SuperMini/HW-747-style board using the ESP32 -S3FH4R2" | |
| Battery pads | present on some HW-747 versions | Specifications table | "Present on some common HW-747-style versions" | |
| Outline | about 22.5 × 18 mm (conflicts with E1) | Specifications table | "Typical size About 22.5 × 18 mm" | |
| Schematic source | none; the page points readers to the seller | Battery Pads | "Confirm polarity with the seller schematic or a multimeter" | |

### E1b. ME6217 Series datasheet (E1's 3.3 V regulator)

- Maker: Nanjing Micro One Electronics (Microne). A **maker-authored document hosted by the distributor LCSC**; the maker's
  own product page links no datasheet.
- Number / revision: ME6217 V02 (PDF modified 2017-09-14), 10 pages
- URL: https://atta.szlcsc.com/upload/public/pdf/source/20170919/C81592_1505787400735977273.pdf
  (maker selection table: https://www.microne.com.cn/en/ldo-linear-regulator, saved copy SHA-256
  `b557941165dc14462af3323221ab939421a042c65680dadccefdba9c2ad71ef6`, `.tmp/research/e1-microne-ldo-list/`)
- Fetched: 2026-12-09
- SHA-256: `80eaafe634c50d5436a3b5cbd3a563261a8f460d8d144dbb3fa2e7ffa71b0dfa`
- Local copy (not committed): `.tmp/research/e1-me6217-ds/ME6217_C81592.pdf`
- Terms: p10 "Use of the information described herein for other purposes and/or reproduction or copying without the express
  permission of Nanjing Micro One Electronics Inc is strictly prohibited." Also p10: the products "cannot be used as part of
  any device or equipment affecting the human body, such as … any apparatus installed in airplanes and other vehicles,
  without prior written permission of Nanjing Micro One Electronics Inc."

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Maximum output current | 800 mA at VIN ≥ VOUT + 1.0 V; may not be met because of package dissipation | p1 Features; p4 note 4 | "Maximum Output Current: 800 mA （VIN≥VOUT(T)+1.0V）" / "Due to restrictions on the package power dissipation, this value may not be satisfied." | |
| Dropout (3.0–5.5 V parts) | 100 mV typ, 180 mV max at 300 mA | p4 Electrical Characteristics | "IOUT =300mA … 3.0V≤VOUT (T)≤5.5V - 100 180" | 5 V rail into the 5V pad: about 1.7 V of headroom (*derived*). |
| Dropout at 100 mA (maker web table) | 35 mV | Microne LDO table, ME6217 row | "Vdrop@100mA … 35mV" | |
| Operating input | 2 to 6.5 V | p1 | "Operating Voltage Range: 2V～6.5V" | |
| Absolute maximum input | 7.0 V | p2 Absolute Maximum Ratings | "Input Voltage VIN 7.0 V" | |
| Short-circuit current | 350 mA typ | p4 | "Short-circuit current Ishort CE pin = ON, VOUT = 0 V - 350 - mA" | |
| Quiescent current | 100 µA typ, 130 µA max | p4 | "Current consumption during operation ISS1 … 100 130 μA" | |
| Reverse condition | VOUT must not exceed VIN + 0.3 V | p5 Operation §2 | "Be sure that VOUT does not exceed VIN + 0.3 V" | |
| Operating temperature | −40 to +85 °C | p2 | "Operating Temperature Range TOPR －40～＋85 ℃" | |
| SOT-23-5 power dissipation | NOT FOUND (only SOT-89-5, 1000 mW, is given) | p2 | — | |
| Output accuracy (read 2026-12-17, card H4) | ×0.99 to ×1.01 of VOUT(T) at 100 mA | p4 | "VOUT(E) … IOUT=100mA X 0.99 VOUT (T) X 1.01" | pcb/esp32s3_supermini PU2 model (tol 0.01) |
| Load regulation (read 2026-12-17, card H4) | 10 mV typ, 50 mV max over 1 to 300 mA (*derived*: 0.167 Ω at the max) | p4 | "Load Regulation ∆ VOUT 1mA≤IOUT≤300mA - 10 50 mV" | PU2 r_out_ohm |
| CE thresholds (read 2026-12-17, card H4) | VCEH 1.5 V min; VCEL 0.3 V max; CE neither pulled up nor down | p4; p5 §3 | "CE “High” Voltage VCEH … 1.5" / "the CE pin is neither pulled down nor pulled up internally" | CE tied to VIN on the board (E1) |
| Thermal resistance and junction maximum (read 2026-12-17, card H4) | NOT FOUND (thermal shutdown 160 °C typ is the only junction figure) | p2; p4 | "Thermal Shutdown Protection Tsd … 160 ℃" | PU2 carries no thermal block |

### E1c. BAT60B Silicon Schottky Diode (E1's battery-to-VBUS diode PD1)

- Maker: Infineon Technologies (maker-published; Infineon originated the BAT60B type). Who made the diode actually fitted is unknown.
- Number / revision: dated 2007-04-19, "Edition 2006-02-01", file v01_01
- URL: https://www.infineon.com/dgdl/Infineon-BAT60BSERIES-DS-v01_01-en.pdf?fileId=db3a304314dca3890115195908c50f0b
- Fetched: 2026-12-09
- SHA-256: `c961db033cf1c7af6362a0badf8a4d0be224e0102a65ca2f0175da897bc62236`
- Local copy (not committed): `.tmp/research/e1-bat60b-ds/Infineon-BAT60BSERIES-DS-v01_01-en.pdf`
- Terms: p6 "© Infineon Technologies AG 2007. All Rights Reserved."

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Forward voltage | 0.24 V typ / 0.30 V max at 10 mA; 0.32 / 0.38 V at 100 mA; 0.40 / 0.50 V at 500 mA | p2 DC Characteristics | "VF 0.2 0.26 0.32 0.36 0.24 0.32 0.4 0.48 0.3 0.38 0.5 0.6 V" (min / typ / max rows at 10 / 100 / 500 / 1000 mA) | |
| Ratings | VR 10 V; IF 3 A | p1 Maximum Ratings | "Diode reverse voltage2) VR 10 V Forward current IF 3 A" | |
| Reverse leakage at 5 V | 5 µA typ, 15 µA max | p2 | "VR = 5 V … 5 … 15" | |
| Power and junction (read 2026-12-17, card H4) | Ptot 1350 mW at TS ≤ 28 °C; Tj 150 °C; RthJS ≤ 90 K/W (junction to soldering point; no RthJA, "refer to Application Note") | p1 Maximum Ratings; p2 | "Total power dissipation TS ≤ 28°C Ptot 1350 mW" / "Junction temperature Tj 150 °C" / "Junction-soldering point1) … ≤ 90" | pcb/esp32s3_supermini PD1 model (p_max_w) |
| SPICE fit (card H4, *derived*) | is 4.354 µA, n 1.202, rs 0.0988 Ω, fitted to typ VF 0.24 / 0.32 / 0.48 V at 10 / 100 / 1000 mA; 0.409 V at 500 mA against 0.40 V typ | p2 | (arithmetic on the VF row) | PD1 model |

### E1d. ESP32-S3-SuperMini KiCad footprint (9veedz/esp32s3supermini)

- Maker: **secondary: community**
- Number / revision: repository HEAD, pushed 2026-09-25
- URL: https://github.com/9veedz/esp32s3supermini
- Fetched: 2026-12-09
- SHA-256: `ESP32-S3-SuperMini.kicad_mod` `fe0a9bb89e8ca035542e8defc43440f61ca099b377cb561f6878ee5059992b63`;
  `LICENSE` `6a0a180cd3d3a17e9751440eee14316afce70d765588f6780904d174c1702a8d`;
  `README.md` `7e56deb086ac00b63728d6ea445935540c14f5085b16345c55e2355907572b35`
- Local copy (not committed): `.tmp/research/e1-community-footprint/`
- Terms: LICENSE "MIT License / Copyright (c) 2026 9veedz"

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Edge pad grid | 2.54 mm pitch; rows at x = ±7.62 mm (15.24 mm centre to centre) | .kicad_mod pad list | `(pad "1" thru_hole oval (at -7.62 -5.08` / `(pad "12" thru_hole oval (at 7.62 0` | |
| 3-D model | NOT FOUND: the footprint has no `(model` entry. The README pinout text looks wrong, so use the pad geometry only. | .kicad_mod | — | |

### E2. Waveshare ESP32-S3-Zero

Not the fitted board (owner's photo identification). Not researched.

### E3. Playing Audio with ESP32 and PCM5102A (makerguides.com), with board photos and a module schematic

- Maker: **secondary: community**. The schematic image ("Schematic of PCM5102A module with function jumpers") carries no
  author or source. No maker-published GY-PCM5102 schematic was found.
- Number / revision: web article (2026 uploads)
- URL: https://www.makerguides.com/playing-audio-with-esp32-and-pcm5102/ (images
  `https://www.makerguides.com/wp-content/uploads/2026/02/image-14.png`: schematic; `image-12`: front/back; `image-16`: SCK bridge;
  `image-17`: pinout; `image-37`: H1L–H4L)
- Fetched: 2026-12-09
- SHA-256: page `574fdc8263d0753267cbc0799dd6eb35b743e24e6a41be7923a5a18d899d75c9`; image-14
  `8164a6a5e7f0354a42753f252f8da1b2ff12bcdd152ad10a82014ad5a737e602`; image-12 `06137c4714cc134864325040c13d0c2967e1d72a462b8a8ddca0ec6eb6670726`;
  image-16 `fc1860940ada53844bff9a19c7bb2018ddba112fc50492b6e9c860f6b5d140dd`; image-17
  `cf5f0480c692e4062dfa931a2d6dc07b2457615bd1de698020acecf48b23d1c5`; image-37 `0a03e5df001fd714f71c0941c19b545d2971c41cdfecd4ad82624c6c8c72a98d`
- Local copy (not committed): `.tmp/research/e3-makerguides-page/`, `.tmp/research/e3-makerguides-img/`
- Terms: footer "Copyright © 2026 Makerguides.com | Privacy Policy | Terms & Conditions | Disclaimer"

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Jumper-to-pin map | H1L = FLT, H2L = DEMP, H3L = XSMT, H4L = FMT | Function Jumpers | "H1L / FLT = Filter select … H2L / DEMP = De-emphasis … H3L / XSMT = Soft mute control: Soft mute (Low) / soft un-mute ( High )" | WIRING: "H1L..H4L = FLT / DEMP / XSMT / FMT". Agrees. |
| H vs L | each jumper has an H and an L pad; bridging ties the pin to 3.3 V (H) or GND (L); the header pins are an alternative, never both at once | Function Jumpers; schematic "Function Pin HIGH/LOW" | "connect to 3.3V (H) or GND (L) … use either the pins or the bridges but not both at the same time!" | WIRING: "bridging jumper 3 (XSMT) to H". Agrees. |
| Function meaning (L/H) | per TI (B1 p5): FLT L = normal latency; DEMP L = off; XSMT H = un-mute; FMT L = I2S | schematic legend | "FLT = Normal latency" / "DEMP = 44.1KHz off" / "XMST = Soft un-mute" / "FMT = I2S" (as printed) | WIRING: FLT/DEMP/FMT Low, XSMT High. Agrees. (The page text wrongly says FMT Low = "Right justified"; TI governs.) |
| Pull resistors on option pins | none drawn; only bare H/L solder bridges, so an unbridged pin floats | schematic image-14 | (drawing: no resistor on FLT, DEMP, XSMT, FMT) | WIRING: "XSMT is an active-low soft-mute with an internal pull-DOWN". Unsupported: no pull-down in TI (B1) or in this schematic. |
| Factory jumper state | NOT FOUND | whole page | — | WIRING: the board "ships with XSMT low (muted)". |
| On-board regulators | two ME6211C33M5G, both fed from VIN: "A 3.3V" feeds AVDD/CPVDD, the A3V3 pin and the power LED (1 kΩ); "D 3.3V" feeds DVDD | schematic image-14 | "ME6211C33M5G A 3.3V" / "ME6211C33M5G D 3.3V" | README Power: "a low-noise LDO off the 5 V for the DAC analog rail". WIRING DAC pin table row: VIN → 3V3. **MISMATCH**: with VIN at 3.3 V both ME6211C33 are in dropout (E3d), so the analog rail is the S3's 3V3 minus dropout, unregulated. The schematic's host-side label for VIN is "5V". |
| AGND vs GND | every ground drawn (header GND, the chip's AGND/DGND/CPGND, jack G) uses one ground symbol, i.e. one net; the header's AGND pins are listed but their wiring is not drawn | schematic image-14 | (drawing: a single ground symbol throughout) | WIRING: AGND "is a separate net from the digital GND / DGND" and must not be jumped to it. **MISMATCH** (secondary; check with a continuity test). TI requires the grounds tied (B1). |
| Supply input range | 3.3 V to 5 V | Operating Conditions | "designed to operate from a single power supply, in the range of 3.3V to 5V" | WIRING DAC pin table row: VIN → 3V3 |
| A3V3 pad | header pin 5 = "A 3.3V", between FMT (4) and AGND (G) | schematic header list | "5 A3V3 A 3.3V" | WIRING: "XSMT pin ("3") → A3V3 (the analog 3.3 V pin between pin 4 and G)". Agrees; TI allows XSMT tied to AVDD (B1 p16). |
| Output pad name | back silk reads "LROUT" (photos image-12 and image-17, as in the owner's photo); the schematic labels it "L LOUT" | image-17; image-14 | silk "LROUT" / schematic "L LOUT L Audio Jack" | WIRING: header "LOUT · AGND · ROUT · AGND". **MISMATCH** (pad name only). |
| 3.5 mm jack shares the output pads | yes: jack L/R/G are the header L/R/AGND nets, after 470 Ω and 2.2 nF on each channel | text; image-14 | "the 3.5mm jack duplicates the Line Out pins" / schematic "470" on OUTL/OUTR to jack "L R G" | The harness takes LROUT/ROUT/AGND. |
| Output network | 470 Ω series, 2.2 nF shunt per channel (as in TI's recommended filter, B1) | image-14 | "470" / "2.2" | |
| I2S series resistors | 22 Ω on SCK, BCK, DIN and LRCK | image-14 | "22" (×4) | |
| SCK to GND | a front solder bridge ties SCK to GND | SCK Bridge; image-16 | "we don't provide SCK and therefore need to solder the SCK bridge to connect SCK to ground" | README: "SCK jumper must go to GND". Agrees. |
| Back silk / pad order | long edge LROUT, AGND, ROUT, AGND, A3V3, FMT, XSMT, DEMP, FLT; short edge SCK, BCK, DIN, LRCK, GND, VIN; PCM5100/5101/5102 checkboxes | image-17 | silk as listed | Matches the owner's photo. |
| Outline, pad pitch, 3-D model | NOT FOUND | whole page | — | |

### E3a. GY PCM5102 DAC module (mt32-pi GitHub wiki)

- Maker: **secondary: community**
- Number / revision: wiki page (footer "2020-2022")
- URL: https://github.com/dwhinham/mt32-pi/wiki/GY-PCM5102-DAC-module
- Fetched: 2026-12-09
- SHA-256: `985973abfdcb6d3f2ad0ef9f01cb8f85d5493df1abb8ec07703d8a058703a001`
- Local copy (not committed): `.tmp/research/e3-mt32pi-wiki/page.html`
- Terms: footer "© Dale Whinham 2020-2022. Released under the GNU General Public License v3.0"

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Required jumpers | 1 = L, 2 = L, 3 = H, 4 = L | Jumpers | "1 = L 2 = L 3 = H 4 = L" | WIRING: XSMT (3) to H, the others Low. Agrees. |
| Factory state | varies: some boards arrive unsoldered or wrong | Jumpers | "Some boards arrive with no jumpers soldered at all, or configured incorrectly" | WIRING: "ships with XSMT low (muted)". Not confirmed: the wiki reports variation, not a fixed Low. |
| Jack | integrated 3.5 mm jack | intro | "small breakout board with integrated 3.5mm jack" | |

### E3b. PCM5102 I2S Stereo DAC pre-soldered module manual (ShillehTek)

- Maker: **secondary: seller**; the module maker is not named.
- Number / revision: web manual
- URL: https://shillehtek.com/blogs/shillehtek-product-manuals/pcm5102-i2s-stereo-dac-presoldered-module-manual
- Fetched: 2026-12-09, through a summarising web fetch only. A direct save returned a bot-check page (HTTP 403,
  "Verifying your connection..."), so there is no content hash; the bot-check page hashes to
  `1028de1ecee0eeb079360f990f46fa92d84bc34991ea7d9a86d3a243b73a6e9c`. **The quotes below are not verified against a saved copy.**
- Local copy (not committed): `.tmp/research/e3-shillehtek-page/page.html` (bot-check page only)
- Terms: "© 2026 ShillehTek. All rights reserved." (footer, via the summarising fetch)

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| VIN range | 3.3 V to 5 V | pinout text | "3.3 V to 5 V on VIN" (unverified) | WIRING DAC pin table row: VIN → 3V3 |
| XSMT | must be high; if the jumper is not set, tie XSMT to A3V3 | text | "XSMT must be high: the DAC is muted while it is low" / "connect XSMT to the A3V3 pin" (unverified) | WIRING: same fix. Agrees. |

### E3c. GY-PCM5102 listing (HESTORE)

- Maker: **secondary: distributor**; the module maker is not named.
- Number / revision: product page `prod_10043341`
- URL: https://www.hestore.eu/en/prod_10043341.html
- Fetched: 2026-12-09
- SHA-256: `ce5d2a48597084ad6ff9e9c4cf3c9cbdb9a6b742a72c491d5a2b311808b0af05`
- Local copy (not committed): `.tmp/research/e3-hestore-page/page.html`
- Terms: footer "HESTORE Hungary Ltd., all rights reserved! - HESTORE ® - 2026"

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Outline | 32 × 14 mm | product properties | `"Méretek","value":"32 x 14mm"` | |
| Supply | 3.3 V DC (conflicts with "3.3V to 5V" in E3 and E3b) | product properties | `"Tápfeszültség","value":"3.3V DC"` | WIRING DAC pin table row: VIN → 3V3 |

### E3d. ME6211 datasheet (the GY-PCM5102 regulators, per the community schematic in E3)

- Maker: Nanjing Micro One Electronics (Microne). A **maker-authored document hosted by the distributor LCSC**, in Chinese.
- Number / revision: ME6211 V30, 27 pages
- URL: https://atta.szlcsc.com/upload/public/pdf/source/20250530/60CE153C45E33CC3B9EA78DF6714D2EA.pdf
- Fetched: 2026-12-09
- SHA-256: `747a7d7346cbe4ca9cc0276cfcd9c7a0fd1d52b4e3d7e5de5e10eac4a2809c49`
- Local copy (not committed): `.tmp/research/e3-me6211-ds/ME6211_lcsc_20250530.pdf`
- Terms: p27 "未经本公司许可，严禁以任何形式复制或转载本资料的部分或全部内容。" (copying or reprinting any part without the
  company's permission is prohibited). Also p27: "未经本公司书面许可，不得用于……航空器械及车载器械等" (not to be used in
  aviation or vehicle equipment, among others, without written permission).

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Maximum output (C33, SOT-23-5) | 500 mA at VIN = VOUT + 1 V | p11 ME6211C33 table | "最大输出电流 IOUTMAX VIN= VOUT+1V 500 mA" | |
| Dropout (C33) | 120 mV typ at 100 mA; 260 mV typ at 200 mA | p11 | "VDIF1 IOUT =100mA 120 mV" / "VDIF2 IOUT =200mA 260 mV" | With VIN = 3V3 the regulators cannot regulate. **MISMATCH** (see E3). |
| PSRR (C33) | 70 dB at 1 kHz, 10 mA; 62 dB at 10 kHz, 100 mA | p11 | "IOUT=10mA,1kHZ 70 dB" / "IOUT=100mA,10kHZ 62" | PSRR is specified at VIN = VOUT + 1 V, which a 3V3 VIN does not meet. |
| Output noise | 50 µVrms (300 Hz–50 kHz, 40 mA) | p11 | "输出噪声 EN IOUT =40mA，300Hz~50kHz 50 uVrms" | |
| Operating input | 1.2 to 6.0 V | p1 | "工作电压范围：1.2V ~ 6.0V" | |
| Absolute maximum | VIN 6.5 V; IOUT 600 mA; SOT-23-5 dissipation 0.60 W | p6 | "输入脚电压 VIN 6.5 V" / "输出脚电流 IOUT 600 mA" / "SOT23-5 0.60" | A 5 V VIN is within limits. |
| Thermal (read 2026-12-17, card H4) | SOT-23-5 θJA 210 °C/W; junction −40 to +150 °C | p6 | "封装热阻 … θJA 230 210 270 …" (SOT23-3, SOT23-5, …) / "结温范围 TJ -40 ~ +150 ℃" | pcb/gy_pcm5102 U102 / U103 thermal blocks |
| C33 accuracy, load regulation, quiescent current, CE (read 2026-12-17, card H4) | ×0.99 to ×1.01 at 30 mA; 9 mV typ over 1 to 100 mA (*derived*: 0.091 Ω); ISS 30 typ / 60 max µA; VCEH 1.0 V min; short-circuit 70 mA typ; IOUTMAX 500 mA typ (no current-limit row) | p11 ME6211C33 table | "负载特性 … 1mA≤IOUT≤100mA 9 mV" / "静态电流 ISS … 30 60 μA" / "CE 端“高”电平 VCEH Start up 1.0" / "短路电流 ISHORT … 70 mA" | U102 / U103 models |
| Marking table | NOT FOUND (the fitted parts are marked LG33; nothing in V30 ties a marking to a part number) | whole document | — | BENCH B-DAC-02 |

## F. Standards

### F1. Universal Serial Bus Specification, Revision 2.0, and the USB 2.0 Connect Timing Update ECN

- Maker: USB Implementers Forum; the core specification's authors are Compaq, Hewlett-Packard, Intel, Lucent, Microsoft, NEC and Philips (standard)
- Number / revision: Revision 2.0, April 27, 2000 (`usb_20.pdf`); ECN "USB 2.0 Connect Timing Update", "Applies to: Universal Serial Bus Specification, Revision 2.0" (`Connect Timing ECN.pdf`, 6 pages, undated); both in the package `usb_20_20190524.zip`
- URL: https://www.usb.org/sites/default/files/usb_20_20190524.zip
- Fetched: 2026-12-22 (lane USBUP). CITATION.md REF-034.
- SHA-256: zip `7d18ed2a791469994904bc567044989c8f46f42e38c5b535e6bbb1f4a2334da4`; usb_20.pdf `d39698a33486c399124af92bd02e4f978fd9a836b5cf4e52e6e4633eb1d89f61`; Connect Timing ECN.pdf `31528541e9d829b1401fd0c747829012c56e6d6d6b12d8f1591ff4cb6549b73b`
- Local copy (not committed): the session scratchpad of lane USBUP; not yet in `.archive/research/`
- Terms: usb_20.pdf p2: "Copyright © 2000, Compaq Computer Corporation, ... All rights reserved." and "... DOES NOT PROVIDE YOU WITH ANY LICENSE, EXPRESS OR IMPLIED ..."
- Page / section: PDF page, printed page in brackets for usb_20.pdf.

| Fact | Value | Page / section | Exact quote | Firmware assumes |
|---|---|---|---|---|
| Attach time, original text | TSIGATT: under 100 ms from VBUS valid (4.01 V) to the device signalling attach, for a device powered from the bus | usb_20.pdf p178 [150] §7.1.7.3; p216 [188] Table 7-14 | "t2 must be less than 100 ms for all hub and device implementations. (This requirement only applies if the device is drawing power from the bus.)" | Superseded by the ECN, next row. |
| Attach time, as amended | TSVLD_CON_PWD: at most 1 s from VBUS crossing VSESS_VLD to a powered-up peripheral connecting; it applies to bus-powered peripherals and to peripherals already powered up | ECN p6 (Table 7-14 instruction); p4–5 Δt1; p3 ("In Section 7.1.7.3, replace Figure 7-29 ...") | "replace TSIGATT with TSVLD_CON_PWD. In the Parameter box, replace the existing text with “Time from VBUS crossing VSESS_VLD to a powered up peripheral connecting (pull D+ or D- above VIH).” Replace the max value of 100ms with 1sec." / "For bus powered peripherals and peripherals that are already powered up, this time is TSVLD_CON_PWD." | upd_logic.h `UPD_ATTACH_WINDOW_MS` 1100: the 1 s rule plus 100 ms for the host stack's start and the root port's settle. DESIGN.md cites "USB 2.0 7.1.7.3"; the 1 s is §7.1.7.3 as amended by this ECN. |
| Why the ECN made it 1 s | compliance testing already required connect within 1 s of VBUS valid | ECN p2 | "During compliance testing, a device that is already powered up must connect within 1 second of VBUS valid." | |
| Port voltage and device current | high-power port VBUS 4.75 to 5.25 V; high-power function 500 mA; unconfigured function 100 mA (ICCINIT) | usb_20.pdf p206 [178] Table 7-7 | "High-power Port VBUS ... 4.75 ... 5.25 V" / "High-power Function (in) ICCHPF ... 500 mA" / "Unconfigured Function/Hub (in) ICCINIT ... 100 mA" | Bench row B-USB-01: the box's 5 V rail is the drive's VBUS. |
| Device load on VBUS at attach | at most 10 µF in parallel with 44 Ω; hub VBUS droop at most 330 mV | usb_20.pdf p205 [177] §7.2.4.1 | "The maximum load (CRPB) that can be placed at the downstream end of a cable is 10 µF in parallel with 44 Ω." / "The maximum droop in the hub VBUS is 330 mV" | Bench row B-USB-01 hot-plug capture: the box's rail has no port switch, so a drive plugged into a running box loads the 5 V rail directly. |

---

## Notes for the lead (licences and hazards)

- **TI**: `docs/datasheets/pcm5102a.pdf` is committed to this public repository. TI's notice permits use "only for
  development of an application" and says "Other reproduction and display of these resources is prohibited" (B1).
- **LightWare**: guides and data sheets may not be reproduced "in part or whole … without written consent" (T&C §16.1).
  The SF30 STEP model has no licence grant (A4). The SampleLibrary code is Unlicense (A3).
- **Garmin**: single-copy download only, no redistribution, export-control notice (D1).
- **Espressif**: datasheet and TRM grant no licence. ESP-IDF source is Apache-2.0 (C1–C9).
- **Microne** (ME6217, ME6211): both datasheets prohibit copying, and they forbid use "in airplanes" / aviation equipment
  without the maker's written permission (E1b, E3d).
- **Hazard**: the HW-747 5V pad is USB VBUS with no diode (E1). With the aircraft 5 V rail on that pad, plugging USB into
  a PC back-feeds the PC's USB port.
- **Reset forensics**: a brown-out that escalates to a Chip Reset reports hardware code 0x01, the same as power-on. It logs
  as `ESP_RST_POWERON` and wipes RTC memory. `ESP_RST_BROWNOUT` appears only through the IDF interrupt path, which this
  build enables (C2, C9).
- No fetched page tried to instruct the researcher. One seller page (E3b) returned a bot-verification page, and nothing it asked for was done.

## Open items

- SF30/C start-up time, power-on to first valid reading: NOT FOUND (A1 §3, §5, §7.5, §9.1, §12).
- SF30/C factory default output type: NOT FOUND (A1 Table 2 defaults, Table 3). The README's "Distance over USB" has no source.
- SF30/C range at reflectivities other than 70 %, and over dark surfaces or water: NOT FOUND in A1. A2 (superseded, secondary copy) gives natural vs reflective targets only.
- SF30/C exposure time for 78 readings/s (README: 12793 µs): NOT FOUND. A1 gives only the 50–25587 µs endpoints.
- SF30/C lost-signal code on the 2-byte stream: maker sources disagree, "230" (A1, no unit) vs 16000 (A3 code). Settle with LightWare or by measurement.
- SF30/C `#S` (return mode) and `#Z` (zero offset) commands: NOT FOUND in A1 or A2; only in A3 sample code.
- Fitted SF30/C firmware version: unknown. It decides whether "Full communication mode" exists (A1) and whether serial commands work (≥ 1.5.0, A2).
- SF30/C discrete baud steps (is 460800 selectable?): A1 gives only "9 600 to 921600". A3 code uses 460800.
- SF30/C cable shield, where and at which end to earth it: NOT FOUND beyond "must be earthed" (A1 §7.5).
- PCM5102A delay from clock restart to audio when leaving power-down mode: NOT FOUND (B1 §9.3.5.3, §11.4, §11.5).
- PCM5102A XSMT pull-down claimed by WIRING ("internal pull-DOWN"): NOT FOUND. TI states no internal pull (B1 p5, p7), and the community breakout schematic draws none (E3).
- GY-PCM5102 "ships with XSMT low (muted)" (WIRING): NOT FOUND. E3a says factory jumper state varies.
- ESP32-S3 brown-out threshold in the datasheet: NOT FOUND (C1). Only TRM (2.7 V) and IDF (2.44 V, "estimates") give values.
- Espressif source for "wake-edge framing garbage", which config.h calls "documented": NOT FOUND. Espressif documents clock gating and *lost* characters on UART wake, not corrupted bytes (C2 ch. 26, C3, C4, C5, `esp_sleep.h`).
- Whether RTC SRAM survives a System Reset (codes 0x0F/0x10/0x12/0x13): NOT FOUND stated explicitly (C2 ch. 7, ch. 10; C6; `esp_attr.h`).
- Number of characters lost after a UART wake, and S3 light-sleep wake latency: NOT FOUND as numbers (C2 ch. 10, ch. 26; C4; C5).
- GMA 245 music input common-mode range: NOT FOUND (D1 Table 1-3, §4.6.6, Appendix C).
- HW-747 V0.0.2 maker and a maker schematic: NOT FOUND. Nothing ties it to the 2024-10-08 community drawing (E1); read the regulator, diode and charger markings on the fitted board.
- HW-747 outline: secondary sources disagree, 23.5 × 18 mm (E1) vs 22.5 × 18 mm (E1a). No maker drawing.
- HW-747 3-D model: NOT FOUND (E1, E1a, E1d, GitHub and model-site searches).
- ME6217 SOT-23-5 power dissipation: NOT FOUND (E1b p2). TP4054 charger datasheet: not fetched.
- GY-PCM5102 maker and schematic: NOT FOUND. The ME6211C33 regulators come from an uncredited community drawing and are unverified on the fitted board (E3).
- GY-PCM5102 pad pitch and 3-D model: NOT FOUND. Outline is distributor-only, 32 × 14 mm (E3c).
- GY-PCM5102 supply range: secondary sources conflict, 3.3–5 V (E3, E3b) vs "3.3V DC" (E3c).
- E3b (ShillehTek) quotes come from a summarising fetch and are unverified against a saved copy.

## Mismatches

1. A1: README says the SF30/C ships at "921600 baud" over USB, but the guide's default serial setting is 115200 8N1. (The README §1 heading also says 115200, while the firmware uses 460800.)
2. A1: config.h says the SF30/C has no "Full communication mode", but guide Rev 10.3 lists it as an Output type.
3. A1: the firmware sends `#Z0:` and `#S1:`, but neither is in the guide's command table. Both come from LightWare sample code (A3).
4. A1 vs A3: the firmware lost-signal sentinel is 16000 cm, matching LightWare's sample code, but the guide says out-of-range output is "230".
5. A1: the README Studio table sets Return mode "First", but the firmware sends `#S1:` (last return).
6. A1: the sensor sits behind a plain acrylic disc. LightWare calls window mounting "not recommended" and asks for non-reflective, flush, 905 nm AR-coated glass.
7. A5: autodetect looks for "SF30/D" or "SF30D", but the SF30/D product name is "Always SF30", so the SF30/D can never be detected.
8. B1 vs D1: the PCM5102A needs a load of at least 1 kΩ, but the GMA 245 music and receiver inputs are 600 Ω.
9. B1/E3: WIRING treats DAC AGND as separate from GND, but TI requires all grounds tied within 0.2 V and the breakout schematic draws one ground net.
10. D1: README calls the panel input a "stereo unbalanced aux" input. The GMA 245 stereo inputs are MUSIC 1/2, "600 Ω (differential)"; AUX 1–3 are mono, 100 Hz–6.5 kHz.
11. D1: one shield carries power, button and audio in the harness, but Garmin's example puts each music input on its own shielded 3-conductor cable.
12. C2 vs C9: the TRM gives a default brown-out threshold of "2.7 V", but the IDF default is level 7, "2.44V" (an estimate). The build uses level 7.
13. C2: the TRM's brown-out `RST_SEL` encoding contradicts itself (§10.3.4.4 vs Register 10.51).
14. C1/E1: the README BOM asks for "≥8 MB flash", but the fitted ESP32-S3FH4R2 has 4 MB. The sdkconfig 4MB setting is correct.
15. E1: config.h says the board breaks out only GPIO 1–13, but the HW-747 also has back pads for GPIO14–18, 21, 33–42 and 45–48.
16. E1: WIRING and config.h call the TX/RX pads the "USB-console" / "USB TX/RX", but they are UART0 (GPIO43/44). The console is USB-Serial-JTAG.
17. E3: WIRING names the left output pad "LOUT", but the board silk says "LROUT".
18. E3/E3d: WIRING's DAC pin table row VIN → 3V3 puts the breakout's ME6211C33 LDOs in dropout, so there is no regulation, yet the README promises a low-noise LDO for the analog rail.
