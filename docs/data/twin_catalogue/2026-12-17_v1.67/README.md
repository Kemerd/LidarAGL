# LidarAGL firmware v1.67 flown through the T2 scenario catalogue

| Field | Value |
|---|---|
| What it is | dev's v1.67 (FW3, `614c62c`) on the firmware host, flown through the 19 T2 scenarios × seeds 1-3 × two builds (sleep off, the default per D-070; sleep on), judged from the DAC output against the true height. Run twice: with the judge as landed in T3, and with the judge's skip test counting the box's measured decide-to-DAC latency |
| Command | `python -I sim/twin/agl/tools/run_catalogue.py --out .nihil/build/scenario-runs/agl/t4_latency --jobs 8` (this judge). The judge-as-landed run is `t4_judge_t3`, same command, with the plant built from dev `614c62c` (which carries T3 as landed) before this folder's judge change |
| Branch and commit | `swarm/twin`, the commit that adds this folder |
| Date | 2026-12-17 |
| State | SUPERSEDED for the verdicts by `docs/data/twin_catalogue/2026-12-17_v1.67_d082/`: the same flights and trace hashes, judged by the owner's 5 ft rule (D-082) |
| How to reproduce | `nihil --project <worktree> build module --cc clang`, then the command above. The judge change touches only the verdict: the 114 trace hashes are identical between the two runs. `runs.csv` holds both verdicts per run |

Every run's `.agl.json` records `"fw_version": "v1.67"` (114 of 114).

## Result

| Judge | Pass | Of the sleep-off runs |
|---|---|---|
| as landed in T3 | **54/114**: FW3's figure, confirmed | 51/57 |
| skip test with the box's measured latency | **56/114** | 53/57 |
| (v1.66, T2, judge as landed, for reference) | 26/114 | |

## The decide-to-DAC latency, and the three "twenty" skips

**Where the latency comes from.**
- The box logs `callout N ft (state=…)` (app_main.c) right after it queues the word.
- The plant records each such line at its virtual time, and the judge has each word's first DAC sample.
- For each fired callout where the voice was idle and no other decision came before the word started, the latency is the word's start minus the line. That is the box's own figure, never an assumed one.
- The skip test uses the smallest value measured on the same run, because it excuses least. A word decided when the rung's window opens then reaches the DAC no sooner than that.

**Measured:**
- 0.083-0.096 s per run (smallest per run). The largest single value is 0.100 s.
- Measured in 92 of 114 runs; the rest started no word on an idle voice. In those runs the test adds nothing, as before.
- Per run in `runs.csv`, columns `decide_to_dac_*`. FW3's figure was 0.088-0.092 s.

**The three remaining T2 "twenty" skips:**

| Case (both builds) | Box's latency on that run | Twenty, if spoken, ends vs ten's deadline: judge as landed | with the latency | Verdict now |
|---|---|---|---|---|
| steep_3750 s2 | 0.088 s (sleep on: 0.084) | 61 ms early (fits, so `rungs_missed` = 1) | 27 ms late (23 ms sleep on) | **skip excused: passes** |
| descent_6000 s2 | 0.088 s (0.092) | 61 ms early (fits) | 27 ms late (31 ms) | **skip excused: passes** |
| go_around_40 s1 | 0.084 s (0.086) | 36 ms early (40 ms) | 36 ms early (40 ms): unchanged | **still `rungs_missed` = 1** |

In go_around_40 s1 the latency does not apply, so the miss stands:
- When twenty's window opened (121.92 s), the voice was still saying "thirty" until 122.063 s. The earliest twenty could start is the end of that word, and no decision latency comes into it.
- The box's smallest measured gap between one word's end and the next queued word's start is 7 ms, across every run. Adding it leaves a margin of 29 ms.
- Ten's deadline here is the judge's earlier one: the constant-sink prediction from the window's opening (122.649 s). The aircraft is in its round-out (sink 2000 to 739 ft/min), and the true deadline is 122.854 s.
- By the judge's line, twenty fits either way. The box skipped it (`callout 20 ft skipped: 10 ft would be late`, 121.90 s) by its own rule.
- FW3 gives that rule's two costs:
  - (b) "late" there is the owner's 5 ft heard tolerance (`CALLOUT_LATE_TOL_LO_FT`, config.h:457), stricter than the judge's DAC-start line;
  - (c) the tracker's rate lags the round-out.
- Which definition of late governs is the owner's question that FW3 raised. The acceptance line was not changed, so this stays red as a finding.

## Every remaining red, with its cause

| Line | Runs | Cause |
|---|---|---|
| `light_sleeps` = 0 | 54 (every sleep-on run) | T2 finding F2: the sleep-on build never enters light sleep (the I2S driver's PM lock; audio.c's 20 ms delay is under the idle threshold). Sleep is off by default (D-070) |
| `unidentified_sounds` = 1 | 7 sleep-on runs (lost_150_2s s1-2, unplug_200 s1-3, garbage_cruise s3, garbage_approach s3) | T2 finding 7: about 0.07-0.11 s of old audio replayed by the I2S DMA when the box resumes audio (each one at "sensor data live again -> tone restored") |
| `tone_blind_audible` | stuck_pattern s1-3, both builds (6) | T2 finding 5: a stuck byte pattern the box takes for a live height keeps the tone; B-LID-02 is open |
| `rungs_missed` = 1 | go_around_40 s1, both builds (2) | above: twenty skipped by the firmware's 5 ft rule where the judge's DAC line says it fitted |

Failing lines, v1.66 (T2) against v1.67 (this run), counted over the 114 runs:

| Line | v1.66 | v1.67 | What went |
|---|---|---|---|
| `other_words` | 42 | 0 | the boot voice ("please reset unit on the ground") and the in-flight restart booting as if parked (D-076) |
| `alerts_false` | 10 | 0 | the garbage chirps on the ground |
| `tone_parked_audible` | 8 | 0 | the tone on the ground after a blind approach |
| `tone_blind_audible` | 12 | 6 | the tone from 230 ft (`lost_whole_approach_230`); stuck_pattern remains |
| `rungs_missed` | 10 | 2 | the conservative "twenty" skips (FW3), and steep_3750 s2 / descent_6000 s2 through this judge change |
| `unidentified_sounds` | 25 | 7 | all but the sleep-on resume replay |
| `light_sleeps` | 54 | 54 | unchanged (F2) |

The climb alarm (D-075) has no line of its own. Counted from the words heard (`results.md`):
- **Fault-free scenarios** (nominal_flare, steep_3750, descent_6000, grass_approach, go_around_40, touch_and_go, taxi_3min, long_run): v1.66 sounded the in-air sensor alert 60 times, all on climbs out of reach. v1.67 sounded it 0 times.
- **Scenarios that inject a sensor or power fault** (brownouts, garbage, a 2 s loss, unplugging, power-up at 100 ft): 90 before, 30 now, none of them false (`alerts_false` = 0).
- On the sortie it went from 4 per sortie to 0 (`docs/data/twin_sortie/2026-12-17_v1.67/`).

## Files

| File | What |
|---|---|
| `runs.csv` | per run: verdict and failing lines with this judge, the same with the judge as landed, trace hash, firmware version, measured decide-to-DAC latency (min, max, n) |
| `results.md` | per run, every word heard with its true height and class (this judge) |
