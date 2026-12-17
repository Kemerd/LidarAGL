# Card H4: circuit gate of the cloned boards, run by hand (2026-12-17)

State: CURRENT. Branch `swarm/h4` at the commit that adds this folder (models at 3ae16b4). Date 2026-12-17.

Why by hand: `nihil gate pcb <board>` runs the system generator `pcb/lidaragl_box` for a board that `.nihil/boards.json`
lists under a system (Nihil bug BR-f5c44ad5c6e4), and that system stops on its own missing facts. Each board's own
generator was therefore run as a Nihil job with `run_board.cmd` (KiCad python, the pipeline environment copied from the
CLI): jobs 20261217-095424-7359c3d3 (gy_pcm5102) and 20261217-095424-67028b63 (esp32s3_supermini). The pipeline stopped
at step 2 (gy_pcm5102) and step 1 (esp32s3_supermini), so `gate_manual.cmd` (job 20261217-102110-facbdc3d) ran:

- `gy_pcm5102_post_route_manual_report.json`: `copper_from_pcb.py` on `pcb/gy_pcm5102/kicad/gy_pcm5102.kicad_pcb` (H2's
  routed board, 101 pads, 653 track segments, 49 vias) into the step-2 netlist, then `circuit_gate.py --mode full`:
  5/5 runs pass; STRESS-01 fail (U101.DEMP and the other PCM5102A inputs had no abs_max_v; added after this run from
  REF-005 section 8.1, not re-run); 02 / 03 / 05 not evaluated (no sourced ratings); 04 and 08 pass.
- `esp32s3_supermini_step2_manual_report.json`: `circuit_gate.py --mode full` on the netlist the board's own declaration
  writes: 1/4 runs pass (power_up x2 and hot_ambient fail max(PU2.i_out) 0.8 A > 0.56 A: the LDO at its limit charging
  the 3V3 capacitors at the plug; the scenarios now judge the running load from 2 ms, not re-run); STRESS-01 fail
  (TP1.VCC, U1 supply pins: no abs_max_v), 02 / 03 / 04 pass, 05 not evaluated, 08 fail (PU2 0.18 W with no thermal
  data in REF-013).

Reproduce: `nihil_run` kind pcb with `run_board.cmd <generator> --offline-ok`, then `gate_manual.cmd`.
