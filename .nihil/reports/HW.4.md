Card HW.4 (lane HW, H3: system and harness), pass 2: the owner's harness decisions. Date: 2026-12-16 16:50 -08:00. Branch swarm/system, merged with origin/dev at b0baa39 (a fast-forward), pushed, not landed.

## Commits
- 908bc0c4c35200f9813d7a68e3fd450bae05b72b: System: cockpit cable is Alpha Wire 6342 (UL 2464, 6 x AWG 22, foil), ambient per D-080
- (pass 1, landed on dev at 68487de: 5648a059f0bbe2024efd2f22d0f49140b473507b)

Files: pcb/lidaragl_box/gen_lidaragl_box.py, pcb/wires/wire_catalog.json (+alpha-6342, +alpha-6342-core), CITATION.md (+REF-023), docs/bench/BENCH_REGISTER.md (B-HAR-02 text).

## Decisions carried
- **D-078, cable.** The shipped catalogs have no UL 2464 cable. Search by a haiku agent: `nihil library list hardware|parts --find` with 13 terms ("2464", "UL2464", "shielded 22", "multi-conductor", ...) found no cable; the only shelves are filaments, hardware and parts. I opened the maker's sheet and cited it as REF-023: Alpha Wire 6342, Rev 0.123, 08-29-2026, catalog.belden.com/techdata/EN/6342_techdata.pdf, a saved copy with its SHA-256 in .archive/research.
  - Catalog row from p1: 6 conductors, 22 AWG 7x30 tinned copper, SR-PVC insulation 0.25 mm with a 1.3 mm insulation diameter, an aluminium/polyester shield at 100 % with a 24 AWG 7x32 drain, a PVC jacket 0.81 mm thick and 6.12 mm OD, AWM 2464, 80 °C, 300 V.
  - The sheet contradicts itself: its shield table also lists a 65 % tinned-copper braid that the product description does not name. The row takes the description (foil) and records the conflict in its notes.
  - The part number is my pick of the first sheet that matches D-078; buying it is the owner's call.
- **D-077, one cable.** The cable is declared as one 6-core cable entry, alpha-6342, with one shield (foil, coverage 1.0, from REF-023), one jacket (PVC, 6.12 mm, 80 °C) and spec UL AWM 2464.
  - A Nihil lead joins exactly two parts, and every conductor must land on a pin of both. The six cores land on H2, J101 and H1 at the box and on PS1, AP1 and SW1 at the panel. So the one cable is declared as its three legs (COCKPIT_POWER 1-2, COCKPIT_AUDIO 3-5, COCKPIT_BUTTON 6), each naming the same cable entry, shield and jacket. Nothing in Nihil can declare it as one lead without inventing breakout parts, which I did not do.
  - Filed as BR-c9d792418393.
  - No waiver row was written or suggested.
- **D-080, ambient.** The environment() src now cites D-080: 0 to 40 °C, sealed. D-080 states no nominal ambient and environment() requires one, so it stays open. No midpoint was invented.

## Missing facts: 12 of 14 remain (build() refuses and lists them)
- 6 lead lengths: SF30_LEAD, I2S_LINK, DAC_POWER, COCKPIT_POWER, COCKPIT_AUDIO, COCKPIT_BUTTON (B-HAR-02)
- WIRE_SF30: LightWare's own cable, not the planned harness (B-HAR-02)
- WIRE_IN_BOX: the hook-up wire of I2S_LINK and DAC_POWER; D-078 covers the cockpit cable only (B-HAR-02)
- SHIELD_TYPE_SF30 and SHIELD_BONDING_SF30 (B-HAR-02)
- AMBIENT_NOMINAL_C: D-080 gives the range only; the owner's figure
- DAC_MOUNT: the housing layout (B-MECH-01, B-MECH-02)
- Resolved: WIRE_COCKPIT (alpha-6342) and SHIELD_TYPE_COCKPIT (foil).
- Checked in memory only, never committed: with the 12 still-missing facts given placeholder values, system_problems() returns [] and the system netlist validates with 0 errors. The cockpit legs resolve to tinned copper AWG22, 7 strands, PVC UL2464, 1.3 mm, 80 °C, 300 V, with a foil 1.0 shield and a PVC 6.12 mm jacket.

## Checks (chain job 20261217-004700-31500497)
- `nihil gate cabling`: exit 0, verdict NOT JUDGED. It looked for pcb/**/*_netlist.json and found 0.
- Does the gate now judge the rules that do not need lengths? **No.** harness() refuses a lead without length_m, so no system netlist can be written, and the gate reads only netlists. BR-b35ca6407957 (unsent, not fixed in 0.8.2) is the cause.
- F1, F2 and F3 stay red, now with the cable's real construction declared:
  - F1 and F2: the power and button legs bond the shield at the source end (the panel); the policy says load end.
  - F3: power shares the jacket with signal; the policy says apart.
  - F6: the audio leg conforms.
- `nihil bench check`: exit 0, 14 rows, missing 0. Still reported: shape 1 (REAL-SENSOR, from before this card) and uncited 4 (B-PWR-01 and B-LID-01/02/03, from before this card).
- `nihil gate ci --only citations`: GREEN, 23 rows, missing 0, unverified 0.
- `nihil guide build --check`: exit 0, "no assembly with a build under cad".
- `nihil things`: system lidaragl_box with 2 boards, 6 harnesses and parts LID1, AP1, SW1, PS1.

## Already in the repo before this card
- pcb/wires/wire_catalog.json's starter rows cite REF-152..161 and REF-244, which are not in this project's CITATION.md.

## Bugs
- BR-c9d792418393 (no way to declare one cable whose cores land on several parts at each end): "Filed bug report BR-c9d792418393. It is saved on this machine and has not been sent. To send it to the Nihil team, open Help > Bug reports and press Send (one Send takes every report that is waiting)."
- BR-b35ca6407957 (from pass 1, still the reason the gate cannot judge): "Filed bug report BR-b35ca6407957. It is saved on this machine and has not been sent. To send it to the Nihil team, open Help > Bug reports and press Send (one Send takes every report that is waiting)."
