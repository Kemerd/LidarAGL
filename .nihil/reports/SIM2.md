# SIM2: the twin flies a 3-D flight (permanent)

Landed on dev at d6a5404 with WHY1. Files: sim/twin/agl/plant/geometry.c/.h, plant.c/.h, sf30_wire.c/.h, verdict.c, plant.cmake, params/agl_common.txt, plant/tests/test_geometry.c, sim/twin/agl/realistic/ (tools/make_realistic.py), sim/twin/README.md "The 3-D flight (card SIM2)".

- Kinematics: groundspeed from PROFILE speeds (final 84, pattern 110, Vy 113 kt) less headwind (NO SOURCE -10/0/15 kt); x from each final's planned touchdown point.
- Attitude: pitch = flight-path angle + AoA (NO SOURCE 3/6/9 deg, scaled (84/V)^2) + turbulence; bank in the turn to final (NO SOURCE 15/25/35 deg, roll-out 300/500/700 ft, 5/10/15 deg/s); attitude turbulence and smooth vertical gusts on the truth (NO SOURCE triples).
- Beam on the airframe (mount pitch/roll NO SOURCE -5/0/5, 0/3/6 deg; CAD: housing axis perpendicular to the skin, window tilted 7.0 deg), ray cast to terrain features (block, canopy with gaps, rolling, step, dark), reach x sqrt(reflectance x cos incidence) (Lambert, REF-001 p8).
- Faults: I2S clock (mute + recover_ms NO SOURCE 1/20/100) and data (garble) per REF-005 p15/p28/p33; random airborne brown-outs; housing scatter; saved settings seeded into NVS (cfg.posrate/audio_mode/start_alt_ft/gear_check_ft).
- Off by default: T2 catalogue 114/114 trace hashes identical to docs/data/twin_catalogue/2026-12-17_v1.68 (verdicts unchanged); T3 sortie v1.65 12/12 identical (tree rows differ only by v1.67 -> v1.68 firmware).
- Self-check: .nihil/build/module/test_agl_geometry.exe 26/26 (slant = h/cos, spot position, mount + attitude, terrain lookup, face incidence, canopy).
- Realistic family: 15 scenarios x 2 builds x 3 seeds = 90 runs (realistic_summary.csv): no silent approach on either build; v1.65 alarms on every climb.
- Not modelled: yaw / cross-track terrain, terrain off the approach path, sensor offset from the wheels with pitch, the aircraft's response to gusts, the panel after the DAC.
