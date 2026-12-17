# Catalogue comparison

| Field | Value |
| --- | --- |
| New results | `.nihil/build/scenario-runs/agl/t5_d082/results.json` (swarm/t5) |
| Previous runs.csv | `docs/data/twin_catalogue/2026-12-17_v1.67/runs.csv` (T4 judge) |
| Runs compared | 114 |
| Runs only in new | 0 |
| Runs only in previous | 0 |

## Pass count

| Runs | previous | new |
| --- | --- | --- |
| all runs | 56/114 | 57/114 |
| sleep0 runs | 53/57 | 54/57 |

## Traces

All 114 trace hashes are identical.

## Changed verdicts

| scenario | build | seed | previous | new | previous failing lines | new failing lines |
| --- | --- | --- | --- | --- | --- | --- |
| go_around_40 | sleep0 | 1 | FAIL | PASS | rungs_missed=1 |  |
| go_around_40 | sleep1 | 1 | FAIL | FAIL | rungs_missed=1 light_sleeps=0 | light_sleeps=0 |

## Failing lines

| line | previous | new |
| --- | --- | --- |
| light_sleeps | 54 | 54 |
| rungs_missed | 2 | 0 |
| tone_blind_audible | 6 | 6 |
| unidentified_sounds | 7 | 7 |
