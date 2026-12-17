#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Interpreter: Python 3 (run: python <this file>)
"""
test_flightlog_tables.py -- self-check that the flight-log reader's tables match
the firmware's recorder format.

Run:  python tools/flightlog/test_flightlog_tables.py

flightlog.py decodes the box's flight recorder, and its tables (event codes,
record types, the sector magic) are copies of the format the firmware defines
in firmware/esp32s3_lidaragl/main/flightlog_codec.h. When the firmware adds an
event -- v1.66 added event 11 -- and the reader is not updated, a real flight's
log reads "EV11" or worse, and that is the evidence the owner flies to get.
This test reads the C header and fails when the two disagree.
"""

import os
import re
import sys

# The reader lives next to this file; put this folder on the import path so
# the test runs from any working directory. Importing it must not run anything:
# the reader only defines names and guards its entry point with __main__.
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import flightlog

# Paths are built from this file's location: the repository root is two
# folders up, and the firmware's format header sits down the firmware tree.
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
HEADER = os.path.join(REPO, "firmware", "esp32s3_lidaragl", "main",
                      "flightlog_codec.h")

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


def main():
    # Read the format's single definition: the firmware's recorder header,
    # as UTF-8 text, straight from the repository.
    with open(HEADER, encoding="utf-8") as f:
        text = f.read()

    # Pull the event enum out of the header, line by line: every
    # FLOG_EV_<NAME> = <code>, into a dict of code -> C name.
    header_events = {}
    for m in re.finditer(r"^\s*FLOG_EV_([A-Z0-9_]+)\s*=\s*(\d+)\s*,",
                         text, re.MULTILINE):
        header_events[int(m.group(2))] = m.group(1)

    # Same for the record-type enum: FLOG_REC_<NAME> = <code>, code -> C name.
    header_recs = {}
    for m in re.finditer(r"^\s*FLOG_REC_([A-Z0-9_]+)\s*=\s*(\d+)\s*,",
                         text, re.MULTILINE):
        header_recs[int(m.group(2))] = m.group(1)

    # Same for the sector magic: the one #define, parsed as a hex number.
    magic_m = re.search(r"#define\s+FLOG_MAGIC\s+(0x[0-9A-Fa-f]+)u?", text)
    header_magic = int(magic_m.group(1), 16) if magic_m else None

    # 1) The header must still hold the shape the patterns expect: at least 11 events, 5 record types, a magic.
    expect(len(header_events) >= 11,
           "header gave %d events: its format changed and the test's patterns need a look"
           % len(header_events))
    expect(len(header_recs) >= 5,
           "header gave %d record types: its format changed and the test's patterns need a look"
           % len(header_recs))
    expect(header_magic is not None,
           "header gave no FLOG_MAGIC: its format changed and the test's patterns need a look")

    # 2) Every event code the firmware defines must have a name in the reader, or a real log reads "EV<code>".
    missing = sorted(code for code in header_events if code not in flightlog.EVENTS)
    expect(not missing,
           "reader EVENTS is missing header codes: %s"
           % ", ".join("FLOG_EV_%s=%d" % (header_events[c], c) for c in missing))

    # 3) Every code the reader names must exist in the firmware, or it decodes a name the recorder never writes.
    extra = sorted(code for code in flightlog.EVENTS if code not in header_events)
    expect(not extra,
           "reader EVENTS has codes the header does not define: %s"
           % ", ".join("%d" % c for c in extra))

    # 4) The reader's sector magic must equal the header's, or every written sector reads as unused.
    expect(flightlog.MAGIC == header_magic,
           "MAGIC mismatch: reader 0x%08X, header 0x%08X"
           % (flightlog.MAGIC, header_magic))

    # 5) The reader's five record-type constants must match the header's, checked by name.
    rec_by_name = {name: code for code, name in header_recs.items()}
    for const, cname, value in (("REC_TEXT", "TEXT", flightlog.REC_TEXT),
                                ("REC_RAW", "RAW", flightlog.REC_RAW),
                                ("REC_DECISION", "DECISION", flightlog.REC_DECISION),
                                ("REC_EVENT", "EVENT", flightlog.REC_EVENT),
                                ("REC_AUDIO", "AUDIO", flightlog.REC_AUDIO)):
        expect(rec_by_name.get(cname) == value,
               "%s: reader value %d, header FLOG_REC_%s value %s"
               % (const, value, cname, rec_by_name.get(cname)))

    print("ALL CHECKS PASSED")


if __name__ == "__main__":
    main()