# docs/data: citable results

Results go to docs, caches go to `.tmp/`. Anything another agent or the owner will cite later (summary JSON / CSV, result
tables, verdicts, reports, render stills, small proof logs) lives here under `docs/data/<topic>/<date>/`. Fit and clash
decision images live in `docs/cad_decisions/<date>/<topic>/`.

Every topic folder has a `README.md` with:

| Field | Example |
|---|---|
| What it is | thermal soak of the motor driver at 2 A, 30 min |
| Command | `nihil sim run sim/sessions/driver_soak.json --seed 1` or the exact command line |
| Branch and commit | `swarm/thermal` at `1a2b3c4d` |
| Date | 2026-11-03 |
| State | CURRENT / SUPERSEDED (by which folder) / STALE (why) |
| How to reproduce | the steps, the inputs, the seed |

Raw and bulky output stays in `.tmp/<job>/` and then moves to the archive. Each file here is at most 50 MB; large CSVs
are gzipped or digested (one row per run). Videos are listed with their archive path, never committed.

## Topic index

| Folder | What it is | State |
|---|---|---|
| `twin_catalogue/2026-12-16/` | firmware v1.66 flown through the T2 scenario catalogue (19 scenarios x 3 seeds x sleep off/on): verdicts, trace hashes, findings | SUPERSEDED by `twin_catalogue/2026-12-17_v1.67/` |
| `twin_catalogue/2026-12-17_v1.67/` | firmware v1.67 through the T2 catalogue: 54/114 with the judge as landed (FW3's figure), 56/114 with the box's measured decide-to-DAC latency in the skip test; every remaining red with its cause | SUPERSEDED by `twin_catalogue/2026-12-17_v1.67_d082/` |
| `twin_catalogue/2026-12-17_v1.67_d082/` | the same v1.67 flights (identical trace hashes) judged by the owner's 5 ft late rule (D-082): 57/114, 54/57 sleep off, `rungs_missed` 0; the go-around "twenty" skip excused; every remaining red with its cause | SUPERSEDED by `twin_catalogue/2026-12-17_v1.68/` |
| `twin_catalogue/2026-12-17_v1.68/` | firmware v1.68 through the T2 catalogue (D-082 judge): 113/114, 57/57 sleep off, 56/57 sleep on; stuck-pattern tone, sleep that never slept and old audio on resume fixed; the one red with its cause | SUPERSEDED by `twin_catalogue/2026-12-17_v1.69/` |
| `twin_catalogue/2026-12-17_v1.69/` | firmware v1.69 (FW5) through the T2 catalogue, the sortie and the why/ and realistic/ families against v1.68: line garbage no longer blinds the box (why_garbage_pattern seed 3 silent 3/3 -> 0/3 approaches), 113/114 with no pass->fail, sortie and realistic identical; mechanism from the recorder, every moved metric | CURRENT (sortie rows: SUPERSEDED by `twin_catalogue/2026-12-18_v1.69_sortie_ga150/`) |
| `twin_catalogue/2026-12-18_v1.69_sortie_ga150/` | the sortie re-flown with case B's go-around begun at 150 ft (the 0.5 g pull-up from 3750 ft/min could not arrest the sink from 100 ft and met the runway): v1.69 12/12, v1.65 as flown 0/12 by design | CURRENT |
| `silent_approach/2026-12-17/` | WHY1/SIM2: why the flown v1.65 approaches were silent: hypotheses on v1.65 and v1.68 (twin why/ and realistic/ families), ranked conclusion, recorder checklist, CAD window tilt, SF30/PCM5102A/I2S facts (SF1-SF3) | CURRENT |
| `twin_sortie/2026-12-16/` | one Glasair III sortie (GLASAIR_III_PROFILE.md) flown by v1.65 as flown and by v1.66: per-approach rung tables, firmware-AGL graphs, approach audio, causes from the firmware's own log and recorder | SUPERSEDED by `twin_sortie/2026-12-17_v1.67/` |
| `twin_sortie/2026-12-17_v1.67/` | the same sortie re-flown on v1.67 against v1.65 as flown: climb alarm 4 -> 0 per sortie, no "please reset" on the seed-3 boot, rungs as v1.66 with every "ten" on time (height and time to touchdown) | CURRENT |
| `h4_circuit_gate/2026-12-17/` | card H4: the circuit gate of the two cloned boards run by hand (Nihil workaround, BR-f5c44ad5c6e4): gy_pcm5102 post-route on H2's routed board, esp32s3_supermini step 2 (its pipeline stops at step 1, CUR-01) | CURRENT |
| `builds/2026-12-17_v1.68/` | firmware v1.68 as released: `bootloader.bin`, `partition-table.bin`, `LidarAGL.bin` and `flash_args` with their SHA-256, the commit and the flown sdkconfig they were built with | SUPERSEDED by `builds/2026-12-17_v1.69/` |
| `builds/2026-12-17_v1.69/` | firmware v1.69 as released: `bootloader.bin`, `partition-table.bin`, `LidarAGL.bin` and `flash_args` with their SHA-256, the commit and the flown sdkconfig they were built with; what `flash_esp32.bat` writes | CURRENT |
| `flight_logs/<YYYY-MM-DD_HHMMSS>[_label]/` | one whole-flash backup of a unit per folder, made by `flightlog.py backup` (and by `flash_esp32.bat` before every flash): `flash_full.bin`, the unit's partition table, the firmware it held, its saved settings (`config.txt`) and every flight-recorder session decoded; each folder has its own README | CURRENT (one folder per backup, never overwritten) |
| `approach_videos/2026-12-17/` | two videos of v1.67 flying `nominal_flare_s1` and `go_around_40_s1` in the twin (T5 runs): the plane at its true height, the box's AGL data and every callout at its recorded time; frames and videos uncommitted, listed by Memoria | CURRENT |
