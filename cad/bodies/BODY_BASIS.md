# 3-D bodies of the bought modules: what the sources give, and why nothing is drawn yet

Card H1 (lane HW), 2026-12-09. The unit has no custom PCB: an ESP32-S3 Super Mini (HW-747 V0.0.2, D-064), a purple
GY-PCM5102 breakout (D-066) and a LightWare SF30/C, joined by hand-soldered wires. This note records, for each module,
every dimension a cited source gives, the source, and the dimensions no source gives. A body is drawn in Nihil's CAD
only from cited dimensions; a dimension no source gives is not drawn. Sources are rows of `CITATION.md`.

**State: the SF30/C is drawn from LightWare's own model (section 3); neither board is.** A solid needs a thickness. No source gives the board thickness, the height of any part on
either board, or a mass, so any solid drawn now would rest on an invented number. Both board bodies wait on the
caliper rows of `docs/bench/BENCH_REGISTER.md`: B-MECH-01 (Super Mini) and B-MECH-02 (GY-PCM5102).

## Searched first

| Where | Command | Result (2026-12-09) |
|---|---|---|
| Nihil hardware library | `nihil library list hardware --find <words>` with `esp32-s3`, `esp32 s3`, `supermini`, `super mini`, `hw-747`, `pcm5102`, `pcm5102a`, `gy-pcm5102`, `pcm510`, `sf30`, `lightware` | 0 matches of 4474 entries each. `lidar` matched 95 entries, none of them an SF30 |
| Project parts library | `nihil library list parts --find <same words>` | "this project has no parts library yet" |
| Nihil package generator | `nihil model make ESP32-S3-SuperMini` and `nihil model make GY-PCM5102` | refused: no family reads either name (families: chip, chip3, molded2, sot, so, nolead, can); no file written |

## 1. ESP32-S3 Super Mini (HW-747 V0.0.2)

No maker drawing or model exists (SOURCES E1, E1a, E1d: NOT FOUND). Every source below is secondary.

| Dimension | Value | Source | Use |
|---|---|---|---|
| Outline, width | 18 mm | [REF-011] intro, [REF-012] Specifications table, [REF-014] F.Fab | sources agree |
| Outline, length | 23.5 mm | [REF-011] intro; [REF-014] F.Fab, y -11.75 to +11.75 | disputed: [REF-012] gives "About 22.5 × 18 mm". Not drawn until B-MECH-01 |
| Corner radius | 1 mm | [REF-014] F.Fab corner arcs | one community footprint only |
| USB-C overhang past the outline | 8.94 mm wide, 1.2 mm out, x -4.61 to +4.33 | [REF-014] F.Fab | one community footprint only; no height given |
| Edge-pad pitch | 2.54 mm, castellated | [REF-011] Pinout; [REF-014] pads | sources agree |
| Edge-pad rows | x = -7.62 and +7.62 mm (15.24 mm apart), footprint origin at the outline centre | [REF-014] pads | one community footprint only |
| Left row, from the USB end | TX, RX, 1, 2, 3, 4, 5, 6, 7 at y = -10.16 to +10.16 mm in 2.54 mm steps | [REF-014] pads; order agrees with [REF-011] and the owner's photo | |
| Right row, from the USB end | 5V, GND, 3V3, 13, 12, 11, 10, 9, 8 at y = -10.16 to +10.16 mm | [REF-014] pads; order agrees with [REF-011] | the footprint puts pad 13 at y = -2.5, not -2.54: a slip in the footprint |
| Back pads | GPIO14 to 18, 21, 33 to 42, 45 to 48, B+, B- | [REF-011] back pad table; [REF-014] pads | positions irregular in the footprint; not needed for a body |
| Board thickness | NOT GIVEN | — | B-MECH-01 |
| Height of any part (USB-C, RF can, antenna, buttons) | NOT GIVEN | — | B-MECH-01 |
| Mass | NOT GIVEN | — | B-MECH-01 (spare board only) |

[REF-014] is MIT-licensed (Copyright (c) 2026 9veedz); a body built from its pad grid keeps that notice.

## 2. GY-PCM5102 breakout (purple, 3.5 mm jack)

No maker, maker drawing or model was found (SOURCES E3, E3a, E3c: NOT FOUND). Every source below is secondary.

| Dimension | Value | Source | Use |
|---|---|---|---|
| Outline | 32 x 14 mm | [REF-017] product properties | distributor only; nothing to check it against. Not drawn until B-MECH-02 |
| Pad order, long edge | LROUT, AGND, ROUT, AGND, A3V3, FMT, XSMT, DEMP, FLT | [REF-015] image-17; matches the owner's photo | order only, no positions |
| Pad order, short edge | SCK, BCK, DIN, LRCK, GND, VIN | [REF-015] image-17; matches the owner's photo | order only, no positions |
| Pad pitch and positions | NOT GIVEN | — | B-MECH-02 |
| Board thickness, jack size and height, part heights | NOT GIVEN | — | B-MECH-02 |
| Mass | NOT GIVEN | — | B-MECH-02 (spare board only) |

## 3. LightWare SF30/C (drawn from the maker's STEP, kept out of git)

- LightWare publishes one STEP model for the SF11/C, SF30/C and SF30/D housing [REF-004]:
  https://lightwarelidar.com/wp-content/uploads/2025/01/LightWare-SF11_SF30-CAD.zip (ZIP SHA-256
  `cf2b8fea2de0eb4e31d364384160573714a05a7fb8b03c43502a07801d525518`, one file `LightWare SF11_SF30 CAD.step`,
  24 526 759 bytes, dated 2025-01-06), listed on https://lightwarelidar.com/resources-2d-3d-cad-files/.
- Licence: the CAD page states none. LightWare's Terms and Conditions, 16.1, read on 2026-12-09
  (https://lightwarelidar.com/terms-and-conditions/): "The Customer acknowledges that LightWare is the owner or licensor
  of all intellectual property rights, including its technology, software, products, product designs, services, […]
  product guides, data sheets, or any material created by and for LightWare and that reproduction in part or whole is
  prohibited without written consent from an authorized representative of LightWare." The EULA covers software only.
- This repository is public, so the STEP and the mesh made from it are **git-ignored** and stay on the owner's machine
  (`cad/bodies/vendor/`; only the note with the source and the terms is tracked). LightWare's written consent would be
  needed to commit them. `cad/bodies/import_sf30.py <zip>` makes both files; it refuses any zip but the one above. On
  2026-12-22 the maker's site answered a scripted download with a block page (HTTP 403): use a browser.
- Checked 2026-12-22: the model measures 56.50 x 30.00 x 50.00 mm, the product guide's own figures
  [REF-001 p18 §7.1 Figure 14]. It is LightWare's SF11/SF30 housing with its boards; the cable is not in it.
- Placed in `cad/lidaragl_housing` with no move: the flange's underside is at z -29.50, the lens compressor's top at
  z -29.50, and the lens tubes clear the compressor by 0.10 mm.
- Finding: the main body's bore has a key at +X, 2.6 mm wide, whose face is at x 27.95; the model's flange reaches
  x 28.21 there, a 0.26 mm overlap. The drawing alone does not say whether the printed part was relieved.
