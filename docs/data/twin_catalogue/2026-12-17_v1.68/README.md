# LidarAGL firmware v1.68 through the T2 scenario catalogue (card FW4)

| Field | Value |
|---|---|
| What it is | The 19 T2 scenarios × seeds 1-3 × two builds (sleep off, the default per D-070; sleep on), flown with firmware v1.68 and judged by the D-082 judge, against the v1.67 result `docs/data/twin_catalogue/2026-12-17_v1.67_d082/` |
| Command | `python -I sim/twin/agl/tools/run_catalogue.py --out .nihil/build/scenario-runs/agl/fw4_v168c --jobs 8`, then `python -I sim/twin/agl/tools/compare_catalogue.py --new .nihil/build/scenario-runs/agl/fw4_v168c/results.json --prev docs/data/twin_catalogue/2026-12-17_v1.67_d082/runs.csv --out <this folder>` |
| Branch and commit | `swarm/fw4`, the commit that adds this folder |
| Date | 2026-12-17 |
| State | SUPERSEDED by `docs/data/twin_catalogue/2026-12-17_v1.69/` (firmware v1.69, card FW5: line garbage locked v1.68 blind) |
| How to reproduce | `nihil --project <worktree> build module --cc clang`, then the two commands above. Host tests: `nihil firmware test esp32s3_lidaragl` (8/8 suites pass) |

Every trace hash differs from v1.67's (the firmware changed, and its boot banner says v1.68); `compare_catalogue.py`
exits 2 for that reason, by design. Its verdict table is what this folder records.

## What changed in the firmware

| Finding (v1.67) | Cause | v1.68 change |
|---|---|---|
| A stuck pattern sounds the tone: `tone_blind_audible` ~1500 blocks, stuck_pattern all 6 runs (T2 finding 5) | `range_filter.c` adopts any level that persists `RF_BREAK_S` (1 s) as a track break; one frozen wire code (1219 cm) passes every consistency test | A break also needs a candidate that moved: at least one member off its first raw value (`c_varied`). First lock and a resume near the held value are not breaks, so a noiseless parked return still locks |
| Sleep on never sleeps: `light_sleeps` 0 in all 57 sleep-on runs (T2 finding 6, F2) | Suspended, `audio.c` polled every 20 ms = 2 ticks, under the 3-tick tickless-idle threshold | The suspended audio task blocks up to 500 ms on a one-slot wake queue; resume, a callout and the sensor alert post to it |
| Old audio on resume: `unidentified_sounds` in 7 sleep-on runs (T2 finding 7) | `i2s_channel_enable()` restarts the DMA at desc[0] with the buffers' old contents | `i2s_channel_preload_data()` fills the ring with silence before every enable (the PC host's I2S model gained the same call, as ESP-IDF 6.0 does it) |
| Exposed once the box really slept: sleep-on seeds 2 and 3 missed rungs with the tone silent (wake-edge corruption `sleep.corrupt_p` 0.02 / 0.1) | Every wake corrupted the next drain, the read path condemned it, and the box slept on, blind, for the whole flight | A condemned drain makes the line suspect (`rf_line_suspect`) for `RANGE_NOTRACK_POLLS` clean drains, and the box does not sleep while it is |

## Result

| Build | v1.67 (D-082 judge) | v1.68 |
|---|---|---|
| All runs | 57/114 | **113/114** |
| Sleep off | 54/57 | **57/57** |
| Sleep on | 3/57 | **56/57** |

No run that passed on v1.67 fails on v1.68 (`compare.md`). Over all 114 runs: `tone_blind_audible` 0,
`unidentified_sounds` 0, and 56 of the 57 sleep-on runs light-slept.

The one red: `lost_whole_approach_230_sleep1` seed 3, `light_sleeps` = 0. Seed 3 starts the sensor 3 s late, so
the box boots with no reading and seeds itself ARMED at an unknown height (D-076); the sleep policy then never
relaxes "while armed and inside the tone band", and the 230 cm lost value never moves it. The box behaves as D-076
and the sleep policy say; the scenario's `light_sleeps >= 1` line assumed a GROUND boot. Sleep stays off by D-070.

Sortie (24 runs, `--folder sim/twin/agl/sortie`): 10/24, the same failing lines as v1.67 (the v1.65 reference
runs, and case B seed 1 `touchdowns=4`).
