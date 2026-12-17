# Hardware design standards (rule book for every board and harness)

Status: skeleton written at project set-up. The rules below are the method's defaults; section 0 holds the project decisions
the onboarding interview fills in. These are design targets, not certification claims.

Every rule has an id. The id is what a checker prints, what a review comment cites and what a waiver names. Relaxing a rule
needs a cited basis (a row of this file, an IPC table, the fab's capability page) written into the commit that relaxes it;
"the router could not make it" is not a basis. Rules marked **machine** are checked by a script (the pipeline's DRC today,
`pcb/tools/standards_check.py` once it exists, see the roadmap in docs/PCB.md; the STRESS rules of section 11 by the circuit gate, `sim/circuit/tools/circuit_gate.py`, step 2 of the pipeline); **manual** rules are a review checklist item.

Every table has the same four columns. **Id** is the name the rule goes by; **Rule** is what must hold; **Basis** is the
cited source (a public standard by its name and clause, a datasheet, or a fab capability page; "paywalled" is written where
the text cannot be linked, and the rule then says what was read instead); **Check** is the hook: the script that judges it
(`machine: <what it reads>`) or `manual` with the review item that covers it.

**Waiver format.** A rule is relaxed for one board, one part or one net, never for the project. A waiver is one row of
`pcb/standards_waivers.json` and the commit that adds it cites the basis:

```json
{"waivers": [{"rule": "DER-01", "board": "<board id>", "refs": ["C12"], "basis": "<standard clause, datasheet table or fab page>",
              "reason": "<one sentence: why the rule does not apply here>", "owner": "<who signed it>", "date": "<YYYY-MM-DD>"}]}
```

A waiver without a basis, a reason or an owner is refused, like a waiver of the audit gates. Waived rules stay in every
report, marked waived.

## 0. Project decisions (filled by the onboarding interview; every board reads its values from here)

| Decision | Value | Decided by / date | Notes |
|---|---|---|---|
| Main power bus nominal voltage and window | One regulated 5 V rail feeds the ESP32-S3 board, the PCM5102A and the SF30 lidar over the cockpit harness. Today it comes from the aircraft bus through a buck converter at the far end of the harness (owner, 2026-12-09; the converter's part number and the bus voltage are not recorded yet); the owner plans to replace it with a better filtered USB 5 V supply. Worst transient is not measured: the firmware assumes the rail may brown out and reboot in flight (boot_buffer.c), and the SF30 is a noisy load on the shared rail (WIRING.md section 3). | owner, interview, 2026-12-09 | sets DER-01 and TVS-01 classes |
| Highest voltage on any board | (interview) | | sets FAB-02 spacing row |
| Protection class | (interview: eFuse / hot-swap, resettable PTC, or both per rail; a blow fuse only where a trip can never be a transient) | | sets PROT-01..03: resettable protection is the default, a one-time fuse is the exception that needs a written reason |
| Derating policy | (interview: the default is 50 % of rated voltage and 50 % of rated current for passives and connectors, 80 % of absolute maximum for semiconductors, a junction-temperature margin; name the table it follows, e.g. NASA/GSFC PD-ED-1201, MIL-STD-975 style, IPC-9592 for power conversion) | | sets DER-01, CUR-01, STRESS-02 / 03 / 08; a stricter project value replaces the default here and every checker reads it from this row |
| Connector redundancy | (interview: **two contacts for power and two for ground on every board-to-board connector** by default; say where a single contact is allowed and why) | | sets RED-01 |
| Environmental target | (interview: the profile the product must survive: RTCA DO-160G sections (vibration, temperature, humidity, shock) or IEC 60068 parts (60068-2-6 vibration, 60068-2-14 temperature change, 60068-2-30 damp heat), or "bench use only") | | sets the STRESS-08 ambient window, the coating row, the connector and sealing rows |
| Board class (IPC-6012 / IPC-A-610) | Class 2, coated when the enclosure is vented | default taken, 2026-12-09 | sets FAB-01 annular ring |
| Conformal coating | Class 2, coated when the enclosure is vented | default taken, 2026-12-09 | allows the coated spacing column in FAB-02 |
| Fab and assembly house | JLCPCB | default taken, 2026-12-09 | its capability page is the FAB-* basis |
| Default layer count and stack-up | (interview) | | more layers are allowed; report the price delta |
| Operating ambient range | 0..40 operating, -20..60 storage | default taken, 2026-12-09 | the STRESS-08 ambient window; `environment(ambient_min, ambient_max, ...)` |
| Conductor temperature rise budget | 10 degC above the board | agent, delegated by the owner (D-083, D-084), 2026-12-17 | sets CUR-01; `environment(trace_rise_c=10)` on every board and the system |
| Enclosure sealing | sealed when it lives outdoors or near fluids, else vented | default taken, 2026-12-09 | thermal budget, connector choice, STRESS-08 |
| Monte-Carlo units N and allowed violating ppm | (interview: e.g. "N = 10 000, 0 ppm") | | sets `stress(n_units=, max_violating_ppm=)` and STRESS-07; zero units of N may violate when the allowed ppm is 0 |
| Thermal margin | (interview: e.g. "10 degC") | | `thermal.margin_c` of every part, STRESS-08 |
| Project wire list | Wire families: shielded multi-conductor cable, PVC jacket (UL 2464 style, 80 degC, 300 V); Conductor plating: tinned copper; Gauges you stock: AWG 22 for signals, AWG 18-20 for power up to a few amps; Exact part numbers: none | owner, interview, 2026-12-09 | the entries of `pcb/wires/wire_catalog.json` (`pcb/wires/README.md`); every harness conductor names one by `wire` id and takes its gauge, material, insulation and `t_max_c` from it; WIRE-01 |
| Field simulation in the stress gate | yes | default taken, 2026-12-09 | runs the ESD strike solver (PEEC parasitics, IEC 61000-4-2 / 61000-4-4), the radiated-emission field solver (FDTD, FCC 15.109 / CISPR 32 class, or the project's table for a paywalled standard) in every post-route circuit run and, where a scenario has a `conducted` window and a LISN sits on each supply lead, the conducted-emission check (FCC 15.107 / CISPR 32 class, or the project's table, 0.7.8), and judges STRESS-09 / STRESS-10 / STRESS-11; `Board.fields(enabled=, esd=, re=, ce=)`, `Board.lisn()`, `sim/circuit/FIELDS.md`. Design practice (TVS-01, EMC-01..05, WIRE-*) applies whatever this row says |

Until a row is decided, the rule that depends on it is reported as "undecided" by reviews, never silently assumed.

## 1. Protection (PROT, TVS)

| Id | Rule | Basis | Check |
|---|---|---|---|
| PROT-01 | No one-time (blow) fuses on any board. Use an eFuse / hot-swap controller (adjustable limit, thermal shutdown, auto-retry or latch) or, on small rails, a resettable PTC (with PROT-03). | A blown fuse is invisible to firmware: the system sees "the rail died" with no cause. Owner rule of the method. | machine: no fuse part class in the BOM / schematic (reference prefix F + a non-resettable MPN family) |
| PROT-02 | The FLT / PG (fault, power-good) output of every eFuse or hot-swap controller reaches an MCU input, or a connector pin an MCU reads, with a pull to the FAULT level so an open line reads "fault". | Firmware must see and log every trip; a floating fault line must fail safe. | machine: net trace from the pin (by symbol pin name) to an MCU or connector within one passive hop |
| PROT-03 | The load side of every PTC reaches an ADC input, comparator or GPIO within two passive hops (a divider is fine), so a trip is observable. | A tripped PTC drops the rail to the hold-current IR drop; without a sense line that looks like a dead board. | machine: net trace as PROT-02 |
| PROT-04 | Every protection event (eFuse trip, PTC trip, over-temperature, reverse polarity, brown-out) has a status bit in the node's telemetry and a latched flag cleared only by an explicit command; firmware retries a bounded number of times, then latches. | Same as PROT-02, on the firmware side. | manual (firmware review) |
| PROT-05 | Failure-safe defaults: enables and arm lines default to OFF through pulls; a cut wire disarms. | Single-fault safety. | manual |
| TVS-01 | A TVS (stand-off voltage at or above the rail's maximum, clamp below the downstream absolute maximum where a part exists) from every power pin and every off-board signal pin of every connector to ground, placed at the connector. | Connectors are where ESD and cable transients enter (IEC 61000-4-2 / 4-5 test methods). | machine (roadmap: standards_check.py): every connector pin net has a TVS / ESD part on it |
| TVS-02 | Protection coordination: every pin on a net a TVS protects (directly, or through a series part such as a PTC or ferrite that a fast transient passes) is rated, absolute maximum, at or above the TVS's maximum clamp voltage at its rated pulse current; derived nodes (a divider output) declare their worst case; the TVS stand-off is at or above the rail's operating maximum. | A clamp that conducts above a part's absolute maximum protects the connector, not the part (the clamp voltage, not the breakdown voltage, is what the part sees during a surge). | machine, implemented: `board_pipeline.py` design step; parts declare `abs_max_v` / `tvs` / `series`, nets `net_limits()`; an unrated supply pin is a finding |

## 2. Redundancy and contacts (RED)

| Id | Rule | Basis | Check |
|---|---|---|---|
| RED-01 | Every power net and every ground net lands on at least two contacts of every connector with three or more contacts; each contact alone carries the whole net current at 80 % or less of its rating. | A single fretted or cracked contact must not drop a rail (avionics practice; the 50 % connector derating of NASA/GSFC PD-ED-1201 with a failed-contact margin). | machine: count contacts per power / ground net per connector; ERROR below 2 |
| RED-02 | A ground pin within two pitches of every fast signal; each differential pair on adjacent pins. | Return-path continuity through the connector. | machine (pin map), manual for cables |

## 3. Derating (DER)

| Id | Rule | Basis | Check |
|---|---|---|---|
| DER-01 | Ceramic capacitors at or below 50 % of rated voltage (60 % for film, per the derating table); semiconductors at or below 80 % of their absolute-maximum voltage at the highest bus voltage of section 0; resistors at or below 50 % of rated power. | NASA/GSFC PD-ED-1201 "EEE Parts Derating" (public), derived from MIL-STD-975 / EEE-INST-002. | machine: BOM ratings against the rail table; manual for power |
| DER-02 | Every power part has at least one second source with stock recorded in the BOM data. | Supply resilience. | machine (BOM data) |

## 4. Current capacity (CUR)

| Id | Rule | Basis | Check |
|---|---|---|---|
| CUR-01 | Conductor cross-section from IPC-2152 charts (or the IPC-2221B fit `I = k * dT^0.44 * A^0.725`, A in square mils, with k = 0.024 for internal conductors and k = 0.048 for external ones: an inner layer carries half the current of an outer layer of the same section at the same rise, so a net the router may place on an inner layer is sized with k = 0.024 and the inner copper weight) at the temperature rise budget of section 0 and 1.25 x the design current; via arrays sized per via at the same rise (barrel = pi x drill x plating). The fit is the pre-route sizing rule; the post-route thermal simulation of the real copper is the check that counts. | IPC-2221B section 6.2 (the fit; paywalled, reproduced in TI application notes and every trace-width calculator); IPC-2152 "Standard for Determining Current-Carrying Capacity in Printed Board Design" (the charts). | machine (step 1): `netclass(..., current_a=)` against `environment(trace_rise_c=)`; a power net class without a design current is a finding; vias counted post-route |
| CUR-02 | Currents a 2 oz plane cannot carry, or feeds that must be serviceable, go on a wire, not wider copper. | Practical limit; repairability. | manual |

## 5. Fabrication (FAB) - the fab's capability is enforced as DRC rules

| Id | Rule | Basis | Check |
|---|---|---|---|
| FAB-01 | Annular ring at or above the board class minimum (IPC-6012 Class 2 / 3 per section 0) and at or above the fab's published minimum; the larger wins. | IPC-6012 (paywalled); the fab's capability page. | machine: KiCad DRC minimum annular width (set by the pipeline's rules dict) |
| FAB-02 | Conductor spacing from IPC-2221B Table 6-1 for the voltage between conductors (coated column only if section 0 says the boards are coated), never below the fab minimum. | IPC-2221B section 6.3 (paywalled; the table is widely reproduced). | machine: KiCad DRC clearance + net-class clearance for high-voltage nets |
| FAB-03 | Boards with switching regulators or fast edges use at least four layers with an unbroken ground plane next to the signal layer. | Return-path control (Ott, "Electromagnetic Compatibility Engineering"). | machine: layer count vs presence of switching parts |
| FAB-04 | Track width, clearance, via size, drill, hole-to-hole and copper-to-edge minimums equal to the fab capability page values or larger; they are written into the board's design rules by the pipeline, so KiCad's DRC enforces them. Severities are KiCad's defaults; no rule is ever demoted. | The fab's capability page (for JLCPCB: jlcpcb.com/capabilities). | machine: final DRC |

## 6. EMC (EMC)

| Id | Rule | Basis | Check |
|---|---|---|---|
| EMC-01 | Fast and switching traces run over an unbroken reference plane on the adjacent layer; no split under them. | Return-path theory (Ott; Johnson & Graham). | machine (plane fill under the net) |
| EMC-02 | A ground stitching via within 2 mm of every signal via on a fast net; edge stitching at a pitch of lambda/20 or less at the highest frequency of concern. | Return current follows the signal through layer changes. | machine: distance from each fast-net via to the nearest ground via |
| EMC-03 | Switching-regulator hot loop (input ceramic - high-side switch - low-side switch - ground) as small as the package allows: input ceramic within 4 mm of the VIN / GND pins, same layer, ground via beside its ground pad; SW node copper as small as the current allows. | TI SLVA773 "Reduce buck converter EMI and voltage stress by minimizing inductive parasitics" (public). | machine: distance VIN cap to regulator pins; SW track length |
| EMC-04 | Every connector signal pin has a filter element on its net (TVS, ferrite, series resistor or shunt capacitor). | Cable-borne emissions and susceptibility. | machine |
| EMC-05 | Antenna keep-outs from the module datasheet are copper-free on every layer; no switching node within 10 mm of an antenna. | Module vendor integration guides. | machine (keep-out rule areas) |

## 7. Mechanical (CLR)

| Id | Rule | Basis | Check |
|---|---|---|---|
| CLR-01 | Part bodies keep the project's mechanical clearance (section 0 or 1 mm by default) to enclosure walls, fasteners and moving parts, checked against the CAD with the board's `<board>_cad_fit.json`. Exceptions are written rows (CLR-EX-nn) with the reason. | Assembly tolerance stack-up. | machine in the CAD fit check |
| CLR-02 | Courtyards never overlap; copper keeps the fab's edge clearance. | KiCad DRC (courtyards_overlap, copper_edge_clearance). | machine: placement DRC and final DRC |

## 8. Wires and harnesses (WIRE)

| Id | Rule | Basis | Check |
|---|---|---|---|
| WIRE-01 | Wire type, gauge and insulation chosen per run from the project wire list (`pcb/wires/wire_catalog.json`, section 0 row "Project wire list"), considering current, temperature and flex life: every harness conductor names its entry (`"wire": "<id>"`, or `wire=` on a `power_pair`), so its gauge, conductor material, insulation and temperature rating come from the list and are never retyped; a wire the list lacks is added from its spec sheet first (`pcb/wires/README.md`). Bundles derated per SAE AS50881 / FAA AC 43.13-1B chapter 11 practice. | Public AC 43.13-1B. | `Board.harness()` resolves and checks the id (unknown id or contradicting field refused); manual + harness JSON review |
| WIRE-02 | Every connector has strain relief; wires are tied or bonded at the connector (IPC/WHMA-A-620 workmanship). | IPC/WHMA-A-620 (paywalled). | manual |

**Systems (several boards in one circuit).** A product of several PCBs joined by cables is declared as ONE system (`pcb/tools/board_pipeline.py` `System`, `sim/circuit/SYSTEM.md`): one netlist with global net names, every board through all the rules of this book in its own KiCad project, the circuit gate judging the whole system. Reference designators are unique across the system: a hundreds block per board (primary board 1..99, the next 101..199, ...), and `System.add()` refuses a clash by name. Environment, stress, fields, sources, harnesses, scenarios and the UI are system-wide decisions, declared once on the system (a member board that declares one is refused); the cables between boards, and to off-board parts such as a battery, a bench supply's posts or a charger plug (`System.part(..., off_board=True)`), are harnesses under WIRE-01 with every conductor's net on a pin of both end parts, and every off-board part is reached by a harness or a source.

## 9. Board layout and look (STAGE, LOOK)

First pass. Method and reasons: the skill's `docs/PCB.md`, "Stages" and "Board look". The STAGE items are a strong guideline, not a wall: follow them as far as you can, and note an exception with its reason. A small add-on fix does not mean redoing the board. Boxes ideally don't overlap; a slight overlap is fine.

- **STAGE-01:** every part belongs to one named stage in `pcb/<board>/stages.json`, with its job, inputs and outputs.
- **STAGE-02:** one floorplan region per stage, in signal order where the board's shape allows; passives sit beside the pin they serve, inside their stage.
- **STAGE-03:** each stage has a rectangle and a title on silk, on each face it uses. No fake stages: say in the table when a group is just how the circuit is.
- **STAGE-04:** a first pass may be rough, but no board routes or lands before a reviewer who is not its author has checked every part against the stages. The look is a row of `docs/reviews/BOARD_REVIEWS.md` (`nihil review add`): both faces rendered, the stage table hashed, a PASS or the moves to make first. `"review_before": "route"` in the stage table makes a board run and the router refuse to start without a PASS on the table as it stands.
- **STAGE-05:** for each real stage, search published circuits before fixing the topology, compare two or three with citations, and note the choice. Cite each in `CITATION.md` (the REF tags the citation gate checks). The published design is a floor, never a ceiling: the stage may do better for the project's section 0 targets, and the note says how.
- **STAGE-06:** a stuck router means stop, render, place by hand: no longer run. Hand-placed copper is a patch, `<board>.handcopper.json` in rounds, sealed against the routed board it was written on (`nihil copper seal`) and replayed after every run by `pcb/tools/hand_copper.py`; a round whose assumed copper has moved is refused, never applied.
- **LOOK-02:** the stage boxes and titles are silkscreen, drawn by `pcb/tools/stages.py draw` before `place_labels.py` runs, so the labels (LOOK-01) are placed around them; `stages.py check` counts what does not fit and never blocks.
- **LOOK-01:** every part keeps its reference designator on silk, placed by `pcb/tools/place_labels.py`. Never moved off silk to pass a check.
- **LOOK-02:** reference designators also sit on the fabrication layer (the one the assembly house and the reviewer read), so a populated board can be checked part by part without the silk.
- **LOOK-03:** boards must look designed. Silk text is one orientation family (two at most, 90 degrees apart), never over a pad or a via, at the fab's minimum height and stroke; connectors, test points and jumpers are named on silk. Polarity and pin 1 are marked on every polarised part: a "+" beside the positive (anode) pads and a "-" beside the negative (cathode) pads of every polarised capacitor (aluminium, tantalum, polymer, supercapacitor), every polarised diode (rectifier, Schottky, Zener, unidirectional TVS, LED, photodiode), every battery and holder, every polarised buzzer and any two-ended part whose pins are + / - or A / K, and the footprint's pin-1 triangle kept. Non-polarised parts (ceramic and film capacitors, resistors, inductors, a bidirectional TVS) carry no sign. The pipeline draws both (`Board(keep_polarity_marks=True, polarity_signs=True)`, the defaults; `pcb/tools/silk_art.py` has the rule) and lists the parts it could not decide or find room for.
- **LOOK-04:** parts align on a grid and in rows; mirrored or repeated channels are placed as mirrored or repeated groups; the outline, mounting holes and keep-outs read as intended, not as what was left over. A reviewer who sees the board for the first time can name each stage by its box (STAGE-03).

## 10. Review checklist (manual items, every board)

- resistor power and junction temperature at the worst-case ambient of section 0
- creepage on any input above 50 V
- shield termination style on finished cables
- ferrite and TVS placement at the connector, not mid-board
- the CPL rows `ASSEMBLY_NOTE.txt` lists, in the assembly house's preview (step 14 decides each row for the board's
  assembler and lists what it could not decide; see `pcb/tools/assembly_cpl.py`), and the parts it says the assembly
  would not place

## 11. Circuit stress (STRESS, machine, implemented)

Checked by the circuit simulator (`sim/circuit`) as step 2 of the pipeline, before the schematic or the board exist: the generator writes `<board>_netlist.json` (schema `hil-netlist/1`, `sim/circuit/NETLIST_SCHEMA.md`) from the declared parts, models, net limits and sources, and `sim/circuit/tools/circuit_gate.py` runs every scenario of the board's `scenarios/MATRIX.txt` through `hil_circuit_run` and every `sweep` line through `hil_circuit_sweep`. A violation stops the run: no schematic, no board, no fab file. Every number in the report says which fidelity produced it. A rule whose inputs nobody declared is reported `evaluated: false` and is a finding in a full run, never a silent pass; a part without a `model` on a modelled net is a finding ("needs a model"). A board that declares models must also declare `environment()` and its scenarios (`scenario_dir()`). Rule text and report shape: `sim/circuit/STRESS_RULES.md`.

| Id | Rule | Basis | Check |
|---|---|---|---|
| STRESS-01 | Every pin stays within its absolute-maximum window in every scenario: `abs_min_v <= v_pin(t) <= abs_max_v` at all times, including hot-plug and switching windows. A supply or input pin on a modelled net with no `abs_max_v` is a finding. | The datasheet absolute-maximum table of each part (cited in the part's `model.src`); TVS-02 is the static twin of this rule. | machine, implemented: time domain, every accepted step; inputs `pins[].abs_max_v {min, max}` |
| STRESS-02 | Every part's dissipation stays at or below its rating: resistors `p_rated_w` (average over any 1 s), LEDs `i_max_a` (instantaneous), diodes and TVS `p_max_w` / `ipp` (pulse), FETs and bridges `p_max_w` or their thermal rating through STRESS-08. | DER-01 (resistors at 50 % of rated power) and the datasheet ratings. | machine, implemented: time domain; inputs `model.p_rated_w`, `i_max_a`, `p_max_w`, `ipp` |
| STRESS-03 | Capacitor voltage derating in the time domain (DER-01): ceramics at or below 50 % of `v_rated`, film 60 %, electrolytic 80 %, at every instant after the first 1 ms of a hot-plug window (the inrush spike is judged by STRESS-01 against the capacitor's `v_rated`). The DC-bias curve is applied, so the lost capacitance shows in STRESS-04. | NASA/GSFC PD-ED-1201 via DER-01. | machine, implemented: time domain; inputs `model.v_rated`, `dielectric`, `dc_bias` |
| STRESS-04 | Every rail with `limits` stays inside `[min, max]` after its declared settling time in every scenario, its ripple (switching windows) at or below `ripple_pp`, and its start-up overshoot at or below `max`. | The rail window of the part that sources it (datasheet accuracy table) and of the loads on it. | machine, implemented: `min` / `max` / `pp` metrics; inputs `net_limits(min=, max=, ripple_pp=, settle_s=)` |
| STRESS-05 | Current through every PTC / eFuse and every connector contact is at or below its rating in normal profiles; a PTC / eFuse trips only in scenarios declared `fault`; inrush peak into the board is at or below the source's declared limit. | PROT-01..04 (the protection must work and must stay quiet); connector datasheet ratings; RED-01. | machine, implemented: time domain + `trips`; inputs `ptc.*`, `efuse.i_limit`, `connector.i_rated_a`, the source |
| STRESS-06 | Bus electrical: I2C rise time at or below 300 ns (Fm) / 120 ns (Fm+) with the declared `c_bus_pf`; VIH / VIL margins of at least 0.2 V at every receiver; SPI setup and hold at the chosen clock; zero decoder bit errors. Needs an `electrical` fidelity window over real traffic. | NXP UM10204 (I2C-bus specification) rise-time limits; the receivers' datasheet VIH / VIL. | machine, implemented: electrical windows only; inputs `net_limits(bus_c_pf=, bus=)`, chip and device thresholds |
| STRESS-07 | Monte-Carlo over the declared tolerances (`tol` / `dist` on parts, ambient and source corners): zero units of N violate STRESS-01..05 / 08 (N = `stress(n_units=)`, limit = `max_violating_ppm`, both from section 0). Sub-circuits run averaged / behavioural with a fixed step; a unit that does not converge is `sim_invalid`, reported on its own and failing the gate by itself. Switching-fidelity questions get corner analysis (2^k vertices, k <= 6) instead. | Section 0 row "Monte-Carlo units N and allowed violating ppm". | machine, implemented: `hil_circuit_sweep`; inputs `stress(questions=[...])`, `tol` |
| STRESS-08 | Every junction and case temperature is at or below its rating minus `margin_c` at the worst ambient of section 0, in the long scenarios (`hot_stall`, `hot_ambient`), with the board thermal grid carrying the dissipation. A part dissipating above `p_floor_w` with no thermal data is a finding, and so is a rated part with no `place` block (its heat has nowhere to go and its Tj would silently read the ambient). | Datasheet thermal tables (cited in `thermal.src`); section 0 rows "Operating ambient range" and "Thermal margin". | machine, implemented: time domain with the thermal step; inputs `thermal.*`, `place`, `environment(...)`, the board geometry (`thermal_board(...)`) |
| STRESS-09 | ESD: for every declared strike (IEC 61000-4-2 contact and air levels, both polarities, at every connector pin or the declared points; IEC 61000-4-4 EFT on I/O connectors) applied to the ROUTED board with its extracted parasitics (copper fidelity 3: partial inductances, plane and pad capacitances, package inductances), every pin stays inside its transient window (`pins[].esd.transient_max_v`, else `abs_max_v`), every TVS stays inside its pulse current and energy rating, and the firmware is still running 1 ms after the strike; the connector-to-board ground shift is reported. Judged in the post-route run only (step 12); the pre-route run reports it `evaluated: false` (no copper yet); a project whose section 0 row says "no" reports it `evaluated: false` with the decision cited. | IEC 61000-4-2 / 61000-4-4 waveforms and set-up (cited through public reproductions, the standards being paywalled), the parts' ESD tables, the PEEC literature rows in `CITATION.md`; `sim/circuit/FIELDS.md` section 3. | machine (card L, `sim/circuit/src/fields/esd_rules.cpp`): time domain at tens of ps over the strike; inputs `fields.esd`, `model.esd`, `pins[].esd`, the `copper` section |
| STRESS-10 | Radiated emissions (0.7.8: also MIL-STD-461G RE102 by platform at 1 m on the standard's bench, and RE103 on the same limit outside the transmitter's band): the far field of the routed board and its harness at the standard's distance, computed by the full-wave field solver from the circuit's own recorded currents over the switching events (one-way coupling), read through the CISPR 16-1-1 receiver model (by default the peak reading, an upper bound of the quasi-peak; each limit with its own detector when `fields.re.detector` is "as specified"), stays under the class limit of section 0 row "EMI / EMC" over 30 MHz .. 1 GHz, with the declared pre-compliance margin (default 6 dB) as a finding below it; the dominant radiating element is reported. Judged in the post-route run only; `evaluated: false` with the reason when no copper, no GPU within the CPU time cap, or the section 0 row says "no". | 47 CFR 15.109(a) class B limits (eCFR, public); CISPR 32 class A / B from the public reproduction of its tables (0.7.8); a paywalled standard (DO-160G Section 21) only from the project's own table; Yee / CPML / NTFF rows in `CITATION.md`; `sim/circuit/FIELDS.md` section 4. | machine (card M, `hil_circuit_fields`, `sim/circuit/src/fields/re_rules.cpp`): FDTD on the CPU or the GPU (`HIL_GPU=1`); inputs `fields.re`, `board_geometry.er`, the `copper` and `harness` sections, a scenario `record` window |
| STRESS-11 | Conducted emissions (0.7.8): each LISN on a supply lead (a `lisn` part, `Board.lisn()`) read over a scenario's `conducted` window by the CISPR 16-1-1 receiver model (the band's bandwidth, peak, quasi-peak and average detectors), each limit line with its own detector, stays under the limit of section 0 row "EMI / EMC" (FCC 15.107, CISPR 32, MIL-STD-461G CE102 by source voltage or CE101 through its Table II receiver and peak detector with its own Figure 6 LISN, or the project's table) over the standard's band, with the declared margin as a finding below it; the worst line is reported. `evaluated: false` with the reason when the section 0 row says "no" or the record could not be read. | 47 CFR 15.107 (eCFR, public); CISPR 32 Tables A.9 / A.10 from the public reproduction; CISPR 16-1-1 / 16-1-2 from their public previews; `sim/circuit/scenarios/GRAMMAR.md` "Conducted emissions". | machine (`hil_circuit_run`, `sim/circuit/src/fields/ce_rules.cpp`): the transient run itself; inputs `fields.ce`, the `lisn` parts, a scenario `conducted` window |
| STRESS-12 | Radio coexistence (0.7.8): every victim receiver the board declares (`Board.fields(radio=...)`: a preset of the engine's library and where its antenna is) reads the board's emission in its band at its antenna, from the radiated solve, under the receiver's tolerance (public: ITU-R RNSS thresholds, ICAO field strengths with ITU-R SM.1009-1's protection ratio, the noise floor with ITU-R M.1767's I/N, ITU-R M.2013's TACAN figure; else the project's from the receiver's datasheet). An antenna on the board itself reads a far-field estimate, said. | ITU-R M.1903-1 / M.1905-1 / M.1902-2, IS-GPS-200N / 705J, the Galileo, GLONASS and BeiDou ICDs, 47 CFR, 3GPP TS 36.101 / 38.101-1, the Bluetooth Core specification, LoRaWAN RP002, ERC 70-03 (CITATION.md REF-346 to REF-370). | machine (`hil_circuit_fields`, `sim/circuit/src/fields/radio_rules.cpp`): the radiated run; inputs `fields.radio` |

## 12. Schematic drawing (SCH) - the diagram view of the simulator and every hand-drawn schematic

The KiCad schematic the pipeline writes (step 4) is label-style on purpose (every pin carries a net label, no drawn
wires: deterministic and diff-able, never meant to be read by eye). The diagram people DO read is the simulator's
schematic view (`sim/circuit/web`), and any schematic drawn for a review or a README. Those follow the conventions
below; the view's auto-layout implements them and a board can pin positions with `Board.sim_layout()`.

| Id | Rule | Basis | Check |
|---|---|---|---|
| SCH-01 | Signal and power flow left to right: sources and inputs (the connector, the sensor) on the left, processing (regulators, the MCU) in the middle, loads and outputs (the driver, the display) on the right. A reader follows cause to effect across the page. | Horowitz & Hill, "The Art of Electronics", 3rd ed., Cambridge University Press 2015, Appendix B "How to Draw Schematic Diagrams" (2nd ed.: Appendix E). | machine: the view's stage columns are ordered along the declared power/signal flow |
| SCH-02 | Potential runs top to bottom: supply rails along the top, signals in the middle, ground at the bottom; ground symbols point down and are never drawn upward; a divider is drawn vertically so its tap reads as "between" its rails. Current falls down the page and flows rightward. | same | machine: rails are top-anchored, GND pins and symbols bottom-anchored in every stage |
| SCH-03 | One stage, one box: the diagram is grouped by the board's declared stages (the same names as the silkscreen stage boxes, STAGE-01), each titled, laid out left to right in flow order; decoupling and local passives sit beside the part they serve, inside its stage. | STAGE-01 (section 9); same appendix (group by function). | machine: `stage` per part from the netlist; parts without a stage land in an "unstaged" box, which is a review finding |
| SCH-04 | Every part shows its reference designator and value (R1 1k, U2 TPS62933P); pin names are drawn at the pin and pin numbers on request; every wire can show its net name (toggle), with net classes tinted (power, ground, signal, bus). Nothing a reader needs is hidden in a hover card only. | same; IEEE Std 315 graphic symbols for the part glyphs. | machine: refs / values always on; pin-number and net-name toggles in the view |
| SCH-05 | Wires are orthogonal, junctions are dotted, crossings without a junction are not connected, no four-way junctions (offset the fourth wire); a long net may be broken with a named label flag rather than drawn across the page. | same appendix. | machine: the auto-router draws only orthogonal segments, dots every junction, never a four-way tee |

## 13. Buses and power domains (BUS)

A bus is a contract between boards: who drives it, how fast, at what voltage, how it ends. The contract is written down
before the stage is laid out, in the board's generator data and in its README, so a reviewer checks the board against it
and the circuit gate (STRESS-06) checks the electrical side.

| Id | Rule | Basis | Check |
|---|---|---|---|
| BUS-01 | Every bus names its standard, its controller, its speed, its voltage domain and where it ends (pull-ups, termination, bias); nothing is left to a default. | The contract above. | manual: the bus table in the board README matches the netlist; machine: STRESS-06 reads the declared capacitance and speed |
| BUS-02 | One set of pull-ups per I2C segment, sized for the rise time of the bus capacitance (400 pF at most in Standard and Fast mode). A CAN bus is terminated with 120 ohm at its two ends only, an RS-485 line at both ends with fail-safe bias at one. | NXP UM10204 (I2C-bus specification), ISO 11898-2 (CAN high-speed medium), TIA/EIA-485-A. | machine: STRESS-06 (rise time); manual: termination count per bus |
| BUS-03 | A signal that crosses between voltage domains passes a level shifter or a part whose input is rated for the higher domain at the lower supply; no input is driven above its own supply plus the absolute-maximum margin. | Absolute-maximum ratings of the receiving part (STRESS-01). | machine: STRESS-01 in the power-up scenarios |
| BUS-04 | Every domain has a named rail, a place in the power-up order and a power-good an MCU reads (PROT-02). A domain that is off never receives power through the clamp diodes of another domain's I/O: the off-state pin voltage is checked, not assumed. | Back-powering through ESD clamps is the usual way a half-powered board misbehaves; the part datasheet's off-state input rating. | machine: STRESS-01 with the domain switched off in the scenario |
| BUS-05 | Device addresses are unique on a segment and listed in the board README; a part that cannot change address gets its own segment or a multiplexer. | The standard's addressing rule for the bus. | manual |
| BUS-06 | A bus that leaves the board has protection and a return at the connector (TVS-01, EMC-04), and is isolated where the two ends do not share a ground. Stub and cable length stay inside the standard's limit for the speed used. | ISO 11898-2 (stub length per bit rate), TIA/EIA-485-A (cable and load limits). | manual, with the cable length from the harness data |
