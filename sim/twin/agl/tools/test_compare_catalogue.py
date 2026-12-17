#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Interpreter: Python 3.10+ (standard library only); run: python -I sim/twin/agl/tools/test_compare_catalogue.py
"""
test_compare_catalogue.py -- self-check that compare_catalogue.py proves a judge change
left every simulated flight unchanged.

Run:  python -I sim/twin/agl/tools/test_compare_catalogue.py

compare_catalogue.py compares a new twin catalogue run (results.json, schema
"lidaragl-twin-catalogue/1") against the previous tracked runs.csv: it matches every run
on (scenario, build, seed), writes runs.csv and compare.md into --out, and ends with one
summary line. Exit codes: 0 when every run matched and every trace hash is identical,
2 when a trace hash differs or a run is in only one input, 1 when an input cannot be
read (one line naming the file and the problem, never a traceback).

This test builds small synthetic inputs in throwaway temp folders, runs the script on
them through subprocess (never imported: it rewraps stdout at import), and fails loudly
if any of those behaviours breaks. Eight checks: the all-green comparison, the _sleep1
build split, a verdict flip, a moved trace hash, an unmatched run, a null run summary,
a wrong schema, and a previous CSV missing the trace column.
"""

import csv
import json
import os
import subprocess
import sys
import tempfile

# The script under test lives next to this file; find it from this file's own location so
# the test runs from any working directory. It is never imported (it rewraps stdout at
# import); every run goes through subprocess with -I, exactly as CI runs it.
SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "compare_catalogue.py")

# A Windows console starts in a legacy code page; a character it cannot encode would
# raise in the middle of a print. Switch both streams to UTF-8 and replace what the
# console still cannot show, so output never stops a run.
for _stream in (sys.stdout, sys.stderr):
    if _stream is not None and hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

# The one catalogue schema results.json must carry; bad_schema feeds the script a wrong
# one on purpose to prove the gate refuses it by name.
SCHEMA_NEW = "lidaragl-twin-catalogue/1"

# The previous side's runs.csv header this test writes: the columns the comparison reads,
# in the order the tracked file carries them.
PREV_HEADER = ["scenario", "build", "seed", "fw_version", "verdict", "failing_lines",
               "trace_fnv1a64"]

# Distinct 16-hex-digit trace hashes for the synthetic runs; every check reuses these
# constants so a failure says exactly which hash was meant.
HASH_NOMINAL = "0f1e2d3c4b5a6978"   # nominal_flare sleep0
HASH_SLEEP1 = "1a2b3c4d5e6f7081"    # nominal_flare sleep1 (the _sleep1 build)
HASH_GOAROUND = "2b3c4d5e6f708192"  # go_around_40 sleep0
HASH_MOVED = "9f8e7d6c5b4a3928"     # what trace_moved moves nominal_flare's hash to
HASH_STEEP = "3c4d5e6f708192a3"     # the previous-only steep_3750 run of unmatched


# ---------------------------------------------------------------- helpers

def make_run(scenario, seed, verdict, hash_, failing=None):
    """One run dict exactly as results.json carries it: scenario name, integer seed,
    verdict, trace hash, failing acceptance lines and the plant's run summary.

    The summary is the v1.67 shape the tracked file records (fw_version plus the
    decide-to-DAC latency triple); a check that wants a broken summary overwrites this
    dict's "summary" key afterwards, null_summary with None."""
    return {
        "scenario": scenario,
        "seed": seed,
        "verdict": verdict,
        "hash": hash_,
        "failing": list(failing) if failing is not None else [],
        "summary": {"fw_version": "v1.67",
                    "decide_to_dac": {"min_s": 0.084, "max_s": 0.096, "n": 5}},
    }


def base_runs():
    """The three runs on the new side, the base data every check builds on: nominal_flare
    seed 1 PASS, nominal_flare_sleep1 seed 1 FAIL on light_sleeps, go_around_40 seed 1
    FAIL on rungs_missed. Built fresh per call, so a check may mutate its copy."""
    return [
        make_run("nominal_flare", 1, "PASS", HASH_NOMINAL, []),
        make_run("nominal_flare_sleep1", 1, "FAIL", HASH_SLEEP1, ["light_sleeps=0"]),
        make_run("go_around_40", 1, "FAIL", HASH_GOAROUND, ["rungs_missed=1"]),
    ]


def base_prev_rows():
    """The matching three rows on the previous side: same (scenario, build, seed) keys,
    verdicts, failing lines and hashes as base_runs(), as the tracked runs.csv carries
    them -- one row per cell, in PREV_HEADER's order."""
    return [
        ["nominal_flare", "sleep0", "1", "v1.67", "PASS", "", HASH_NOMINAL],
        ["nominal_flare", "sleep1", "1", "v1.67", "FAIL", "light_sleeps=0", HASH_SLEEP1],
        ["go_around_40", "sleep0", "1", "v1.67", "FAIL", "rungs_missed=1", HASH_GOAROUND],
    ]


def write_results_json(path, runs, schema=SCHEMA_NEW):
    """Write a catalogue results.json: the schema and the runs list. bad_schema passes a
    wrong schema through here to prove the script refuses anything but the one it reads."""
    with open(path, "w", encoding="utf-8") as f:
        json.dump({"schema": schema, "runs": runs}, f, indent=2)


def write_runs_csv(path, rows, header=None):
    """Write a runs.csv: the given header (PREV_HEADER by default) and the rows. The
    missing_column check passes a reduced header and rows trimmed to match it."""
    if header is None:
        header = PREV_HEADER
    with open(path, "w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(header)
        writer.writerows(rows)


def read_runs_csv(path):
    """Read a runs.csv back as a list of dicts, the way the script's own output is meant
    to be read: csv.DictReader over the file the script wrote."""
    with open(path, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def read_text(path):
    """Read a UTF-8 text file (compare.md) as one string."""
    with open(path, encoding="utf-8") as f:
        return f.read()


def md_section(md_text, heading):
    """The lines of one Markdown section: from just after the "## " heading line up to
    the next "## " heading or the end of the file. Used to look inside "## Changed
    verdicts" without matching "None." anywhere else in the document."""
    lines = []
    inside = False
    for line in md_text.splitlines():
        if line.startswith("## "):
            inside = line == heading
            continue
        if inside:
            lines.append(line)
    return lines


def run_compare(new_path, prev_path, out_dir):
    """Run compare_catalogue.py on the three paths, isolated (-I) and captured with
    UTF-8 text, exactly as CI runs it; return the CompletedProcess."""
    return subprocess.run(
        [sys.executable, "-I", SCRIPT,
         "--new", new_path, "--prev", prev_path, "--out", out_dir],
        capture_output=True, text=True, encoding="utf-8")


def write_inputs(tmp, runs, prev_rows, schema=SCHEMA_NEW, prev_header=None):
    """Write the two inputs into tmp and return their (results.json, runs.csv) paths.
    Every check gets its own temp folder through this, so nothing is left behind."""
    new_path = os.path.join(tmp, "results.json")
    prev_path = os.path.join(tmp, "runs_prev.csv")
    write_results_json(new_path, runs, schema)
    write_runs_csv(prev_path, prev_rows, prev_header)
    return new_path, prev_path


# ---------------------------------------------------------------- checks

def check_identical():
    # The all-green case, the shape CI greps: the same three runs on both sides must
    # exit 0, end stdout with the exact summary line, say every trace hash is identical
    # and list no changed verdicts. Protects against the summary line's wording or the
    # exit code drifting, which would make a judge change look green when it is not.
    with tempfile.TemporaryDirectory() as tmp:
        new_path, prev_path = write_inputs(tmp, base_runs(), base_prev_rows())
        out_dir = os.path.join(tmp, "out")
        proc = run_compare(new_path, prev_path, out_dir)

        # Exit 0: every run matched, every trace hash identical.
        if proc.returncode != 0:
            return False, "exit %d, expected 0; stdout: %s" % (proc.returncode, proc.stdout.strip())

        # The last stdout line, exactly: the one summary the CI reads.
        lines = [ln for ln in proc.stdout.splitlines() if ln.strip()]
        last = lines[-1] if lines else ""
        expected = ("compare: 3 runs, pass 1 -> 1 (sleep0 1 -> 1), changed 0 "
                    "(pass->fail 0), traces differing 0, unmatched 0")
        if last != expected:
            return False, "summary line is %r, expected %r" % (last, expected)

        # compare.md: the traces sentence and an empty changed-verdicts section.
        md = read_text(os.path.join(out_dir, "compare.md"))
        if "All 3 trace hashes are identical." not in md:
            return False, "compare.md does not say all 3 trace hashes are identical"
        section = md_section(md, "## Changed verdicts")
        if not any(ln.strip() == "None." for ln in section):
            return False, "## Changed verdicts does not say None."
        return True, None


def check_sleep_split():
    # The sleep build split: a scenario name ending in _sleep1 is the sleep-on build, so
    # the written runs.csv must carry it as scenario "nominal_flare" with build
    # "sleep1" and its trace marked same as previous -- and no row may keep the raw
    # _sleep1 name. Protects against the suffix leaking into the tracked file, which
    # would break (scenario, build, seed) matching on the next comparison.
    with tempfile.TemporaryDirectory() as tmp:
        new_path, prev_path = write_inputs(tmp, base_runs(), base_prev_rows())
        out_dir = os.path.join(tmp, "out")
        proc = run_compare(new_path, prev_path, out_dir)
        if proc.returncode != 0:
            return False, "exit %d, expected 0" % proc.returncode

        # The written runs.csv, read back the way a reader of the tracked file would.
        rows = read_runs_csv(os.path.join(out_dir, "runs.csv"))
        hit = [r for r in rows
               if r.get("scenario") == "nominal_flare" and r.get("build") == "sleep1"]
        if not hit:
            return False, "no row with scenario nominal_flare and build sleep1"
        if hit[0].get("trace_same_as_prev") != "yes":
            return False, "sleep1 row trace_same_as_prev is %r, expected yes" % (
                hit[0].get("trace_same_as_prev"),)

        # No row may keep the raw _sleep1 scenario name.
        raw = [r.get("scenario") for r in rows if (r.get("scenario") or "").endswith("_sleep1")]
        if raw:
            return False, "row(s) keep the raw _sleep1 name: %s" % raw
        return True, None


def check_verdict_flip():
    # A verdict that moved must be reported, not hidden: flipping the new side's
    # go_around_40 to PASS (failing empty) must still exit 0 (a verdict change alone is
    # not a flight change), show pass 1 -> 2 and changed 1 (pass->fail 0), and list the
    # run in compare.md's changed table as previous FAIL, new PASS. Protects against a
    # regression being silently swallowed and against pass->fail being miscounted.
    with tempfile.TemporaryDirectory() as tmp:
        runs = base_runs()
        for r in runs:
            if r["scenario"] == "go_around_40":
                r["verdict"] = "PASS"
                r["failing"] = []
        new_path, prev_path = write_inputs(tmp, runs, base_prev_rows())
        out_dir = os.path.join(tmp, "out")
        proc = run_compare(new_path, prev_path, out_dir)

        # Exit 0: the traces all matched; only a verdict moved.
        if proc.returncode != 0:
            return False, "exit %d, expected 0" % proc.returncode

        # The summary counts: one more pass than before, one changed run, none pass->fail.
        summary = proc.stdout.strip()
        if "pass 1 -> 2" not in summary:
            return False, "summary lacks 'pass 1 -> 2': %s" % summary
        if "changed 1 (pass->fail 0)" not in summary:
            return False, "summary lacks 'changed 1 (pass->fail 0)': %s" % summary

        # The changed-verdicts table names the run with its two verdicts side by side.
        md = read_text(os.path.join(out_dir, "compare.md"))
        if "| go_around_40 | sleep0 | 1 | FAIL | PASS |" not in md:
            return False, "compare.md changed table lacks the go_around_40 FAIL -> PASS row"
        return True, None


def check_trace_moved():
    # The heart of the proof: a moved trace hash means the box did not fly the same
    # flight, so it must exit 2, be counted in the summary, be bullet-listed in
    # compare.md naming both the previous and the new hash, and be marked
    # trace_same_as_prev "no" in runs.csv. Protects against a real regression passing
    # as green, the one failure mode this whole script exists to prevent.
    with tempfile.TemporaryDirectory() as tmp:
        runs = base_runs()
        for r in runs:
            # Move only the sleep0 nominal_flare seed 1's hash; everything else stays.
            if r["scenario"] == "nominal_flare" and r["seed"] == 1:
                r["hash"] = HASH_MOVED
        new_path, prev_path = write_inputs(tmp, runs, base_prev_rows())
        out_dir = os.path.join(tmp, "out")
        proc = run_compare(new_path, prev_path, out_dir)

        # Exit 2: a trace differs, so the flight did not repeat.
        if proc.returncode != 2:
            return False, "exit %d, expected 2" % proc.returncode

        # The summary counts the one differing trace.
        if "traces differing 1" not in proc.stdout.strip():
            return False, "summary lacks 'traces differing 1': %s" % proc.stdout.strip()

        # compare.md: the differ sentence and one bullet naming both hashes.
        md = read_text(os.path.join(out_dir, "compare.md"))
        if "1 trace hashes differ:" not in md:
            return False, "compare.md lacks '1 trace hashes differ:'"
        bullets = [ln for ln in md.splitlines() if ln.startswith("- ")]
        named = [b for b in bullets if HASH_NOMINAL in b and HASH_MOVED in b]
        if not named:
            return False, "no bullet names both %s and %s" % (HASH_NOMINAL, HASH_MOVED)

        # The runs.csv row for it carries the "no" mark.
        rows = read_runs_csv(os.path.join(out_dir, "runs.csv"))
        row = [r for r in rows
               if r.get("scenario") == "nominal_flare" and r.get("build") == "sleep0"]
        if not row or row[0].get("trace_same_as_prev") != "no":
            return False, "nominal_flare sleep0 row is not marked trace_same_as_prev no"
        return True, None


def check_unmatched():
    # A run that exists on only one side must be counted, not skipped: a fourth previous
    # row (steep_3750 sleep0 seed 2) the new side lacks must exit 2 with unmatched 1.
    # Protects against a dropped or invented run being compared as if it were there.
    with tempfile.TemporaryDirectory() as tmp:
        rows = base_prev_rows() + [
            ["steep_3750", "sleep0", "2", "v1.67", "FAIL", "climb_loss=1", HASH_STEEP]]
        new_path, prev_path = write_inputs(tmp, base_runs(), rows)
        out_dir = os.path.join(tmp, "out")
        proc = run_compare(new_path, prev_path, out_dir)

        # Exit 2: one run is in only one of the two inputs.
        if proc.returncode != 2:
            return False, "exit %d, expected 2" % proc.returncode

        # The summary counts the one unmatched run.
        if "unmatched 1" not in proc.stdout.strip():
            return False, "summary lacks 'unmatched 1': %s" % proc.stdout.strip()
        return True, None


def check_null_summary():
    # A crashed runner's run (summary null) must still land in runs.csv with empty
    # firmware and latency cells -- never the string "None" and never a traceback --
    # while the exit stays 0 because the flight itself matched. Protects against the
    # tracked file carrying "None" where a value is absent.
    with tempfile.TemporaryDirectory() as tmp:
        runs = base_runs()
        for r in runs:
            if r["scenario"] == "go_around_40":
                r["summary"] = None   # json writes this as null, like a crashed runner
        new_path, prev_path = write_inputs(tmp, runs, base_prev_rows())
        out_dir = os.path.join(tmp, "out")
        proc = run_compare(new_path, prev_path, out_dir)
        if proc.returncode != 0:
            return False, "exit %d, expected 0" % proc.returncode

        # The row for it: all four summary cells empty, nothing else touched.
        rows = read_runs_csv(os.path.join(out_dir, "runs.csv"))
        row = [r for r in rows if r.get("scenario") == "go_around_40"]
        if not row:
            return False, "no go_around_40 row in runs.csv"
        for col in ("fw_version", "decide_to_dac_min_s", "decide_to_dac_max_s",
                    "decide_to_dac_n"):
            if row[0].get(col) != "":
                return False, "%s is %r, expected empty" % (col, row[0].get(col))
        return True, None


def check_bad_schema():
    # The schema gate: a results.json that is not the catalogue schema must be refused
    # with exactly one non-empty stderr line naming the schema it got, exit 1, and no
    # traceback on either stream. Protects against CI reading a wall of traceback
    # instead of the one line that names the wrong file.
    with tempfile.TemporaryDirectory() as tmp:
        new_path, prev_path = write_inputs(tmp, base_runs(), base_prev_rows(),
                                           schema="something-else/1")
        out_dir = os.path.join(tmp, "out")
        proc = run_compare(new_path, prev_path, out_dir)

        # Exit 1: the input could not be read.
        if proc.returncode != 1:
            return False, "exit %d, expected 1" % proc.returncode

        # Exactly one non-empty stderr line, naming the schema it refused.
        err_lines = [ln for ln in proc.stderr.splitlines() if ln.strip()]
        if len(err_lines) != 1:
            return False, "stderr has %d non-empty lines, expected 1: %r" % (
                len(err_lines), proc.stderr)
        if "something-else/1" not in err_lines[0]:
            return False, "stderr line does not name something-else/1: %r" % err_lines[0]

        # No traceback anywhere: CI reads the one line, not a stack.
        if "Traceback" in proc.stdout or "Traceback" in proc.stderr:
            return False, "a Traceback leaked: stdout=%r stderr=%r" % (proc.stdout, proc.stderr)
        return True, None


def check_missing_column():
    # The previous CSV's column gate: a runs.csv without trace_fnv1a64 must be refused
    # naming the column, exit 1, no traceback -- without that column nothing can be
    # matched on trace, so the comparison must stop at the door. Protects against a
    # half-tracked file being compared against and reporting a false green.
    with tempfile.TemporaryDirectory() as tmp:
        # The reduced header and rows trimmed to it: everything but the trace column.
        header = ["scenario", "build", "seed", "fw_version", "verdict", "failing_lines"]
        rows = [row[:6] for row in base_prev_rows()]
        new_path, prev_path = write_inputs(tmp, base_runs(), rows, prev_header=header)
        out_dir = os.path.join(tmp, "out")
        proc = run_compare(new_path, prev_path, out_dir)

        # Exit 1: the input could not be read.
        if proc.returncode != 1:
            return False, "exit %d, expected 1" % proc.returncode

        # stderr names the missing column.
        if "trace_fnv1a64" not in proc.stderr:
            return False, "stderr does not name trace_fnv1a64: %r" % proc.stderr

        # No traceback anywhere.
        if "Traceback" in proc.stdout or "Traceback" in proc.stderr:
            return False, "a Traceback leaked: stdout=%r stderr=%r" % (proc.stdout, proc.stderr)
        return True, None


# ---------------------------------------------------------------- entry

def main():
    # Every check is independent: its own temp folder, the script run fresh on it, so
    # one check's failure never hides another's. A check that raises counts as a failure
    # with the exception's words as what was seen. Print the tally and exit 0 only when
    # all eight passed: CI treats a non-zero exit as a broken guard.
    checks = [
        check_identical,
        check_sleep_split,
        check_verdict_flip,
        check_trace_moved,
        check_unmatched,
        check_null_summary,
        check_bad_schema,
        check_missing_column,
    ]
    passed = 0
    for fn in checks:
        name = fn.__name__[len("check_"):]   # "check_identical" -> "identical"
        try:
            ok, detail = fn()
        except Exception as exc:
            ok, detail = False, "%s: %s" % (type(exc).__name__, exc)
        if ok:
            passed += 1
            print("PASS %s" % name)
        else:
            print("FAIL %s: %s" % (name, detail))

    # The one tally line, then the exit code: 0 only when every check passed.
    print("test_compare_catalogue: %d/8 checks passed" % passed)
    return 0 if passed == len(checks) else 1


if __name__ == "__main__":
    sys.exit(main())