# WHY1: why the flown v1.65 approaches were silent

Landed on dev at d6a5404 (twin at b90f293-rebased, results in docs/data/silent_approach/2026-12-17/, State CURRENT). No firmware change.

## Ranked conclusion
1. Go-around "odd word" = v1.65's own sensor alarm (calibration_error.pcm, 1.05 s speech) on EVERY climb through the reach: every v1.65 run, at 339-376 ft true (why_base s1-3 ALERT@354/372/359; all 45 realistic v1.65 runs). v1.68: none (D-075).
2. "Positive rate" on a go-around: reproduced only with posrate saved ON + the sensor sending 230 cm out of range (REF-001 p31, B-LID-02) or any out-of-range reading above the lens floor: re-anchor at 4.5 ft AGL after each climb arms the detector; GA climb says it at 95-139 ft. 3/3 seeds in 7 flight shapes incl. T3 sortie A/B; v1.68 0 of 39. Approaches still speak (47 numbers / 9 approaches).
3. Silent approaches: (a) the GMA 245 muting MUSIC (alert mute default ON, REF-010 p2-10 §2.9.4; no MUSIC in PILOT/CREW isolation by default §2.9.3; TAWS SINK RATE on 2000 fpm finals per the owner's config.h note) or an audio-lead fault: not in the twin, recorder healthy; (b) saved tone-only mode: 9/9 silent both builds; (c) reach <= 60 ft: 9/9 silent (100 ft: 3/9); (d) start-alt 10 ft. Not reproduced: mount angle / pitch / AoA / bank / turbulence / gusts / wind / 140 kt / terrain (0 silent in 45 v1.65 realistic runs), sinks 1000-3750, 20 min cruise, garbage, byte loss, 1-8 brown-outs.

## Evidence (runs in why_runs.csv, decoded in recorder_evidence.txt)
- why_posrate_lost_230_v165 s2: raw.csv 230 x 25451 samples; "re-anchored at 4.5 ft AGL" after each climb, "re-anchored at ~305 ft" each final; positive rate at 52.7 s (take-off), 190.0 s (TG), 319.4 s @119 ft (go-around).
- why_cfg_tone_only_v165 s2: "I2S up ... callouts=0 tone=1", 19 rungs FIRED, all NOT PLAYED.
- why_reach_60_v165 s2: ladder armed: no, 0 rungs.
- why_brownout_150_v165 s3: session 2 reset reason BROWNOUT, SENSOR SILENT + calibration error, initial state 0, re-armed, 10 rungs fired.
- v1.68 finding: why_garbage_pattern seed 3 loses all 3 approaches on v1.68 (v1.65 speaks).

## Recorder signatures for the owner's pull
README "Recorder checklist": sessions/reset reasons; boot lines (callouts=0, cap, positive-rate ON/OFF); FIRED + PLAYED on approaches (-> panel/audio path); armed: no (-> reach); raw.csv value at altitude (16000 vs 230); re-anchor at 4.5 ft and posrate on the GA climb (-> 230); ALERT_START on climbs (-> the odd word). B-LID-02 ground test: laser at open sky, read raw.csv.

## Commands
nihil --project <wt> build module --cc clang; python -I sim/twin/agl/tools/make_why.py; nihil scenarios generate sim/twin/agl/why/scenarios/catalogue.json; python -I sim/twin/agl/tools/run_catalogue.py --folder sim/twin/agl/why --out .nihil/build/scenario-runs/agl/why1_why --jobs 8; python -I sim/twin/agl/tools/why_report.py --run <dir> --out <dir>; python -I tools/flightlog/flightlog.py decode <run>.flightlog.bin --sessions 0.

## Robustness changes (not implemented)
range_filter.c rf_push_cm: treat 230 (or the learned out-of-range value) / readings below ground_ref+margin while armed as no return; state_machine.c: arm posrate only from a ground reached by tracked motion (park_ok), never from sm_reanchor; app_main.c: announce a non-default saved mode at power-up.
