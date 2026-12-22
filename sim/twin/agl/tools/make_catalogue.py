# -*- coding: utf-8 -*-
# Interpreter: Python 3.10+ (standard library only); run as  python -I sim/twin/agl/tools/make_catalogue.py
"""
Write sim/twin/agl/scenarios/catalogue.json, the LidarAGL scenario catalogue.

Why a script: every scenario exists twice (the default build, light sleep off, and the sleep-on build), shares one
set of acceptance lines, and its flight is a phase program whose numbers come from cited sources. Writing those
from one place keeps the two variants identical and every source next to the number it explains. The catalogue it
writes is the file Nihil reads; after running this, run  nihil scenarios generate sim/twin/agl/scenarios/catalogue.json
to write the .scn files and the MATRIX block (never edit those by hand).
"""
import io
import json
import os
import sys

# Windows console: UTF-8 out, anything unprintable replaced rather than raised.
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace")

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "scenarios", "catalogue.json"))

# ---------------------------------------------------------------------------------------------------------------------
#  Sourced flight numbers (every one cited where it is used)
# ---------------------------------------------------------------------------------------------------------------------
SRC_2000 = "host_tests/test_flight.c:766-774: the Glasair III routinely comes down at ~2000 fpm"
SRC_3750 = "host_tests/test_flight.c:798-805: gear down at idle the Glasair III sinks 3500-4000 fpm (3750 mid-range)"
SRC_6000 = "host_tests/test_flight.c:872: the firmware's matrix tests approach sinks up to 6000 fpm, arrested at 1 g"
SRC_CLIMB = "host_tests/test_flight.c:787: climb-out 25 ft/s (1500 fpm) to the 1000 ft pattern"
SRC_GRASS = "host_tests/test_flight.c:665-668 and config.h:432: grass and fields only return from ~250 ft of range"
CLIMB_FPM = 1500
PATTERN_FT = 1000

# Phase kinds (sim/twin/agl/plant/aircraft.h)
HOLD, CLIMB, DESCEND, ROLL = 1, 2, 3, 4


def program(*phases):
    """environment.plant entries for a phase program: (kind, a, b, c) per phase."""
    env = {}
    for i, (kind, a, b, c) in enumerate(phases):
        env[f"ac.p{i}.kind"] = kind
        env[f"ac.p{i}.a"] = a
        env[f"ac.p{i}.b"] = b
        env[f"ac.p{i}.c"] = c
    return env


def takeoff(roll_s=20.0):
    """Ground roll and climb to the pattern, level 30 s above the sensor's reach."""
    return [(ROLL, roll_s, 0, 0), (CLIMB, CLIMB_FPM, PATTERN_FT, 0), (HOLD, 30.0, 0, 0)]


def land(rate_fpm, rollout_s=20.0, parked_s=40.0):
    """Descent at a rate to a landing (constant-deceleration round-out), roll-out, then parked."""
    return [(DESCEND, rate_fpm, 0, 0), (ROLL, rollout_s, 0, 0), (HOLD, parked_s, 0, 0)]


def t_climb_end(roll_s=20.0):
    """Seconds from t = 0 to the level-off at the pattern (the acceleration limit adds well under 2 s)."""
    return roll_s + PATTERN_FT / (CLIMB_FPM / 60.0)


# ---------------------------------------------------------------------------------------------------------------------
#  Acceptance lines shared by every scenario (the owner's decisions and the firmware's configuration)
# ---------------------------------------------------------------------------------------------------------------------
def common_lines():
    req = "requirement"
    return [
        ("rungs_late", "==", 0, req, "D-069: every spoken rung is on time; window from CALLOUT_LEAD_S, CALLOUT_LEAD_MAX_FT and T_late (verdict.c), late-rung window CALLOUT_LATE_TOL_* after blindness"),
        ("rungs_phantom", "==", 0, req, "D-003: a wrong callout is worse than silence; no word without a true crossing of its rung, none early"),
        ("callouts_on_ground", "==", 0, req, "LidarAGL_SPEC 6.2: no callouts on the ground (taxi, parked)"),
        ("rungs_missed", "==", 0, req, "D-069: a rung is skipped only when speaking it would make it or a lower rung late"),
        ("ten_not_on_time", "==", 0, req, "D-069: \"ten\" is always on time"),
        ("other_words", "==", 0, req, "config defaults: gear check and positive rate are off (config_load_gear_check_alt, config_load_positive_rate)"),
        ("unidentified_sounds", "==", 0, req, "every sound the box makes is one of its own clips (callouts.c)"),
        ("alerts_missed", "==", 0, req, "app_main.c sensor alert: a chirp within LOST_SIGNAL_MUTE_MS (config.h) of an outage above the tone band, plus 2 x POLL_MS_CRUISE, the 20 ms tick and the I2S queue"),
        ("alerts_false", "==", 0, req, "the chirp means missing data: never without an outage of at least LOST_SIGNAL_MUTE_MS"),
        ("tone_band_silent", "==", 0, req, "LidarAGL_SPEC 7.3: the tone sounds from TONE_START_FT down, full by TONE_FULL_FT (judged in word-free blocks from 100 ft, after T_late, to 2 x FLARE_FADE_FT, armed, clean data)"),
        ("tone_parked_audible", "==", 0, req, "LidarAGL_SPEC 6.2 GROUND: no tone; FLARE_FADE_OUT_MS (config.h) after touchdown it is silent"),
        ("tone_blind_audible", "==", 0, req, "config.h LOST_SIGNAL_MUTE_MS: data older than this mutes the tone (+ T_late)"),
        ("tone_pitch_out", "==", 0, req, "config.h F_AT_TONE_START..F_AT_GROUND (600-1400 Hz), judge.pitch_tol margin"),
        ("flog_boots_missing", "==", 0, req, "flight recorder (flightlog.c): every boot leaves a BOOT event"),
        ("flog_callouts_missing", "==", 0, req, "flight recorder (flightlog.c): every spoken callout leaves a CALLOUT_DEQUEUED event"),
        ("detector_mismatch", "<=", 0, "derived", "the listener's words equal the recorder's started callouts whenever the recorder holds every boot (-1: not checkable)"),
        ("wdt_trips", "==", 0, req, "v1.61 task watchdog: no task may starve"),
        ("panics", "==", 0, req, "no panic reset"),
        ("log_overflow", "==", 0, "derived", "the verdict saw every word and crossing"),
        ("frame_errors_unseen", "==", 0, req, "sf30c.c: the read path discards a drain that carried a framing error, so the driver must post UART_FRAME_ERR (robust range filter, v1.59)"),
    ]


def ladder_lines(owed_min, touchdowns, tone=True):
    lines = [("rungs_owed", ">=", owed_min, "derived", "the approach reaches the ladder: the rungs crossed with the sensor clean for RF_BREAK_S (300 sits in the reach's edge; over grass 200 is within the ragged band's second)"),
             ("touchdowns", "==", touchdowns, "derived", "the phase program's landings")]
    if tone:
        lines.append(("tone_band_blocks", ">=", 1, "derived", "the approach passes 100-20 ft armed with clean data and some of it free of words, so the tone check runs"))
    return lines


# ---------------------------------------------------------------------------------------------------------------------
#  The scenarios (one definition each; both variants are written from it)
# ---------------------------------------------------------------------------------------------------------------------
def scenarios():
    S = []
    tc = t_climb_end()

    def add(sid, family, title, desc, run_s, env, lines, injects=(), tier="regression", tags=(), sleeps=True,
            variants=("sleep0", "sleep1"), extra=None):
        """variants: which builds fly it (VARIANTS); extra: {variant: [lines]} added to that variant only."""
        S.append(dict(id=sid, family=family, title=title, description=desc, run_s=run_s, env=env,
                      lines=lines, injects=list(injects), tier=tier, tags=list(tags), sleeps=sleeps,
                      variants=list(variants), extra=dict(extra or {})))

    # ---- approaches -----------------------------------------------------------------------------------------------
    add("nominal_flare", "approach", "Nominal flared approach at 2000 ft/min",
        f"Take-off, climb at {CLIMB_FPM} ft/min to {PATTERN_FT} ft (above the sensor's 328 ft reach), level, then the "
        f"normal Glasair III final at 2000 ft/min ({SRC_2000}) with a constant-deceleration round-out and flare, "
        "roll-out and 40 s parked (past GROUND_RESET_MS). Every rung from 200 down is owed and must be on time.",
        190, {**program(*takeoff(), *land(2000)), "recorder.wav": 1}, common_lines() + ladder_lines(7, 1), tier="smoke",
        tags=["approach", "flare"])
    add("steep_3750", "approach", "Steep approach at 3750 ft/min, then the round-out",
        f"As nominal_flare but gear down at idle: {SRC_3750}. Low rungs arrive close together; D-069 applies.",
        180, program(*takeoff(), *land(3750)), common_lines() + ladder_lines(7, 1), tags=["approach", "steep"])
    add("descent_6000", "approach", "6000 ft/min descent, arrested by the round-out",
        f"As nominal_flare at 6000 ft/min: {SRC_6000}. The round-out at the acceleration limit begins above the ladder's "
        "low rungs; D-069 decides which rungs can be spoken on time.",
        175, program(*takeoff(), *land(6000)), common_lines() + ladder_lines(5, 1), tags=["approach", "steep"])
    add("grass_approach", "approach", "Approach over grass: returns only from ~250 ft",
        f"Climb-out over concrete (reach 328 ft), approach over grass ({SRC_GRASS}): the reach drops to 250 ft while "
        "level at the pattern. The sensor re-acquires the ground on final at ~247 ft; 300 is not reachable.",
        190, program(*takeoff(), *land(2000)), common_lines() + ladder_lines(6, 1),
        injects=[(tc + 15.0, "reach", 250)], tags=["approach", "surface"])
    add("go_around_40", "approach", "Go-around from 40 ft, second approach to a landing",
        "Final at 2000 ft/min, go-around at 40 ft (a climb at 1500 ft/min back to the pattern), level, a second final "
        "and a landing. The rungs re-arm on the climb (REARM_MARGIN_FT, REARM_SUSTAIN_MS) and are owed again.",
        285, program(*takeoff(), (DESCEND, 2000, 40, 0), (CLIMB, CLIMB_FPM, PATTERN_FT, 0), (HOLD, 20.0, 0, 0),
                     *land(2000)),
        common_lines() + ladder_lines(10, 1), tags=["approach", "go-around"])
    add("touch_and_go", "approach", "Touch-and-go, then a full-stop landing",
        "Land at 2000 ft/min, roll 5 s, climb straight back to the pattern, a second approach and a full stop. The "
        "short roll keeps the ladder armed (GROUND_RESET_MS 30 s); the climb re-arms the rungs.",
        295, program(*takeoff(), (DESCEND, 2000, 0, 0), (ROLL, 5.0, 0, 0), (CLIMB, CLIMB_FPM, PATTERN_FT, 0),
                     (HOLD, 20.0, 0, 0), *land(2000)),
        common_lines() + ladder_lines(14, 2), tags=["approach", "touch-and-go"])

    # ---- the ground ----------------------------------------------------------------------------------------------
    t_land = tc + 30.0 + PATTERN_FT / (2000 / 60.0) + 5.0
    taxi0 = t_land + 20.0
    bursts = []
    for i in range(12):
        t0 = taxi0 + 5.0 + 15.0 * i
        bursts += [(round(t0, 2), "garbage_on", 1), (round(t0 + 3.0, 2), "garbage_off", 0)]
    add("taxi_3min", "ground", "Landing, then 3 minutes of taxi with garbage bursts (the phantom 50-40-30-20-10 case)",
        "The flight that produced the taxi phantom: a landing, then taxi-back with the ladder still armed (inside "
        "GROUND_RESET_MS) while the line carries garbage that decodes to plausible distances (v1.59 robust-range-filter "
        "note). Twelve 3 s bursts, 15 s apart. No word and no tone may come out on the ground.",
        round(taxi0 + 200.0), program(*takeoff(), (DESCEND, 2000, 0, 0), (ROLL, 20.0, 0, 0), (ROLL, 180.0, 0, 0),
                                      (HOLD, 20.0, 0, 0)),
        common_lines() + ladder_lines(7, 1) + [("garbage_pairs", ">=", 1, "derived", "the bursts put garbage on the line")],
        injects=bursts, tags=["ground", "garbage"])

    # ---- the sensor ------------------------------------------------------------------------------------------------
    add("lost_150_2s", "sensor", "Lost signal at 150 ft for 2 s, then back",
        "Final at 2000 ft/min; at 150 ft the surface stops returning for 2 s (water, a dark wet patch: REF-001's "
        "no-return cases) and comes back at ~83 ft. Above the tone band the alert is due after LOST_SIGNAL_MUTE_MS; "
        "the rungs crossed blind are excused, the late-rung window may announce 100; the low rungs are owed.",
        190, {**program(*takeoff(), *land(2000)), "fault.blind_at_ft": 150, "fault.blind_for_s": 2.0},
        common_lines() + ladder_lines(5, 1) + [("alerts_mistimed", "==", 0, "requirement", "app_main.c sensor alert: a chirp for this outage starts between LOST_SIGNAL_MUTE_MS and LOST_SIGNAL_MUTE_MS + 2 x POLL_MS_CRUISE + tick + I2S queue after it began (a 2.0 s outage is shorter than that worst case, so the chirp may or may not come)")],
        tags=["sensor", "lost-signal"])
    add("lost_whole_approach", "sensor", "Lost signal through the whole approach (lost value 16000)",
        "The surface returns nothing from the top of the descent to after the landing: the box must stay silent (no "
        "number from erroneous values, no tone on held data).",
        190, program(*takeoff(), *land(2000)), common_lines() + [("touchdowns", "==", 1, "derived", "one landing")],
        injects=[(tc + 25.0, "blind_on", 1), (185.0, "blind_off", 0)], tags=["sensor", "lost-signal"])
    add("lost_whole_approach_230", "sensor", "Lost signal through the whole approach, lost value \"230\"",
        "As lost_whole_approach with the lost-signal value the product guide gives, 230 cm (REF-001 p31; B-LID-02 "
        "open): 7.5 ft of range, a plausible height near touchdown.",
        190, {**program(*takeoff(), *land(2000)), "sensor.lost_cm": 230},
        common_lines() + [("touchdowns", "==", 1, "derived", "one landing")],
        injects=[(tc + 25.0, "blind_on", 1), (185.0, "blind_off", 0)], tags=["sensor", "lost-signal"])
    add("stuck_pattern", "sensor", "A stuck byte pattern in cruise, then a normal approach",
        "Level at the pattern (sensor blind) the line repeats one distance, 1219 cm (40 ft of range), for 15 s: a "
        "self-consistent stuck pattern (config.h RF_BREAK_S notes). No number may come out; the approach after it "
        "must call normally.",
        220, program(*takeoff(), (HOLD, 30.0, 0, 0), *land(2000)), common_lines() + ladder_lines(7, 1),
        injects=[(tc + 10.0, "stuck", 1219), (tc + 25.0, "unstuck", 0)], tags=["sensor", "stuck"])
    add("unplug_200", "sensor", "Sensor unplugged at 200 ft on final",
        "The connector opens at 200 ft (no power, no data) and stays open. Above the tone band the alert is due; no "
        "number may follow; the tone stays silent.",
        190, {**program(*takeoff(), *land(2000)), "fault.unplug_at_ft": 200, "recorder.wav": 1},
        common_lines() + [("touchdowns", "==", 1, "derived", "one landing"),
                          ("alerts_expected", ">=", 1, "derived", "an outage at 200 ft needs the chirp")],
        tags=["sensor", "harness"])

    # ---- garbage ----------------------------------------------------------------------------------------------------
    add("garbage_cruise", "line", "UART garbage in cruise",
        "Level at the pattern (sensor blind, above its reach) the line carries garbage for 20 s: plausible distance "
        "pairs and corrupted bytes. No number may come out; the approach after it must call normally.",
        220, program(*takeoff(), (HOLD, 30.0, 0, 0), *land(2000)),
        common_lines() + ladder_lines(7, 1) + [("garbage_pairs", ">=", 1, "derived", "garbage was on the line")],
        injects=[(tc + 5.0, "garbage_on", 1), (tc + 25.0, "garbage_off", 0)], tags=["line", "garbage"])
    add("garbage_approach", "line", "UART garbage on approach",
        "Garbage on the line from 15 s into the final (about 500 ft) to after the landing. Rungs crossed in garbage are "
        "not owed (excused as unclean), but no word may be wrong or late.",
        190, program(*takeoff(), *land(2000)),
        common_lines() + [("touchdowns", "==", 1, "derived", "one landing"),
                          ("garbage_pairs", ">=", 1, "derived", "garbage was on the line")],
        injects=[(tc + 30.0 + 15.0, "garbage_on", 1), (180.0, "garbage_off", 0)], tags=["line", "garbage"])
    add("garbage_parked", "line", "UART garbage while parked (never flown)",
        "A box powered on the ramp, parked: 40 s of garbage on the line. No word, no tone.",
        70, program((HOLD, 70.0, 0, 0)),
        common_lines() + [("garbage_pairs", ">=", 1, "derived", "garbage was on the line"),
                          ("callouts_heard", "==", 0, "requirement", "LidarAGL_SPEC 6.3: no callout before the ladder is armed")],
        injects=[(15.0, "garbage_on", 1), (55.0, "garbage_off", 0)], tags=["line", "garbage", "ground"])

    # ---- power -------------------------------------------------------------------------------------------------------
    add("brownout_150", "power", "Brown-out reset at 150 ft on final",
        "The planned USB 5 V supply (D-065) dips and the box resets (brown-out) at 150 ft on a 2000 ft/min final. It "
        "must come back armed (LidarAGL_SPEC 5, app_main.c airborne seeding) and call every rung it crosses once "
        "running with the sensor re-acquired; the recorder must hold both boots.",
        190, {**program(*takeoff(), *land(2000)), "fault.brownout_at_ft": 150, "recorder.dump": 1},
        common_lines() + [("touchdowns", "==", 1, "derived", "one landing"),
                          ("resets_injected", "==", 1, "derived", "one brown-out"),
                          ("boots", "==", 2, "derived", "power-up and the brown-out")],
        tags=["power", "brown-out"])
    add("brownout_x3_20s", "power", "Three brown-outs in 20 s on final",
        "Brown-outs at 600 ft and 7 s and 14 s later (about 370 and 130 ft at 2000 ft/min). The box must come back "
        "each time and call what it can on time; the recorder must hold all four boots.",
        200, {**program(*takeoff(), *land(2000)), "fault.brownout_at_ft": 600, "fault.brownouts_n": 3,
              "fault.brownout_every_s": 7.0},
        common_lines() + [("touchdowns", "==", 1, "derived", "one landing"),
                          ("resets_injected", "==", 3, "derived", "three brown-outs"),
                          ("boots", "==", 4, "derived", "power-up and three brown-outs")],
        tags=["power", "brown-out"])
    add("power_at_100", "power", "Power applied at 100 ft in a descent",
        "The box and the sensor get power at 100 ft on a 2000 ft/min final (the aircraft starts at 400 ft already "
        "descending). The box must boot armed (airborne at boot) and call what it crosses once running.",
        60, {**program((DESCEND, 2000, 0, 0), (ROLL, 20.0, 0, 0), (HOLD, 25.0, 0, 0)), "ac.h0_ft": 400,
             "ac.v0_fpm": -2000, "box.power_at_ft": 100, "recorder.dump": 1},
        common_lines() + [("touchdowns", "==", 1, "derived", "one landing"),
                          ("boots", "==", 1, "derived", "one power-up")],
        tags=["power", "in-flight-power"], sleeps=False)

    # ---- v1.70: the USB-drive updater in front of the flight program (D-089) ---------------------------------------
    # Which supply events are which on the ESP32-S3 (ESP-IDF 6.0.1): the brown-out scenarios above are the brown-out
    # DETECTOR's reset (CONFIG_ESP_BROWNOUT_USE_INTR=y in the flown configuration: its interrupt sets the BROWNOUT hint
    # and calls esp_rom_software_reset_system(), esp_hw_support/power_supply/brownout.c; ROM reason CORE_SW 0x03,
    # esp_reset_reason() ESP_RST_BROWNOUT, RTC memory kept). That is not a power-on, so on v1.70 the bootloader takes
    # otadata's normal choice and a confirmed image boots straight away: no updater, no added time. A dip deep or long
    # enough to drop the chip below its power-on reset, or a full loss, gives ROM reason 0x01 (CHIP_POWER_ON, the same
    # code as CHIP_BROWN_OUT on this chip; esp_system/port/soc/esp32s3/reset_reason.c maps it to ESP_RST_POWERON), and
    # on v1.70 the updater runs first (fw.updater_poweron_s, agl_common.txt). The power-cut scenarios below are that
    # case, flown on v1.70 (this tree) and on v1.65 as flown (no updater) so the cost is measured, not assumed.
    cut_lines = [("touchdowns", "==", 1, "derived", "one landing"),
                 ("power_cuts", "==", 1, "derived", "one full power loss"),
                 ("boots", "==", 2, "derived", "power-up and the power-on after the cut"),
                 ("flog_boot_reason_wrong", "==", 0, "requirement",
                  "flight recorder (flightlog.c FLOG_EV_BOOT): each boot records the reset that started it; on v1.70 "
                  "the power-on that ran the updater, carried by the boot record (boot_handoff.h)")]
    v170_cut = [("updater_runs", "==", 2, "requirement",
                 "DESIGN.md \"Who boots\": every chip power-on starts the updater (the first power-up and the cut)"),
                ("ota_state_end", "==", 2, "requirement",
                 "DESIGN.md \"What the flight program does\": a confirmed image stays VALID and writes nothing"),
                ("ota_confirms", "==", 0, "requirement",
                 "DESIGN.md: an already confirmed program writes nothing")]
    add("power_cut_250_1s", "power", "Full power loss at 250 ft on final, back after 1 s",
        "The box and the sensor lose power at 250 ft on the 2000 ft/min final (a supply connector or breaker, not the "
        "brown-out detector), after the \"three hundred\" has ended on every seed (a cut inside a word truncates it, "
        "which the listener rightly calls an unidentified sound), and get it back 1 s later: a chip power-on. On v1.70 "
        "the USB-drive updater runs first "
        "(fw.updater_poweron_s); v1.65 has none. The box must come back armed, call what it crosses once running, and "
        "record the power-on in both boots. ready_after_reset_max_s, rungs_owed and first_callout_after_reset_s give "
        "the cost against the v1.65 run of the same flight.",
        190, {**program(*takeoff(), *land(2000)), "fault.power_cut_at_ft": 250, "fault.power_cut_s": 1.0,
              "recorder.dump": 1},
        common_lines() + cut_lines, tags=["power", "power-cut", "updater"], variants=("sleep0", "noupd", "v165"),
        extra={"sleep0": v170_cut})
    add("power_cut_150_0s2", "power", "Power bounce at 150 ft on final (0.2 s off)",
        "A 0.2 s loss of power at 150 ft on the 2000 ft/min final (a connector bounce deep enough to reach the chip's "
        "power-on reset): the box is back at about 143 ft and, on v1.70, starts the flight program only after the "
        "updater's look for a drive. Flown on v1.70 and v1.65 to measure which low rungs that time costs.",
        190, {**program(*takeoff(), *land(2000)), "fault.power_cut_at_ft": 150, "fault.power_cut_s": 0.2,
              "recorder.dump": 1},
        common_lines() + cut_lines, tags=["power", "power-cut", "updater"], variants=("sleep0", "noupd", "v165"),
        extra={"sleep0": v170_cut})
    add("fresh_install_flight", "power", "First flight after a USB-drive install: the image confirms itself",
        "ota_0 was just written by the updater (otadata NEW). Power-on: the updater looks for a drive, selects the "
        "image again and restarts; the bootloader starts it PENDING_VERIFY. Once its three flight tasks have run "
        "BOOT_CONFIRM_RUN_MS (15 s, config.h) together and the audio is quiet, it confirms itself (VALID) once; the "
        "flight after it is the nominal one.",
        190, {**program(*takeoff(), *land(2000)), "ota.state": 0, "recorder.dump": 1},
        common_lines() + ladder_lines(7, 1) + [
            ("ota_confirms", "==", 1, "requirement", "DESIGN.md \"What the flight program does\": it confirms itself once"),
            ("ota_state_end", "==", 2, "requirement", "the image ends VALID"),
            ("updater_runs", "==", 1, "requirement", "one power-on, one updater run"),
            ("flog_boot_reason_wrong", "==", 0, "requirement", "the recorder holds the power-on")],
        tags=["power", "updater", "confirm"], variants=("sleep0",))
    add("fresh_install_write_fail", "power", "First flight after an install: the first two otadata writes fail",
        "As fresh_install_flight, but the flight program's first two otadata program/erase calls fail "
        "(ESP_ERR_FLASH_OP_FAIL). It must retry after BOOT_CONFIRM_RETRY_MS (config.h) and confirm on the third try, "
        "with no effect on the callouts.",
        190, {**program(*takeoff(), *land(2000)), "ota.state": 0, "fault.otadata_fail_ops": 2, "recorder.dump": 1},
        common_lines() + ladder_lines(7, 1) + [
            ("ota_confirms", "==", 1, "requirement", "boot_confirm.c: a failed write is retried, then it confirms"),
            ("ota_state_end", "==", 2, "requirement", "the image ends VALID")],
        tags=["power", "updater", "confirm", "fault"], variants=("sleep0",))

    # ---- the long run -------------------------------------------------------------------------------------------------
    add("long_run", "sortie", "Taxi, take-off, 20 min above range, approach, landing, taxi back, 30 s parked",
        "One sortie: 60 s taxi, take-off, climb to the pattern, 20 minutes above the sensor's reach, the 2000 ft/min "
        "final, landing, roll-out, 120 s taxi back and 30 s parked.",
        1540, program((ROLL, 60.0, 0, 0), (ROLL, 20.0, 0, 0), (CLIMB, CLIMB_FPM, PATTERN_FT, 0), (HOLD, 1200.0, 0, 0),
                      (DESCEND, 2000, 0, 0), (ROLL, 30.0, 0, 0), (ROLL, 120.0, 0, 0), (HOLD, 30.0, 0, 0)),
        common_lines() + ladder_lines(7, 1), tier="soak", tags=["sortie"])
    return S


def threshold(metric, op, limit, kind, source):
    return {"metric": metric, "op": op, "limit": limit, "kind": kind, "source": source}


def main():
    cat = {
        "schema": "nihil-scenarios/1",
        "title": "LidarAGL: the unmodified firmware flown through the catalogue on fwhost",
        "defaults": {"host": "twin", "params": "agl.txt", "tier": "regression", "seeds": 3},
        "bindings": {"events": {
            "garbage_on": {"set": "fault.garbage", "value": 1},
            "garbage_off": {"set": "fault.garbage", "value": 0},
            "blind_on": {"set": "fault.blind", "value": 1},
            "blind_off": {"set": "fault.blind", "value": 0},
            "reach": {"set": "surface.reach_ft"},
            "stuck": {"set": "fault.stuck_cm"},
            "unstuck": {"set": "fault.stuck_cm", "value": 0},
            "brownout": {"command": "brownout"},
        }},
        "scenarios": [],
    }
    # The builds a scenario can be flown on: id suffix, params file, title and description additions, tags, and the
    # plant settings the variant adds to the scenario's own.
    VARIANTS = {
        "sleep0": ("", "agl.txt", "", " Default build, light sleep off (D-070).", ["sleep-off"], {}),
        "sleep1": ("_sleep1", "agl_sleep1.txt", " (light sleep on)", " Sleep-on build (SLEEP_MODE_ENABLE=1).",
                   ["sleep-on"], {}),
        "v165": ("_v165", "agl_v165.txt", " (v1.65 as flown)",
                 " v1.65 as flown (tag pre-nihil, light sleep off): no updater in front of it, for comparison.",
                 ["sleep-off", "v1.65"], {}),
        "noupd": ("_noupd", "agl.txt", " (updater time 0)",
                  " This tree's default build with the updater's power-on time set to 0 (updater.poweron_s): the "
                  "same firmware and flight without the look for a drive, so the difference to the default run is "
                  "the updater's cost alone.",
                  ["sleep-off", "updater-time-0"], {"updater.poweron_s": 0}),
    }
    for s in scenarios():
        for vname in s["variants"]:
            suffix, params, t_add, d_add, v_tags, v_env = VARIANTS[vname]
            variant = 1 if vname == "sleep1" else 0
            sc = {
                "id": s["id"] + suffix,
                "family": s["family"],
                "title": s["title"] + t_add,
                "description": s["description"] + d_add,
                "params": params,
                "run_s": s["run_s"],
                "tier": s["tier"],
                "tags": s["tags"] + v_tags,
                "environment": {"plant": {**s["env"], **v_env}},
                "thresholds": [threshold(*ln) for ln in s["lines"] + s["extra"].get(vname, [])],
            }
            if variant and s["sleeps"]:
                sc["thresholds"].append(threshold(
                    "light_sleeps", ">=", 1, "requirement",
                    "config.h SLEEP_MODE_ENABLE: 1 = allow light-sleep in GROUND/CRUISE; app_main.c sleep policy "
                    "(sleep while the sensor is dark or the state is GROUND). This flight has both"))
            if s["injects"]:
                sc["environment"]["injects"] = [
                    {"t": t, "event": ev, "value": v} for (t, ev, v) in s["injects"]]
            cat["scenarios"].append(sc)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        json.dump(cat, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(f"wrote {OUT}: {len(cat['scenarios'])} scenarios")


if __name__ == "__main__":
    main()
