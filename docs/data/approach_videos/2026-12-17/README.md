# Approach videos: LidarAGL v1.67 flying two approaches in the Nihil twin

| | |
|---|---|
| What it is | Two short videos drawn only from two flown twin runs: a little plane at the run's true `agl_ft`, the AGL data the box sees (height, vertical speed, its state bits, the tone) and every word the box spoke, shown from the word record's `t_s` to its `end_s`. `nominal_flare_s1`: a normal approach from 1000 ft, the 300/200/100/50/30/10 callouts, flare and touchdown. `go_around_40_s1`: the same descent, a go-around a few feet above the runway, the climb back to 1000 ft and a second approach to touchdown |
| Source runs | `.claude/worktrees/t5/.nihil/build/scenario-runs/agl/t5_d082/<scenario>.csv` and `<scenario>.agl.json` (`swarm/t5` at `5492c2a`, firmware v1.67, sleep-off build, seed 1), read-only |
| Command | `python -I sim/twin/agl/tools/render_approach_video.py --run <source run folder> --scenario <scenario> --out docs/data/approach_videos/2026-12-17/<scenario>/frames --fps 30`, then `nihil media encode docs/data/approach_videos/2026-12-17/<scenario>/frames --run docs/data/approach_videos/2026-12-17/<scenario>` |
| Branch and commit | `swarm/vid`, the commit that adds this folder |
| Date | 2026-12-17 |
| State | CURRENT |
| How to reproduce | The two commands above, per scenario, from the worktree root |

## What is here and what is not

Per scenario: `frames/frame_0001.png ...` (1280x720, 30 fps, real time: 1 s sim = 1 s video) and the video `nihil media encode` wrote into the scenario folder. Following this tree's rule, neither is committed: Memoria lists the videos (and the frames folder each was made from) where they lie; this README and the script are the committed record.

| Scenario | Frames | Crop (sim s) | Words shown |
|---|---|---|---|
| `nominal_flare_s1` | 1349 | 83.67-128.61 | 6: three hundred 113.67, two hundred 116.50, one hundred 119.50, fifty 121.03, thirty 121.63, ten 122.37 |
| `go_around_40_s1` | 4148 | 83.67-221.91 | 12: the six above (ten at 122.55), then three hundred 206.95, two hundred 209.79, one hundred 212.79, fifty 214.29, thirty 214.89, ten 215.66 |

The rungs whose crossing outcome was `skipped_d069` (40 and 20 ft on every approach) are listed, muted, in each video's callout log at their crossing time.

## How to read a frame

- Crop: from 30 s before the first word to 5 s after the later of the final touchdown (the last `on_ground` 0 -> 1 edge) and the last word end / rung crossing.
- Side view, horizontal axis: schematic. The run has no along-track position, so the plane moves at a constant ground speed (the axis ticks are sim time) and the runway strip is drawn under each place the approach bottomed out. Vertical axis: the trace's true `agl_ft` on a square-root scale, so the 10-50 ft rungs can be told apart; dashed lines are the rungs the run's `crossings` name.
- Right column: the true height and `vs_fpm` interpolated at the frame time; `box_on`, `running`, `armed`, `sensor_dark`, `voice`, `on_ground` and the tone (`tone_hz`, `tone_dbfs`) as the trace's last 10 Hz sample; a strip chart of the whole crop with a cursor.
