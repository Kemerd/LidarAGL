# LidarAGL firmware v1.69 through the twin (card FW5)

| Field | Value |
|---|---|
| What it is | Firmware v1.69 (the line-garbage fix) flown through the T2 catalogue (19 scenarios × seeds 1-3 × sleep off/on, D-082 judge), the T3 sortie, and the WHY1/SIM2 `why/` and `realistic/` families, each against v1.68 |
| Baselines | catalogue `docs/data/twin_catalogue/2026-12-17_v1.68/runs.csv`; sortie, why and realistic: the v1.68 runs behind `docs/data/silent_approach/2026-12-17/` (same twin, card WHY1; its `why_garbage_pattern` v1.68 trace hashes reproduce exactly on this twin) |
| Commands | `nihil --project <worktree> build module --cc clang`; `python -I sim/twin/agl/tools/run_catalogue.py --out .nihil/build/scenario-runs/agl/fw5c_cat_v169 --jobs 8` (and `--folder sim/twin/agl/sortie`, `--folder sim/twin/agl/why`, `--folder sim/twin/agl/realistic`); `python -I sim/twin/agl/tools/compare_catalogue.py --new <catalogue run>/results.json --prev docs/data/twin_catalogue/2026-12-17_v1.68/runs.csv --out <this folder>`; `python -I sim/twin/agl/tools/why_report.py --run <why or realistic run> --out <dir>` |
| Branch and commit | `swarm/fw5`, the commit that adds this folder |
| Date | 2026-12-17 |
| State | CURRENT |
| How to reproduce | The commands above in a worktree at that commit. Host tests: `nihil firmware test esp32s3_lidaragl` (8/8 suites pass) |

Every catalogue trace hash differs from v1.68's (the boot banner says v1.69); `compare_catalogue.py` exits 2 for that
reason, by design.

## The regression (twin `why_garbage_pattern` seed 3)

Garbage on the sensor line from the first pattern on, at the twin's worst NO SOURCE corner
(`sim/twin/agl/params/agl_common.txt`: 20 % of real bytes corrupted, every corrupted byte with a framing error, one
junk distance pair per frame). v1.65 spoke 13 numbers on the three approaches; v1.68 none.

| | v1.68 | v1.69 |
|---|---|---|
| Recorder: drains condemned after the onset (t = 125 s) | 891 of 891 recorded (the 500 ms CRUISE poll) | 10,875 of 22,285 (49 %, the 20 ms poll) |
| Tracker state from the onset to the end | LOST for 447 s, `valid` 0 | LOST above the reach, a new track on every final |
| Numbers per approach (land / go-around / land) | - / - / - | 200 100 50 30 10 / 200 100 / 200 100 50 30 10 |

The mechanism, from the v1.68 recorder (`flightlog.py decode`) and the console: the box climbed out of reach (track
LOST, `ground out of the sensor's reach ... no alert`) and, dark, polled at POLL_MS_CRUISE 500 ms. The read path
(`sf30c.c`, since v1.66) throws a whole drain away on any UART framing event, because the event says that a byte was
bad, never which. A 500 ms drain carries about 78 real bytes (78 frames/s × 2 bytes × 0.5 s), so it survives only if
none is flagged: 0.8^78 = 2.8e-8. Every drain was condemned, a condemned drain counts as "nothing usable", the box
stayed dark, the poll stayed at 500 ms, and the approaches descended through the whole ladder with nothing reaching
the filter. Neither `c_varied` nor the condemn-hold of v1.68 rejected a return; none arrived. The same lock is in
v1.67 (the v1.67 catalogue's `garbage_approach` seed 3 heard 0 numbers and passed, `twin_catalogue/2026-12-17_v1.67`);
v1.65 never received the framing events (its seed-3 run: `frame_errors_unseen` 13824) and parsed everything.

## The fix

`range_filter.c`: a drain condemned while the line is still suspect from an earlier one makes the line
**condemning** (`rf_line_condemning`); it clears after the suspicion has (RANGE_NOTRACK_POLLS clean drains) and
RANGE_CONDEMNING_CLEAR_S = 4 s of clean line. `state_machine.c` `sm_poll_period_ms`: a condemning line is never polled
slower than POLL_MS_LINE_CONDEMNING (= POLL_MS_DESCENT, 2 ticks = 20 ms), armed or not, so drains are short enough for
about half to survive that corner. `app_main.c`: no light sleep while condemning. What the drains carry still faces
the same filter (gate, M-of-N, RF_BREAK_S with a candidate that moved), so v1.68's protections stand:
`tone_blind_audible` 0 over all 114 catalogue runs, `stuck_pattern` 6/6 green. A single wake-edge glitch (one condemned
drain, clean ones after it) is suspect only and keeps v1.68's hold exactly.

Two narrower attempts were measured first and rejected: keying the fast poll on the bare suspect flag cut the sleep-on
awake hold to 0.2 s (sleep-on runs slept ~5× as often, 11 seed-3 sleep-on runs lost a word); clearing "condemning" with
the suspicion alone still shortened it (one sleep-on approach re-entered 1 s late). The 4 s clear restores v1.68's awake
time at the CRUISE cadence.

## Result

| Family | v1.68 | v1.69 |
|---|---|---|
| T2 catalogue, all runs | 113/114 | **113/114**, no pass->fail (`compare.md`) |
| ...sleep off | 57/57 | 57/57 |
| ...numbers heard, sleep off / sleep on | 263 / 263 | 269 / 270 |
| T3 sortie | 10/24 | 10/24, same failing lines, every metric identical, v1.65 hashes identical (`sortie_runs.csv`); superseded by `../2026-12-18_v1.69_sortie_ga150/` (case B go-around from 150 ft: v1.69 12/12) |
| `why/` approaches silent (the 114 tree-firmware runs of 228) | 45/348 | 42/348: only `why_garbage_pattern` changed, 3/9 -> 0/9 silent, numbers 25 -> 42 (v1.65: 47); the other 42 silent approaches are the hypotheses that silence both builds by design (tone only, short reach, start altitude) |
| `realistic/` approaches silent | 0/135, 550 numbers | 0/135, 550 numbers, every metric identical in all 90 runs |

Nothing is newly silent anywhere. Every per-run metric that moved against v1.68 is in `metric_changes.csv`:

- Sleep off: `garbage_approach` seed 2 (4 -> 6 numbers) and seed 3 (0 -> 5): the same lock, fixed. `garbage_cruise`
  seed 3: 6 -> 5, the 300 rung (not owed by the judge in either build) missed: the line is clean at that approach; the
  fast-poll stretch during the earlier garbage shifted the 500 ms CRUISE poll phase by 0.1 s, the drain at 142.05 s held
  too few returns, and the next one (142.55 s) confirmed the track at 292 ft, 8 ft under the rung (recorder of a
  dump-enabled copy of the run). v1.68's phase confirmed at 305 ft. `garbage_cruise` seed 2: first number 0.09 s earlier.
- Sleep on: light sleeps and time asleep within a few percent of v1.68 (time asleep over the catalogue 4800 s -> 4886 s),
  56 of 57 runs light-slept as before, numbers unchanged except the garbage runs (`garbage_approach_sleep1` s2 4 -> 6,
  s3 0 -> 5).
- `why/`: only `why_garbage_pattern` s2 (10 -> 15 numbers, 3 -> 1 alerts: fewer stale stretches) and s3 (0 -> 12).

The one red is v1.68's: `lost_whole_approach_230_sleep1` seed 3, `light_sleeps` = 0 (D-076 armed boot, explained in
`twin_catalogue/2026-12-17_v1.68/README.md`).

## Files

| File | What |
|---|---|
| `compare.md`, `runs.csv` | `compare_catalogue.py` against v1.68: verdicts, trace hashes, failing lines |
| `results.md` | the catalogue run's own table (words heard per run) |
| `metric_changes.csv` | every per-run metric that differs from v1.68 in the catalogue, sortie, why and realistic runs |
| `sortie_runs.csv` | the 24 sortie runs, v1.69 beside v1.68 |
| `why_runs.csv`, `why_summary.csv`, `realistic_runs.csv`, `realistic_summary.csv` | `why_report.py` on the v1.69 runs (v1.65 rows unchanged, identical hashes) |
