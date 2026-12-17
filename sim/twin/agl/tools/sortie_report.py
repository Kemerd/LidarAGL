# -*- coding: utf-8 -*-
# Interpreter: Python 3.10+ (standard library only); run as
#   python -I sim/twin/agl/tools/sortie_report.py --run <run folder> --out <results folder> --wav-dir <folder>
"""
Turn the T3 sortie runs into what the owner reads: per run, a graph of the true height, the firmware's own height and
every callout and skip against time, a table of every rung of every approach, and the audio as heard.

Inputs, per run in the run folder (written by run_catalogue.py --folder sim/twin/agl/sortie):
  <stem>.agl.json            the judge's words (true height at each start), the true rung crossings and their outcome
  <stem>.csv                 the trace: true height every 100 ms
  <stem>.console.txt         the firmware's console at virtual time ("callout 40 ft skipped: ...")
  <stem>.flightlog.bin       the flight recorder; decoded here by the project's own decoder (tools/flightlog/flightlog.py)
  <stem>.wav                 what the pilot hears, the whole flight (copied to --wav-dir: one is ~80 MB, past the
                             results tree's 50 MB a file, so the whole-flight audio stays out of the repository)

Outputs in --out:
  graphs/<stem>.csv, graphs/<stem>.graph.json   true AGL, firmware AGL (the recorder's DECISION records, 10 Hz), and
                                                every word heard, every logged skip and every missing rung as events
  rungs.md                                      per build, case, surface and seed: each approach, each rung
  rungs.csv                                     the same, one row per rung and approach
  audio/<stem>_ap<k>.wav                        seed 1's approaches as heard, from 3 s before the first rung to 4 s
                                                after the last (one channel when the two are the same sample for
                                                sample; the firmware pans voice and tone, so usually two)
  audio_index.csv                               every audio file, seeds 1 to 3: path, bytes, seconds, sha256
In --wav-dir (outside the repository, the results tree's rule for bulky output): every whole flight and every
approach excerpt of every seed (approaches/).
The recorder's session k is the run's boot k (the plant starts the recorder empty; each boot opens a session), and
its t_ms counts from that boot, so a record's virtual time is the boot's time plus t_ms.
"""
import argparse
import csv
import glob
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import wave

# Windows console: UTF-8 out, anything unprintable replaced rather than raised.
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace")

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
DECODER = os.path.join(ROOT, "tools", "flightlog", "flightlog.py")

# The SF30/C ladder, highest first (sensor_profile.c; the decision's armed_mask LSB is callouts[0])
LADDER = [300, 200, 100, 50, 40, 30, 20, 10]
APPROACH_NAMES = ["1 full-stop landing", "2 touch-and-go", "3 go-around at 100 ft", "4 full-stop landing"]

# Console lines (app_main.c): "callout 50 ft (state=4)" and, from v1.66 on, "callout 40 ft skipped: <reason> (state=4)"
RX_CON = re.compile(r"^\s*([0-9.]+)\s+[IWE] \(\d+\) app: callout (\d+) ft(?: skipped: (.*?))? \(state=\d+\)")


def decode_recorder(bin_path):
    """Run the project's decoder once; returns its output folder (or None when the image is missing)."""
    if not os.path.isfile(bin_path):
        return None
    out_dir = os.path.splitext(bin_path)[0] + "_decoded"
    if not os.path.isfile(os.path.join(out_dir, "decisions.csv")):
        subprocess.run([sys.executable, "-I", DECODER, "decode", bin_path, "--sessions", "0"],
                       cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace", check=False)
    return out_dir if os.path.isfile(os.path.join(out_dir, "decisions.csv")) else None


def session_clock(rows, boots):
    """Map recorder session ids to the virtual time of the boot that opened them (in order)."""
    sids = sorted({int(r["session"]) for r in rows})
    return {sid: boots[i]["t_s"] for i, sid in enumerate(sids) if i < len(boots)}


def read_csv(path):
    with open(path, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def nearest_decision(dec, t):
    """The last decision at or before t (dec sorted by time), or None."""
    lo, hi, best = 0, len(dec) - 1, None
    while lo <= hi:
        mid = (lo + hi) // 2
        if dec[mid]["t"] <= t:
            best = dec[mid]
            lo = mid + 1
        else:
            hi = mid - 1
    return best


def approaches(crossings):
    """Split the downward rung crossings into approaches: a new one begins where a rung is not below the last."""
    out, cur, prev = [], [], None
    for c in crossings:
        if prev is not None and c["rung_ft"] >= prev:
            out.append(cur)
            cur = []
        cur.append(c)
        prev = c["rung_ft"]
    if cur:
        out.append(cur)
    return out


def evidence(d):
    """The firmware's own view at a moment, from a DECISION record."""
    if d is None:
        return "no decision record (box not running)"
    return (f"fw state {d['state']}, fw AGL {d['agl']:.0f} ft, range tracker {d['trk']} "
            f"(rf_tracking {d['tracking']}), ladder armed {d['armed']}")


def touchdowns(trace):
    """Virtual times the wheels met the surface (the trace's on_ground going 0 -> 1)."""
    out, prev = [], None
    for tr in trace:
        g = int(float(tr["on_ground"]))
        if prev == 0 and g == 1:
            out.append(float(tr["t_s"]))
        prev = g
    return out


def rung_rows(run, dec, con, ev, t_late, tds):
    """One row per rung per approach: what was heard, skipped or missing, and why.

    tds: touchdown times; a heard word's row carries the time from its start to the next one."""
    words = [w for w in run["words"] if w["class"] not in ("alert", "unidentified", "other")]
    rows = []
    for k, ap in enumerate(approaches(run["crossings"])):
        name = APPROACH_NAMES[k] if k < len(APPROACH_NAMES) else f"{k + 1}"
        t_lo = ap[0]["t_s"] - 30.0
        t_hi = ap[-1]["t_s"] + 10.0
        for c in ap:
            R, t = c["rung_ft"], c["t_s"]
            row = {"approach": name, "rung_ft": R, "crossed_s": round(t, 2), "sink_fpm": c["sink_fpm"],
                   "owed": c["owed"], "verdict": c["outcome"], "said": "", "detail": "", "heard_ft": "",
                   "to_touchdown_s": ""}
            # ---- heard: the judge matched a word to this crossing
            if c.get("word_t_s", -1) >= 0:
                h = c["word_true_agl_ft"]
                row["said"] = "heard"
                row["heard_ft"] = round(h, 1)
                # Time from the word's start to the next touchdown (none on a go-around that stays airborne)
                nxt = [x for x in tds if x >= c["word_t_s"] - 0.05]
                if nxt and nxt[0] - c["word_t_s"] < 60.0:
                    row["to_touchdown_s"] = round(nxt[0] - c["word_t_s"], 2)
                if c["outcome"] == "late":
                    # Late: started below the latest on-time height (the crossing, minus T_late of sink)
                    lim = R - (c["sink_fpm"] / 60.0) * t_late
                    row["detail"] = f"heard at {h:.0f} ft, late by {lim - h:.0f} ft"
                    # Why: when the logic fired it (console) and what the voice was still saying then
                    fired = [s for s in con if s["ft"] == R and not s["reason"] and t_lo <= s["t"] <= t_hi]
                    prev = [x for x in words if x["end_s"] <= c["word_t_s"] + 1e-3 and x["t_s"] < c["word_t_s"]]
                    if fired:
                        row["detail"] += f"; fired at {fired[0]['t']:.2f} s (console \"callout {R} ft\")"
                    if prev and fired and prev[-1]["end_s"] > fired[0]["t"]:
                        row["detail"] += (f", queued behind \"{prev[-1]['clip']}\" until {prev[-1]['end_s']:.2f} s, "
                                          f"started at {c['word_t_s']:.2f} s")
                else:
                    row["detail"] = f"heard at {h:.0f} ft"
                if row["to_touchdown_s"] != "":
                    row["detail"] += f", {row['to_touchdown_s']:.2f} s before touchdown"
                rows.append(row)
                continue
            # ---- not heard: a logged skip (console, v1.66 on), a recorder skip event, or missing
            skip = [s for s in con if s["ft"] == R and s["reason"] and t_lo <= s["t"] <= t_hi]
            stale = [e for e in ev if e["event"] == "CALLOUT_STALE_SKIPPED" and e["ft_a"] == R and t_lo <= e["t"] <= t_hi]
            lowwin = [e for e in ev if e["event"] == "CALLOUT_SKIPPED_LOW_RUNGS_WIN" and e["ft_a"] == R
                      and t_lo <= e["t"] <= t_hi]
            fired = [s for s in con if s["ft"] == R and not s["reason"] and t_lo <= s["t"] <= t_hi]
            if skip:
                row["said"] = "skipped"
                row["detail"] = f"skipped at {skip[0]['t']:.2f} s: \"{skip[0]['reason']}\" (console)"
            elif lowwin:
                row["said"] = "skipped"
                row["detail"] = f"skipped at {lowwin[0]['t']:.2f} s: recorder CALLOUT_SKIPPED_LOW_RUNGS_WIN (kept {lowwin[0]['ft_b']} ft)"
            elif stale:
                row["said"] = "skipped"
                row["detail"] = (f"skipped at {stale[0]['t']:.2f} s by the audio task as stale: recorder "
                                 f"CALLOUT_STALE_SKIPPED (newer {stale[0]['ft_b']} ft kept)")
            elif fired:
                row["said"] = "missing"
                row["detail"] = (f"fired by the logic at {fired[0]['t']:.2f} s (console \"callout {R} ft\") but no word "
                                 f"heard; {evidence(nearest_decision(dec, fired[0]['t']))}")
            else:
                # owed 0: the twin's truth says the sensor could not see the surface (or the box was not running)
                # for RF_BREAK_S at the crossing; no altimeter could have said it
                row["said"] = "missing" if c["owed"] else "missing, not owed"
                row["detail"] = f"never fired; at the crossing: {evidence(nearest_decision(dec, t))}"
            rows.append(row)
    return rows


def excerpt(src, dst, t0, t1):
    """Write src's [t0, t1) to dst; one channel when left and right are identical there (nothing is lost)."""
    with wave.open(src, "rb") as w:
        ch, sw, fs, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        f0 = max(0, int(t0 * fs))
        f1 = min(n, int(t1 * fs))
        if f1 <= f0 or sw != 2:
            return False
        w.setpos(f0)
        raw = w.readframes(f1 - f0)
    out_ch = ch
    if ch == 2:
        import array
        a = array.array("h")
        a.frombytes(raw)
        if a[0::2] == a[1::2]:
            raw = a[0::2].tobytes()
            out_ch = 1
    with wave.open(dst, "wb") as o:
        o.setnchannels(out_ch)
        o.setsampwidth(sw)
        o.setframerate(fs)
        o.writeframes(raw)
    return True


def main():
    ap = argparse.ArgumentParser(description="T3 sortie: graphs, rung tables and audio from a run folder")
    ap.add_argument("--run", required=True, help="run folder (run_catalogue.py --out)")
    ap.add_argument("--out", required=True, help="results folder (docs/data/twin_sortie/<date>)")
    ap.add_argument("--wav-dir", required=True, help="folder the WAV files are moved to (outside the repository)")
    a = ap.parse_args()
    run_dir = os.path.abspath(a.run)
    out_dir = os.path.abspath(a.out)
    gdir = os.path.join(out_dir, "graphs")
    os.makedirs(gdir, exist_ok=True)
    os.makedirs(a.wav_dir, exist_ok=True)

    all_rows, index, audio = [], [], []
    for jpath in sorted(glob.glob(os.path.join(run_dir, "*.agl.json"))):
        stem = os.path.basename(jpath)[:-len(".agl.json")]
        with open(jpath, encoding="utf-8") as f:
            run = json.load(f)
        m = re.match(r"sortie_([AB])_(concrete|grass)(_v165)?_s(\d+)$", stem)
        if not m:
            continue
        case, surf, v165, seed = m.group(1), m.group(2), bool(m.group(3)), int(m.group(4))
        # The build is the firmware's own version string, as the run recorded it
        build = run.get("fw_version") or ("v1.65" if v165 else "?")
        t_late = run["windows"]["t_late_s"]

        # ---- the firmware's own record: decisions (AGL, state) and events, at virtual time
        dec, ev = [], []
        ddir = decode_recorder(os.path.join(run_dir, stem + ".flightlog.bin"))
        if ddir:
            drows = read_csv(os.path.join(ddir, "decisions.csv"))
            clock = session_clock(drows, run["boots"])
            for r in drows:
                sid = int(r["session"])
                if sid not in clock:
                    continue
                dec.append({"t": clock[sid] + int(r["t_ms"]) / 1000.0, "agl": float(r["agl_ft"]), "state": r["state"],
                            "tracking": int(r["tracking"]), "trk": r["trk_state"], "armed": int(r["armed"])})
            dec.sort(key=lambda d: d["t"])
            for r in read_csv(os.path.join(ddir, "events.csv")):
                sid = int(r["session"])
                if sid not in clock:
                    continue
                ia, ib = int(r["a"]), int(r["b"])
                ida = [10, 20, 30, 40, 50, 100, 200, 300, 400, 500, 600]   # callouts.h callout_id_t order
                ev.append({"t": clock[sid] + int(r["t_ms"]) / 1000.0, "event": r["event"],
                           "ft_a": ida[ia] if 0 <= ia < len(ida) else ia, "ft_b": ida[ib] if 0 <= ib < len(ida) else ib})

        # ---- console: callouts fired and (v1.66 on) skips with their reason
        con = []
        with open(os.path.join(run_dir, stem + ".console.txt"), encoding="utf-8", errors="replace") as f:
            for line in f:
                mm = RX_CON.match(line)
                if mm:
                    con.append({"t": float(mm.group(1)), "ft": int(mm.group(2)), "reason": mm.group(3) or ""})

        trace = read_csv(os.path.join(run_dir, stem + ".csv"))
        tds = touchdowns(trace)
        rows = rung_rows(run, dec, con, ev, t_late, tds)
        for r in rows:
            r.update({"build": build, "case": case, "surface": surf, "seed": seed})
        all_rows += rows

        # ---- graph table: true height (trace, 100 ms) and the firmware's height (last decision, held)
        gcsv = os.path.join(gdir, stem + ".csv")
        di = 0
        with open(gcsv, "w", encoding="utf-8", newline="") as f:
            w = csv.writer(f)
            w.writerow(["t_s", "true_agl_ft", "fw_agl_ft"])
            for tr in trace:
                t = float(tr["t_s"])
                while di + 1 < len(dec) and dec[di + 1]["t"] <= t:
                    di += 1
                fw = ""
                if dec and dec[di]["t"] <= t and t - dec[di]["t"] <= 1.0 and int(float(tr["box_on"])):
                    fw = f"{dec[di]['agl']:.1f}"
                w.writerow([f"{t:.2f}", tr["agl_ft"], fw])

        # ---- events on the graph: words heard, logged skips, missing rungs
        notes = []
        for wd in run["words"]:
            # The alert's clip is the firmware's calibration_error.pcm (callouts.c), also the in-flight sensor alarm
            what = "sensor-failure alert" if wd["class"] == "alert" else f"\"{wd['clip']}\""
            notes.append({"kind": "event", "x": round(wd["t_s"], 2),
                          "label": f"{what} heard at {wd['true_agl_ft']:.0f} ft ({wd['class']})"})
        for r in rows:
            if r["said"] == "skipped":
                notes.append({"kind": "event", "x": r["crossed_s"], "label": f"{r['rung_ft']} skipped: {r['detail']}",
                              "severity": "warning"})
            elif r["said"] == "missing":
                notes.append({"kind": "event", "x": r["crossed_s"], "label": f"{r['rung_ft']} missing",
                              "severity": "critical"})
        graph = {
            "format": "nihil-graph/1",
            "title": f"Sortie {build}, case {case}, {surf}, seed {seed}",
            "caption": "True wheel height and the firmware's own AGL (flight recorder DECISION records); events: "
                       "every word heard (true height at its start), every logged skip, every rung not spoken.",
            "data": {"run": {"path": stem + ".csv"}},
            "x": {"field": "t_s", "title": "Time", "unit": "s"},
            "panels": [{"title": "Height above ground", "y": {"unit": "ft"},
                        "series": [{"data": "run", "y": "true_agl_ft", "title": "True AGL"},
                                   {"data": "run", "y": "fw_agl_ft", "title": "Firmware AGL"}],
                        "annotations": notes}],
        }
        with open(os.path.join(gdir, stem + ".graph.json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(graph, f, indent=1, ensure_ascii=False)

        # ---- the audio: each approach as heard, and the whole flight beside the results (outside the repository)
        wav = os.path.join(run_dir, stem + ".wav")
        if os.path.isfile(wav):
            xdir = os.path.join(a.wav_dir, "approaches")
            os.makedirs(xdir, exist_ok=True)
            for k, apr in enumerate(approaches(run["crossings"])):
                name = f"{stem}_ap{k + 1}.wav"
                if excerpt(wav, os.path.join(xdir, name), apr[0]["t_s"] - 3.0, apr[-1]["t_s"] + 4.0):
                    audio.append(os.path.join(xdir, name))
                    # Seed 1 of every build, case and surface is kept with the results
                    if seed == 1:
                        adir = os.path.join(out_dir, "audio")
                        os.makedirs(adir, exist_ok=True)
                        shutil.copyfile(os.path.join(xdir, name), os.path.join(adir, name))
                        audio.append(os.path.join(adir, name))
            whole = os.path.join(a.wav_dir, stem + ".wav")
            if not (os.path.isfile(whole) and os.path.getsize(whole) == os.path.getsize(wav)):
                shutil.copyfile(wav, whole)
            audio.append(whole)
        # The alarm and the boot: alert words in the air and on the ground, and every non-rung word heard
        al_air = [w for w in run["words"] if w["class"] == "alert" and w["true_agl_ft"] > 0.0]
        al_gnd = [w for w in run["words"] if w["class"] == "alert" and w["true_agl_ft"] <= 0.0]
        other = [w for w in run["words"] if w["class"] in ("other", "unidentified")]
        index.append((build, case, surf, seed, stem, run["fw_version"], len(al_air),
                      " ".join(f"{w['true_agl_ft']:.0f}" for w in al_air), len(al_gnd),
                      "; ".join(f"{w['clip']}@{w['t_s']:.1f}s/{w['true_agl_ft']:.0f}ft" for w in other),
                      run.get("decide_to_dac", {}).get("min_s", ""), run.get("decide_to_dac", {}).get("max_s", ""),
                      run.get("decide_to_dac", {}).get("n", "")))
        print(f"[sortie] {stem}: {len(rows)} rung rows, {len(dec)} decisions, {len(notes)} events, fw {run['fw_version']}")

    # ---- rungs.csv and rungs.md
    keys = ["build", "case", "surface", "seed", "approach", "rung_ft", "crossed_s", "sink_fpm", "owed", "verdict",
            "heard_ft", "to_touchdown_s",
            "said", "detail"]
    with open(os.path.join(out_dir, "rungs.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=keys)
        w.writeheader()
        for r in all_rows:
            w.writerow({k: r[k] for k in keys})
    with open(os.path.join(out_dir, "rungs.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write("# The sortie: every rung of every approach\n\n")
        f.write("`said`: heard (with the true height the word started at), skipped (with the firmware's logged "
                "reason), missing (with the firmware's own record at that moment), or missing, not owed (the twin's "
                "truth says the sensor could not see the surface, or the box was not running, for RF_BREAK_S at the "
                "crossing).\n")
        order = sorted({(r["build"], r["case"], r["surface"], r["seed"]) for r in all_rows},
                       key=lambda x: (x[1], x[2], x[3], x[0]))
        for b, c, s, sd in order:
            f.write(f"\n## {b}, case {c}, {s}, seed {sd}\n\n| Approach | Rung | Said | Detail |\n|---|---|---|---|\n")
            for r in all_rows:
                if (r["build"], r["case"], r["surface"], r["seed"]) == (b, c, s, sd):
                    f.write(f"| {r['approach']} | {r['rung_ft']} | {r['said']} | {r['detail']} |\n")
    # ---- audio index: where every file is, its size, its length and its hash
    with open(os.path.join(out_dir, "audio_index.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["path", "bytes", "seconds", "channels", "sha256"])
        for pth in audio:
            h = hashlib.sha256()
            with open(pth, "rb") as fh:
                for blk in iter(lambda: fh.read(1 << 20), b""):
                    h.update(blk)
            with wave.open(pth, "rb") as wv:
                secs, chans = wv.getnframes() / float(wv.getframerate()), wv.getnchannels()
            w.writerow([os.path.relpath(pth, ROOT).replace(os.sep, "/"), os.path.getsize(pth), f"{secs:.2f}", chans,
                        h.hexdigest()])
    with open(os.path.join(out_dir, "runs_index.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["build", "case", "surface", "seed", "stem", "fw_version", "alerts_in_air", "alert_heights_ft",
                    "alerts_on_ground", "other_words", "decide_to_dac_min_s", "decide_to_dac_max_s",
                    "decide_to_dac_n"])
        w.writerows(index)
    print(f"[sortie] {len(index)} runs, {len(all_rows)} rung rows -> {out_dir}")


if __name__ == "__main__":
    main()
