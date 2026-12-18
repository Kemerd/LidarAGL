# -*- coding: utf-8 -*-
# Interpreter: Python 3.10+ (standard library only); run as  python -I sim/twin/agl/tools/make_why.py
"""
Write sim/twin/agl/why/scenarios/catalogue.json: card WHY1, "why were the flown v1.65's approaches silent?".

The owner's report (fact): on approaches the box said NO callouts at all; on a go-around he thinks he heard "positive
rate" or something odd. Each scenario below is one hypothesis (or one point of a sweep) flown on both builds: v1.65
as flown (agl_v165.txt, tag pre-nihil) and this tree's firmware (agl.txt). After running this, run
  nihil scenarios generate sim/twin/agl/why/scenarios/catalogue.json
to write the .scn files and MATRIX.txt.

Two flights:
  - the pattern of make_realistic.py (take-off, touch-and-go, go-around at 100 ft, full stop), optionally with a long
    cruise above the reach before the first final;
  - the T3 sortie of make_sortie.py (docs/aircraft/GLASAIR_III_PROFILE.md "The sortie": full stop, taxi back,
    touch-and-go, go-around, full stop).
Every number is cited where it is used. The swept unknowns (the effective reach, the housing's scatter, the faults'
rates) are NO SOURCE: each sweep point is its own scenario, and the sweep is the low..high range. The 3-D flight's
own unknowns (angle of attack, mount tilt, bank, turbulence, wind) are the params' NO SOURCE triples, flown at their
low, nominal and high corners by seeds 1, 2 and 3.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
# The shared pattern, terrains and per-build scenario writer (make_realistic.py), the sortie's phase program
# (make_sortie.py) and the shared acceptance lines (make_catalogue.py, which also sets the console up for UTF-8).
from make_catalogue import common_lines, program, threshold  # noqa: E402
from make_realistic import SINK_NORMAL, SINK_IDLE, builds, scenario, terrain_env  # noqa: E402
from make_sortie import sortie, SIM_RUN_S  # noqa: E402

OUT = os.path.normpath(os.path.join(HERE, "..", "why", "scenarios", "catalogue.json"))

SIM_GARBAGE_ON_S = 125.0   # garbage on from here: before the first final on every climb-rate corner (sim's choice)
SIM_CRUISE_S = 1200.0      # a long cruise: 20 minutes level above the reach (as the T2 catalogue's long_run)

# The swept unknowns (NO SOURCE): see the README's hypotheses table for why each range
REACHES = (250, 150, 100, 60, 30)     # effective reach behind the window, ft of range (328 = rated, [REF-001] p8)
SINKS = (1000, 3000, SINK_IDLE)        # 1000 below the normal final, up to gear-down idle (profile)
LOST_230 = 230                         # the out-of-range value the product guide names ([REF-001] p31; B-LID-02)


def hypotheses():
    """Every hypothesis on the pattern: (id, title, hypothesis, sink, env, injects, cruise_s)."""
    S = []

    def add(sid, title, hyp, sink=SINK_NORMAL, env=None, injects=(), cruise_s=0.0):
        S.append((sid, title, hyp, sink, env or {}, list(injects), cruise_s))

    # ---- the baseline: a healthy unit on the pattern ------------------------------------------------------------------
    add("base", "Healthy unit, rated reach, 2000 ft/min finals", "baseline")
    add("long_cruise", "Healthy unit, 20 min level above the reach before the first final", "c: dynamics",
        cruise_s=SIM_CRUISE_S)
    # ---- (f) the sensor's no-return value: 230 cm ([REF-001] p31) instead of 16000 (firmware's SF30_LOST_SIGNAL_CM) -
    add("lost_230", "The sensor sends 230 cm out of range", "f: lost 230", env={"sensor.lost_cm": LOST_230})
    add("posrate_lost_230", "Positive rate ON, the sensor sends 230 cm out of range", "f: lost 230",
        env={"cfg.posrate": 1, "sensor.lost_cm": LOST_230})
    add("posrate_lost_230_pre0", "Positive rate ON, 230 cm out of range, the last good reading repeated before it",
        "f: lost 230", env={"cfg.posrate": 1, "sensor.lost_cm": LOST_230, "sensor.pre_mode": 0})
    add("posrate_lost_230_cruise", "Positive rate ON, 230 cm out of range, 20 min cruise before the first final",
        "f: lost 230", env={"cfg.posrate": 1, "sensor.lost_cm": LOST_230}, cruise_s=SIM_CRUISE_S)
    add("posrate_lost_230_3750", "Positive rate ON, 230 cm out of range, finals at 3750 ft/min", "f: lost 230",
        sink=SINK_IDLE, env={"cfg.posrate": 1, "sensor.lost_cm": LOST_230})
    # ---- (a) window loss / dirt / a dark surface: the effective reach ---------------------------------------------------
    for r in REACHES:
        add(f"reach_{r}", f"Effective reach {r} ft (window loss, dirt, a dark surface)", "a: reach",
            env={"surface.reach_ft": r})
    # ---- (c) speed: the sink on final -------------------------------------------------------------------------------
    for s in SINKS:
        add(f"sink_{s}", f"Finals at {s} ft/min", "c: dynamics", sink=s)
    add("sink_3750_reach_150", "Finals at 3750 ft/min with a 150 ft reach", "c: dynamics", sink=SINK_IDLE,
        env={"surface.reach_ft": 150})
    # ---- (d) vibration: line garbage, byte loss and power dropouts --------------------------------------------------------
    add("garbage_pattern", "Garbage on the sensor line from the first pattern to the end", "d: line",
        injects=[(SIM_GARBAGE_ON_S, "garbage_on", 1)])
    add("byte_loss_5pct", "5 % of the sensor line's bytes lost all flight (a marginal connector)", "d: line",
        env={"fault.byte_loss": 0.05})
    add("brownout_900", "One brown-out reset at 900 ft on the first final (above the reach)", "d: power",
        env={"fault.brownout_at_ft": 900})
    add("brownout_150", "One brown-out reset at 150 ft on the first final", "d: power",
        env={"fault.brownout_at_ft": 150})
    add("brownout_x3_900", "Three brown-outs 7 s apart from 900 ft on the first final (all above the reach)",
        "d: power", env={"fault.brownout_at_ft": 900, "fault.brownouts_n": 3, "fault.brownout_every_s": 7.0})
    add("brownout_x3_400", "Three brown-outs 5 s apart from 400 ft on the first final (across the reach)",
        "d: power", env={"fault.brownout_at_ft": 400, "fault.brownouts_n": 3, "fault.brownout_every_s": 5.0})
    add("brownout_every_45s", "Eight brown-outs 45 s apart from 900 ft on the first final (a loose supply lead)",
        "d: power", env={"fault.brownout_at_ft": 900, "fault.brownouts_n": 8, "fault.brownout_every_s": 45.0})
    add("posrate_brownout_900", "Positive rate ON, brown-out at 900 ft on the first final", "d: power",
        env={"cfg.posrate": 1, "fault.brownout_at_ft": 900})
    add("audio_clock", "Intermittent I2S clock: the DAC drops out 0.3 s every 20 s on average", "d: audio",
        env={"audio.fault_kind": 1, "audio.good_mean_s": 20, "audio.bad_mean_s": 0.3})
    # ---- (e) saved settings --------------------------------------------------------------------------------------------
    add("cfg_tone_only", "Saved audio mode: tone only (AUDIO_MODE_MONO_TONE)", "e: settings", env={"cfg.audio_mode": 3})
    add("cfg_start_10", "Saved callout start altitude 10 ft (the lowest the menu offers)", "e: settings",
        env={"cfg.start_alt_ft": 10})
    add("posrate", "Positive rate saved ON, healthy unit", "e: settings", env={"cfg.posrate": 1})
    add("posrate_reach_60", "Positive rate ON, 60 ft reach", "e: settings", env={"cfg.posrate": 1, "surface.reach_ft": 60})
    # ---- (b) the real flight: attitude, mount, terrain (the 3-D flight, geometry.h) -------------------------------------
    mixed = terrain_env("mixed")
    add("real_flat", "3-D flight over flat ground", "b: 3-D flight", env=terrain_env("flat"))
    add("real_mixed", "3-D flight over rolling fields, a wood, a road and a fence", "b: 3-D flight", env=mixed)
    add("real_mixed_posrate", "Positive rate ON, 3-D flight over the mixed terrain", "b: 3-D flight",
        env={**mixed, "cfg.posrate": 1})
    add("real_mixed_posrate_lost_230", "Positive rate ON, 230 cm out of range, 3-D flight over the mixed terrain",
        "b: 3-D flight", env={**mixed, "cfg.posrate": 1, "sensor.lost_cm": LOST_230})
    add("real_trees_solid_3750", "3-D flight over a solid tree line at 3750 ft/min", "b: 3-D flight", sink=SINK_IDLE,
        env=terrain_env("trees_solid"))
    add("real_valley", "3-D flight over a river valley 40 ft below the runway", "b: 3-D flight",
        env=terrain_env("valley"))
    # ---- (a') diffuse scatter from the housing, in flight only (contamination). The 7 deg window tilt designs the mirror
    #      echo out (cad/lidaragl_housing) and the owner's ground test read cleanly, so only a reading of the housing
    #      wall when the ground gives no return is flown (150 cm: above the lens floor ground_ref - GROUND_BELOW_DEV_FT
    #      = 1.5 ft = 46 cm, so the box takes it as a height) ------------------------------------------------------------
    add("posrate_scatter_last_150", "Positive rate ON, scatter read at 150 cm when the ground gives no return",
        "a: scatter", env={"cfg.posrate": 1, "window.echo_p": 1.0, "window.echo_cm": 150, "window.echo_first": 0})
    return S


def sortie_scenarios():
    """The T3 sortie (make_sortie.py) with the 230 cm no-return value and positive rate ON, both sinks."""
    out = []
    for case, sink in (("A", SINK_NORMAL), ("B", SINK_IDLE)):
        for suffix, params, words, tag in builds():
            env = program(*sortie(sink))
            env.update({"recorder.dump": 1, "cfg.posrate": 1, "sensor.lost_cm": LOST_230})
            out.append({
                "id": f"why_sortie_{case}_posrate_lost_230{suffix}",
                "family": "why",
                "title": f"T3 sortie at {sink} ft/min, positive rate ON, 230 cm out of range ({words})",
                "description": ("Hypothesis f: the sensor's no-return value. docs/aircraft/GLASAIR_III_PROFILE.md 'The "
                                "sortie' steps 1-9 (make_sortie.py), concrete, the sensor sending 230 cm when nothing "
                                "is in range ([REF-001] p31; B-LID-02 open; the firmware assumes 16000), positive rate "
                                f"saved ON. Firmware {words}."),
                "params": params,
                "run_s": SIM_RUN_S,
                "tier": "regression",
                "tags": ["why", "f", tag],
                "environment": {"plant": env},
                "thresholds": [threshold(*ln) for ln in common_lines()],
            })
    return out


def main():
    cat = {
        "schema": "nihil-scenarios/1",
        "title": "LidarAGL card WHY1: why the flown v1.65 approaches were silent (v1.65 as flown and this tree)",
        "defaults": {"host": "twin", "params": "agl.txt", "tier": "regression", "seeds": 3},
        "bindings": {"events": {
            "garbage_on": {"set": "fault.garbage", "value": 1},
            "garbage_off": {"set": "fault.garbage", "value": 0},
            "brownout": {"command": "brownout"},
        }},
        "scenarios": [],
    }
    for sid, title, hyp, sink, env, injects, cruise_s in hypotheses():
        cat["scenarios"] += scenario(f"why_{sid}", "why", title, f"Hypothesis {hyp}.", sink, env, injects, cruise_s,
                                     tags=[hyp.split(":")[0].strip()])
    cat["scenarios"] += sortie_scenarios()
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        json.dump(cat, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(f"wrote {OUT}: {len(cat['scenarios'])} scenarios")


if __name__ == "__main__":
    main()
