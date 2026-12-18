# -*- coding: utf-8 -*-
# Interpreter: Python 3.10+ (standard library only); run as  python -I sim/twin/agl/tools/make_realistic.py
"""
Write sim/twin/agl/realistic/scenarios/catalogue.json: the "realistic approaches" family (card SIM2).

The T2 catalogue flies a vertical beam onto one flat floor. These scenarios fly the 3-D flight instead (geo.enable 1,
sim/twin/agl/plant/geometry.h): the aircraft moves along the track at its groundspeed, pitches with its flight path
and angle of attack, banks in the turn to final, shakes in turbulence and gusts, and the beam, fixed to the airframe,
sweeps terrain that is not flat. Each scenario is flown on both builds: this tree's firmware (agl.txt) and v1.65 as
flown (agl_v165.txt). After running this, run  nihil scenarios generate sim/twin/agl/realistic/scenarios/catalogue.json
to write the .scn files and MATRIX.txt.

The pattern is defined here (pattern(), run_seconds()) and make_why.py imports it, so both families fly the same
circuit: ramp power-up, take-off, climb at Vy to the 1000 ft pattern, the level legs as one
hold, final to a touch-and-go; pattern, final to the go-around at 100 ft; pattern, final to a full stop
(docs/aircraft/GLASAIR_III_PROFILE.md "Pattern procedure", D-073).

The terrain under the final (TERRAINS) is NO SOURCE: there is no survey of the owner's runways. Each feature is a
plausible one (a wood, a road, a fence, a berm, rolling fields, a river valley, rising ground) placed where the normal
final (2000 ft/min at 84 kt: a 13 degree path, about 4.3 ft forward per ft of height) passes it inside the sensor's
328 ft reach. Positions are ft from the planned touchdown point, negative before it.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
# The shared acceptance lines and phase helpers of the T2 catalogue (also sets the console up for UTF-8).
from make_catalogue import common_lines, program, threshold, HOLD, CLIMB, DESCEND, ROLL  # noqa: E402

OUT = os.path.normpath(os.path.join(HERE, "..", "realistic", "scenarios", "catalogue.json"))

# ---------------------------------------------------------------------------------------------------------------------
#  From the profile (docs/aircraft/GLASAIR_III_PROFILE.md, cited by row; the value is the profile's)
# ---------------------------------------------------------------------------------------------------------------------
PATTERN_FT = 1000      # "Not from the POH": pattern altitude 1000 ft above ground
FLARE_FT = 20          # "Not from the POH": flare starts at 20 ft
GO_AROUND_FT = 100     # "Not from the POH": go-around starts at 100 ft
TOUCH_GO_ROLL_S = 5    # "Not from the POH": touch-and-go ground roll about 5 s
SINK_NORMAL = 2000     # "Sink rates, Normal approach"
SINK_IDLE = 3750       # "Sink rates, Gear down at idle" (3500 to 4000, mid-range)

# ---------------------------------------------------------------------------------------------------------------------
#  Not in the profile: this simulation's choices (as make_sortie.py)
# ---------------------------------------------------------------------------------------------------------------------
SIM_RAMP_S = 30.0          # parked after power-up (boot, 1 s ground fill, margin)
SIM_TAKEOFF_ROLL_S = 20.0  # ground roll to lift-off (as the T2 catalogue)
SIM_PATTERN_S = 60.0       # downwind + before base + base as one level hold
SIM_ROLLOUT_S = 20.0       # roll-out after the full stop
SIM_PARK_S = 20.0          # parked at the end

# Terrain feature kinds (sim/twin/agl/plant/geometry.h)
BLOCK, CANOPY, ROLLING, STEP, DARK = 1, 2, 3, 4, 5

# The terrain under the final, NO SOURCE (see the module text): (kind, x0, x1, h, a, p) per feature, at most 4.
TERRAINS = {
    "flat": [],
    # A wood whose canopy stands 50 ft, 20 ft deep, 20 % of the pulses through a gap to the ground (last-return mode
    # sees through foliage: [REF-001] p22), under the final from 300 down to 190 ft.
    "trees": [(CANOPY, -1300, -800, 50, 20, 0.2)],
    # The same wood with solid tops (dense conifers: no gaps).
    "trees_solid": [(BLOCK, -1300, -800, 50, 0, 0)],
    # A dark road (30 % of the runway's reflectance), a 6 ft fence and a 12 ft berm before the threshold.
    "road_fence_berm": [(DARK, -520, -480, 0, 0, 0.3), (BLOCK, -330, -329.5, 6, 0, 0), (BLOCK, -260, -230, 12, 0, 0)],
    # Rolling fields: 15 ft amplitude, 800 ft wavelength, out to the field's edge.
    "rolling": [(ROLLING, -6000, -400, 15, 800, 0)],
    # A river valley 40 ft below the runway under the final from about 370 to 160 ft.
    "valley": [(STEP, -1600, -700, -40, 0, 0)],
    # High ground 30 ft above the runway out to 900 ft before the touchdown point.
    "rising": [(STEP, -3000, -900, 30, 0, 0)],
    # All of it: rolling fields, the wood, the road and the fence.
    "mixed": [(ROLLING, -6000, -1300, 15, 800, 0), (CANOPY, -1300, -800, 50, 20, 0.2),
              (DARK, -520, -480, 0, 0, 0.3), (BLOCK, -330, -329.5, 6, 0, 0)],
}


def pattern(sink_fpm, cruise_s=0.0):
    """The flight: take-off, three circuits (touch-and-go, go-around at 100 ft, full stop). cruise_s: an extra level
    hold above the reach before the first final (a long cruise)."""
    circuit = [(CLIMB, 0, PATTERN_FT, 0), (HOLD, SIM_PATTERN_S, 0, 0)]       # climb rate: ac.climb_fpm (seeded)
    ph = [(HOLD, SIM_RAMP_S, 0, 0), (ROLL, SIM_TAKEOFF_ROLL_S, 0, 0)]
    ph += circuit
    if cruise_s > 0.0:
        ph.append((HOLD, cruise_s, 0, 0))
    ph += [(DESCEND, sink_fpm, 0, FLARE_FT), (ROLL, TOUCH_GO_ROLL_S, 0, 0)]             # approach 1: touch-and-go
    ph += circuit + [(DESCEND, sink_fpm, GO_AROUND_FT, 0)]                              # approach 2: go-around
    ph += circuit + [(DESCEND, sink_fpm, 0, FLARE_FT), (ROLL, SIM_ROLLOUT_S, 0, 0), (HOLD, SIM_PARK_S, 0, 0)]
    return ph


def run_seconds(sink_fpm, cruise_s=0.0):
    """Flight length on the slowest corners (climb 1000 ft/min: ac.climb_fpm low), plus 30 s of margin."""
    holds = SIM_RAMP_S + SIM_TAKEOFF_ROLL_S + 3 * SIM_PATTERN_S + TOUCH_GO_ROLL_S + SIM_ROLLOUT_S + SIM_PARK_S
    climbs = 3 * PATTERN_FT / (1000 / 60.0)
    finals = (PATTERN_FT + (PATTERN_FT - GO_AROUND_FT) + PATTERN_FT) / (sink_fpm / 60.0)
    return int(holds + climbs + finals + cruise_s + 30)


def terrain_env(name):
    """environment.plant entries for a terrain: the 3-D flight on, its features in slots 0..3."""
    env = {"geo.enable": 1}
    for i, (kind, x0, x1, h, a, p) in enumerate(TERRAINS[name]):
        env.update({f"terrain.f{i}.kind": kind, f"terrain.f{i}.x0": x0, f"terrain.f{i}.x1": x1,
                    f"terrain.f{i}.h": h, f"terrain.f{i}.a": a, f"terrain.f{i}.p": p})
    return env


def builds():
    """The two builds every scenario is flown on: (suffix, params file, words, tag)."""
    return (("", "agl.txt", "this tree's firmware", "tree"),
            ("_v165", "agl_v165.txt", "v1.65 as flown (tag pre-nihil)", "v1.65"))


def scenario(sid, family, title, what_flies, sink, env, injects=(), cruise_s=0.0, tags=()):
    """One catalogue entry per build for a flight on the pattern."""
    out = []
    for suffix, params, words, tag in builds():
        e = program(*pattern(sink, cruise_s))
        e.update(env)
        e["recorder.dump"] = 1      # the flight recorder, for tools/why_report.py and flightlog.py decode
        lines = common_lines() + [
            ("touchdowns", "==", 2, "derived", "the pattern: a touch-and-go and a full stop (the go-around does not land)"),
        ]
        sc = {
            "id": f"{sid}{suffix}",
            "family": family,
            "title": f"{title} ({words})",
            "description": (f"{what_flies} Ramp power-up, take-off, climb at Vy (ac.climb_fpm) to {PATTERN_FT} ft, "
                            f"{SIM_PATTERN_S:.0f} s level{', then %.0f s more level' % cruise_s if cruise_s else ''}, "
                            f"final at {sink} ft/min to a touch-and-go (flare from {FLARE_FT} ft); pattern, final to "
                            f"the go-around at {GO_AROUND_FT} ft; pattern, final to a full stop "
                            f"(docs/aircraft/GLASAIR_III_PROFILE.md, D-073). Firmware {words}."),
            "params": params,
            "run_s": run_seconds(sink, cruise_s),
            "tier": "regression",
            "tags": [family, tag] + list(tags),
            "environment": {"plant": e},
            "thresholds": [threshold(*ln) for ln in lines],
        }
        if injects:
            sc["environment"]["injects"] = [{"t": t, "event": ev, "value": v} for (t, ev, v) in injects]
        out.append(sc)
    return out


def realistic():
    """The realistic approaches: every terrain, then the harder flights over the mixed terrain."""
    S = []
    for name in TERRAINS:
        S += scenario(f"real_{name}", "realistic", f"3-D flight over {name.replace('_', ', ')} terrain",
                      f"The 3-D flight (geometry.h) over the '{name}' terrain of make_realistic.py.", SINK_NORMAL,
                      terrain_env(name), tags=["terrain"])
    mixed = terrain_env("mixed")
    S += scenario("real_fast_mixed", "realistic", "Fast final: 120 kt with a 20 kt tailwind (140 kt over the ground)",
                  "The 3-D flight over the mixed terrain, the final flown at 120 kt (NO SOURCE: a fast final, gear down "
                  "under the profile's Vle 122 kt, flaps up above its Vfe 104 kt) with a 20 kt tailwind (NO SOURCE).",
                  SINK_NORMAL,
                  {**mixed, "geo.final_kt": 120, "geo.wind_kt": -20}, tags=["speed"])
    S += scenario("real_steep_mixed", "realistic", "Gear-down idle final (3750 ft/min) over the mixed terrain",
                  "The 3-D flight over the mixed terrain at the profile's gear-down idle sink.", SINK_IDLE, mixed,
                  tags=["sink"])
    S += scenario("real_low_turn_mixed", "realistic", "Descending turn to final rolled out at 200 ft, 30 deg bank",
                  "The 3-D flight over the mixed terrain, the base-to-final turn flown descending at 30 deg of bank "
                  "and rolled out at 200 ft (NO SOURCE: a low turn to final).", SINK_NORMAL,
                  {**mixed, "geo.turn_end_ft": 200, "geo.bank_deg": 30}, tags=["bank"])
    S += scenario("real_rough_mixed", "realistic", "Rough air: 4 deg attitude turbulence, 4 ft gusts",
                  "The 3-D flight over the mixed terrain in rough air (NO SOURCE: 4 deg and 4 ft, 1 sigma).",
                  SINK_NORMAL, {**mixed, "geo.turb_deg": 4, "geo.gust_ft": 4}, tags=["turbulence"])
    S += scenario("real_audio_clock", "realistic", "Vibration on the I2S clock: the DAC drops out 0.3 s every 20 s",
                  "The 3-D flight over the mixed terrain with an intermittent I2S clock line (audio.fault_kind 1, "
                  "NO SOURCE: good 20 s, broken 0.3 s on average): the PCM5102A mutes and restarts ([REF-005] p15, p33).",
                  SINK_NORMAL, {**mixed, "audio.fault_kind": 1, "audio.good_mean_s": 20, "audio.bad_mean_s": 0.3},
                  tags=["vibration", "audio"])
    S += scenario("real_audio_data", "realistic", "Vibration on the I2S data line: 0.3 s of garble every 20 s",
                  "The 3-D flight over the mixed terrain with an intermittent I2S DIN line (audio.fault_kind 2, NO "
                  "SOURCE: good 20 s, broken 0.3 s on average).", SINK_NORMAL,
                  {**mixed, "audio.fault_kind": 2, "audio.good_mean_s": 20, "audio.bad_mean_s": 0.3},
                  tags=["vibration", "audio"])
    S += scenario("real_power_vib", "realistic", "Vibration on the supply lead: a reset every 100 s on average in the air",
                  "The 3-D flight over the mixed terrain with random brown-out resets while airborne (vib.brownout_hz "
                  "0.01, NO SOURCE).", SINK_NORMAL, {**mixed, "vib.brownout_hz": 0.01}, tags=["vibration", "power"])
    return S


def main():
    cat = {
        "schema": "nihil-scenarios/1",
        "title": "LidarAGL: realistic approaches, the 3-D flight over terrain (card SIM2), both builds",
        "defaults": {"host": "twin", "params": "agl.txt", "tier": "regression", "seeds": 3},
        "bindings": {"events": {
            "garbage_on": {"set": "fault.garbage", "value": 1},
            "garbage_off": {"set": "fault.garbage", "value": 0},
            "brownout": {"command": "brownout"},
        }},
        "scenarios": realistic(),
    }
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        json.dump(cat, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(f"wrote {OUT}: {len(cat['scenarios'])} scenarios")


if __name__ == "__main__":
    main()
