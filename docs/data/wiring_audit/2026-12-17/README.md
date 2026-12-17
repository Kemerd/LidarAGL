# Wiring audit: WIRING.md against config.h against the system model

Date: 2026-12-17. Worker: opencode-WA1 (branch swarm/WA1). Read-only audit; no code changed.

Sources read (line numbers quoted throughout):

- `interfaces/WIRING.md` sections 2 and 3 (SF30 pin table lines 44-52; DAC pin table lines 79-86;
  config-button table lines 104-107; analog-output block lines 117-143; cockpit-harness table lines 147-154;
  power section lines 162-167)
- `firmware/esp32s3_lidaragl/main/config.h` — every `PIN_` define: `PIN_SF30C_RX` = 8 (line 826),
  `PIN_SF30C_TX` = 9 (line 827), `PIN_I2S_BCK` = 5 (line 832), `PIN_I2S_LRCK` = 6 (line 833),
  `PIN_I2S_DIN` = 7 (line 834), `PIN_CONFIG_BTN` = 4 (line 839)
- `pcb/lidaragl_box/gen_lidaragl_box.py` — `DAC_JOIN` (lines 82-90), `LID1_NETS` (line 140), `AP1_NETS`
  (line 147), `SW1_NETS` (line 151), `PS1_NETS` (line 155), conductor lists `SF30_CONDUCTORS` (lines 165-173),
  `I2S_CONDUCTORS` (174-178), `DAC_POWER_CONDUCTORS` (179-182), `COCKPIT_POWER_CONDUCTORS` (183-186),
  `COCKPIT_AUDIO_CONDUCTORS` (187-191), `COCKPIT_BUTTON_CONDUCTORS` (192-194); the six `sysm.harness(...)`
  calls (lines 269-301)
- `pcb/esp32s3_supermini/gen_esp32s3_supermini.py` — edge headers H1 (pins and nets, lines 525-534) and
  H2 (lines 536-545): H1 pads 1..4 = GP7, GP6, GP5, GP4; H2 pads 1..3 = VBUS, GND, 3V3; H2 pads 8, 9 = GP9, GP8
- `pcb/gy_pcm5102/gen_gy_pcm5102.py` — J102 bottom row (lines 221-225): pads 1..6 = SCK_IN, BCK_IN, DIN_IN,
  LRCK_IN, GND, VIN; J101 left row (lines 314-319): pad 1 LOUT, pads 2 and 4 AGND (drawn on GND), pad 3 ROUT;
  the system's join of the pad-row nets happens through `build(join=DAC_JOIN)` (lines 174-200), so with the
  system's `DAC_JOIN` the joined nets read GP5, GP6, GP7, 3V3, GND.

Legend: "model harness" names the harness (or join) in `gen_lidaragl_box.py`; "model pad/net" gives the pad
of each end and the net it carries. `NOT FOUND` = no pin located.

## Table

| signal | device end | WIRING.md says | config.h define = value | model harness | model pad/net | verdict |
|--------|-----------|----------------|-------------------------|---------------|---------------|---------|
| SF30 TXD (UART1 RX) | SF30 pin 3 (yellow), WIRING line 46 | → S3 GPIO 8, `PIN_SF30C_RX` | `PIN_SF30C_RX` = 8 (line 826) | SF30_LEAD, conductor 3 (lines 166, 269) | LID1 pad 3 → H2 pad 9; net GP8 (LID1_NETS line 140; H2 net map line 543) | OK |
| SF30 RXD (UART1 TX) | SF30 pin 4 (orange), WIRING line 47 | → S3 GPIO 9, `PIN_SF30C_TX` | `PIN_SF30C_TX` = 9 (line 827) | SF30_LEAD, conductor 4 (lines 167, 269) | LID1 pad 4 → H2 pad 8; net GP9 (LID1_NETS line 140; H2 net map line 543) | OK |
| SF30 GND | SF30 pin 6 (black), WIRING line 48 | → common GND | — (power, no PIN_ define) | SF30_LEAD, conductor 6 (lines 168, 269) | LID1 pad 6 → H2 pad 2; net GND (LID1_NETS line 140; H2 net map line 543) | OK |
| SF30 VIN | SF30 pin 7 (red), WIRING line 49 | → shared clean 5 V rail | — (power, no PIN_ define) | SF30_LEAD, conductor 7 (lines 169, 269) | LID1 pad 7 → H2 pad 1; net VBUS (LID1_NETS line 140; H2 net map line 543) | OK |
| SF30 Alarm / Sync / Analog | SF30 pins 1, 2, 5, WIRING lines 50-52 | unused — cap off | — (no pins) | SF30_LEAD, conductors 1, 2, 5 with empty net (lines 170-172, 269) | LID1 pads 1, 2, 5; net "" (capped); LID1_NETS lists only 3, 4, 6, 7 (line 140) | OK |
| I2S BCK | PCM5102A BCK (J102 pad 2), WIRING line 81 | → S3 GPIO 5, `PIN_I2S_BCK` | `PIN_I2S_BCK` = 5 (line 832) | I2S_LINK, conductor BCK (line 175, 274) | H1 pad 3 → J102 pad 2; net GP5 (H1 net map line 532; DAC_JOIN line 83; J102 line 224) | OK |
| I2S LRCK | PCM5102A LRCK (J102 pad 4), WIRING line 82 | → S3 GPIO 6, `PIN_I2S_LRCK` | `PIN_I2S_LRCK` = 6 (line 833) | I2S_LINK, conductor LRCK (line 176, 274) | H1 pad 2 → J102 pad 4; net GP6 (H1 net map line 532; DAC_JOIN line 84; J102 line 224) | OK |
| I2S DIN | PCM5102A DIN (J102 pad 3), WIRING line 83 | → S3 GPIO 7 (I2S DOUT), `PIN_I2S_DIN` | `PIN_I2S_DIN` = 7 (line 834) | I2S_LINK, conductor DIN (line 177, 274) | H1 pad 1 → J102 pad 3; net GP7 (H1 net map line 532; DAC_JOIN line 85; J102 line 224) | OK |
| DAC SCK | PCM5102A SCK (J102 pad 1), WIRING line 84 | → GND (internal PLL, no MCLK) | — (no pin) | DAC_JOIN `SCK_IN` → GND (line 88; a join, not a lead) | J102 pad 1; net GND (J102 line 224) | OK |
| DAC VIN | PCM5102A VIN (J102 pad 6), WIRING line 85 | → 3V3 | — (power, no PIN_ define) | DAC_POWER, conductor VIN (line 180, 277); DAC_JOIN `VIN` → 3V3 (line 86) | H2 pad 3 → J102 pad 6; net 3V3 (H2 net map line 543; J102 line 224) | OK |
| DAC GND | PCM5102A GND (J102 pad 5), WIRING line 86 | → common GND | — (power, no PIN_ define) | DAC_POWER, conductor GND (line 181, 277) | H2 pad 2 → J102 pad 5; net GND (H2 net map line 543; J102 line 224) | OK |
| Config button | SW1 pad 1 → cockpit button, WIRING lines 106 and 154 | one side → GPIO 4, other side → GND, `PIN_CONFIG_BTN` | `PIN_CONFIG_BTN` = 4 (line 839) | COCKPIT_BUTTON, conductor 6 (line 193, 296); SW1 net 2 = GND (line 151) | SW1 pad 1 → H1 pad 4; net GP4 (SW1_NETS line 151; H1 net map line 532) | OK |
| Config button GND | SW1 pad 2 | other side → GND | — (no pin) | SW1 part net (line 151; no lead conductor — the return is the box GND) | SW1 pad 2; net GND (SW1_NETS line 151) | OK |
| Audio L | PCM5102A LROUT (J101 pad 1) → GMA 245 MUSIC L, WIRING lines 126 and 151 | conductor 3, line level | — (no pin) | COCKPIT_AUDIO, conductor 3 (line 188, 289) | J101 pad 1 → AP1 pad L; net LOUT (J101 line 318; AP1_NETS line 147) | OK |
| Audio R | PCM5102A ROUT (J101 pad 3) → GMA 245 MUSIC R, WIRING lines 127 and 152 | conductor 4, line level | — (no pin) | COCKPIT_AUDIO, conductor 4 (line 189, 289) | J101 pad 3 → AP1 pad R; net ROUT (J101 line 318; AP1_NETS line 147) | OK |
| Audio LO (AGND) | PCM5102A AGND (J101 pads 2 and 4) → GMA 245 audio LO, WIRING lines 128-129 and 153 | conductor 5; AGND is a *separate net* from digital GND (lines 120-123, 141-143) | — (no pin) | COCKPIT_AUDIO, conductor 5 (line 190, 289) | J101 pads 2 and 4 → AP1 pad LO; net GND (J101 line 318; AP1_NETS line 147) | MISMATCH |
| Cockpit + (5 V) | PS1 pad 1 → box (H2 pad 1), WIRING lines 149 and 164 | conductor 1, clean 5 V rail | — (power, no PIN_ define) | COCKPIT_POWER, conductor 1 (line 184, 283) | PS1 pad 1 → H2 pad 1; net VBUS (PS1_NETS line 155; H2 net map line 543) | OK |
| Cockpit − (GND) | PS1 pad 2 → box (H2 pad 2), WIRING lines 150 and 164 | conductor 2, power ground | — (power, no PIN_ define) | COCKPIT_POWER, conductor 2 (line 185, 283) | PS1 pad 2 → H2 pad 2; net GND (PS1_NETS line 155; H2 net map line 543) | OK |

### The one MISMATCH, in words

Audio LO (AGND): WIRING.md (lines 120-123, 141-143) states the DAC's AGND is a **separate net** from the
board's digital GND/DGND and must not be bridged to it. The model draws J101 pads 2 and 4 on **GND**
(`gen_gy_pcm5102.py` line 318, following the community drawing [REF-015]), and `AP1_NETS` lands the GMA
245's LO on GND (`gen_lidaragl_box.py` line 147). The model itself flags the divergence — "WIRING section 2
says AGND is a separate net. Which is true of the fitted board: BENCH B-DAC-03" (lines 145-146) — so this is
a known open bench question, not an unnoticed error: WIRING.md and the model differ on the AGND/GND net.

## Extras

In the model but not a WIRING.md connection:

- **PS1** — the planned filtered USB 5 V supply is a part of the system (`gen_lidaragl_box.py` lines 153-155,
  251-252, D-065); WIRING.md only says "clean regulated 5 V rail" (lines 149, 164) without naming a supply.
- **Cockpit cable spec** — the six conductors are declared as one shielded Alpha Wire 6342 cable
  (D-077/D-078, lines 107-115, 280-301); WIRING.md says "6-conductor, shielded" (line 145) with no cable part.
- **SF30 shield facts** — shield type and bonding are declared `None` pending BENCH B-HAR-02 (lines 106, 116);
  WIRING.md does not state them either (no conflict, just an open fact the model names).

In WIRING.md but not in the model: none found. Every pin table of WIRING.md sections 2 and 3 has a row above.

## Count

18 rows, 17 OK, 1 MISMATCH, 0 NOT FOUND.