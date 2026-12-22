#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
build_history.py - writes the project's work before Nihil (2026-06-01 to 2026-10-12, firmware up to v1.65) as past
                   work Nihil reads: .nihil/archive/waves/*.json, one nihil-lanes/2 file per stretch of work.

Interpreter: any Python >= 3.9, standard library and git only.
Run from the project root:   python tools/port/build_history.py [--check]

What is written by hand and what is not:
  - the cut into waves and cards, each card's title and its one-line goal are the table below, written from the commit
    messages. The repository never named waves, so every wave says titleBy: importer;
  - every date, commit id and subject comes from git at run time;
  - every number is a quotation: the script stops when the commit it names does not hold those very words.
  - every commit up to the tag branch `pre-nihil` (v1.65) sits on exactly one card, or the script stops.
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

# Windows consoles default to a legacy code page; commit subjects may hold any character
for _stream in (sys.stdout, sys.stderr):
    _stream.reconfigure(encoding="utf-8", errors="replace")

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / ".nihil" / "archive" / "waves"

# The last commit before the project became a Nihil project (v1.65, also the branch pre-nihil)
LAST = "a2e380a"

# (wave id, title, [(card, title, first commit, last commit, goal, [(quoted number, commit)])])
WAVES = [
    ("pre-1", "First build: spec, firmware, callout clips, web emulator", [
        ("SPEC", "Specification", "3039578", "76acbeb",
         "The repository and LidarAGL_SPEC.md: the intended design, written down before the code.", []),
        ("CORE", "First firmware", "f851f58", "a3c15fc",
         "The first implementation: audio engine, boot buffer, SF30 driver, callouts, host tests and tools.", []),
        ("CLIPS", "Voice callouts as embedded PCM", "8b48187", "2c47222",
         "The recorded callouts, turned from WAV files into PCM clips the firmware embeds.", []),
        ("MENU", "Boot config menu, stereo audio, pin map", "4168142", "ff7abab",
         "The hold-at-boot menu with its stored settings, stereo output, the pin map for the small ESP32-S3 board "
         "and the one-hole mount guide.", []),
        ("EMU", "Web emulator running the real firmware logic", "3e5de70", "c93ce8b",
         "The firmware's own logic compiled to WebAssembly in a browser page, kept in step with the audio work: "
         "flare fade, second harmonic, master volume and the voice duck.", []),
    ]),
    ("pre-2", "On the bench: hardware bring-up, audio, options (v1.58)", [
        ("WIRE", "Wiring guide and ESP-IDF v6 build", "aabdf3d", "3282ba9",
         "Wiring guide updates, 4 MB flash defaults and the driver components ESP-IDF v6 asks for.", []),
        ("BENCH", "Bench simulator over USB, I2S hardening", "f925371", "9a01984",
         "A PC tool that streams simulated SF30 frames over USB so the box runs without the lidar, and bounded, "
         "retried I2S writes.", []),
        ("LEVELS", "Loudness and voice clean-up", "7e1ffbd", "60f1f29",
         "Output makeup gain, a lower full-tone level, separate tone and voice trims, softer consonants.", []),
        ("CALLS", "Check-gear and positive-rate callouts", "5b8e408", "34734d7",
         "Two optional reminders, with their menu entries, stored settings and tests.", []),
        ("VARIO", "Sink and climb blip", "c0cb658", "80765e3",
         "The tone chopped by vertical rate, as an Off / Sink / Climb choice, and a scaled real-sensor bench mode.", []),
        ("SF30", "SF30/C distance-over-serial driver", "e9f418b", "4bb71f2",
         "The driver moved to the serial format the real SF30/C speaks, with a raw byte dump for wiring checks.", []),
        ("UI", "Emulator page, disclaimer, photos", "132420b", "bf7bb9c",
         "Tone start and ILS controls in the emulator, its layout and demo package, the disclaimer and the photos. "
         "The boot log names the firmware version from here (v1.58).", []),
    ]),
    ("pre-3", "Show demo build and the first range filter (v1.59)", [
        ("DEMO", "DEMO_MODE for the show-floor rig", "5b1da92", "5b1da92",
         "A compile-time build that scales height for a demo rig and never stores a ground reference. "
         "Branch demo-mode points here.", []),
        ("FILTER", "Robust range filter and fault injection", "1359750", "27b7b3e",
         "A filter against phantom descents from corrupted serial data, and a fault injector to test it.", []),
    ]),
    ("pre-4", "Two pre-flight audits (v1.60, v1.61)", [
        ("AUDIT60", "v1.60: critical and major audit findings", "b0548e4", "59cdb5f",
         "A full review of the firmware; every critical and major finding fixed.",
         [("identified 28 findings", "b0548e4"), ("223/223 host tests pass", "b0548e4")]),
        ("AUDIT61", "v1.61: second audit", "b9658be", "b9658be",
         "Six more defects fixed at the cause, among them callouts lost on resume, no watchdog on the flight loops "
         "and a sensor failure in flight that made no sound. Branch v161-audit-fixes points here.",
         [("Host suite: 235 tests, 0 failures", "b9658be")]),
    ]),
    ("pre-5", "The silent approach after a climb out of range (v1.62)", [
        ("SILENT", "v1.62: silent approach, tracking policy, sortie tests", "f6c312d", "391137c",
         "Climbing above the sensor's ceiling left the next approach silent. Fixed, with sleep tied to sensor "
         "tracking, stored data hardened and full simulated sorties as tests.",
         [("the original failure plus 9 corruption scenarios", "f6c312d"), ("across seven sorties", "16bf5fb")]),
    ]),
    ("pre-6", "Flight recorder and the Kalman tracker (v1.63, v1.64)", [
        ("QC", "Hardware check scripts", "234afe1", "bd571f3",
         "Scripts that run the box on the bench and read its log; simulated ranges can no longer overwrite the "
         "stored ground.", []),
        ("LOGGER", "v1.63: flight recorder", "410fb2f", "410fb2f",
         "A black box in flash: raw sensor data, decisions and audio events, with a decoder on the PC.", []),
        ("TRACK", "v1.64: Kalman range tracker", "b98b87a", "9861703",
         "The filter rebuilt as a per-sample Kalman tracker with callout lead and late-rung re-entry. "
         "Branch v1.64-kalman-tracker points here.",
         [("690 host tests pass", "9861703"), ("0 phantoms, 0 in-flight disarms", "9861703"),
          ("flat-terrain heard error <= 1.9 ft at every rate (v1.63: 7.3 ft at 4000 fpm, 15.8 ft at 6000 fpm)",
           "9861703")]),
    ]),
    ("pre-7", "The flown build (v1.65)", [
        ("I2S", "v1.65: I2S timeout units, real ground reference in the log", "a2e380a", "a2e380a",
         "The audio write timeout was given in ticks where milliseconds were meant, which buried any real stall in "
         "the flight log. The last build before Nihil, kept on branch pre-nihil.",
         [("15k over a 16 h bench soak, zero dropped audio", "a2e380a")]),
    ]),
]


def git(*args):
    """One git call in the project; a failure stops the script with git's own words."""
    run = subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True, text=True, encoding="utf-8")
    if run.returncode != 0:
        sys.exit(f"build_history: git {' '.join(args)}: {run.stderr.strip()}")
    return run.stdout


def read_commits():
    """[(sha7, ISO date, subject, whole message with its white space folded)], oldest first."""
    out = []
    for block in git("log", "--reverse", "--abbrev=7", "--format=%h%x1f%aI%x1f%s%x1f%B%x1e", LAST).split("\x1e"):
        if block.strip():
            sha, date, subject, body = block.strip().split("\x1f")
            out.append((sha, date, subject, re.sub(r"\s+", " ", body)))
    return out


def short(text, limit=160):
    """A subject as one line; one commit put its whole message there."""
    return text if len(text) <= limit else text[: limit - 3].rstrip() + "..."


def build():
    """{file name: document} for every wave; stops on a commit left out, used twice, or a number not in its commit."""
    commits = read_commits()
    index = {c[0]: i for i, c in enumerate(commits)}
    docs, nxt = {}, 0
    for wave_id, title, cards in WAVES:
        rows, begin = [], nxt
        for card, card_title, first, last, goal, numbers in cards:
            # ---- the ranges run on without a gap, so every commit has exactly one card
            if index.get(first) != nxt or index.get(last, -1) < nxt:
                sys.exit(f"build_history: {card}: {first}..{last} does not follow on; expected {commits[nxt][0]}")
            mine = commits[nxt: index[last] + 1]
            nxt = index[last] + 1
            for words, sha in numbers:
                if words not in commits[index[sha]][3] or sha not in [c[0] for c in mine]:
                    sys.exit(f"build_history: {card}: commit {sha} does not say: {words}")
            rows.append({
                "id": f"{wave_id}.{card}", "title": card_title, "status": "done", "domains": ["firmware"],
                "goal": goal, "sha": mine[-1][0], "started": mine[0][1], "finished": mine[-1][1],
                "facts": [{"text": short(c[2]), "anchor": c[0], "at": c[1]} for c in mine],
                **({"acceptance": [{"text": f"{w} [{s}]", "command": f"git show -s {s}"} for w, s in numbers]}
                   if numbers else {}),
            })
        # ---- one person's line of work in every wave: one lane, no invented teams
        docs[f"{wave_id}.json"] = {
            "schema": "nihil-lanes/2", "mode": "single",
            "waves": [{"id": wave_id, "title": title, "titleBy": "importer", "status": "done",
                       "started": commits[begin][1], "finished": commits[nxt - 1][1]}],
            "lanes": [{"id": f"{wave_id}-main", "title": "Main line", "status": "done", "wave": wave_id,
                       "domains": ["firmware"], "cards": rows}],
        }
    if nxt != len(commits):
        sys.exit(f"build_history: {len(commits) - nxt} commits after {commits[nxt - 1][0]} are on no card")
    return docs, len(commits)


def main():
    ap = argparse.ArgumentParser(description="Work before Nihil as past work")
    ap.add_argument("--check", action="store_true", help="write nothing; exit 1 when a file differs from the build")
    check = ap.parse_args().check
    docs, count = build()
    stale = []
    for name, doc in docs.items():
        text, path = json.dumps(doc, indent=1, ensure_ascii=False) + "\n", OUT / name
        if check:
            if not path.is_file() or path.read_text(encoding="utf-8") != text:
                stale.append(name)
        else:
            OUT.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8", newline="\n")
    cards = sum(len(d["lanes"][0]["cards"]) for d in docs.values())
    print(f"build_history: {len(docs)} waves, {cards} cards, {count} commits" + (f", stale: {stale}" if stale else ""))
    return 1 if stale else 0


if __name__ == "__main__":
    sys.exit(main())
