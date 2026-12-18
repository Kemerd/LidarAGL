# Sortie, v1.69, case B go-around from 150 ft (2026-12-18)

State: CURRENT for the sortie family. Supersedes the sortie rows of `../2026-12-17_v1.69/` (`sortie_runs.csv` there).

## What changed
The Glasair III sortie's case B (3750 ft/min final) began its go-around at 100 ft. At the twin's softest pull-up
(`ac.accel_fps2` low corner, 16 ft/s², seed 1) a 62.5 ft/s sink needs 62.5² / (2 × 16) = 122 ft to arrest, so the
simulated aircraft flew into the runway during the go-around: a fourth touchdown, the only failing line of
`sortie_B_concrete` and `sortie_B_grass` seed 1. That was the test aircraft, not the firmware. Case B now begins its
go-around at 150 ft (bottoms out at 28 ft at the softest pull-up, below the 100 rung at every seed); case A
(2000 ft/min) keeps 100 ft. Source: `sim/twin/agl/tools/make_sortie.py` `CASES`, `docs/aircraft/GLASAIR_III_PROFILE.md`
"Not from the POH". Firmware unchanged (v1.69).

## Result
| Build | Before (go-around 100 ft) | Now |
|---|---|---|
| v1.69 (this tree) | 10/12 | **12/12** |
| v1.65 as flown | 0/12 | 0/12 |

- Case A traces are identical to the previous run (12 of 12 hashes); only case B was re-flown differently.
- The v1.65 rows fail by design: they are the flown firmware, kept as the baseline. Every one fails on late "ten"
  callouts and callouts on the ground (`rungs_late`, `ten_not_on_time`, `callouts_on_ground`), the faults later
  versions fixed; seed 3 also speaks one other word (the climb-out sensor alarm).

## How it was run
- Branch `swarm/sor1` from dev `e6bb8f4` + the `make_sortie.py` change, scenarios regenerated with
  `nihil scenarios generate sim/twin/agl/sortie/scenarios/catalogue.json`.
- Module: `nihil build module --cc clang`, Nihil job `20261218-084359-f9bb29e7`.
- Runs: `python -I sim/twin/agl/tools/run_catalogue.py --folder sim/twin/agl/sortie --out .nihil/build/scenario-runs/sortie/sor1 --jobs 8`,
  Nihil job `20261218-084436-b3d6ed97` (the job reports FAILED because the v1.65 baseline rows fail).
- `sortie_runs.csv`: each run's verdict, failing lines and trace hash, beside the previous run's (`*_ga100`).
