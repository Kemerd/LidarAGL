#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Interpreter: Python 3 (run: python <this file>)
"""
test_gen_clips.py -- self-check that the bench beeps never touch the firmware clips.

Run:  python tools/test_gen_clips.py

Decision D-072: the placeholder beep mode of the clip generator writes its
files only into its own beep folder and never changes a byte of the firmware
clip folder (firmware/esp32s3_lidaragl/assets/clips/), the folder the flight
firmware embeds via EMBED_FILES. This test hashes the firmware clip folder,
points the beep folder at a throwaway temp folder, runs the placeholder
generator, and proves the firmware folder came out byte-identical. If someone
later points the beeps back at the firmware folder, the checks below fail.
"""

import hashlib
import os
import sys
import tempfile

# The generator lives next to this file; put this folder on the import path so
# the test runs from any working directory. Importing it must not run anything:
# the generator only defines names and guards its entry point with __main__.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import gen_clips

# A Windows console starts in a legacy code page; a character it cannot encode would
# raise in the middle of a print. Switch both streams to UTF-8 and replace what the
# console still cannot show, so output never stops a run.
for _stream in (sys.stdout, sys.stderr):
    if _stream is not None and hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")


def expect(cond, msg):
    """Stop on the first broken guard: print why, and exit non-zero."""
    if not cond:
        print("FAIL:", msg)
        sys.exit(1)


def snapshot(folder):
    """SHA-256 hex digest of every file in folder, keyed by file name.

    A missing folder gives an empty dict. Files are read in binary mode in
    65536-byte chunks, so large clips never load whole into memory.
    """
    snaps = {}
    if not os.path.isdir(folder):
        return snaps
    for name in sorted(os.listdir(folder)):
        path = os.path.join(folder, name)
        if not os.path.isfile(path):
            continue
        digest = hashlib.sha256()
        with open(path, "rb") as f:
            while True:
                chunk = f.read(65536)
                if not chunk:
                    break
                digest.update(chunk)
        snaps[name] = digest.hexdigest()
    return snaps


def main():
    # 1) The beep folder and the firmware clip folder must be two different
    #    places: D-072 keeps the bench beeps out of the folder the firmware
    #    embeds its clips from. Same path on a case-insensitive system too.
    beep_dir = os.path.normcase(os.path.abspath(gen_clips.BEEP_DIR))
    clip_dir = os.path.normcase(os.path.abspath(gen_clips.CLIP_DIR))
    expect(beep_dir != clip_dir, "beep folder is the firmware clip folder")

    # 2) Neither folder may live inside the other: os.path.commonpath of the
    #    two absolute paths equals the shallower one whenever one contains the
    #    other, so if either equals the common path they are nested and a
    #    stray write in one could land in the other's territory.
    common = os.path.commonpath([beep_dir, clip_dir])
    expect(beep_dir != common and clip_dir != common,
           "beep folder and firmware clip folder are nested: %s / %s (common %s)"
           % (beep_dir, clip_dir, common))

    # 3) Hash the firmware clip folder before anything runs: every clip the
    #    flight firmware embeds must be present and accounted for, or there is
    #    nothing to prove was protected.
    before = snapshot(gen_clips.CLIP_DIR)
    expect(len(before) > 0, "firmware clip folder is empty: nothing to protect")

    # 4) Point the beep folder at a throwaway temp folder and run the
    #    generator's placeholder mode; the old value goes back in a finally so
    #    the module is left as it was found even if the run blows up.
    with tempfile.TemporaryDirectory() as tmp:
        old_beep_dir = gen_clips.BEEP_DIR
        try:
            gen_clips.BEEP_DIR = tmp
            gen_clips.gen_placeholders()
        finally:
            gen_clips.BEEP_DIR = old_beep_dir

        # 5) The run must produce exactly the clip stems plus the calibration
        #    chirp and nothing else: an extra file would be a stray write and
        #    a missing one means the beep set drifted from the clip list.
        written = sorted(os.listdir(tmp))
        expected = sorted([stem + ".pcm" for stem in gen_clips.CLIPS]
                          + ["calibration_error.pcm"])
        expect(written == expected,
               "beep folder contains %s, expected %s" % (written, expected))

        # 6) Every beep file is non-empty and holds a whole number of 16-bit
        #    samples: the clips are headerless raw s16le PCM, so an odd byte
        #    count or an empty file means a truncated or malformed write.
        for name in written:
            size = os.path.getsize(os.path.join(tmp, name))
            expect(size > 0, "beep file %s is empty" % name)
            expect(size % 2 == 0,
                   "beep file %s has odd byte count %d: not whole 16-bit samples"
                   % (name, size))

    # 7) Hash the firmware clip folder again: the whole bench run must have
    #    left not one byte of it changed, added or removed.
    after = snapshot(gen_clips.CLIP_DIR)
    added = sorted(set(after) - set(before))
    removed = sorted(set(before) - set(after))
    changed = sorted(n for n in set(before) & set(after) if before[n] != after[n])
    expect(not added and not removed and not changed,
           "firmware clip folder changed during the bench run: "
           "added=%s removed=%s changed=%s" % (added, removed, changed))

    print("ALL CHECKS PASSED")


if __name__ == "__main__":
    main()