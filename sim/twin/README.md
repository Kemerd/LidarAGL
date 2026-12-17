# sim/twin: LidarAGL flown on its own firmware

The `agl` plant flies the unmodified LidarAGL firmware (v1.66 from `dev`) on the deterministic firmware host
(`sim/twin/plant/fwhost`, T1) through named flights, and judges what comes out of the audio DAC against the true
height. Two builds of the same firmware are flown: `sleep0` (the default, `SLEEP_MODE_ENABLE=0`, D-070) and `sleep1`
(`SLEEP_MODE_ENABLE=1`, the second variant).

```
sim/twin/agl/
  params/agl.txt, agl_sleep1.txt   the two builds; both include agl_common.txt (every number with its source)
  plant/                           aircraft.c (phase program), sf30_wire.c (sensor and line faults), plant.c (world),
                                   judge.c (listens to the DAC), verdict.c (the acceptance lines)
  fwdll/                           the two firmware builds as DLLs the plant loads (agl_fw_sleep0/1.dll)
  scenarios/catalogue.json         THE catalogue: edit it (or tools/make_catalogue.py), never the .scn files
  tools/make_catalogue.py          writes catalogue.json; `nihil scenarios generate` writes the .scn and MATRIX.txt
  tools/run_catalogue.py           runs every scenario x seed, in parallel, and writes results.json / results.md
  tools/compare_catalogue.py       a run's results.json against the last tracked runs.csv: the new runs.csv, compare.md
                                   (pass counts, changed verdicts, trace hashes); exit 2 if a trace hash moved or a
                                   run is in only one of the two
  tools/test_compare_catalogue.py  self-check of compare_catalogue.py on synthetic inputs (8 checks)
  params/agl_v165.txt              v1.65 AS FLOWN: the sources at tag pre-nihil, built unedited (agl_fw_v165_sleep0.dll)
  sortie/scenarios/catalogue.json  the T3 sortie (tools/make_sortie.py): one Glasair III flight, v1.66 and v1.65
  sortie/params/                   the sortie's params: each includes the matching file in params/
  tools/sortie_report.py           a sortie run folder -> graphs, per-approach rung tables, approach audio
sim/rigs/agl.json, agl_sleep1.json        the two rigs (plant agl, 19 scenarios each)
sim/sessions/agl_nominal_flare*.json      a session per build for the viewer
.nihil/extensions/agl-catalogue/          the CI tests extension (group twin_agl)
```

## Run it

Build the plant (also builds both firmware DLLs):

```
nihil --project <worktree> build module --cc clang
```

One scenario, one seed (the output folder must exist):

```
.nihil\build\module\hil_twin_agl.exe sim/twin/agl/params/agl.txt sim/twin/agl/scenarios/nominal_flare.scn --seed 1 --out <dir>
```

It writes `<scenario>_s<seed>.csv` (the trace, 100 ms rows), `.json` (verdict, every acceptance line with its value),
`.agl.json` (every word heard with its true height, every rung crossing and its outcome, boots, outages, tone failures,
the host counters and the light-sleep vetoes), `.console.txt` (all firmware console text, at virtual time). With
`recorder.wav 1` it also writes `.wav`, the box's audio as the pilot hears it; with `recorder.dump 1`, `.flightlog.bin`,
the flight recorder partition, which `tools/flightlog/flightlog.py decode <file> --sessions 0` reads.

All scenarios, seeds 1-3, both builds (about 30 s on 8 workers):

```
python -I sim/twin/agl/tools/run_catalogue.py --build [--only <regex>] [--seeds 1,2,3] [--jobs 8] [--out <dir>]
```

or through CI: `nihil gate ci --group twin_agl`. A run that has not finished in 120 s plus its flight time is
stopped and recorded as `HANG`.

After a judge change, prove the flights did not move and see what the verdicts did, against the last tracked result:

```
python -I sim/twin/agl/tools/compare_catalogue.py --new <run dir>/results.json --prev docs/data/twin_catalogue/<latest>/runs.csv --out <dir>
```

## The sortie (v1.65 as flown against v1.66)

`plant.cmake` stages the firmware at git tag `pre-nihil` (v1.65, the old layout: `main/` and `assets/` at the root)
together with this tree's firmware host into `<build>/agl_v165_tree` by `git archive`, builds it there as a separate
CMake project and wraps it as `agl_fw_v165_sleep0.dll`; `fw.image = 1` loads it. No source file is edited: the staged
files are the tag's blobs. The sortie flies both builds over the same flight:

```
python -I sim/twin/agl/tools/make_sortie.py
nihil scenarios generate sim/twin/agl/sortie/scenarios/catalogue.json
python -I sim/twin/agl/tools/run_catalogue.py --folder sim/twin/agl/sortie --out <run dir> --jobs 8
python -I sim/twin/agl/tools/sortie_report.py --run <run dir> --out <results dir> --wav-dir <folder outside the repo>
```

The sortie has no rig: a rig reads only the plant's own `scenarios/` folder.

## Seeds

Each seed flies the same flight with the same random streams. Every unsourced number is written as `low nominal high`
in `agl_common.txt`: seed 1 flies the low value, seed 2 the nominal, seed 3 the high. A failure on one seed only is
tied to the parameter that seed changes; that parameter is a bench item (table below).

## The acceptance lines

Each scenario carries its lines in its `.scn` header with their source. The common ones:

| Line | What it means | Source |
|---|---|---|
| `rungs_late == 0` | every spoken rung starts on time: no earlier than the lead window, no later than T_late after the crossing | D-069; CALLOUT_LEAD_S, CALLOUT_LEAD_MAX_FT (config.h); T_late = 2 x POLL_MS_ARMED + 20 ms tick + one I2S buffer = 135 ms (T1) |
| `rungs_phantom == 0` | no word without a true crossing of its rung | D-003 |
| `callouts_on_ground == 0` | no callout on the ground | LidarAGL_SPEC 6.2 |
| `rungs_missed == 0` | an owed rung is skipped only when it could not start on time or would make the next lower rung late (judged on the true deadline and on a constant sink from the moment its window opened, whichever is earlier; a word decided then reaches the DAC no sooner than the box's own decide-to-DAC latency, measured on the same run from its "callout N ft" console lines and the words heard, smallest value seen: metrics `decide_to_dac_ms` and `decide_to_dac_n`). "Late" for the next lower rung is the firmware's own rule: its word would be heard more than the owner's late-rung tolerance below it (5 ft for the low rungs), i.e. it would start more than CALLOUT_LATE_TOL_* / sink after the rung comes due at its lead-compensated height | D-069; D-082; CALLOUT_LATE_TOL_* (config.h) |
| `ten_not_on_time == 0` | "ten" is always on time | D-069 |
| `other_words == 0` | gear check and positive rate are off by default, so no other voice clip | config defaults |
| `unidentified_sounds == 0` | every sound is one of the box's own clips | callouts.c |
| `alerts_missed == 0`, `alerts_false == 0`, `alerts_mistimed == 0` | the sensor chirp comes after a real outage of LOST_SIGNAL_MUTE_MS above the tone band, within its window, and never without one | app_main.c sensor alert |
| `tone_band_silent`, `tone_parked_audible`, `tone_blind_audible`, `tone_pitch_out` (all `== 0`) | the tone sounds in the band, is silent parked and on stale data, and its pitch is inside F_AT_TONE_START..F_AT_GROUND | LidarAGL_SPEC 6.2/7.3, config.h |
| `flog_boots_missing == 0`, `flog_callouts_missing == 0` | the recorder holds every boot and every spoken callout | flightlog.c |
| `detector_mismatch <= 0` | the words the judge heard are the callouts the recorder says audio started | cross-check of the judge |
| `wdt_trips == 0`, `panics == 0` | no watchdog, no panic | v1.61 |
| `frame_errors_unseen == 0` | a framing error on the line reaches the driver as UART_FRAME_ERR | sf30c.c, v1.59 |
| `light_sleeps >= 1` (sleep1, scenarios that pass through CRUISE or GROUND) | a sleep-on build sleeps | config.h SLEEP_MODE_ENABLE, app_main.c sleep policy |

## What each scenario proves

| Scenario | It shows |
|---|---|
| `nominal_flare` | the 2000 ft/min Glasair III final calls every rung from 200 down on time |
| `steep_3750` | gear-down idle (3500-4000 ft/min): D-069 skips only what must be skipped, "ten" on time |
| `descent_6000` | the 6000 ft/min case arrested at the acceleration limit |
| `grass_approach` | returns from ~250 ft only: the re-acquire on final and the rungs below it |
| `go_around_40` | the ladder re-arms on the climb and the second approach calls again |
| `touch_and_go` | the short roll keeps the ladder armed; the climb re-arms it |
| `taxi_3min` | the v1.59 taxi phantom: garbage on the line while taxiing, no word, no tone |
| `lost_150_2s` | a 2 s loss at 150 ft: no wrong number, the chirp in its window if it comes, the rungs after |
| `lost_whole_approach`, `_230` | no return all approach (lost value 16000, and the product guide's 230): silence, no number, no tone |
| `stuck_pattern` | a self-consistent stuck distance in cruise: no number, no tone, normal approach after |
| `unplug_200` | the sensor cable opens at 200 ft: chirp, then nothing |
| `garbage_cruise`, `garbage_approach`, `garbage_parked` | garbage on the line in each phase: no word from garbage |
| `brownout_150` | a brown-out reset at 150 ft: back armed, calls what it crosses, the recorder holds both boots |
| `brownout_x3_20s` | three resets in 14 s on final |
| `power_at_100` | power applied at 100 ft in the descent: boots armed and calls what it crosses |
| `long_run` | a whole sortie with 20 min above the sensor's reach |

Each has a `_sleep1` twin flown on the sleep-on build.

## Parameters

Sourced numbers (cited beside each in `agl_common.txt`): the SF30/C rate 78/s, baud 460800, accuracy +-5 cm, rated
range 100 m (328 ft), lost-signal value 16000, the "erroneous values before lost signal" behaviour, grass returns from
~250 ft, the Glasair III sink rates (2000, 3500-4000, 6000 ft/min), the firmware's own ticks, poll periods and I2S
buffers. The supply is the planned filtered USB 5 V (D-065): a brown-out is commanded as a reset at a time; no rail
waveform is modelled here.

Unsourced numbers, flown at three values each. Every one is an open bench item:

| Parameter | Low / nominal / high | What would settle it | Scenarios it decides |
|---|---|---|---|
| `ac.accel_fps2` | 16 / 24 / 32 ft/s^2 | the Glasair III's vertical acceleration in a round-out and go-around (flight data) | all approaches |
| `ac.td_fpm` | 60 / 180 / 300 ft/min | touchdown sink in a flared landing (flight data) | all landings |
| `ac.climb_fpm` | 1000 / 1500 / 2000 ft/min | the Glasair III's climb rate at Vy (the profile gives the speed only; flight data) | the T3 sortie's climbs |
| `sensor.lost_confirm_n` | 1 / 3 / 250 | the fitted unit's "Lost signal confirmations" (LightWare Studio, B-LID-01) | lost-signal cases |
| `sensor.lost_cm` | 16000 (230 flown separately) | which value the fitted SF30/C sends on lost signal (B-LID-02) | `lost_whole_approach_230` |
| `sensor.err_lo_cm`..`err_hi_cm` | 0..10000 cm | the distribution of the erroneous values before the lost-signal value | lost-signal cases |
| `sensor.ragged_ft` | 0 / 20 / 40 ft | how wide the band below the reach is where returns thin out (bench, over grass and concrete) | `grass_approach`, every climb and descent through the reach |
| `sensor.startup_s` | 0.1 / 1.0 / 3.0 s | the SF30/C's silence after power is applied (SOURCES A3: not found) | every boot; all seed-3 `other_words` failures |
| `garbage.pairs_hz`, `garbage.corrupt_p`, `garbage.frame_err_p` | 5/20/78 Hz, 0.01/0.05/0.2, 0/0.5/1 | what the line actually carries when it is noisy (scope on the UART in the aircraft) | garbage and taxi cases |
| `sleep.corrupt_p` | 0 / 0.02 / 0.1 | bytes corrupted by a light-sleep wake edge | sleep1 builds |
| `brownout.sensor_restart` | 0 / 1 / 1 | whether the SF30/C restarts in a dip that resets the ESP32-S3 | `brownout_*` |
| `sensor.mount_ft` | 3.0 ft | the measured belly height of the sensor (MOUNT_OFFSET_FALLBACK_FT stands in) | every height |
