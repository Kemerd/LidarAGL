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
  plant/geometry.c, geometry.h     the 3-D beam (card SIM2): attitude + mount -> beam, ray cast to the terrain, Lambert
  plant/tests/test_geometry.c      self-check of the geometry (built with the module: test_agl_geometry.exe)
  realistic/                       "realistic approaches" (tools/make_realistic.py): the 3-D flight over terrain,
                                   both builds (this tree, v1.65 as flown); params/ includes the shared files
  why/                             card WHY1's hypotheses (tools/make_why.py): the silent approaches of the flown v1.65
  tools/why_report.py              a run folder -> per-approach numbers, per-climb words, alerts (runs.csv, summary.csv)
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

`plant.cmake` stages the firmware at git tag `pre-nihil` (v1.65, the old layout: `main/`, `assets/` and
`partitions.csv` at the root) into `<build>/agl_v165_tree` by `git archive`, builds this tree's firmware host on it as a
separate CMake project (`-DFWH_FW_DIR`) and wraps it as `agl_fw_v165_sleep0.dll`; `fw.image = 1` loads it. No source
file is edited: the staged files are the tag's blobs. The host reads the staged `partitions.csv`, so v1.65 runs on its
own single-app table with no updater in front of it, while this tree's builds run on the v1.70 table (updater in
`factory`, flight program in `ota_0`, `otadata`). The sortie flies both builds over the same flight:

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
| `geo.wind_kt` | -10 / 0 / 15 kt | the headwind component on the owner's finals (- = tailwind) | `realistic/`, `why_real_*` |
| `geo.aoa_deg` | 3 / 6 / 9 deg | the Glasair III's angle of attack on final at 84 kt (no source has it) | every 3-D flight |
| `geo.mount_pitch_deg`, `geo.mount_roll_deg` | -5 / 0 / 5, 0 / 3 / 6 deg | the skin's slope at the housing's hole and the wing's incidence (the housing axis is perpendicular to the skin) | every 3-D flight |
| `geo.bank_deg`, `geo.turn_end_ft`, `geo.roll_dps` | 15 / 25 / 35 deg, 300 / 500 / 700 ft, 5 / 10 / 15 deg/s | how the owner flies the turn to final | every 3-D flight |
| `geo.turb_deg`, `geo.turb_tau_s`, `geo.gust_ft`, `geo.gust_tau_s` | 0 / 1.5 / 3 deg, 0.5 / 1 / 2 s, 0 / 1.5 / 3 ft, 1 / 2 / 4 s | turbulence on the owner's approaches (flight data: an IMU log) | every 3-D flight |
| `audio.recover_ms` | 1 / 20 / 100 ms | the PCM5102A's power-up sequence after a clock fault ([REF-005] p33 says it runs, not how long) | `audio.fault_kind 1` |

## v1.70: the USB-drive updater in front of the flight program (D-089)

This tree's firmware runs from `ota_0` behind the updater in `factory` (`firmware/esp32s3_lidaragl_updater/DESIGN.md`).
The firmware host models the bootloader, the updater (its own decision code) and the OTA calls the flight program
makes (`plant/fwhost/README.md`, "The partition table and the boot chain"); v1.65 as flown keeps its single-app table
and has none of it.

**Time from a reset to the program.** The host's pre-`app_main` boot (ROM, bootloader, startup) costs zero time on
every image (fwhost README, deviation 4): a reset starts `app_main` at once and the firmware's own startup takes it to
its "running" line (1.82 s in the default build at seeds 1-2). On v1.70 a chip power-on adds the updater's time before
that, `fw.updater_poweron_s` (agl_common.txt, nominal 1.1 s from DESIGN.md: the USB attach window of USB 2.0 7.1.7.3
plus 100 ms). Not in it, and an open bench item: the updater's own image load and startup and the second bootloader
pass. A reset that is not a power-on, of a confirmed image, goes straight to `ota_0` and costs nothing more.

**Which supply events are which on the ESP32-S3.** The `brownout_*` scenarios and `vib.brownout_hz` are the brown-out
DETECTOR's reset: with `CONFIG_ESP_BROWNOUT_USE_INTR=y` (flown configuration) its interrupt sets the BROWNOUT hint and
calls `esp_rom_software_reset_system()` (`esp_hw_support/power_supply/brownout.c`): ROM reason 0x03, ESP_RST_BROWNOUT,
RTC memory kept. Not a power-on, so on v1.70 no updater runs and nothing is added. A dip that takes the chip below its
power-on reset, or a full loss, gives ROM reason 0x01 (CHIP_POWER_ON, the same code as CHIP_BROWN_OUT on this chip),
ESP_RST_POWERON, and the updater runs first. `power_at_100` is a power-on too. The `power_cut_*` scenarios
(`fault.power_cut_at_ft`, `fault.power_cut_s`: the box and the sensor lose power, the host runs on with nothing in it,
then a power-on) are that case, each flown three ways: v1.70 as configured, v1.70 with `updater.poweron_s 0`
(`_noupd`: the same firmware without the look for a drive, so the difference is the updater alone) and v1.65 as flown
(`_v165`, no updater; its other faults, the dropped low rungs of the twin findings, show up there too).

Other keys: `ota.state` (ota_0's otadata state at the first power-up: a fresh install is 0, NEW),
`fault.otadata_fail_ops` (the flight program's next N otadata writes fail). Metrics: `power_cuts`, `updater_runs`,
`updater_s`, `ota_confirms`, `ota_state_end`, `flog_boot_reason_wrong` (the recorder's BOOT reason against the reset
that started each boot).

## The 3-D flight (card SIM2)

The original sensor model is a vertical beam over one flat floor: range = wheel height + mount. Real flight is not
that, so the plant can fly the beam in three dimensions instead. A scenario switches it on with `geo.enable 1` (before
the first step). Off, nothing below is read and every run is the original model: the catalogue's and the sortie's
trace hashes did not move when it was added (`docs/data/silent_approach/2026-12-17/compare_*`).

What it models (`plant/geometry.c`, `plant/plant.c` "The flight in three dimensions"):

| Piece | Model | Source |
|---|---|---|
| Along-track motion | groundspeed = the phase's airspeed less the headwind (final and climbs fly into the wind, the level legs take the airspeed); a final starts its position at the planned touchdown point's distance (the straight path at the phase's sink), so terrain features sit at the same place before the runway on every approach; the spot does not move on the ground | airspeeds `geo.final_kt` 84, `geo.pattern_kt` 110, `geo.climb_kt` 113: docs/aircraft/GLASAIR_III_PROFILE.md (D-073); wind NO SOURCE |
| Pitch | flight-path angle (true vertical speed over the airspeed) + angle of attack + turbulence; the angle of attack scales from the final's with (84 / V)^2; level on the ground. So the airframe is nose-down on a 2000 ft/min final (path about -13 deg) and rotates nose-up through the flare and the go-around | lift L = 1/2 rho V^2 S C_L at constant weight, C_L linear in AoA (derived); AoA NO SOURCE |
| Bank | rolled into `geo.bank_deg` while descending above `geo.turn_end_ft`, wings level otherwise, at `geo.roll_dps` | NO SOURCE |
| Turbulence | pitch and roll: two first-order random processes (`geo.turb_deg`, `geo.turb_tau_s`); vertical gusts: a displacement of the flight path (`geo.gust_ft`, `geo.gust_tau_s`; a first-order random process smoothed by a lag of the same time constant, so the path's vertical speed stays bounded) added to the TRUE height (the judge sees it too), faded out below 20 ft and absent on the ground; the pitch takes the phase program's vertical speed, not the gust's | NO SOURCE |
| The beam | down the housing axis, tilted in the airframe by `geo.mount_pitch_deg` (forward +) and `geo.mount_roll_deg` (right +); a right bank turns the belly, and the beam, to the left | the housing axis is perpendicular to the skin it clamps (cad/lidaragl_housing, card WHY1); the tilts NO SOURCE |
| Range | the slant range along the beam to the terrain (a ray march and bisection): h / cos(tilt) over flat ground. The firmware does no tilt correction (AGL = range - ground reference), so a tilted beam reads HIGH and the callouts come late in true height | geometry |
| Reach | the rated reach x sqrt(reflectance x cos incidence): Lambert's cosine law in the lidar range equation, P ~ rho cos(i) / R^2 | [REF-001] p8 (100 m on 70 % albedo); Lambert (derived) |
| Terrain | flat runway-level ground plus up to four features under the approach, `terrain.f<N>.kind/x0/x1/h/a/p` (x in ft from the planned touchdown point, negative before it): 1 block (a berm, a fence, a solid tree line), 2 canopy (top h, depth a, a gap to the ground with chance p; last-return mode sees through foliage, [REF-001] p22), 3 rolling (amplitude h, wavelength a), 4 step (the ground h ft up or down), 5 dark (reflectance p) | every height and position NO SOURCE (make_realistic.py TERRAINS) |

Faults from vibration (each off until a scenario sets it):

| Key | Model | Source |
|---|---|---|
| `audio.fault_kind` 1, `audio.good_mean_s`, `audio.bad_mean_s` | an intermittent I2S clock (BCK/LRCK): a two-state process (good, broken) with exponential holding times; while broken and for `audio.recover_ms` after, the DAC's output is bipolar zero | [REF-005] p15 9.3.2.1 (LRCK/BCK invalid > 4 LRCK: outputs forced to bipolar zero until resync), p28 11.2 (clock error: attenuate, then hard mute), p33 11.5.2 (clock error or halt: standby; power-up sequence when the clocks return); the rates NO SOURCE |
| `audio.fault_kind` 2 | an intermittent I2S data line (DIN): the clocks run, every sample played while broken is garbled | the rates NO SOURCE |
| `vib.brownout_hz` | brown-out resets at random while airborne (a loose supply lead) | NO SOURCE |
| `fault.byte_loss`, `fault.garbage` (existing) | bytes lost or corrupted on the sensor line | the T2 catalogue's line faults |
| `window.echo_p`, `window.echo_cm`, `window.echo_first` | the housing's diffuse scatter read as a distance when the ground gives no return (last-return mode), or also over a ground farther than 5 m (first-return mode) | [REF-001] p22 (window reflections, first/last pulse, 5 m separation), p19 (a recess: false short readings); the housing tilts its window 7.0 deg so the mirror reflection misses the receiver (cad/lidaragl_housing) |
| `cfg.posrate`, `cfg.audio_mode`, `cfg.start_alt_ft`, `cfg.gear_check_ft` | the pilot's saved settings written into the NVS the ramp boot leaves (config.h NVS_KEY_*, the same keys in v1.65 and this tree) | config.h |

What the 3-D flight does not model: yaw and the cross-track offset of the spot (the terrain varies along the track
only), the sensor's position on the airframe relative to the wheels as the airframe pitches, terrain off the approach
path (the climbs and the pattern fly over flat ground), the wind's change with height, the aircraft's own response to
a gust (the gust moves the path, the phase program does not react).

Run the realistic family (both builds, seeds 1-3) and the geometry self-check:

```
python -I sim/twin/agl/tools/make_realistic.py
nihil scenarios generate sim/twin/agl/realistic/scenarios/catalogue.json
python -I sim/twin/agl/tools/run_catalogue.py --folder sim/twin/agl/realistic --out <run dir> --jobs 8
python -I sim/twin/agl/tools/why_report.py --run <run dir> --out <results dir>
.nihil\build\module\test_agl_geometry.exe
```
Each run of a 3-D flight also writes `<stem>.geo.csv` beside its trace (every 100 ms: true height, along-track
position, pitch, roll, bank, slant range, reach, whether the beam met the terrain, the spot's position, the gust); it
is not part of the trace or its hash.
