# LidarAGL firmware v1.66 flown through the T2 scenario catalogue

| Field | Value |
|---|---|
| What it is | The unmodified firmware (v1.66, `dev` b28ebcb merged) on the firmware host, flown through 19 scenarios x seeds 1-3 x two builds (sleep off, the default per D-070; sleep on), judged from the DAC output against the true height |
| Command | `python -I sim/twin/agl/tools/run_catalogue.py --build --out <dir> --jobs 8`, or `nihil gate ci --group twin_agl` |
| Branch and commit | `swarm/twin` at `1da843c` |
| Date | 2026-12-16 |
| State | SUPERSEDED by `docs/data/twin_catalogue/2026-12-17_v1.67/` (the firmware moved to v1.67) |
| How to reproduce | build with `nihil --project <worktree> build module --cc clang`, run the command above; every run is deterministic: the same 114 trace hashes came out of three separate runs (two catalogue runs and the CI gate) |

Files: `results.md` (per run: verdict, trace hash, failing lines, every word heard with the true height at its start),
`runs.csv` (one row per run). Result: 26 of 114 runs pass every line. The trace hashes are in both files.

## Findings

Times are virtual seconds from power-on; heights are the true wheel height. "Seed 3" means the high value of every
unsourced parameter (`sim/twin/README.md`, Parameters).

1. **An in-flight reset with no valid reading during the 1 s ground fill boots as if parked.** The box logs
   `SENSOR SILENT at boot`, `airborne=0 calib_err=1`, plays two chirps and the blocking "please reset unit on the
   ground" (about 4 s in all), and starts in state 0 (GROUND) about 5.9 s after the reset (`app_main.c`
   capture_ground_fill, the SENSOR SILENT and calib_error blocks). It happens:
   - on every seed after a reset above the sensor's reach (brownout_x3_20s, reset at 600 ft: the voice at 469 ft),
     where the sensor sends only lost-signal values;
   - with seed 3 (sensor restarting in the dip, 3 s start-up) after resets at 366 and 133 ft (brownout_x3_20s s3)
     and 150 ft (brownout_150 s3: the voice runs from 19 ft through touchdown; no callout below 200 ft);
   - with seed 3 when power comes on at 100 ft (power_at_100 s3).
   A reset with valid readings in the fill boots armed (`airborne=1`, state 2) 1.82 s after the reset and calls what
   it crosses.
2. **"Twenty" skipped when it would have fitted** (D-069 asks a skip only when needed). steep_3750 s2,
   descent_6000 s2, go_around_40 s1, brownout_x3_20s s1 and s2, both builds: the firmware logs "20 ft skipped: 10 ft
   would be late", yet started as early as the voice was free, "twenty" (0.55 s) would have ended 36 to 136 ms before
   the latest on-time start of "ten" (judged on the true deadline and on a constant sink from when the 20 ft window
   opened). "Ten" was on time in every run.
3. **Garbage on the line on the ground makes the sensor chirp repeat.** taxi_3min s2 (13 chirps) and s3 (11),
   garbage_parked s2 (3) and s3 (1), garbage_approach s2 (3), both builds: the sensor never stopped returning; the
   firmware discards every drain that carried a framing error (`sf30c.c` "UART errors flagged; discarding drain"), the
   data goes stale for LOST_SIGNAL_MUTE_MS and the alert fires (`app_main.c` sensor alert). Whether a chirp is wanted
   for garbage-caused data loss on the ground is an owner question.
4. **Tone on the ground after a blind approach.** lost_whole_approach (all seeds, both builds) and garbage_approach
   s3: when returns come back after the landing the track re-anchors at 0 ft ("range track BROKEN -> re-anchored at
   0.0 ft", "sensor data live again -> tone restored") and the tone sounds about 3 s (298 blocks, ~600 Hz, -18 dBFS)
   while parked.
5. **Tone from a value that is not a height.** lost_whole_approach_230 (lost value 230 cm, the product guide's,
   B-LID-02 open): at 360 ft true the track re-anchors at 4.5 ft and the tone sounds about 3 s. stuck_pattern (one
   distance repeated for 15 s while level above the reach): re-anchored at 37 ft at 1000 ft true, the tone sounds the
   whole 15 s.
6. **The sleep-on build never sleeps (F2).** light_sleeps = 0 in all 57 sleep1 runs. The host's veto report:
   while the channel is up the IDF I2S driver's own PM lock (`i2s_driver`) holds the chip awake; while it is
   suspended the audio task wakes every 20 ms (`audio.c:1305`, `vTaskDelay(pdMS_TO_TICKS(20))`, 2 ticks at 100 Hz),
   under the 3-tick tickless-idle threshold, so the idle task never sleeps.
7. **Sleep on: old audio on every resume.** Each audio resume plays about 0.11 s of sound no clip explains before
   the new sound: on final at 59-60 ft when the 2 s loss ends (lost_150_2s_sleep1 s1, s2), at 160 ft before the
   unplug chirp (unplug_200_sleep1, all seeds), before each ground chirp (taxi_3min_sleep1, garbage_parked_sleep1,
   garbage_approach_sleep1, seeds 2-3), and at 12.75 ft on the climb-out of every seed-3 sleep1 run that takes off.
   `i2s_channel_enable`
   restarts the DMA at its first descriptor with the buffers as they were (IDF 6.0.3); `auto_clear` clears only
   buffers that have played, so buffers queued when the channel was disabled play again. `audio.c` purges the clip
   state on suspend but not the DMA buffers.
8. **Seed 3 on the ramp: "please reset unit on the ground" at every power-up** (all 19 scenarios, both builds). With
   a 3 s sensor start-up the ground fill is empty: SENSOR SILENT, calib_err=1, chirps and the voice, running at
   5.89 s. This depends only on `sensor.startup_s` (unsourced).

Expected-red items from v1.65 that are green on v1.66: framing errors reach the driver (`frame_errors_unseen` 0 in
every run), the recorder holds every boot after a restart (`flog_boots_missing` 0; `tools/flightlog/flightlog.py
decode` reads the host's recorder image: brownout_150 s1 shows session 2 with reset reason BROWNOUT), and the fast
descents call on time on seeds 1. v1.65 itself (`pre-nihil`, a2e380a) was not flown here.
