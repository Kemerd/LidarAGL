# T4: the Glasair III sortie re-flown on v1.67, against v1.65 as flown

| | |
|---|---|
| What it is | The T3 sortie (`docs/data/twin_sortie/2026-12-16/`, the same flight, matrix and tools) re-flown with dev's v1.67 in place of v1.66, against v1.65 as flown. Light sleep off in both builds. Cases A and B, concrete and grass, seeds 1-3: 24 runs |
| Command | `python -I sim/twin/agl/tools/run_catalogue.py --folder sim/twin/agl/sortie --out .nihil/build/scenario-runs/sortie/t4_run1 --jobs 8`, then `python -I sim/twin/agl/tools/sortie_report.py --run .nihil/build/scenario-runs/sortie/t4_run1 --out docs/data/twin_sortie/2026-12-17_v1.67 --wav-dir .tmp/twin_sortie/2026-12-17_v1.67/wav` |
| Branch and commit | `swarm/twin`, the commit that adds this folder (dev `614c62c` merged: v1.67, FW3) |
| Date | 2026-12-17 |
| State | CURRENT |
| How to reproduce | `nihil --project <worktree> build module --cc clang`, then the two commands above. A second run (`t4_run2`) gave the same 24 trace hashes. The 12 v1.65 traces are byte-identical to T3's |

## Firmware

Every run's `.agl.json` records the firmware's own `FIRMWARE_VERSION`: "v1.67" in all 12 runs of this tree's image, "v1.65" in all 12 of the tag `pre-nihil` image (`runs_index.csv`, column `fw_version`).

## Judge change since T3

Since T3, the judge's skip test also counts the box's decide-to-DAC latency, measured on each run from the firmware's own output; see `docs/data/twin_catalogue/2026-12-17_v1.67/README.md`. Measured per run: 0.083-0.096 s (`runs_index.csv`). On this sortie it changes no rung outcome in either build.

Since T4, the judge counts a lower rung late by the owner's 5 ft rule (D-082; `docs/data/twin_catalogue/2026-12-17_v1.67_d082/README.md`). The sortie was flown again with that judge (`swarm/t5`, `--out .nihil/build/scenario-runs/sortie/t5_d082`): the 24 trace hashes, verdicts and failing lines are identical to this folder's `runs.csv` (10/24 pass), so the tables here stand.

## Findings

**1. Climb alarm: 0 per sortie on v1.67.**

| Build | In-flight sensor alarms per sortie | Heights |
|---|---|---|
| v1.65 as flown (this run) | 4 in every one of the 12 runs | 348-375 ft over concrete, 273-304 ft over grass |
| v1.66 (T3) | 4 in every one of the 12 runs | the same |
| v1.67 | 0 in every one of the 12 runs | none |

Column `alerts_in_air` of `runs_index.csv`.

**2. Seed-3 ramp boot: no "please reset" on v1.67.**
- Seed 3 flies the high corner of `sensor.startup_s`: 3.0 s, NO SOURCE, longer than the box's 1 s ground fill. The SF30/C is still silent when the fill ends.
- **v1.65:** the boot chirp twice, then "please reset unit on the ground" (3.9 s). The judge counts it as `other_words` = 1.
- **v1.67:** one alert chirp at 1.83 s, then nothing. Its console reads:
  - `SENSOR SILENT at boot: no LiDAR data during the ground fill`;
  - `no stored ground and no reading; using 3.00 ft ground ref, not persisted, nothing spoken (D-076)`.
- `other_words` = 0 on v1.67. The one chirp is the silent-sensor alert, and the judge does not count it as a false alert (`alerts_false` = 0).

**3. Rungs. v1.67 says exactly what v1.66 said in T3: all 346 rung outcomes are the same** (seed 3 shifts by about 20 ms with the new boot path).

The table covers the three approaches that end on the runway, both surfaces, seeds 1-3: 18 per case. Heights are the true wheel height at the word's start.

| Case | Rung | v1.65 as flown | v1.67 |
|---|---|---|---|
| A, 2000 ft/min | 300 | at 293-294 ft where owed (6); not owed 12 | the same |
| A | 200 / 100 / 50 | at 203-204 / 103-104 / 53-54 ft | the same |
| A | 40 | at 36 ft | skipped (18): "voice busy, it would start late" |
| A | 30 | dropped by the audio task (18), recorder `CALLOUT_STALE_SKIPPED`, no console line | at 33-34 ft |
| A | 20 | at 18-19 ft | skipped (18): "10 ft would be late" |
| A | 10 | late (18): at 2.8-6.0 ft, 0.11-0.75 s before touchdown | **at 12.9-13.9 ft, 0.50-1.14 s before touchdown** (18, on time) |
| B, 3750 ft/min | 300 | at 295-296 ft where owed (4); not owed 14 | the same |
| B | 200 / 100 | at 183-206 / 104-107 ft (200 not owed in 2) | the same |
| B | 50 | at 49-52 ft | skipped (15); at 51 ft (3) |
| B | 40 | dropped (18), stale skip | at 45-47 ft (15); skipped (3) |
| B | 30 | dropped (18), stale skip | skipped (18): "voice busy, it would start late" |
| B | 20 | at 17-20 ft | skipped (18): "10 ft would be late" |
| B | 10 | on the runway (18): starts after touchdown | **at 12.3-16.4 ft, 0.22-0.32 s before touchdown** (18, on time) |

The go-around approach:
- Case A: 300 (where owed), 200 and 100 on time in both builds.
- Case B: the sink carries the aircraft below 100 ft on every seed (T3 finding 3): to the runway on seed 1, 19 ft on seed 2, 39 ft on seed 3. Below 100 ft v1.67 says, on both surfaces:
  - seed 1: 50, 30, ten (skips 40 and 20, logged);
  - seed 2: 50, 30, 20 (skips 40, logged);
  - seed 3: 50, 40.
  - The logged reasons are in `rungs.md`.

**No owed rung is missing in either build.** Every unheard 300 or 200 is "not owed": the sensor could not see the surface, and the firmware's record shows its tracker LOST.

## Acceptance lines (`runs.csv`)

| Build | Pass | Red lines and cause |
|---|---|---|
| v1.67 | 10 of 12 | `touchdowns` = 4 on case B seed 1 (both surfaces): the go-around from 100 ft at 3750 ft/min with the 16 ft/s² acceleration corner touches the runway (T3 finding 3; the plant's physics, not the firmware) |
| v1.65 | 0 of 12 | unchanged from T3: the stale skip (`rungs_missed`), the late ten (`rungs_late`, `ten_not_on_time`), ten on the runway in case B (`callouts_on_ground`), the seed-3 boot voice (`other_words`), and on case B seed 1 the go-around touch and no word-free tone block (`tone_band_blocks`) |

No line was changed. The flare question from T3 (finding 4: the profile's 20 ft flare cannot arrest 3750 ft/min) stands as before.

## Files

| File | What |
|---|---|
| `rungs.md`, `rungs.csv` | every rung of every approach: heard (true height, and for heard words the time to the next touchdown), late by N ft, skipped (logged reason), or missing (recorder state) |
| `graphs/<run>.graph.json`, `.csv` | per run: true AGL, the firmware's own AGL (recorder DECISION records), every word, skip and missing rung as events. Tagged to run, scenario, seed and card T4 |
| `audio/<run>_ap<k>.wav` | seed 1's approaches as heard, 3 s before the first rung to 4 s after the last |
| `audio_index.csv` | every audio file (whole flights and seeds 2-3 in `.tmp/twin_sortie/2026-12-17_v1.67/wav/`) with bytes, length and sha256 |
| `runs.csv` | verdict, failing lines and trace hash per run |
| `runs_index.csv` | per run: build, firmware version, in-air and ground alerts with heights, non-rung words, measured decide-to-DAC latency |
