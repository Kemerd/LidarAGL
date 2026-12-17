# -*- coding: utf-8 -*-
# Interpreter: Python 3.10+ (standard library only); run as  python -I sim/twin/agl/tools/run_catalogue.py [options]
"""
Run the LidarAGL scenario catalogue: every row of sim/twin/agl/scenarios/MATRIX.txt on its seeds, through the
plant's own runner (.nihil/build/module/hil_twin_agl.exe, built by `nihil build module`).

Each run is one process of the runner (it drives the unmodified firmware on the virtual-time host and judges it), so
runs go side by side on separate cores. The runner's verdict is the verdict: this script only collects it, with the
trace hash, the failing acceptance lines and the plant's run summary (<scenario>_s<seed>.agl.json), into
results.json and results.md in the output folder, and ends with one summary line for the CI:

    [hil] agl_catalogue: <passed>/<total> checks passed, <failed> failed

A run counts as passed when the runner said PASS. A runner that is missing, or a run that ends without a verdict
line, is reported as such and counts as failed: it is never skipped.
"""
import argparse
import datetime as _dt
import io
import json
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

# Windows console: UTF-8 out, anything unprintable replaced rather than raised.
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace", line_buffering=True)

HERE = os.path.dirname(os.path.abspath(__file__))
AGL = os.path.normpath(os.path.join(HERE, ".."))
ROOT = os.path.normpath(os.path.join(AGL, "..", "..", ".."))
MATRIX = os.path.join(AGL, "scenarios", "MATRIX.txt")
RUNNER = os.path.join(ROOT, ".nihil", "build", "module", "hil_twin_agl" + (".exe" if os.name == "nt" else ""))

# The runner's two result lines (twin_main.c): the verdict with every accept line's value, and the trace hash.
RE_VERDICT = re.compile(r"^\[twin\] (?P<name>\S+) seed (?P<seed>\d+): (?P<v>PASS|FAIL)(?P<rest>.*)$")
RE_HASH = re.compile(r"^\[twin\] (?P<name>\S+) seed (?P<seed>\d+) trace fnv1a64=(?P<h>[0-9a-f]+) steps=(?P<n>\d+)")
# One accept line's value as the runner prints it: name=value, with (!) when the line failed.
RE_LINE = re.compile(r"(?P<k>[A-Za-z0-9_.()]+)=(?P<v>-?[0-9.eE+-]+|nan|inf)(?P<bad>\(!\))?")

# Below-normal priority on Windows: the catalogue never starves the machine's interactive work.
BELOW_NORMAL = 0x00004000


def read_matrix(path):
    """The rows of the generated MATRIX block: (params file, scenario file, seeds)."""
    rows = []
    inside = False
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.strip()
            if line.startswith("# >>> nihil-scenarios"):
                inside = True
                continue
            if line.startswith("# <<< nihil-scenarios"):
                inside = False
                continue
            if not inside or not line or line.startswith("#"):
                continue
            parts = line.split()
            if len(parts) != 3:
                raise SystemExit(f"MATRIX.txt: a row is not 'params scenario seeds': {line!r}")
            rows.append((parts[0], parts[1], int(parts[2])))
    return rows


def scn_duration(s_path):
    """The scenario's simulated length, s (its duration_s line), or 0 when it has none."""
    try:
        with open(s_path, encoding="utf-8") as f:
            for line in f:
                m = re.match(r"^\s*duration_s\s*=\s*([0-9.]+)", line)
                if m:
                    return float(m.group(1))
    except OSError:
        pass
    return 0.0


def run_one(params, scn, seed, out_dir, folder=AGL):
    """One runner process; returns the parsed result (never raises).

    folder: the catalogue folder, holding scenarios/ (the .scn files) and params/ (the files their rows name)."""
    p_path = os.path.join(folder, "params", params)
    s_path = os.path.join(folder, "scenarios", scn)
    cmd = [RUNNER, p_path, s_path, "--seed", str(seed), "--out", out_dir]
    flags = BELOW_NORMAL if os.name == "nt" else 0
    # Wall limit: the runner flies these flights some 40 times faster than real time, so one second of wall time per
    # simulated second plus two minutes is far past any healthy run. A run that is still going then has stopped
    # advancing simulated time (a hang): it is ended and reported red as such, never waited on forever.
    limit_s = 120.0 + scn_duration(s_path)
    t0 = _dt.datetime.now()
    try:
        cp = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace",
                            creationflags=flags, timeout=limit_s)
        out, code = cp.stdout + cp.stderr, cp.returncode
    except subprocess.TimeoutExpired as e:
        part = e.stdout.decode("utf-8", "replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        out, code = part + f"\nHANG: no verdict after {limit_s:.0f} s of wall time (simulated time stopped advancing)", -2
    except Exception as e:  # a runner that cannot start is a failed run with its reason
        out, code = f"runner did not start: {e}", -1
    wall = (_dt.datetime.now() - t0).total_seconds()
    name = os.path.splitext(scn)[0]
    res = {"scenario": name, "params": params, "seed": seed, "verdict": "NO VERDICT", "hash": "", "steps": 0,
           "failing": [], "values": {}, "exit": code, "wall_s": round(wall, 1), "log_tail": ""}
    for line in out.splitlines():
        m = RE_VERDICT.match(line.strip())
        if m and int(m.group("seed")) == seed:
            res["verdict"] = m.group("v")
            for lm in RE_LINE.finditer(m.group("rest")):
                res["values"][lm.group("k")] = lm.group("v")
                if lm.group("bad"):
                    res["failing"].append(f"{lm.group('k')}={lm.group('v')}")
        h = RE_HASH.match(line.strip())
        if h and int(h.group("seed")) == seed:
            res["hash"] = h.group("h")
            res["steps"] = int(h.group("n"))
    if res["verdict"] == "NO VERDICT":
        if code == -2:
            res["verdict"] = "HANG"
            res["failing"].append(f"hang_wall_s={limit_s:.0f}")
        res["log_tail"] = "\n".join(out.splitlines()[-8:])
    # The plant's own summary of the run: every word, crossing, boot and outage with its true height.
    summ = os.path.join(out_dir, f"{name}_s{seed}.agl.json")
    if os.path.isfile(summ):
        try:
            with open(summ, encoding="utf-8") as f:
                res["summary"] = json.load(f)
        except (OSError, ValueError) as e:
            res["summary_error"] = str(e)
    return res


def word_list(res):
    """The rung words of a run as 'word@true ft (class)', for the table."""
    s = res.get("summary") or {}
    out = []
    for w in s.get("words", []):
        out.append(f"{w['clip']}@{w['true_agl_ft']:.0f}ft({w['class']})")
    return ", ".join(out)


def main():
    ap = argparse.ArgumentParser(description="Run the LidarAGL scenario catalogue on the firmware host twin.")
    ap.add_argument("--out", default="", help="output folder (default .nihil/build/scenario-runs/agl/<stamp>)")
    ap.add_argument("--only", default="", help="run only scenarios whose name matches this regular expression")
    ap.add_argument("--seeds", type=int, default=0, help="seeds per row (default: the MATRIX's)")
    ap.add_argument("--jobs", type=int, default=0, help="runs side by side (default: cores - 2, at least 1)")
    ap.add_argument("--build", action="store_true", help="build the project module first (nihil build module)")
    ap.add_argument("--folder", default="", help="catalogue folder with scenarios/ and params/ (default sim/twin/agl; "
                                                  "the T3 sortie is sim/twin/agl/sortie)")
    a = ap.parse_args()

    # ---- the CI builds the plant first, so a suite run always judges the firmware as it is in the tree
    if a.build:
        nihil = shutil.which("nihil")
        if nihil is None:
            print("[agl] unavailable: nihil is not on PATH, so the module cannot be built here")
            print("[hil] agl_catalogue: 0/0 checks passed, 0 failed")
            return 2
        b = subprocess.run([nihil, "--project", ROOT, "build", "module", "--cc", "clang"], cwd=ROOT)
        if b.returncode != 0:
            print(f"[agl] the module build failed (exit {b.returncode}); nothing was run")
            print("[hil] agl_catalogue: 0/1 checks passed, 1 failed")
            return 1

    if not os.path.isfile(RUNNER):
        print(f"[agl] unavailable: the plant runner is not built ({RUNNER}); run: nihil build module")
        print("[hil] agl_catalogue: 0/0 checks passed, 0 failed")
        return 2
    folder = os.path.abspath(os.path.join(ROOT, a.folder)) if a.folder else AGL
    matrix = os.path.join(folder, "scenarios", "MATRIX.txt")
    if not os.path.isfile(matrix):
        print(f"[agl] unavailable: no MATRIX.txt in {folder}/scenarios")
        print("[hil] agl_catalogue: 0/0 checks passed, 0 failed")
        return 2
    rows = read_matrix(matrix)
    if a.only:
        rx = re.compile(a.only)
        rows = [r for r in rows if rx.search(r[1])]
    stamp = _dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    out_dir = a.out or os.path.join(ROOT, ".nihil", "build", "scenario-runs", "agl", stamp)
    os.makedirs(out_dir, exist_ok=True)
    jobs = a.jobs or max(1, (os.cpu_count() or 4) - 2)
    work = [(p, s, seed) for (p, s, n) in rows for seed in range(1, (a.seeds or n) + 1)]
    print(f"[agl] {len(work)} runs ({len(rows)} rows), {jobs} side by side, results in {out_dir}")

    results = []
    with ThreadPoolExecutor(max_workers=jobs) as ex:
        futs = [ex.submit(run_one, p, s, seed, out_dir, folder) for (p, s, seed) in work]
        for f in futs:
            r = f.result()
            results.append(r)
            bad = (" " + " ".join(r["failing"])) if r["failing"] else ""
            print(f"[agl] {r['scenario']} seed {r['seed']}: {r['verdict']} fnv1a64={r['hash']} ({r['wall_s']} s){bad}")
            if r["log_tail"]:
                print("[agl]   " + r["log_tail"].replace("\n", "\n[agl]   "))

    # ---- results.json (everything) and results.md (the table) beside the runs
    with open(os.path.join(out_dir, "results.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"schema": "lidaragl-twin-catalogue/1", "stamp": stamp, "runner": os.path.relpath(RUNNER, ROOT),
                   "runs": results}, f, indent=1)
    with open(os.path.join(out_dir, "results.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write("| scenario | seed | verdict | trace fnv1a64 | failing lines | words heard |\n|---|---|---|---|---|---|\n")
        for r in results:
            f.write(f"| {r['scenario']} | {r['seed']} | {r['verdict']} | {r['hash']} | {' '.join(r['failing'])} | "
                    f"{word_list(r)} |\n")
    passed = sum(1 for r in results if r["verdict"] == "PASS")
    print(f"[hil] agl_catalogue: {passed}/{len(results)} checks passed, {len(results) - passed} failed")
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    sys.exit(main())
