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
- **Standalone circuit gate:** No simulator models or `environment()` are declared here so `build()` can be added directly
  to the lead's multi-board `System` (`System.add()` refuses member boards that declare `environment()` / `scenario_dir()`).
  Consequently, a standalone full run stops after final DRC and distributor check with step 2 skipped (`verdict: "red"`).
