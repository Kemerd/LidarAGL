# FW4: firmware v1.68

Commits: e915532 (code, tests, catalogue), 998ac49 (build evidence), landed on dev at 7b3165d. Decision D-087: v1.68 is the image to flash.

## Fixes
| Finding | Cause | Change |
|---|---|---|
| Stuck pattern sounds the tone (tone_blind_audible ~1500, 6 runs) | range_filter.c adopted any level persisting RF_BREAK_S as a break; one frozen code passes every test | A break needs a candidate that moved (c_varied) |
| Sleep on never sleeps (light_sleeps 0, 57 runs) | suspended audio task polled every 20 ms = 2 ticks < 3-tick tickless threshold | wait up to 500 ms on a one-slot wake queue; resume, callout and alert wake it |
| Old audio on resume (unidentified_sounds, 7 runs) | i2s_channel_enable restarts DMA at desc[0] with old buffers | i2s_channel_preload_data silence before every enable (fwhost model too) |
| Once sleeping: sleep-on seeds 2/3 blind for the flight | every wake edge corrupted the drain; condemned drains; box slept on | rf_line_suspect: no sleep for RANGE_NOTRACK_POLLS clean drains after a condemned one |

## Checks
- Host tests: `nihil firmware test esp32s3_lidaragl`, 8/8 suites (job 20261217-214702-609f1c16).
- Twin module build: job 20261217-214702-6bda1b2d, 0 warnings.
- Catalogue: 113/114 (v1.67: 57/114); sleep off 57/57; no pass->fail (compare_catalogue.py). Remaining red: lost_whole_approach_230_sleep1 s3 light_sleeps=0, the D-076 armed boot keeps the box awake by policy.
- Sortie: 10/24, failing lines identical to v1.67.
- Flight image: job 20261217-220849-657fb7d6, flown sdkconfig byte-identical, 0 warnings, LidarAGL.bin 1,103,584 B, SHA-256 d5d466ba85fc5c69defe615a8af69a7ab4f31b46715bda068bd4ed1d4b40d243; archived .archive/builds/2026-12-17_v1.68/.

## Data
docs/data/twin_catalogue/2026-12-17_v1.68/, docs/data/builds/2026-12-17_v1.68/.
