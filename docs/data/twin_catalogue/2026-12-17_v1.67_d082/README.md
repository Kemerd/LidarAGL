# LidarAGL firmware v1.67 through the T2 scenario catalogue, judged by the owner's 5 ft rule (D-082)

| Field | Value |
|---|---|
| What it is | The T4 catalogue (`docs/data/twin_catalogue/2026-12-17_v1.67/`) flown again with the same v1.67 firmware: 19 T2 scenarios × seeds 1-3 × two builds (sleep off, the default per D-070; sleep on). Only the judge changed, as D-082 decided: a lower rung counts as late by the firmware's own rule, the owner's 5 ft heard tolerance (`CALLOUT_LATE_TOL_*`, config.h) |
| Command | `python -I sim/twin/agl/tools/run_catalogue.py --out .nihil/build/scenario-runs/agl/t5_d082 --jobs 8`, then `python -I sim/twin/agl/tools/compare_catalogue.py --new .nihil/build/scenario-runs/agl/t5_d082/results.json --prev docs/data/twin_catalogue/2026-12-17_v1.67/runs.csv --out <this folder>` |
| Branch and commit | `swarm/t5`, the commit that adds this folder |
| Date | 2026-12-17 |
| State | SUPERSEDED by `docs/data/twin_catalogue/2026-12-17_v1.68/` (firmware v1.68, card FW4) |
| How to reproduce | `nihil --project <worktree> build module --cc clang --standalone`, then the two commands above. `compare_catalogue.py` exits 0 only when every run matched and every trace hash is identical |

Every run's `.agl.json` records `"fw_version": "v1.67"` (114 of 114). The 114 trace hashes are identical to T4's: the box flew the same flights, only the verdicts were judged again.

## Result

| Judge | Pass | Of the sleep-off runs |
|---|---|---|
| as landed in T3 | 54/114 | 51/57 |
| T4: skip test with the box's measured latency | 56/114 | 53/57 |
| **T5: the owner's 5 ft rule (D-082)** | **57/114** | **54/57** |

Changed against T4: 2 runs, both go_around_40 seed 1. No run passed by T4 fails now (`compare.md`).

| Line | T4 | T5 |
|---|---|---|
| `rungs_missed` | 2 | **0** |
| `light_sleeps` = 0 | 54 | 54 |
| `unidentified_sounds` | 7 | 7 |
| `tone_blind_audible` | 6 | 6 |

## What D-082 changed in the judge

The firmware decides a rung's word late when the word starts more than the owner's tolerance below the rung:
`CALLOUT_LATE_TOL_LO_FT` = 5 ft for the rungs under 100 ft, `CALLOUT_LATE_TOL_HI_FT` = 25 ft from 100 ft up.
The box makes a rung due at its lead-compensated height (`CALLOUT_LEAD_S` = 0.20 s of sink, capped at
`CALLOUT_LEAD_MAX_FT` = 20 ft), and a skip of a higher rung is the box keeping a lower one on time
(D-069, `state_machine.c` voice plan).

The judge's skip test (`sim/twin/agl/plant/verdict.c`) now uses that same rule to set the lower rung's deadline:
- due = the lower rung's lead-compensated crossing, true (from the plant) and predicted (constant sink from the
  moment the skipped rung's window opens);
- deadline = due + tolerance / sink + the box's measured decide-to-DAC latency (smallest on the run);
- the earlier of the true and the predicted deadline is used.

Before, the deadline was the lower rung's DAC-start line, which in a round-out sits later than the firmware's 5 ft
line. A rung's own late test (`rungs_late`) is unchanged.

## The go-around "twenty"

go_around_40 seed 1, the first descent: "thirty" holds the voice until 122.063 s (sleep on: 122.059 s). "Twenty",
had the box spoken it then, would have ended at 122.613 s (122.609 s): its clip is 0.550 s.

| Build | Ten's deadline: T4 judge | Twenty would end | T5 judge (5 ft) | Twenty vs T5 deadline | Verdict |
|---|---|---|---|---|---|
| sleep off | 122.649 s (36 ms to spare) | 122.613 s | 122.596 s | **17 ms late** (24 ms with the box's smallest measured gap between words, 7 ms) | skip excused: **passes** |
| sleep on | 122.649 s (40 ms to spare) | 122.609 s | 122.598 s | **11 ms late** (18 ms) | skip excused; still fails `light_sleeps` = 0 |

The box logged the skip by the same rule: `callout 20 ft skipped: 10 ft would be late` at 121.90 s.

Across the catalogue, all 174 skips judged under both judges kept their outcome except these two, and every one of
their lower-rung deadlines moved earlier, by 0.051-0.174 s, under the 5 ft rule.
At these sinks the rule only excuses more skips. At a very slow sink, 5 ft / sink grows and the deadline could move
later than the DAC-start line. No run in this catalogue is in that regime, and no T4 pass turned red.

## Every remaining red, with its cause

| Line | Runs | Cause |
|---|---|---|
| `light_sleeps` = 0 | 54 (every sleep-on run) | T2 finding F2: the sleep-on build never enters light sleep (the I2S driver's PM lock; audio.c's 20 ms delay is under the idle threshold). Sleep is off by default (D-070); the fix waits until after the v1.67 flash |
| `unidentified_sounds` = 1 | 7 sleep-on runs | T2 finding 7: about 0.07-0.11 s of old audio replayed by the I2S DMA when the box resumes audio. Sleep-on only; after the v1.67 flash |
| `tone_blind_audible` | stuck_pattern s1-3, both builds (6) | T2 finding 5: a stuck byte pattern the box takes for a live height keeps the tone; waits on bench row B-LID-02 |

## Files

| File | What |
|---|---|
| `runs.csv` | per run: this judge's verdict and failing lines, T4's (`verdict_prev`, `failing_lines_prev`), trace hash and whether it equals T4's, firmware version, measured decide-to-DAC latency (min, max, n; -1.0 / 0 where no word started on an idle voice) |
| `compare.md` | the comparison against T4: pass counts, traces, changed verdicts, failing lines |
| `results.md` | per run, every word heard with its true height and class (this judge) |
