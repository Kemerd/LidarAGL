# FW5: firmware v1.69 (line garbage no longer blinds the box)

Commits: 90369b3 (code, tests, twin results), a96ff2c (release evidence, flash script); landed on dev at e6bb8f4. Decision: v1.69 replaces v1.68 (D-087) as the image to flash.

## Mechanism (twin why_garbage_pattern seed 3, v1.68)
| Fact | Number | Source |
|---|---|---|
| Line corner | 20 % of real bytes corrupted, all with framing errors, 1 junk pair per frame | sim/twin/agl/params/agl_common.txt (NO SOURCE triple) |
| Poll after the climb out of reach | 500 ms (CRUISE, dark) | recorder decisions.csv dt_ms |
| Drains condemned after the onset (125 s) | 891 / 891 recorded | recorder raw.csv drain_end aborted |
| Survival of a 500 ms drain | 0.8^78 = 2.8e-8 | 78 Hz x 2 bytes x 0.5 s ([REF-001] p27) |
| Tracker | LOST 447 s, valid 0, no candidate ever fed | recorder |
| Numbers on 3 approaches | 0 (v1.65: 13) | why_report |

The read path (sf30c.c, since v1.66) discards a whole drain on any framing event; a condemned drain counts as nothing usable, so the dark box kept its slow poll and every long drain was condemned: a lock, not a rejection. c_varied and the v1.68 condemn-hold rejected nothing (no sample reached the filter). The same lock is in v1.67 (v1.67 catalogue garbage_approach s3: 0 numbers, PASS).

## Fix
- range_filter: rf_line_condemning = a drain condemned while the line is still suspect; clears after the suspicion and RANGE_CONDEMNING_CLEAR_S = 4 s of clean line (v1.68's awake time at the CRUISE cadence).
- sm_poll_period_ms: a condemning line is never polled slower than POLL_MS_LINE_CONDEMNING (25 ms = 2 ticks = 20 ms), armed or not; logic_task: no light sleep while condemning.
- Measured with it: 10,875 of 22,285 drains condemned (49 %, 0.8^3.1 = 0.50 predicted); numbers 200 100 50 30 10 / 200 100 / 200 100 50 30 10.
- Two narrower variants rejected on the twin (bare suspect flag: sleep-on runs slept ~5x as often, 11 lost a word; clear with the suspicion only: a sleep-on re-entry 1 s late).

## Checks
| Check | Result | Job |
|---|---|---|
| Host tests | 8/8 suites, range_filter 267 assertions | 20261218-070405-0e13bdd6 (at 90369b3) |
| New test test_condemning_line_does_not_blind_the_approach | rule off: 15 failures (116/116 drains condemned, 0 words); rule on: pass, every rung from 200 down once, within 10 ft | 20261218-064309-68129df7 (rule off) |
| Twin module | 0 warnings | 20261218-065243-c3dd61db |
| Catalogue | 113/114, no pass->fail vs v1.68, tone_blind_audible 0, stuck_pattern 6/6 | same chain |
| Sortie | 10/24, identical lines and metrics; v1.65 hashes identical | same chain |
| why/ | silent 45/348 -> 42/348, only why_garbage_pattern (3/9 -> 0/9, numbers 25 -> 42; v1.65 47) | same chain |
| realistic/ | 0/135 silent, 550 numbers, all 90 runs metric-identical | same chain |
| Flight image | flown sdkconfig byte-identical (6bc46014...), 0 warnings, LidarAGL.bin 1,103,744 B, SHA-256 da60535b4ba1d4a6936ddea3474e81c3a3397a0bbb36903fab63fe82d37c726f; bootloader 530c328c..., partition table unchanged 4f192d2e... | 20261218-070405-12796ecb |

## Moved metrics vs v1.68 (all in metric_changes.csv)
- garbage_approach s2 4 -> 6, s3 0 -> 5 numbers (sleep off and on).
- garbage_cruise s3 (sleep off) 6 -> 5: the 300 rung (not owed in either build) missed; line clean at that approach, the 500 ms CRUISE poll phase moved 0.1 s, track confirmed at 292 ft instead of 305 ft.
- Sleep-on: time asleep 4800 s -> 4886 s over the catalogue; 56/57 slept as before.

## Data
docs/data/twin_catalogue/2026-12-17_v1.69/, docs/data/builds/2026-12-17_v1.69/, .archive/builds/2026-12-17_v1.69/.

## Not verified
On hardware: nothing (no bench run of v1.69). The garbage rates are NO SOURCE twin corners. The ESP-IDF build ran outside nihil build firmware (BR-0967d4b1291c, as v1.67/v1.68).
