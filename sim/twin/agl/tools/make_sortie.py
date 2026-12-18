# -*- coding: utf-8 -*-
# Interpreter: Python 3.10+ (standard library only); run as  python -I sim/twin/agl/tools/make_sortie.py
"""
Write sim/twin/agl/sortie/scenarios/catalogue.json: the T3 sortie, one continuous Glasair III flight on the agl twin.

The flight follows docs/aircraft/GLASAIR_III_PROFILE.md ("The sortie" and "Pattern procedure"), every number of it
read from the profile by its row and cited where it is used; nothing the profile gives is restated with a different
value here. The twin is vertical only (the box sees only the height under the belly), so the profile's speeds decide
which phase is flown, never a number in the model: the level legs (downwind 110 kt, before base 100 kt with the gear
going down below 120 kt, base 90 kt) are level holds at the pattern altitude, and all the descent is on final.

Numbers the profile does not give are this simulation's choices and are named below (SIM_*); the climb rate at Vy is
a seeded parameter of the plant (ac.climb_fpm in params/agl_common.txt), not a number here.

Two firmware images (this tree's, agl.txt, its version read from config.h; v1.65 as flown, agl_v165.txt), two final sink cases (A normal,
B gear down at idle) and two surfaces (concrete, grass) make eight scenarios. After running this, run
  nihil scenarios generate sim/twin/agl/sortie/scenarios/catalogue.json
to write the .scn files and MATRIX.txt.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
# The shared acceptance lines and phase helpers of the T2 catalogue: one definition for both catalogues. Importing it
# also sets the Windows console up (UTF-8 out, anything unprintable replaced): wrapping stdout a second time here
# would close the first wrapper's stream.
from make_catalogue import common_lines, program, threshold, HOLD, CLIMB, DESCEND, ROLL  # noqa: E402

CONFIG_H = os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", "firmware", "esp32s3_lidaragl", "main", "config.h"))


def tree_version():
    """This tree's FIRMWARE_VERSION, the non-demo one (config.h: #else branch of DEMO_MODE)."""
    import re
    with open(CONFIG_H, encoding="utf-8", errors="replace") as f:
        found = re.findall(r'#define\s+FIRMWARE_VERSION\s+"([^"]+)"', f.read())
    plain = [v for v in found if "DEMO" not in v]
    if not plain:
        raise SystemExit(f"no FIRMWARE_VERSION in {CONFIG_H}")
    return plain[0]


OUT = os.path.normpath(os.path.join(HERE, "..", "sortie", "scenarios", "catalogue.json"))
PROFILE = "docs/aircraft/GLASAIR_III_PROFILE.md"

# ---------------------------------------------------------------------------------------------------------------------
#  From the profile (cited by row; the value is the profile's)
# ---------------------------------------------------------------------------------------------------------------------
PATTERN_FT = 1000      # PROFILE "Not from the POH": pattern altitude 1000 ft above ground
FLARE_FT = 20          # PROFILE "Not from the POH": flare starts at 20 ft
TOUCH_GO_ROLL_S = 5    # PROFILE "Not from the POH": touch-and-go ground roll about 5 s
# PROFILE "Sink rates" (the final's sink) and PROFILE "Not from the POH" (the go-around height for that sink).
# A go-around begun at height h with sink v and pull-up a bottoms out at h - v^2 / (2 a). The softest pull-up the
# twin flies is the low corner of ac.accel_fps2 (16 ft/s^2, params/agl_common.txt), which loses 35 ft from a
# 2000 ft/min final but 122 ft from a 3750 ft/min one: begun at 100 ft, case B's go-around met the runway (seed 1,
# a fourth touchdown). Case B therefore begins its go-around at 150 ft, which bottoms out at 28 ft at the softest
# pull-up and still crosses the 100 rung at every seed.
CASES = {
    "A": (2000, "Sink rates, Normal approach", 100),
    "B": (3750, "Sink rates, Gear down at idle (3500 to 4000; 3750 mid-range)", 150),
}

# ---------------------------------------------------------------------------------------------------------------------
#  Not in the profile: this simulation's choices (named, listed in sim/twin/README.md)
# ---------------------------------------------------------------------------------------------------------------------
SIM_RAMP_S = 40.0          # parked after power-up before moving (boot, ground fill and some margin)
SIM_TAXI_FEW_M_S = 10.0    # "taxi a few metres": 10 s at walking pace
SIM_TAKEOFF_ROLL_S = 20.0  # ground roll to lift-off (as the T2 catalogue)
SIM_DOWNWIND_S = 60.0      # level downwind at 110 kt
SIM_BEFORE_BASE_S = 20.0   # level at 100 kt, gear down
SIM_BASE_S = 30.0          # level base at 90 kt
SIM_ROLLOUT_S = 20.0       # roll-out after a full-stop landing
SIM_TAXI_BACK_S = 120.0    # taxi back (longer than GROUND_RESET_MS, config.h: the ladder disarms on the ground)
SIM_PARK_S = 60.0          # parked at the end
SIM_RUN_S = 1300           # longest flight (slowest climb corner, case A) is ~1230 s

# Surfaces: the reach of the returns (PROFILE does not cover the sensor)
SURFACES = {
    "concrete": (None, "concrete: the SF30/C's rated 100 m (328 ft) on natural targets ([REF-001] p8 Table 2)"),
    "grass": (250, "grass: returns only from ~250 ft (config.h:430, the v1.62 flight; host_tests/test_flight.c:665-668)"),
}


def circuit(rate_fpm, end, go_around_ft):
    """Climb at Vy to the pattern, the three level legs, then final at the case's sink to `end`.

    end: "land" (full stop or touch-and-go: DESCEND to 0 with the profile's flare) or "go_around" (DESCEND to
    `go_around_ft`, the case's go-around height; the CLIMB that follows is the go-around)."""
    legs = [
        (CLIMB, 0, PATTERN_FT, 0),          # PROFILE Pattern procedure, Takeoff and climb (113 kt, Vy); rate: ac.climb_fpm
        (HOLD, SIM_DOWNWIND_S, 0, 0),       # PROFILE Pattern procedure, Downwind (110 kt, level)
        (HOLD, SIM_BEFORE_BASE_S, 0, 0),    # PROFILE Pattern procedure, Before base (100 kt, gear down below 120 kt)
        (HOLD, SIM_BASE_S, 0, 0),           # PROFILE Pattern procedure, Base (90 kt, level)
    ]
    if end == "land":
        legs.append((DESCEND, rate_fpm, 0, FLARE_FT))        # PROFILE Final (84 kt): all the descent
    else:
        legs.append((DESCEND, rate_fpm, go_around_ft, 0))    # PROFILE Final, to the go-around height
    return legs


def sortie(rate_fpm, go_around_ft):
    """PROFILE "The sortie", steps 1 to 9, as one phase program."""
    ph = []
    ph.append((HOLD, SIM_RAMP_S, 0, 0))                  # 1 power-up on the ramp
    ph.append((ROLL, SIM_TAXI_FEW_M_S, 0, 0))            # 2 taxi a few metres
    ph.append((ROLL, SIM_TAKEOFF_ROLL_S, 0, 0))          # 3 take-off ...
    ph += circuit(rate_fpm, "land", go_around_ft)        # 3-4 climb, full pattern, full-stop landing
    ph.append((ROLL, SIM_ROLLOUT_S, 0, 0))
    ph.append((ROLL, SIM_TAXI_BACK_S, 0, 0))             # 5 taxi back
    ph.append((ROLL, SIM_TAKEOFF_ROLL_S, 0, 0))          # 6 take-off, pattern, touch-and-go
    ph += circuit(rate_fpm, "land", go_around_ft)
    ph.append((ROLL, TOUCH_GO_ROLL_S, 0, 0))
    ph += circuit(rate_fpm, "go_around", go_around_ft)   # 7 pattern, go-around (the next CLIMB is the go-around)
    ph += circuit(rate_fpm, "land", go_around_ft)        # 8 pattern, full-stop landing
    ph.append((ROLL, SIM_ROLLOUT_S, 0, 0))
    ph.append((ROLL, SIM_TAXI_BACK_S, 0, 0))             # 9 taxi back and park
    ph.append((HOLD, SIM_PARK_S, 0, 0))
    assert len(ph) <= 32, "aircraft.h AGL_AC_MAX_PHASES"
    return ph


def main():
    ver = tree_version()
    cat = {
        "schema": "nihil-scenarios/1",
        "title": f"LidarAGL: one Glasair III sortie (GLASAIR_III_PROFILE.md), {ver} and v1.65 as flown",
        "defaults": {"host": "twin", "params": "agl.txt", "tier": "regression", "seeds": 3},
        "bindings": {"events": {"reach": {"set": "surface.reach_ft"}}},
        "scenarios": [],
    }
    for case, (rate, rate_src, go_around_ft) in CASES.items():
        for surf, (reach, surf_src) in SURFACES.items():
            for image, suffix, params, what in ((0, "", "agl.txt", f"{ver} (this tree), light sleep off"),
                                                (1, "_v165", "agl_v165.txt", "v1.65 as flown (tag pre-nihil), light sleep off")):
                env = program(*sortie(rate, go_around_ft))
                env["recorder.wav"] = 1      # what the pilot hears
                env["recorder.dump"] = 1     # the flight recorder, for the firmware's own AGL and events
                if reach is not None:
                    env["surface.reach_ft"] = reach
                # Rungs owed: a landing approach owes 200 down to 10 over concrete (300 sits in the reach's edge),
                # 100 down to 10 plus at most 200 over grass (200 is within the ragged band's second); the
                # go-around (from 100 or 150 ft, bottoming out below 100 ft) owes 200 and 100 (concrete) or 100
                # (grass). Three landings, one go-around.
                owed = 3 * 7 + 2 if reach is None else 3 * 6 + 1
                lines = common_lines() + [
                    ("rungs_owed", ">=", owed, "derived", f"three approaches to the ground and one go-around from {go_around_ft} ft cross the ladder with the sensor clean"),
                    ("touchdowns", "==", 3, "derived", "PROFILE The sortie: full stop, touch-and-go, full stop"),
                    ("tone_band_blocks", ">=", 1, "derived", "the approaches pass 100-20 ft armed with clean data"),
                ]
                cat["scenarios"].append({
                    "id": f"sortie_{case}_{surf}{suffix}",
                    "family": "sortie",
                    "title": f"Glasair III sortie, final at {rate} ft/min, over {surf}, {what}",
                    "description": (f"{PROFILE} 'The sortie' steps 1-9 in order: ramp power-up, taxi a few metres, "
                                    f"take-off and climb at Vy to the pattern, full pattern and full-stop landing, taxi "
                                    f"back; take-off, pattern, touch-and-go; pattern, go-around at {go_around_ft} ft; "
                                    f"pattern, full-stop landing, taxi back and park. Final sink {rate} ft/min "
                                    f"(PROFILE {rate_src}), flare from {FLARE_FT} ft. Surface {surf_src}. "
                                    f"Firmware {what}."),
                    "params": params,
                    "run_s": SIM_RUN_S,
                    "tier": "regression",
                    "tags": ["sortie", f"case-{case}", surf, "v1.65" if image else ver],
                    "environment": {"plant": env},
                    "thresholds": [threshold(*ln) for ln in lines],
                })
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        json.dump(cat, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(f"wrote {OUT}: {len(cat['scenarios'])} scenarios")


if __name__ == "__main__":
    main()
