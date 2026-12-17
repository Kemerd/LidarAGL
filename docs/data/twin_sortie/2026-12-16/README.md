# T3: one Glasair III sortie, v1.65 as flown against v1.66

| | |
|---|---|
| What it is | One continuous sortie, as in `docs/aircraft/GLASAIR_III_PROFILE.md` (D-073), rows "The sortie" and "Pattern procedure". Two final sinks: case A at the row "Sink rates, Normal approach"; case B at "Sink rates, Gear down at idle", mid-range 3750 ft/min. Both with the flare from the row "Not from the POH, flare starts". Two surfaces: concrete, and grass returning only from 250 ft (config.h:430, the v1.62 flight). Seeds 1 to 3. Two firmware builds, both with light sleep off: v1.65 as flown and v1.66. |
| Command | `python -I sim/twin/agl/tools/run_catalogue.py --folder sim/twin/agl/sortie --out .nihil/build/scenario-runs/sortie/run1 --jobs 8`, then `python -I sim/twin/agl/tools/sortie_report.py --run .nihil/build/scenario-runs/sortie/run1 --out docs/data/twin_sortie/2026-12-16 --wav-dir .tmp/twin_sortie/2026-12-16/wav` |
| Branch and commit | `swarm/twin`, the commit that adds this folder (parent `cf2bfa2`) |
| Date | 2026-12-16 |
| State | SUPERSEDED by `docs/data/twin_sortie/2026-12-17_v1.67/` (the firmware moved to v1.67) |
| How to reproduce | `nihil --project <worktree> build module --cc clang` builds both images. Then `python -I sim/twin/agl/tools/make_sortie.py` and `nihil scenarios generate sim/twin/agl/sortie/scenarios/catalogue.json`, then the two commands above. Runs are deterministic: a second full run (`run2`) gave the same 24 trace hashes as `run1` (`runs.csv`). |

## The two builds

- **v1.66**: this tree's `firmware/esp32s3_lidaragl/main`, built with `SLEEP_MODE_ENABLE=0` (`agl_fw_sleep0.dll`).
- **v1.65 as flown**: the sources at git tag `pre-nihil` (`a2e380a`, old layout with `main/` and `assets/` at the repo root).
  - `sim/twin/agl/plant/plant.cmake` takes them by `git archive` into the build folder, together with this tree's firmware host (`sim/twin/plant/fwhost`), and builds them there as a separate CMake project with `SLEEP_MODE_ENABLE=0`.
  - fwhost took them unchanged. The build is clean under the host's warnings-as-errors.
  - Every staged firmware file (`main/`, `assets/clips/`) has the same git blob hash as the tag. Every staged host file has the same blob hash as `HEAD`. The stamp `<build>/agl_v165_tree/.staged` reads `a2e380a9… cf2bfa2a…`.
  - Each run's `.agl.json` records the firmware's own `FIRMWARE_VERSION`: `v1.65` or `v1.66`.
  - `docs/data/flown_config/2026-12-09/README.md` records two facts: the flight sources are blob-identical to `a2e380a`, and the flown image had `SLEEP_MODE_ENABLE = 0`.

## The flight

One phase program, about 1230 s (`sim/twin/agl/tools/make_sortie.py`; the run is 1300 s):

1. Ramp power-up, then taxi a few metres.
2. Take-off, climb at Vy to the pattern altitude.
3. Downwind, before base (gear down), base, all level.
4. All the descent is on final, at the case's sink, with the flare from 20 ft.
5. Full-stop landing, roll-out, taxi back.
6. Take-off, pattern, touch-and-go (5 s roll).
7. Pattern, go-around from 100 ft.
8. Pattern, full-stop landing, taxi back, park.

How the numbers enter the model:
- The twin is vertical only, so the profile's speeds decide which phase is flown, not any number in the model.
- The climb rate at Vy is not in the profile. It is the seeded parameter `ac.climb_fpm`: 1000 / 1500 / 2000 ft/min, NO SOURCE (`sim/twin/agl/params/agl_common.txt`).
- Leg times, taxi times and the take-off roll are this simulation's choices, named `SIM_*` in `make_sortie.py`.
- Seed n flies corner n of every unsourced parameter: 1 low, 2 nominal, 3 high (`sim/twin/README.md`, Seeds).

## The answer: which rungs each build says on this pattern

Every row covers the three approaches that end on the runway (full stop, touch-and-go, full stop), both surfaces and seeds 1 to 3: 18 approaches per case. Heights are the true wheel height when the word started. "Late by" is measured from the lowest on-time height, which is the rung minus 135 ms of sink. Every row of every run is in `rungs.md` and `rungs.csv`.

**Case A, final at 2000 ft/min**

| Rung | v1.65 as flown | v1.66 |
|---|---|---|
| 300 | heard at 293-294 ft where the sensor saw the ground (6 of 18). Not owed in the other 12 (grass, and concrete seed 3 on the reach edge): the firmware's tracker was LOST | the same |
| 200 | heard at 203-204 ft (18 of 18) | the same |
| 100 | heard at 103-104 ft (18) | the same |
| 50 | heard at 53-54 ft (18) | the same |
| 40 | heard at 36 ft (18) | **skipped** (18): console `callout 40 ft skipped: voice busy, it would start late` |
| 30 | **skipped** (18) by the audio task, with no console line. Recorder: `CALLOUT_STALE_SKIPPED` 30 -> 20 | heard at 33-34 ft (18) |
| 20 | heard at 18-19 ft (18) | **skipped** (18): console `callout 20 ft skipped: 10 ft would be late` |
| 10 | **heard late** (18): at 3-6 ft, late by 1-3 ft. Fired on time, then queued behind "twenty" | heard at 13-14 ft (18) |

**Case B, final at 3750 ft/min (gear down, idle)**

| Rung | v1.65 as flown | v1.66 |
|---|---|---|
| 300 | heard at 295-296 ft (4 of 18). Not owed in the other 14 | the same |
| 200 | heard at 183-206 ft (16). Not owed in 2 (grass, seed 3: the grass reach) | the same |
| 100 | heard at 104-107 ft (18) | the same |
| 50 | heard at 49-52 ft (18) | **skipped** (15): `voice busy, it would start late`. Heard at 51 ft (3) |
| 40 | **skipped** (18) by the audio task, no console line. Recorder: `CALLOUT_STALE_SKIPPED` 40 -> 30 | heard at 45-47 ft (15). Skipped (3): `voice busy, it would start late` |
| 30 | **skipped** (18) by the audio task, no console line. Recorder: `CALLOUT_STALE_SKIPPED` 30 -> 20 | **skipped** (18): `voice busy, it would start late` |
| 20 | heard at 17-20 ft (18) | **skipped** (18): `10 ft would be late` |
| 10 | **heard on the runway** (18): it starts after touchdown (true height 0). Fired on time, then queued behind "twenty" | heard at 12-16 ft (18) |

The go-around approach:
- Case A: both builds say 300 (where owed), 200 and 100, on time.
- Case B: the sink carries the aircraft below 100 ft (see the findings), so the lower rungs are crossed too. Both builds then behave as in the table above, row by row in `rungs.md`.

**In one line each:**
- v1.65 says "two hundred, one hundred, fifty, forty, twenty, ten".
  - It drops "thirty" in case A, and "forty" and "thirty" in case B, with nothing on the console. The only trace is the recorder's stale-skip event.
  - Its "ten" comes at 3-6 ft in case A and on the runway in case B.
- v1.66 says "two hundred, one hundred, fifty, thirty, ten" in case A and mostly "two hundred, one hundred, forty, ten" in case B.
  - Every skip is a logged, deliberate D-069 decision.
  - Its "ten" is always on time.
- Neither build missed a rung it owed for any other reason: no rung fired and then went unheard, and no owed rung failed to fire.

## Why: the firmware's own lines

**v1.65.** `main/audio.c:1216-1231` at `pre-nihil`, "NEWEST ALTITUDE WINS":
- When the audio task takes a callout off the queue while another altitude callout waits behind it, it drops the first one, records `FLOG_EV_CALLOUT_STALE` (old, new) and plays the newer one.
- Below 50 ft the rungs are 10 ft apart: 0.3 s at 2000 ft/min and 0.16 s at 3750 ft/min. Each word takes about 0.4-0.5 s.
- So the logic fires every rung on time (each has its console line `callout N ft`), the queue backs up behind the word being spoken, and the next word out is the newest. The others go silently.
- "Ten" is fired on time but has to wait for "twenty" to end. Example, case A seed 1, approach 1: `callout 10 ft` at 271.60 s, "twenty" ends at 272.08 s, "ten" starts at 272.08 s at 3 ft.

**v1.66.** The skip is decided when the rung is due (`state_machine.c`, D-069) and logged on the console:
- `app_main.c:836`: `callout N ft skipped: voice busy, it would start late`;
- `app_main.c:833`: `callout 20 ft skipped: 10 ft would be late`;
- the recorder event is `CALLOUT_SKIPPED` (code 11).

The skip keeps the next lower word on time.

## Other findings on this sortie

1. **The sensor-failure alarm sounds on every climb, in both builds.**
   - When the climb passes the sensor's reach (concrete at 348-375 ft, grass at 273-304 ft), the data goes stale.
   - `app_main.c:1323-1339` then plays the in-flight sensor-failure alert, because the tone is not active. The clip is `calibration_error.pcm`, `callouts.c:124`.
   - Each sortie has 4 climbs, so 4 alarms (graphs, events "sensor-failure alert"). The console line is `sensor data stale >1000 ms (lost signal / silent sensor) -> tone muted`.
   - The firmware's code comment intends this ("a dead LiDAR is indistinguishable from a healthy box"). On this pattern it fires on every departure with the sensor healthy, simply out of range.
2. **Seed 3 boot voice, both builds.**
   - At power-up the high corner of the boot parameters gives "calib error" twice, then "please reset unit on the ground", on the ramp.
   - This is the T2 finding (`docs/data/twin_catalogue/2026-12-16/`), and it is present in v1.65 too.
3. **The case B go-around from 100 ft does not stay above the ground.**
   - The go-around starts at 100 ft (the profile row). At 3750 ft/min the airframe needs room to stop the sink at its acceleration limit `ac.accel_fps2` (16 / 24 / 32 ft/s², NO SOURCE).
   - Seed 1 (16 ft/s²) touches the runway at 802.7 s: the 4th touchdown, which fails `touchdowns == 3`.
   - Seed 2 bottoms at 19 ft. Seed 3 bottoms at 39 ft.
   - Case A bottoms at 65 ft or higher.
4. **The profile's flare from 20 ft cannot arrest the case B sink.**
   - Stopping 62.5 ft/s in 20 ft needs about 98 ft/s² (3 g). With the airframe's limit, case B touches down at 3076-3429 ft/min on every seed. Case A touches down at 300-1302 ft/min.
   - So in this twin, the time between the 20 ft and 10 ft crossings and touchdown is shorter than with a flare started higher. That is what pushes v1.65's "ten" onto the runway in case B.
   - The profile numbers were used as given, not adjusted. Which flare height a real case B approach uses is a question for the profile's owner.
5. **Rungs not owed.** Over concrete the 300 rung sits at the sensor's reach edge (328 ft). Over grass the sensor sees nothing above 250 ft. Where the sensor could not see the ground at the crossing, no build could say the rung. The table marks these "missing, not owed" and gives the firmware's record (tracker LOST).

## Acceptance lines (`runs.csv`)

6 of 24 runs pass: v1.66 case A seeds 1-2 on both surfaces, and v1.66 case B seed 2 on both. Every failure is explained above:

- **v1.65**
  - `rungs_missed` and `rungs_late`: the stale skip, and the late "ten".
  - `ten_not_on_time`.
  - `callouts_on_ground` = 3 in case B: "ten" on the runway, once per landing.
  - `tone_band_blocks` = 0 on case B seed 1: v1.65 speaks through the whole 100-20 ft band at 3750 ft/min, which leaves no word-free 10 ms block to judge the tone in. `tone_band_silent` is 0 in every run, so the tone was never missing when due.
- **Both builds**
  - `other_words` = 1 on seed 3: the boot voice (finding 2).
  - `touchdowns` = 4 on case B seed 1: the go-around touch (finding 3).

No line was changed to make a run pass.

## Files

| File | What |
|---|---|
| `rungs.md`, `rungs.csv` | every rung of every approach of every run: heard at N ft, late by N ft (with when it fired and what it queued behind), skipped (with the logged reason), or missing (with the firmware's recorder state) |
| `graphs/<run>.graph.json`, `graphs/<run>.csv` | per run: true AGL, the firmware's own AGL (flight-recorder DECISION records), and an event for every word heard, every skip and every missing rung. Each is tagged to its run, scenario, seed and card T3 |
| `audio/<run>_ap<k>.wav` | seed 1's approaches as the pilot hears them (DAC output, the firmware's stereo pan), from 3 s before the first rung to 4 s after the last |
| `audio_index.csv` | every audio file with bytes, length and sha256, including the whole-flight WAVs and seeds 2-3 |
| `runs.csv` | verdict, failing lines and trace hash per run |
| `runs_index.csv` | run to build, case, surface, seed and the firmware's own version string |

The whole-flight WAVs (about 83 MB each, 24 of them) and every approach excerpt of seeds 2-3 stay in `.tmp/twin_sortie/2026-12-16/wav/`, as the results tree's rule for bulky output says. They are tagged to card T3, and `audio_index.csv` lists them with their hashes.
