# -*- coding: utf-8 -*-
# Interpreter: Python 3.10+ (standard library only); run as
#   python -I sim/twin/agl/tools/why_report.py --run <run dir> --out <results dir> [--prefix why_]
"""
Card WHY1: what the pilot heard, approach by approach and climb by climb, in every run of a run folder.

For each run (<scenario>_s<seed>) of a run_catalogue.py output folder it reads the trace (<stem>.csv: true height,
vertical speed, wheels on the ground, tone level, 100 ms rows) and the run summary (<stem>.agl.json: every word the
listener heard, with its clip and true height; every boot) and cuts the flight into segments by the truth:
  climb      the vertical speed above +300 ft/min in the air (take-off, after a touch-and-go, a go-around)
  approach   the vertical speed below -300 ft/min in the air, ended by a touchdown ("land") or a climb ("go-around")
Every word is put in the segment it starts in. Per run it writes one row of runs.csv: for each approach the numbers
heard (and the tone's audible time below 100 ft), for each climb the words heard, and the boots, the sensor alerts
("calib error"), "please reset unit on the ground" and "positive rate" counted over the flight. summary.csv folds the
seeds of each scenario and build together.
"""
import argparse
import csv
import io
import json
import os
import re
import sys

sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace", line_buffering=True)
sys.stderr = io.TextIOWrapper(sys.stderr.buffer, encoding="utf-8", errors="replace", line_buffering=True)

# Clip names (callouts.c labels) to the short words the tables use.
SHORT = {"three hundred": "300", "two hundred": "200", "one hundred": "100", "fifty": "50", "forty": "40",
         "thirty": "30", "twenty": "20", "ten": "10", "positive rate": "POSRATE", "check gear": "CHECKGEAR",
         "calib error": "ALERT", "please reset unit on the ground": "PLEASE-RESET"}
NUMBERS = {"300", "200", "100", "50", "40", "30", "20", "10"}
VS_FPM = 300.0          # segment threshold: a climb or a descent, not level flight or a flare's last feet
TONE_DBFS = -60.0       # params judge.tone_audible_dbfs: a tone block at or above this is audible


def short(clip):
    """The table's word for a clip name."""
    return SHORT.get(clip, clip)


def segments(rows):
    """Cut the truth into climbs and approaches: [(kind, t0, t1, end)] with end 'land' / 'go-around' / ''."""
    segs, cur = [], None
    for r in rows:
        air = r["on_ground"] < 0.5 and r["agl"] > 0.5
        kind = "climb" if (air and r["vs"] > VS_FPM) else "approach" if (air and r["vs"] < -VS_FPM) else None
        # The flare's last feet and the round-out stay in the approach until the wheels touch.
        if cur and cur[0] == "approach" and kind is None and air:
            kind = "approach"
        if kind != (cur[0] if cur else None):
            if cur:
                segs.append(cur)
            cur = [kind, r["t"], r["t"], ""] if kind else None
        elif cur:
            cur[2] = r["t"]
    if cur:
        segs.append(cur)
    out = []
    for i, s in enumerate(segs):
        if s[0] == "approach":
            nxt = segs[i + 1][0] if i + 1 < len(segs) else None
            s[3] = "go-around" if nxt == "climb" and (segs[i + 1][1] - s[2]) < 2.0 and \
                not any(r["on_ground"] > 0.5 for r in rows if s[2] <= r["t"] <= segs[i + 1][1]) else "land"
        out.append(tuple(s))

    # A segment is a real climb or approach only when it spans the ladder: from above 250 ft down below 150 ft (an
    # approach, the go-around at 100 ft included), or from below 150 ft up above 250 ft (a climb). Gusts in level
    # flight make short excursions past the speed threshold; they are not segments.
    def h_at(t):
        best = min(rows, key=lambda r: abs(r["t"] - t))
        return best["agl"]

    def spans(s):
        h0, h1 = h_at(s[1]), h_at(s[2])
        return (h0 > 250.0 and h1 < 150.0) if s[0] == "approach" else (h0 < 150.0 and h1 > 250.0)

    return [s for s in out if s[2] - s[1] >= 3.0 and spans(s)]


def read_trace(path):
    """The trace's rows: t, true height, vertical speed, on the ground, tone level."""
    rows = []
    with open(path, encoding="utf-8") as f:
        for r in csv.DictReader(f):
            rows.append({"t": float(r["t_s"]), "agl": float(r["agl_ft"]), "vs": float(r["vs_fpm"]),
                         "on_ground": float(r["on_ground"]), "tone": float(r["tone_dbfs"])})
    return rows


def analyse(stem):
    """One run: its segments with the words heard in each, and the flight's counts."""
    rows = read_trace(stem + ".csv")
    with open(stem + ".agl.json", encoding="utf-8") as f:
        summ = json.load(f)
    segs = segments(rows)
    words = summ.get("words", [])
    res = {"fw": summ.get("fw_version", "?"), "boots": len(summ.get("boots", [])), "approaches": [], "climbs": []}
    for kind, t0, t1, end in segs:
        heard = [w for w in words if t0 <= w["t_s"] <= t1 + (1.0 if kind == "approach" else 0.0)]
        item = {"t0": t0, "t1": t1, "end": end,
                "words": [f"{short(w['clip'])}@{w['true_agl_ft']:.0f}" for w in heard]}
        if kind == "approach":
            # Audible tone below 100 ft in this approach (100 ms rows).
            item["tone_s"] = 0.1 * sum(1 for r in rows if t0 <= r["t"] <= t1 and r["agl"] < 100.0 and r["tone"] >= TONE_DBFS)
            res["approaches"].append(item)
        else:
            res["climbs"].append(item)
    allw = [short(w["clip"]) for w in words]
    res["alerts"] = allw.count("ALERT")
    res["please_reset"] = allw.count("PLEASE-RESET")
    res["posrate"] = allw.count("POSRATE")
    res["posrate_where"] = [f"{w['t_s']:.1f}s@{w['true_agl_ft']:.0f}ft" for w in words if short(w["clip"]) == "POSRATE"]
    res["numbers"] = sum(1 for a in allw if a in NUMBERS)
    res["other"] = sorted({a for a in allw if a not in NUMBERS and a not in ("ALERT", "PLEASE-RESET", "POSRATE")})
    res["echo"] = summ.get("wire", {}).get("window_echo", 0)
    res["audio_fault_buffers"] = summ.get("wire", {}).get("audio_fault_buffers", 0)
    return res


def numbers_of(item):
    """The numbers heard in a segment, as '200 100 50'."""
    return " ".join(w.split("@")[0] for w in item["words"] if w.split("@")[0] in NUMBERS) or "-"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--run", required=True, help="run_catalogue.py output folder")
    ap.add_argument("--out", required=True, help="where runs.csv and summary.csv go")
    ap.add_argument("--prefix", default="", help="only scenarios whose name starts with this")
    a = ap.parse_args()
    with open(os.path.join(a.run, "results.json"), encoding="utf-8") as f:
        results = json.load(f)
    os.makedirs(a.out, exist_ok=True)
    rows = []
    for r in results["runs"]:
        sc, seed = r["scenario"], r["seed"]
        if not sc.startswith(a.prefix):
            continue
        stem = os.path.join(a.run, f"{sc}_s{seed}")
        if not os.path.exists(stem + ".agl.json"):
            continue
        x = analyse(stem)
        build = "v1.65" if sc.endswith("_v165") else x["fw"]
        base = re.sub(r"_v165$", "", sc)
        row = {"scenario": base, "build": build, "seed": seed, "verdict": r.get("verdict", "?"), "trace": r.get("hash", ""),
               "boots": x["boots"], "alerts": x["alerts"], "please_reset": x["please_reset"], "posrate": x["posrate"],
               "posrate_where": " ".join(x["posrate_where"]), "numbers_total": x["numbers"],
               "other_words": " ".join(x["other"]), "echo_frames": x["echo"], "audio_fault_buffers": x["audio_fault_buffers"]}
        for i, ap_ in enumerate(x["approaches"][:5]):
            row[f"ap{i + 1}_end"] = ap_["end"]
            row[f"ap{i + 1}_numbers"] = numbers_of(ap_)
            row[f"ap{i + 1}_tone_s"] = f"{ap_['tone_s']:.1f}"
            row[f"ap{i + 1}_other"] = " ".join(w for w in ap_["words"] if w.split("@")[0] not in NUMBERS)
        for i, c in enumerate(x["climbs"][:5]):
            row[f"climb{i + 1}_words"] = " ".join(c["words"]) or "-"
        rows.append(row)
    keys = []
    for r in rows:
        for k in r:
            if k not in keys:
                keys.append(k)
    with open(os.path.join(a.out, "runs.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys)
        w.writeheader()
        w.writerows(rows)
    # ---- one line per scenario and build: the approaches' numbers over the seeds -----------------------------------
    groups = {}
    for r in rows:
        groups.setdefault((r["scenario"], r["build"]), []).append(r)
    with open(os.path.join(a.out, "summary.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["scenario", "build", "seeds", "approaches_silent", "approaches", "numbers_heard_total",
                    "posrate_heard", "posrate_on_go_around_climb", "alerts", "please_reset", "boots"])
        for (sc, b), rs in sorted(groups.items()):
            n_ap = sum(1 for r in rs for k in r if k.endswith("_numbers"))
            silent = sum(1 for r in rs for k in r if k.endswith("_numbers") and r[k] == "-")
            ga = 0
            for r in rs:
                for k in r:
                    if k.endswith("_end") and r[k] == "go-around":
                        nxt = f"climb{int(k[2]) + 1}_words"   # the go-around is approach k; its climb is climb k+1
                        if "POSRATE" in r.get(nxt, ""):
                            ga += 1
            w.writerow([sc, b, len(rs), silent, n_ap, sum(r["numbers_total"] for r in rs), sum(r["posrate"] for r in rs),
                        ga, sum(r["alerts"] for r in rs), sum(r["please_reset"] for r in rs),
                        "/".join(str(r["boots"]) for r in rs)])
    print(f"why_report: {len(rows)} runs -> {a.out}/runs.csv, summary.csv")


if __name__ == "__main__":
    main()
