# ESP32-S3 Super Mini (HW-747 V0.0.2) — 1:1 clone notes

**Status:** Model of a bought off-the-shelf module (owner decision D-067), **not a custom board to order or fabricate**.
Created so the project's multi-board `System` and wiring harness (`interfaces/WIRING.md`) can attach to its pads.

## Sources

- `[REF-019]` Espressif Systems, *ESP32-S3 Series Datasheet* v2.2: 56 + EP pin table (Table 2-1) and the larger
  5.6 x 5.6 mm exposed pad package specific to `ESP32-S3FH4R2` (Figure 7-2, p. 78).
- `[REF-011]` **secondary: community**: DeepBlueMbedded, 2024-10-08 schematic (`sch-1`..`sch-7`): circuit netlist,
  component designators, packages, and values.
- `[REF-012]` **secondary: community**: ESP32.co.uk: secondary outline figure (~22.5 x 18 mm) disagreeing with
  23.5 x 18 mm in `[REF-011]` / `[REF-014]`.
- `[REF-013]` Microne, *ME6217 Series* datasheet V02: SOT-23-5 3.3 V LDO pinout.
- `[REF-014]` **secondary: community**: 9veedz MIT KiCad footprint `ESP32-S3-SuperMini.kicad_mod`
  (Copyright (c) 2026 9veedz, MIT License): 18.0 x 23.5 mm outline, 15.24 mm row spacing, 2.54 mm pitch, back test-pad grid.
- `[REF-020]` Infineon, *BAT60B Series* datasheet v01_01: SOD-323 Schottky diode.
- Owner's front/back reference photo (`drop-2026-12-09-204600-06baaf.png`, read only, not copied into repo): confirms
  "Super Mini / ESP32-S3 / HW-747 V0.0.2", `ESP32-S3 FH4R2`, `+45 deg` chip rotation, `LTH7` (TP4054) marking,
  square board corners, red `C3` chip antenna, back pad numbers `14..18, 21, 33..42, 45..48` and `B+`/`B-`.

## Unread / Unprinted / Unmeasured Items

1. **RF matching network (`L1`, `UC6`, `UC7`) — values unread (unprinted in source):**
   - Image: `e1-deepblue-sch/sch-4-esp32-s3fh4r2-crystal-antenna-boot-reset.webp`, bottom-left RF antenna block (`ANT-C3`).
   - Finding: `L1`, `UC6`, and `UC7` are drawn with their designators and pi-network connectivity between `A1` (`ANT_FEED`)
     and `U1.1` (`LNA_IN`), but no inductance or capacitance values are printed. Their values are left `UNPRINTED` rather
     than invented.
2. **Crossed-out ADC decoupling box (`UC9`, `UC10`, `UC11`) — excluded per source:**
   - Image: `e1-deepblue-sch/sch-4-esp32-s3fh4r2-crystal-antenna-boot-reset.webp`, upper-center box marked with a red
     warning triangle and greyed/crossed out (`ADC0`, `ADC1`, `ADC2`). Excluded from the netlist because those nets do
     not exist anywhere on the sheet.
3. **Unlabelled circular pad beside edge pad `8`:**
   - Image: `drop-2026-12-09-204600-06baaf.png`, bottom-right of front / bottom-left of back beside pin `8`.
   - Finding: Not present on `sch-7` or `[REF-014]`; left out of the netlist rather than guessing its net.
4. **Board thickness — not measured:**
   - No source gives the PCB thickness. The generator uses the pipeline's `1.6 mm` rigid default; actual thickness and
     component heights wait on bench caliper measurement **BENCH B-MECH-01** (`docs/bench/BENCH_REGISTER.md`).
5. **Outline length disagreement — not measured:**
   - Modeled at `18.0 x 23.5 mm` per `[REF-011]` and `[REF-014]` (`[REF-012]` says "About 22.5 x 18 mm"). Settled by
     **BENCH B-MECH-01**.
6. **USB VBUS back-feed hazard — unverified on fitted board:**
   - `[REF-011]` wires `5V` pad directly to USB `VBUS` with no series diode. Confirmed on hardware by **BENCH B-PWR-03**.

## Copper, Castellation, and Placement Modeling Notes

- **Internal copper is Nihil's:** The real HW-747 V0.0.2 internal copper artwork is not published. The board is routed on
  6 layers (`F.Cu`, `In1.Cu` GND plane, `In2.Cu`, `In3.Cu`, `In4.Cu` 3V3 plane, `B.Cu`) by Nihil's negotiated router
  (`pf_route.py`, allowed per `DESIGN_STANDARDS.md` Section 0; this is a bought-module model, not a board to order, so
  fab price delta does not apply). Trace/space is `0.10 mm / 0.10 mm`, via is `0.30 / 0.15 mm` (`0.075 mm` annular ring),
  and via-to-track is `0.20 mm` — all strictly at or above JLCPCB's published multilayer capability floors
  (`0.09 mm / 3.5 mil` track/space, `0.15 / 0.25 mm` multilayer via, `0.20 mm` via-to-track on
  `jlcpcb.com/capabilities/pcb-capabilities`, and IPC-6012 Class 2 `0.05 mm` annular ring, `DESIGN_STANDARDS.md FAB-01, FAB-04`)
  so the 0.40 mm pitch `ESP32-S3FH4R2` QFN-56 rotated +45 deg fans out cleanly. Three thermal GND stitching vias
  (`0.35 / 0.15 mm`) tie `U1.57` EP directly to `In1.Cu` GND per `[REF-019]` QFN-56 layout guidelines.
- **Castellations:** The real board has 1.0 mm plated header holes on the 15.24 mm x 2.54 mm grid (`x = 1.38, 16.62 mm`)
  plus half-hole edge castellations reaching `0 mm` from the board edge. Here `H1` and `H2` are modeled as the 1.0 mm
  through-hole pads on the exact 15.24 mm x 2.54 mm grid (`0.555 mm` copper-to-edge clearance) so `FAB-04` (`edge = 0.30 mm`)
  is preserved without relaxing any DRC rule.
- **Courtyard spacing adjustments vs photo:** KiCad's stock `USB_C_Receptacle_HRO_TYPE-C-31-M-12` courtyard (`10.64 mm` wide)
  leaves `1.30 mm` on either side to `H1`/`H2`, which fits the 0402 LEDs (`LED1`, `PD4`) and 0201 resistors (`R1`, `PR6`)
  in their photo corners while `PD1` (`D_SOD-323`, `1.90 mm` wide) and `PC3`/`PC7` sit on `B.Cu` beside `B+`/`B-` and behind
  `PU2` respectively to pass KiCad courtyard DRC (`CLR-02`) without overlap. Because stock KiCad USB-C, tactile switch, and
  SOT-23-5 courtyards are slightly larger than the tight hand-packed Chinese clone assembly, `U1` and `LE1` sit ~2-4 mm
  lower along the Y axis than in the raw photo (`LE1` sits beside pin 8 rather than pin 10) while preserving exact edge-pad,
  back-pad, and antenna locations.
- **Back-side column order (`J5`):** Follows the actual back silkscreen (`48, 47, 46, 45, 42, 41, 40, 39` top to bottom)
  verified in the owner's photo and `[REF-011]` text (noting that `sch-7` reverses the printed pad labels against the net
  names in that column).
- **Standalone circuit gate (step 2), checked against the method on 2026-12-16:** No part declares a simulator model, so
  step 2 records `skipped: "no part declares a model"`, and the method is explicit that a skipped step 2 keeps a full
  run red (`nihil_guide` `docs/pcb/03-the-14-steps-nihil` table row 2, and `nihil/boards`: verdict `red` "when any gate
  failed, or step 2 was skipped"). What is true in the earlier claim: `System.add()` refuses a member board that declares
  `environment()`, `scenario_dir()` or another system-wide item, and a board that declares models must call
  `environment()` (guide section 2b). What does not follow from it: part models are not system-wide, so they may be
  declared on the board, and the pipeline runs a System of one board as that board with the system's declarations folded
  in (`System.merged_board()`), so a standalone run with step 2 is possible without breaking `System.add()`. The red here
  is therefore a choice (no models written for this bought module), not something the System rule forces.

## Placement change after RV-002 (2026-12-16)

- Two red routes (6 open nets, then 7) were rendered and read. Cause: U1's lower-right pin row (pins 15..28: GP10..GP21,
  USB D-/D+, the U1.20 3V3 pin) had only about 1 mm of via ring between its pad ends and the bottom edge / H2 / UC1 / WSR1,
  and the upper-left row (GP39..GP42, UART0, XTAL) had PC3, L2 (back) and UR26 (front) inside its via ring.
- Moves: U1 (9.22, 17.65) -> (8.74, 17.37), toward the photo's chip centre (about 9.15, 15.6), as far as the stock
  courtyards of TP1, PU2, UR26 and CC12 / CC13 allow; the three EP stitching vias move with it; PC3 -> (5.85, 9.95) back;
  UR26 -> (3.00, 6.85) beside H1's TX pad (a stage-table exception says why). A new review row records it.
- Reviews RV-003 / RV-004 / RV-007 (MOVES) then moved: PR3 / PR5 to the J4-J3 gap behind TP1 and PR4 above U1's top
  corner (all off U1's back); UC5, UC12, UC14, UC16, C2 and L2 out from under the exposed pad into the band behind
  their own pins, radial, GND end toward the EP (the EP shadow is left to the GND stitching vias); CY1 and UR26 got
  exceptions. Positions are U1-frame offsets, written beside each line in the generator.
  RV-008 (MOVES): PR1 / PR2 0.5 mm down so the USB pads' via channel under the UR row is about 1.2 mm wide.
  RV-009: PASS on that placement.

## Route state after RV-009 (2026-12-16)

- Full run: the negotiated router's best is 4 conflicts (pass 1, 2122 tracks, 98 vias), the same best on a repeat run;
  open nets `/GP18`, `/USBD_N`, `/U0TXD`, `/U0RXD` (from 6 before the placement change).
- Cause, read from a diagnostic route that keeps the colliding copper: both conflicts are two escape vias of adjacent
  0.4 mm-pitch pins closer than the 0.50 mm hole-to-hole rule: pins 49 / 50 (U0TXD / U0RXD) at about (5.6, 14.6), just
  outside the upper-left row, and pins 24 / 25 (GP18 / USBD_N) at about (12.4, 19.5), just outside the lower-right row.
- Hand copper cannot close them yet: the pipeline replays `esp32s3_supermini.handcopper.json` only after a route that
  closed (Nihil bug report BR-a841f0cea236). Open: either that fix, or a further placement change that frees via room
  outside those two pin pairs (UC14 / L2 behind the upper-left row are the nearest back-side parts to pins 49 / 50).
- Router: GPIO / USB nets of that row go first and only GND joins late. A 10-round `patience` was tried and cut the
  negotiation short (best 15 to 18 conflicts), so the negotiation length is the router's default again.
