FW3 report. Date: 2026-12-16 17:15 -08:00. Branch swarm/fw3 (worktree .claude/worktrees/fw3), pushed. Not landed.

## Commits (owner's name only, no trailer)
- d468aa9 SF30 UART: read the drain before the error sweep (from before this session, kept)
- 40de69f Merge origin/dev
- 8235c1f PC host: T1i, a blind approach that gets its returns back on the ground
- 253540a Audio: a silent tone starts where its height puts the flare fade (+ emulator/sim.js mirror)
- 463ce25 Host tests: pin the low-rungs-win plan at its exact boundary
- 502a4dc v1.67 bump (config.h lines 49/51: "v1.67-DEMO" / "v1.67")
- fb67104 v1.67: D-076, D-075, no alert for a climb out of reach. Its message is the complete v1.67 notes and replaces those in 502a4dc.

## Item 1: T2 finding 2, "twenty" skipped when it fitted (D-069). No firmware change.
- **Debug run:** job 20261217-001710-176457ca, with a temporary log that was then removed.
- **The plan's bookkeeping is exact:**
  - voice_busy runs down by the real dt;
  - fifty's busy time 0.559 s = 0.041 s left over from "hundred" + 0.518 s;
  - no block or tail is counted twice;
  - in 4 of the 5 cases the voice was idle when twenty came due.
- **New host checks pin the exact boundary** (test_voice_plan_boundary, SF30/C):
  - at 98% of the boundary sink (1582 fpm) twenty is spoken; at 102% (1646 fpm) it is skipped;
  - ten is spoken both times;
  - the voice clock equals the queued words at every step.
- **Causes:**
  - (a) verdict.c's skip excuse starts the skipped word at t_first, which is the moment the box decides. The box's measured decision-to-DAC latency is 0.088-0.092 s. With that latency and the judge's own constant-sink deadline, twenty would have made ten late:

    | Case | Margin for ten if twenty were spoken |
    |---|---|
    | steep_3750 s2 | -19 ms (late) |
    | descent_6000 s2 | -18 ms (late) |
    | brownout_x3_20s s2 | -18 ms (late) |
    | go_around_40 s1 | +20 ms (fits) |
    | brownout_x3_20s s1 | +35 ms (fits) |

  - (b) The firmware's "late" is the owner's 5 ft heard tolerance (CALLOUT_LATE_TOL_LO_FT). This is about 0.07-0.1 s stricter than T2's line (DAC start no later than the crossing + 135 ms).
  - (c) The tracker's rate lags the round-out by 2.5-4 ft/s. That costs 0.04-0.06 s; with the true rate the plan still skips in all 5 cases.
- **Recommendation:**
  - Ask the owner which definition of "late" governs (the 5 ft heard rule, or T2's DAC line).
  - T3 should start the excuse at the recorder's CALLOUT_SKIPPED time + the box's latency.
  - I could not send this to T3 as a message: "No card T3" (see the Nihil bug below).
- **Status:** go_around_40 s1 now passes; steep_3750 s2, descent_6000 s2 and go_around_40 s1 still show rungs_missed=1.

## Item 2: T2 finding 4, tone on the ground after a blind approach (253540a)
- **Cause:**
  - s_flare_fade stayed at 1.0 while the tone was silent all the way down.
  - On the runway the track re-anchored at 0 ft and the stale-data mute lifted. The box stayed armed, because park_ok=false blocks the parked disarm.
  - So the tone played at full and then faded over 3 s.
- **Fix:** while s_gain_cur is 0, the fade snaps to the target for the current height. A sounding tone is never touched. The emulator mirrors this.
- **Before:** T1i red, peak 4787 LSB (job 20261217-002526-67319161).
- **After:** T1i green on both builds; tone_parked_audible is 0 in every catalogue run.

## Q-060 → D-076: boot armed and quiet on "no return" (fb67104)
- **Classification:**
  - The fill is classified by boot_classify_fill() from rf_sample_counts(), which uses the range filter's own no-return test.
  - NO_RETURN means no reading and no-returns outnumber returns. Not "every sample": in the 600 ft reset the twin's SF30 sent 3 erroneous distances among 61 no-returns.
- **Behaviour by class:**

  | Fill class | Seed | Chirp | "Please reset" voice |
  |---|---|---|---|
  | NO_RETURN | CRUISE, ladder armed | no | no |
  | SILENT (no reading, no no-return) | ARMED, height unknown | yes | no |
  | READINGS | unchanged | unchanged | only for readings that disagree with the stored ground |

- **Related fixes:**
  - boot_buffer_resolve() no longer compares a fabricated 0.0 with the stored ground.
  - The first poll cadence for an armed seed is now POLL_MS_ARMED. Before, it stayed at 750 ms until the first published sample, which lost about 25 ft of rungs.
- **Results:** T2 finding 1 cases now pass (brownout_150 s3, brownout_x3_20s s1-3, power_at_100 s3), and so do all seed-3 ramp "please reset" cases (finding 8).
  - brownout_150 s3 now says "thirty" at 33 ft and "ten" at 13.5 ft. Before, it played "please reset" through touchdown.
- **Cases kept:**
  - fwhost T1c (dead sensor at boot): still chirps, with the line SENSOR SILENT.
  - fwhost T1a (parked boot with good readings): unchanged and green.
- **Check that changed meaning: T1c.**
  - Old pass lines: "calibration error annunciated" and "calibration voice audible".
  - New pass lines: "no reading: fallback reference, no calibration voice (D-076)", "height unknown: seeded armed, ladder hot (D-076)" and "no calibration chirp or voice after the silent-sensor chirp" (peak ≤ 1 LSB).
  - Why: D-076 keeps the voice only for readings that disagree.
- **Consequence for the owner:** a sensor that is silent at boot now boots ARMED. On the ramp that is silent, because the flare fade is below 10 ft, and the box disarms after 30 s parked.

## Q-061 → D-075: chirp in the air only (fb67104)
- sm_on_ground() is true in the GROUND state or when the last height is ≤ GROUND_BAND_FT.
- On the ground: a console line goes to the recorder ("sensor data lost on the ground: recorded, no alert (D-075)"), no chirp.
- **Results:**

  | Run | alerts_false before | after |
  |---|---|---|
  | taxi_3min s2 | 13 | 0, PASS |
  | taxi_3min s3 | 11 | 0, PASS |
  | garbage_parked s2 | 3 | 0, PASS |
  | garbage_parked s3 | 1 | 0, PASS |
  | garbage_approach s2 | 3 | 0, PASS |

  - garbage_approach and garbage_cruise still alert in the air on injected line garbage: 8 chirps, alerts_missed 0.

## T3 sortie item: alert on every climb out of reach (fb67104)
- **Cause:** data_stale counted only "no accepted sample for 1 s". Climbing past the reach (concrete about 350 ft, grass about 280 ft) is exactly that, and the tone is off there, so it chirped.
- **Fix:** rf_beyond_reach().
  - It starts when the track is LOST at or above RANGE_REACH_FLOOR_FRAC (0.70 × ceiling = 230 ft on the SF30/C) while drains still carry samples.
  - It does not require the lost vote. With high "lost signal confirmations" the SF30 sends up to 250 erroneous distances first (3.2 s on seed 3).
  - It holds while the track stays LOST and samples keep arriving.
  - It ends on a new track, or after LOST_SIGNAL_MUTE_MS of a silent line or only condemned drains.
  - The alert waits while it holds, so a silent line, line garbage or a track lost low still chirps in the air.
- **Count:** catalogue chirps on climbs out of reach fell from 106 (in 94 runs, v1.67 before: .tmp/agl_fw3_v167) to 0 (.tmp/agl_fw3_final).
- **Not run:** the T3 sortie itself, because its tools are on swarm/twin and not in this tree. nominal_flare s1 is the catalogue's concrete climb; its 372 ft chirp is gone.
- **New host checks:**
  - out of reach before the data goes stale, at 25/50/500/750 ms polls, over grass and concrete;
  - a silent line and condemned drains make it a failure again within the stale time plus one poll;
  - it holds back into reach until the new track;
  - a track lost at 120 ft, or 8 ft under the floor, is never out of reach.
- **New config constant:** RANGE_REACH_FLOOR_FRAC in config.h. No CONFIG_/sdkconfig change.

## Numbers
- **Host suites:** 8/8, 814 checks, 0 failed (v1.66: 738; at 502a4dc: 749).
  - range_filter 233, state_machine 239, boot_buffer 46, flight 170, flightlog_codec 48, audio_math 32, robust 25, lwnx 21.
- **fwhost:** 35/36. T1a_parked_sleep1 is red on F2 (the sleep-on build never sleeps).
- **agl catalogue:**

  | Run | Pass |
  |---|---|
  | T2, v1.66 | 26/114 |
  | 502a4dc | 30/114 |
  | fb67104 | 54/114 |

- **Job ids:**
  - final (fb67104): job 20261217-010355-45bb7b0e, out .tmp/agl_fw3_final;
  - before D-075/D-076 (502a4dc): job 20261217-003406-d28c3f75.
- **Remaining reds:**
  - light_sleeps=0 in every sleep1 run: F2, sleep is off by default.
  - rungs_missed=1 in steep_3750 s2, descent_6000 s2 and go_around_40 s1, both builds: item 1, a definition and the judge.
  - stuck_pattern s1-3 tone_blind_audible: finding 5, B-LID-02 is still open.
  - unidentified_sounds in some sleep1 runs: finding 7, old audio on resume.

## Nihil
- **Bug filed:** BR-437944a8d7e5. "Filed bug report BR-437944a8d7e5. It is saved on this machine and has not been sent. To send it to the Nihil team, open Help > Bug reports and press Send (one Send takes every report that is waiting)."
- **Not yet filed:** the separate low-severity bug that nihil_run without cwd ran in the main checkout (job 20261217-000911-042513b8).
- Card FW3 was created by title, because PLAN.md's row was not seen.
