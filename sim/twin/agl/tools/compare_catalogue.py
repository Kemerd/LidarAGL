# -*- coding: utf-8 -*-
# Interpreter: Python 3.10+ (standard library only); run as  python -I sim/twin/agl/tools/compare_catalogue.py [options]
"""
Compare a new twin catalogue run against the previous tracked result, the way every judge
change in the AGL twin is proven: the same 114-run catalogue flown again, the box flying
the same flight (every trace hash unchanged), and the verdicts that moved listed out.

Inputs
    --new   a catalogue run's results.json (schema "lidaragl-twin-catalogue/1", written by
            sim/twin/agl/tools/run_catalogue.py): every run with its scenario name, seed,
            verdict, failing acceptance lines, trace hash and the plant's run summary.
            A scenario name ending in "_sleep1" is the sleep-on build: build "sleep1" and
            the scenario the name without that suffix; every other name is build "sleep0".
    --prev  the previous tracked runs.csv: at least the columns scenario, build, seed,
            verdict, failing_lines and trace_fnv1a64. Runs are matched on (scenario, build,
            seed) on both sides.

Outputs (in --out, created when missing)
    runs.csv    one row per run of --new, in its order, with the previous side's verdict,
                failing lines and trace hash beside it and a same-as-previous mark.
    compare.md  the short Markdown summary: pass counts, trace differences, changed
                verdicts and the failing-line tally.

    Standard output ends with exactly one summary line:

        compare: 114 runs, pass 56 -> 56 (sleep0 53 -> 53), changed 0 (pass->fail 0), traces differing 0, unmatched 0

Exit codes
    0  every run matched between the two inputs and every trace hash is identical.
    2  a trace hash differs, or a run is in only one of the two inputs (outputs still written).
    1  an input cannot be read: missing file, bad JSON, wrong schema, missing CSV column
       (one line naming the file and the problem, never a traceback).
"""
import argparse
import csv
import io
import json
import os
import sys

# Windows console: UTF-8 out, anything unprintable replaced rather than raised.
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace", line_buffering=True)

# The one catalogue schema this script reads; anything else is refused by name.
SCHEMA = "lidaragl-twin-catalogue/1"

# A scenario name ending in this suffix is the sleep-on build: build "sleep1", scenario
# the name without the suffix. Any other name is build "sleep0", scenario unchanged.
SLEEP_SUFFIX = "_sleep1"

# The header of the runs.csv this script writes, exactly.
CSV_COLUMNS = [
    "scenario", "build", "seed", "fw_version", "verdict", "failing_lines",
    "verdict_prev", "failing_lines_prev", "trace_fnv1a64", "trace_same_as_prev",
    "decide_to_dac_min_s", "decide_to_dac_max_s", "decide_to_dac_n",
]

# The columns --prev must carry; a CSV with more columns than these is fine.
PREV_COLUMNS = ["scenario", "build", "seed", "verdict", "failing_lines", "trace_fnv1a64"]


def fail(path, problem):
    """One line naming the file and the problem on stderr; exit 1, never a traceback."""
    print(f"compare_catalogue.py: {path}: {problem}", file=sys.stderr)
    sys.exit(1)


def key_of(scenario, build, seed):
    """The match key on both sides: scenario, build and seed, all as text."""
    return (str(scenario).strip(), str(build).strip(), str(seed).strip())


def split_scenario(name):
    """A results.json scenario name -> (scenario, build): _sleep1 is the sleep-on build."""
    if name.endswith(SLEEP_SUFFIX):
        return name[: -len(SLEEP_SUFFIX)], "sleep1"
    return name, "sleep0"


def summary_cells(run):
    """(fw_version, decide_to_dac min_s, max_s, n) as the strings the CSV carries.

    A run whose summary is missing or null (a runner that crashed) gets empty strings for
    all four cells. Otherwise each cell is str() of the JSON value, so 0.084, -1.0 and 0
    are written exactly as they appear in the existing file.
    """
    summary = run.get("summary")
    if not isinstance(summary, dict):
        return "", "", "", ""

    # The latency triple lives under decide_to_dac; a missing or odd one reads as empty.
    dac = summary.get("decide_to_dac")
    if not isinstance(dac, dict):
        dac = {}

    def cell(value):
        return "" if value is None else str(value)

    return (cell(summary.get("fw_version")), cell(dac.get("min_s")),
            cell(dac.get("max_s")), cell(dac.get("n")))


def load_new(path):
    """--new results.json -> one normalised dict per run, in the file's own order."""
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
    except OSError as exc:
        fail(path, f"unreadable: {exc.strerror or exc}")
    except ValueError as exc:  # bad JSON, or the file is not UTF-8 text
        fail(path, f"not valid JSON: {exc}")

    # Only the one catalogue schema is read; anything else is refused with both names.
    if not isinstance(data, dict) or data.get("schema") != SCHEMA:
        got = data.get("schema") if isinstance(data, dict) else type(data).__name__
        fail(path, f"schema is {got!r}, expected {SCHEMA!r}")

    runs = data.get("runs")
    if not isinstance(runs, list):
        fail(path, 'has no "runs" list')

    # Normalise every entry: the fields the comparison needs, validated as it goes, so a
    # garbled entry fails with a named run and a named field instead of a traceback later.
    out = []
    for i, run in enumerate(runs):
        if not isinstance(run, dict):
            fail(path, f"run {i} is not an object")
        scenario = run.get("scenario")
        seed = run.get("seed")
        verdict = run.get("verdict")
        trace = run.get("hash")
        failing = run.get("failing")
        if not isinstance(scenario, str) or not scenario:
            fail(path, f'run {i}: no "scenario" name')
        if not isinstance(seed, int) or isinstance(seed, bool):
            fail(path, f'run {i}: no integer "seed"')
        if not isinstance(verdict, str) or not verdict:
            fail(path, f'run {i}: no "verdict"')
        if not isinstance(trace, str) or not trace:
            fail(path, f'run {i}: no trace "hash"')
        if failing is None:
            failing = []
        if not isinstance(failing, list) or not all(isinstance(x, str) for x in failing):
            fail(path, f'run {i}: "failing" is not a list of strings')

        # The sleep split: _sleep1 names the sleep-on build, everything else sleep0.
        base, build = split_scenario(scenario)
        out.append({
            "scenario": base,       # the name without the _sleep1 suffix
            "build": build,         # "sleep1" or "sleep0"
            "seed": seed,
            "verdict": verdict,
            "failing": failing,
            "hash": trace,
            "summary": summary_cells(run),
        })
    return out


def load_prev(path):
    """--prev runs.csv -> (every row as written, the rows keyed on (scenario, build, seed))."""
    try:
        with open(path, encoding="utf-8", newline="") as f:
            reader = csv.DictReader(f)
            if not reader.fieldnames:
                fail(path, "no header row")
            missing = [c for c in PREV_COLUMNS if c not in reader.fieldnames]
            if missing:
                fail(path, "missing column(s): " + ", ".join(missing))
            rows = list(reader)
    except OSError as exc:
        fail(path, f"unreadable: {exc.strerror or exc}")
    except (UnicodeDecodeError, csv.Error) as exc:  # not UTF-8 text, or not a CSV
        fail(path, f"not a readable UTF-8 CSV: {exc}")

    # Key on the columns as the file writes them; the CSV keeps scenario and build apart.
    keyed = {}
    for row in rows:
        keyed[key_of(row.get("scenario"), row.get("build"), row.get("seed"))] = row
    return rows, keyed


def tally(line_lists):
    """Per failing-line name (the text before '='), how many runs carry it."""
    counts = {}
    for lines in line_lists:
        # A run counts once per name, even if it repeats the same line.
        for name in {line.split("=", 1)[0].strip() for line in lines if line.strip()}:
            counts[name] = counts.get(name, 0) + 1
    return counts


def main():
    ap = argparse.ArgumentParser(
        description="Compare a new twin catalogue run against the previous tracked runs.csv.")
    ap.add_argument("--new", required=True, metavar="RESULTS.JSON",
                    help="the new catalogue run's results.json")
    ap.add_argument("--prev", required=True, metavar="RUNS.CSV",
                    help="the previous tracked runs.csv")
    ap.add_argument("--out", required=True, metavar="FOLDER",
                    help="where runs.csv and compare.md are written (created if missing)")
    a = ap.parse_args()

    new_runs = load_new(a.new)
    prev_rows, prev = load_prev(a.prev)

    # ---- match every run of --new against --prev on (scenario, build, seed), keeping
    # the order of --new: the rows of the new runs.csv follow it exactly.
    seen = set()
    rows = []       # one runs.csv row per run of --new
    changed = []    # (rec, prev row, new failing text) for verdict or line changes
    trace_diff = []  # (rec, previous hash) for runs whose trace moved
    only_new = 0
    for rec in new_runs:
        key = key_of(rec["scenario"], rec["build"], rec["seed"])
        seen.add(key)
        prow = prev.get(key)
        failing = " ".join(rec["failing"])          # one space between lines, "" when none
        fw, dmin, dmax, dn = rec["summary"]         # four cells, "" when summary is null
        if prow is None:
            # No previous row: the three prev-side cells stay empty, as does the mark.
            only_new += 1
            rows.append([rec["scenario"], rec["build"], str(rec["seed"]), fw, rec["verdict"],
                         failing, "", "", rec["hash"], "", dmin, dmax, dn])
            continue
        v_prev = (prow.get("verdict") or "").strip()
        fl_prev = prow.get("failing_lines") or ""
        h_prev = (prow.get("trace_fnv1a64") or "").strip()
        # A run changed when its verdict or its failing lines differ from the previous side.
        if v_prev != rec["verdict"] or fl_prev.strip() != failing:
            changed.append((rec, prow, failing))
        if h_prev != rec["hash"]:
            trace_diff.append((rec, h_prev))
        rows.append([rec["scenario"], rec["build"], str(rec["seed"]), fw, rec["verdict"],
                     failing, v_prev, fl_prev, rec["hash"],
                     "yes" if h_prev == rec["hash"] else "no", dmin, dmax, dn])

    # The previous side's runs that --new does not carry; unmatched is both directions.
    only_prev = sum(1 for key in prev if key not in seen)
    unmatched = only_new + only_prev
    matched = len(new_runs) - only_new

    # ---- pass counts over each side's whole set: P/N for the summary table and line
    pass_prev = sum(1 for r in prev_rows if (r.get("verdict") or "").strip() == "PASS")
    pass_new = sum(1 for r in new_runs if r["verdict"] == "PASS")
    s0_prev = [r for r in prev_rows if (r.get("build") or "").strip() == "sleep0"]
    s0_new = [r for r in new_runs if r["build"] == "sleep0"]
    pass_prev_s0 = sum(1 for r in s0_prev if (r.get("verdict") or "").strip() == "PASS")
    pass_new_s0 = sum(1 for r in s0_new if r["verdict"] == "PASS")

    # pass->fail: runs the previous side called PASS and the new side calls FAIL.
    pass_to_fail = sum(1 for rec, prow, _ in changed
                       if (prow.get("verdict") or "").strip() == "PASS" and rec["verdict"] == "FAIL")

    # ---- compare.md: the short Markdown summary of what changed
    md = []
    md.append("# Catalogue comparison")
    md.append("")
    md.append("| Field | Value |")
    md.append("| --- | --- |")
    md.append(f"| New results | {a.new} |")
    md.append(f"| Previous runs.csv | {a.prev} |")
    md.append(f"| Runs compared | {matched} |")
    md.append(f"| Runs only in new | {only_new} |")
    md.append(f"| Runs only in previous | {only_prev} |")

    # Pass counts: each cell P/N, all runs and the sleep0 build alone, both sides.
    md.append("")
    md.append("## Pass count")
    md.append("")
    md.append("| Runs | previous | new |")
    md.append("| --- | --- | --- |")
    md.append(f"| all runs | {pass_prev}/{len(prev_rows)} | {pass_new}/{len(new_runs)} |")
    md.append(f"| sleep0 runs | {pass_prev_s0}/{len(s0_prev)} | {pass_new_s0}/{len(s0_new)} |")

    # Traces: one sentence, then one bullet per run whose hash moved, previous -> new.
    md.append("")
    md.append("## Traces")
    md.append("")
    if not trace_diff:
        md.append(f"All {matched} trace hashes are identical.")
    else:
        md.append(f"{len(trace_diff)} trace hashes differ:")
        md.append("")
        for rec, h_prev in trace_diff:
            md.append(f"- {rec['scenario']} {rec['build']} {rec['seed']}: {h_prev} -> {rec['hash']}")

    # Changed verdicts: every run whose verdict or failing lines differ, or "None.".
    md.append("")
    md.append("## Changed verdicts")
    md.append("")
    if not changed:
        md.append("None.")
    else:
        md.append("| scenario | build | seed | previous | new | previous failing lines | new failing lines |")
        md.append("| --- | --- | --- | --- | --- | --- | --- |")
        for rec, prow, failing in changed:
            md.append(f"| {rec['scenario']} | {rec['build']} | {rec['seed']} | "
                      f"{(prow.get('verdict') or '').strip()} | {rec['verdict']} | "
                      f"{prow.get('failing_lines') or ''} | {failing} |")

    # Failing lines: per line name (the text before '='), how many runs fail on it on
    # each side, sorted by name. Both sides are read the same way: the new failing lists
    # and the previous CSV's space-joined failing_lines column.
    prev_tally = tally([(r.get("failing_lines") or "").split() for r in prev_rows])
    new_tally = tally([r["failing"] for r in new_runs])
    names = sorted(set(prev_tally) | set(new_tally))
    md.append("")
    md.append("## Failing lines")
    md.append("")
    if not names:
        md.append("None.")
    else:
        md.append("| line | previous | new |")
        md.append("| --- | --- | --- |")
        for name in names:
            md.append(f"| {name} | {prev_tally.get(name, 0)} | {new_tally.get(name, 0)} |")

    # ---- write the two outputs; --out is created when missing
    try:
        os.makedirs(a.out, exist_ok=True)
        with open(os.path.join(a.out, "runs.csv"), "w", encoding="utf-8", newline="") as f:
            writer = csv.writer(f, lineterminator="\n")
            writer.writerow(CSV_COLUMNS)
            writer.writerows(rows)
        with open(os.path.join(a.out, "compare.md"), "w", encoding="utf-8", newline="") as f:
            f.write("\n".join(md) + "\n")
    except OSError as exc:
        fail(a.out, f"cannot write: {exc.strerror or exc}")

    # ---- the one summary line for the CI, then the exit code
    print(f"compare: {len(new_runs)} runs, pass {pass_prev} -> {pass_new} "
          f"(sleep0 {pass_prev_s0} -> {pass_new_s0}), changed {len(changed)} "
          f"(pass->fail {pass_to_fail}), traces differing {len(trace_diff)}, unmatched {unmatched}")

    # Exit 2 when the box did not fly the same flight (a trace moved) or a run is in only
    # one of the two inputs; the outputs above are already written. Otherwise exit 0.
    return 2 if (unmatched or trace_diff) else 0


if __name__ == "__main__":
    sys.exit(main())