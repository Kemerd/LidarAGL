#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Interpreter: Python 3 (run: python <this file>)
"""
flightlog.py -- pull and decode the LidarAGL black-box recorder.

The firmware (firmware/esp32s3_lidaragl/main/flightlog.c) writes every raw SF30 sample, the logic task's
decisions, audio-path events and every console line into the 'flightlog' flash
partition. This tool reads that partition over USB and turns it into files you
can read, grep and plot.

Usage
-----
    python tools/flightlog/flightlog.py backup            # WHOLE flash -> docs/data/flight_logs/<stamp>/
    python tools/flightlog/flightlog.py backup --port COM4 --label after_flight
    python tools/flightlog/flightlog.py backup --from-image flash_full.bin --out-root .tmp/redo
    python tools/flightlog/flightlog.py pull              # auto-find the box, read, decode
    python tools/flightlog/flightlog.py pull --port COM4
    python tools/flightlog/flightlog.py decode dump.bin   # decode a saved image
    python tools/flightlog/flightlog.py decode dump.bin --sessions 0   # every session

'backup' is the one to run before anything is flashed: it reads the whole 4 MB
flash in one esptool session, keeps the image, reads the unit's own partition
table, decodes every recorder session, dumps the saved settings (NVS) and names
the firmware in the app slot. See backup() below for the folder it writes.

Output of 'decode' and 'pull' (one folder per run, next to the .bin; an existing
folder is never overwritten, the next free '_decoded_N' name is used):
    summary.txt     per power-up session: duration, reset reason, config lines,
                    every callout the logic FIRED vs what the audio task STARTED
    timeline.txt    everything, in order: console lines, events, state changes
    decisions.csv   logic-task decisions (10 Hz + every discrete change)
    raw.csv         every raw SF30 sample and drain boundary (replayable)
    audio.csv       1 Hz audio-engine snapshots
    events.csv      discrete events

The on-flash format is defined ONCE in
firmware/esp32s3_lidaragl/main/flightlog_codec.h; the constants
below mirror it byte-for-byte. Change one, change the other.

Needs: pyserial + esptool (both ship in the ESP-IDF Python env). Pulling reboots
the box (esptool resets it into the bootloader and back) -- harmless on the
ground; the reboot simply starts a new session in the log.
"""

import argparse
import base64
import codecs
import csv
import datetime
import glob
import gzip
import hashlib
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time

# --- Windows console: force UTF-8 so log text can never crash the printer ---
try:
    sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace")
    sys.stderr = io.TextIOWrapper(sys.stderr.buffer, encoding="utf-8", errors="replace")
except Exception:
    pass

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# =============================================================================
#  Format constants -- mirror of firmware/esp32s3_lidaragl/main/flightlog_codec.h
# =============================================================================
SECTOR_SIZE = 4096
MAGIC = 0x31474C46                 # "FLG1"
REC_HDR = 6                        # type u8, len u8, t_ms u32
REC_OVERHEAD = REC_HDR + 1         # + crc8
REC_MAX_PAYLOAD = 240

REC_TEXT, REC_RAW, REC_DECISION, REC_EVENT, REC_AUDIO = 1, 2, 3, 4, 5

HDR_FMT = "<IIII"                  # magic, seq, boot_id, t_ms           (16 B)
DECISION_FMT = "<IffhHHBbBB"       # seq range agl trend mask dt state fired flags flags2 (22 B)
EVENT_FMT = "<Bii"                 # code a b                            (9 B)
AUDIO_FMT = "<BBhHHHH"             # flags qdepth tone_agl gain voice stalls short (12 B)
assert struct.calcsize(HDR_FMT) == 16
assert struct.calcsize(DECISION_FMT) == 22
assert struct.calcsize(EVENT_FMT) == 9
assert struct.calcsize(AUDIO_FMT) == 12

F_VALID, F_FRESH, F_TRACK_BREAK, F_TRACKING = 0x01, 0x02, 0x04, 0x08
F_ARMED, F_TONE_ACTIVE, F_TONE_ON, F_SLEEP = 0x10, 0x20, 0x40, 0x80
F2_STALE, F2_POSRATE, F2_STALE_KICK = 0x01, 0x02, 0x04
F2_TRK_SHIFT, F2_TRK_MASK = 3, 0x18          # range tracker state, 2 bits
F2_REENTRY, F2_LATE_RUNG = 0x20, 0x40
TRK_STATES = ["SEARCH", "TRACK", "COAST", "LOST"]   # rf_state_t order


def trk_state(f2):
    """The range tracker's state (rf_state_t) carried in flags2 bits 3-4."""
    return TRK_STATES[(f2 & F2_TRK_MASK) >> F2_TRK_SHIFT]

A_RUNNING, A_CLIP, A_CALLOUTS_EN, A_TONE_EN = 0x01, 0x02, 0x04, 0x08
A_TONE_REQ, A_SUSPEND_REQ, A_ALERT = 0x10, 0x20, 0x40

RAW_MARKER, RAW_ABORT, RAW_TAG_MASK, RAW_REPEAT, RAW_VALUE = 0x8000, 0x4000, 0xC000, 0x4000, 0x3FFF

EVENTS = {
    1: "BOOT", 2: "CALLOUT_DEQUEUED", 3: "CALLOUT_DISCARDED(suspended)",
    4: "CLIP_END", 5: "AUDIO_SUSPEND", 6: "AUDIO_RESUME", 7: "ALERT_START",
    8: "LOG_DROPPED", 9: "CLIP_MISSING", 10: "CALLOUT_STALE_SKIPPED",
    11: "CALLOUT_SKIPPED_LOW_RUNGS_WIN",
}
RESET_REASONS = [
    "UNKNOWN", "POWERON", "EXT", "SW", "PANIC", "INT_WDT", "TASK_WDT", "WDT",
    "DEEPSLEEP", "BROWNOUT", "SDIO", "USB", "JTAG", "EFUSE", "PWR_GLITCH", "CPU_LOCKUP",
]
STATES = ["GROUND", "CLIMB", "ARMED", "CRUISE", "DESCENT"]
# callouts.h callout_id_t order
CALLOUT_IDS = ["10", "20", "30", "40", "50", "100", "200", "300", "400", "500", "600",
               "check gear", "positive rate", "sink rate", "climb rate"]
# sensor_profile.c ladders, indexed by the decision's 'fired' field
LADDER_SF30C = [300, 200, 100, 50, 40, 30, 20, 10]
LADDER_SF30D = [600, 500, 400, 300, 200, 100, 50, 40, 30, 20, 10]


def crc8(data):
    """CRC-8, poly 0x07, init 0 -- identical to flog_crc8()."""
    crc = 0
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x07) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def callout_name(i):
    return CALLOUT_IDS[i] if 0 <= i < len(CALLOUT_IDS) else f"id{i}"


def reset_name(i):
    return RESET_REASONS[i] if 0 <= i < len(RESET_REASONS) else f"reason{i}"


def flags_str(f, f2):
    """Compact human-readable flag list for the timeline."""
    out = []
    if f & F_ARMED:
        out.append("ARMED")
    if f & F_TRACKING:
        out.append("tracking")
    else:
        out.append("DARK")
    if f & F_TONE_ACTIVE:
        out.append("tone-wanted")
    if f & F_TONE_ON:
        out.append("TONE")
    if f & F_SLEEP:
        out.append("sleep")
    if f & F_TRACK_BREAK:
        out.append("TRACK-BREAK")
    if f2 & F2_STALE:
        out.append("STALE")
    if f2 & F2_POSRATE:
        out.append("POSRATE")
    out.append("trk:" + trk_state(f2))
    if f2 & F2_REENTRY:
        out.append("RE-ENTRY")
    if f2 & F2_LATE_RUNG:
        out.append("LATE-RUNG")
    return " ".join(out)


# =============================================================================
#  Partition location (from partitions.csv, so the tool follows the firmware)
#  The table lives beside the ESP-IDF project: firmware/esp32s3_lidaragl/.
# =============================================================================
def find_partition(csv_path=os.path.join(REPO, "firmware", "esp32s3_lidaragl", "partitions.csv"),
                   label="flightlog"):
    with open(csv_path, encoding="utf-8") as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            cols = [c.strip() for c in line.split(",")]
            if len(cols) >= 5 and cols[0] == label:
                return int(cols[3], 0), int(cols[4], 0)
    raise SystemExit(f"no '{label}' partition in {csv_path}")


# =============================================================================
#  Decoding
# =============================================================================
def parse_image(img):
    """Return a list of sessions: {boot_id, sectors, records[(t, type, payload)]}."""
    sectors = []
    for i in range(len(img) // SECTOR_SIZE):
        base = i * SECTOR_SIZE
        magic, seq, boot_id, t0 = struct.unpack_from(HDR_FMT, img, base)
        if magic != MAGIC:
            continue
        recs, off, end = [], base + 16, base + SECTOR_SIZE
        torn = False
        while off + REC_OVERHEAD <= end:
            typ = img[off]
            if typ == 0xFF:
                break                                   # erased tail: end of sector
            plen = img[off + 1]
            total = REC_OVERHEAD + plen
            if typ == 0 or plen > REC_MAX_PAYLOAD or off + total > end:
                torn = True
                break
            if crc8(img[off:off + REC_HDR + plen]) != img[off + REC_HDR + plen]:
                torn = True                             # power cut mid-write
                break
            t_ms = struct.unpack_from("<I", img, off + 2)[0]
            recs.append((t_ms, typ, bytes(img[off + REC_HDR:off + REC_HDR + plen])))
            off += total
        sectors.append((seq, boot_id, t0, recs, torn))

    # Newest-last by the monotonic sector sequence (wrap-safe for our lifetime).
    sectors.sort(key=lambda s: s[0])
    sessions = []
    for seq, boot_id, t0, recs, torn in sectors:
        if not sessions or sessions[-1]["boot_id"] != boot_id:
            sessions.append({"boot_id": boot_id, "records": [], "torn": 0, "sectors": 0})
        sessions[-1]["records"].extend(recs)
        sessions[-1]["sectors"] += 1
        sessions[-1]["torn"] += 1 if torn else 0
    return sessions


def expand_raw(t_rec, payload):
    """RAW entries -> list of ('s', cm) samples and ('m', t_ms, aborted) markers."""
    out, last = [], None
    for (e,) in struct.iter_unpack("<H", payload[: len(payload) // 2 * 2]):
        if e & RAW_MARKER:
            m = e & RAW_VALUE
            t = t_rec - ((t_rec - m) & RAW_VALUE)      # unwrap t_ms mod 16384
            out.append(("m", t, bool(e & RAW_ABORT)))
        elif (e & RAW_TAG_MASK) == RAW_REPEAT:
            if last is not None:
                out.extend([("s", last)] * (e & RAW_VALUE))
        else:
            last = e & RAW_VALUE
            out.append(("s", last))
    return out


def fmt_t(ms):
    s = ms / 1000.0
    return f"{int(s // 60):3d}:{s % 60:06.3f}"


def free_path(path, ext=""):
    """'path'+ext if nothing is there yet, else the first free 'path_2'+ext, ...

    Pulled images and decoded folders are evidence: a second run must never
    write over the first, so every output name goes through here."""
    if not os.path.exists(path + ext):
        return path + ext
    n = 2
    while os.path.exists(f"{path}_{n}{ext}"):
        n += 1
    return f"{path}_{n}{ext}"


def decode(bin_path, sessions_wanted):
    """Decode a saved recorder image into a NEW '<image>_decoded' folder beside it."""
    with open(bin_path, "rb") as f:
        img = f.read()
    out_dir = free_path(os.path.splitext(bin_path)[0] + "_decoded")
    return decode_image(img, sessions_wanted, out_dir)


def decode_image(img, sessions_wanted, out_dir):
    """Decode recorder bytes 'img' into out_dir (created if absent).

    Returns out_dir, or None when the image holds no recorder sector at all."""
    sessions = parse_image(img)
    if not sessions:
        print("No recorder data found (the partition is empty or was never written).")
        return None
    if sessions_wanted > 0:
        sessions = sessions[-sessions_wanted:]

    os.makedirs(out_dir, exist_ok=True)

    # Every file handle is kept so all of them are flushed and closed at the
    # end: a caller that reads the CSVs right after (backup, the tests) must
    # see complete files, not whatever the garbage collector got round to.
    handles = []

    def opened(name, **kw):
        fh = open(os.path.join(out_dir, name), "w", encoding="utf-8", **kw)
        handles.append(fh)
        return fh

    tl = opened("timeline.txt")
    sm = opened("summary.txt")
    dcsv = csv.writer(opened("decisions.csv", newline=""))
    rcsv = csv.writer(opened("raw.csv", newline=""))
    acsv = csv.writer(opened("audio.csv", newline=""))
    ecsv = csv.writer(opened("events.csv", newline=""))
    dcsv.writerow(["session", "t_ms", "seq", "range_ft", "agl_ft", "trend_fps", "state",
                   "armed_mask", "fired_idx", "fired_ft", "dt_ms", "valid", "fresh",
                   "track_break", "tracking", "armed", "tone_active", "tone_on", "sleep",
                   "stale", "posrate", "stale_kick", "trk_state", "reentry", "late_rung"])
    rcsv.writerow(["session", "t_ms", "kind", "cm", "aborted"])
    acsv.writerow(["session", "t_ms", "running", "clip", "callouts_en", "tone_en",
                   "tone_req", "suspend_req", "alert", "queue", "tone_agl_ft",
                   "tone_gain", "voice_gain", "stalls", "short_writes"])
    ecsv.writerow(["session", "t_ms", "event", "a", "b"])

    def both(line):
        print(line)
        sm.write(line + "\n")

    for s in sessions:
        sid = s["boot_id"]
        recs = s["records"]
        ladder = LADDER_SF30C
        dur = (recs[-1][0] - recs[0][0]) / 1000.0 if recs else 0.0
        fired, dequeued, discarded, missing = [], [], [], []
        texts_key, reset, drops = [], None, 0
        prev = None
        armed_ever = tone_ever = False
        pending_raw = []

        tl.write(f"\n{'=' * 78}\nSESSION #{sid}  ({len(recs)} records, {s['sectors']} sectors"
                 f"{', %d torn' % s['torn'] if s['torn'] else ''})\n{'=' * 78}\n")

        for t, typ, p in recs:
            if typ == REC_TEXT:
                line = p.decode("utf-8", "replace")
                tl.write(f"{fmt_t(t)}  | {line}\n")
                if "SF30/D" in line and "active profile" in line:
                    ladder = LADDER_SF30D
                if any(k in line for k in ("firmware", "I2S up", "start-altitude cap",
                                           "gear-check", "positive-rate", "vario blip",
                                           "tone-start", "volume offsets", "ground_ref",
                                           "initial state", "active profile", "suppressed",
                                           "MISSING", "SENSOR SILENT", "calibration",
                                           "no ground reference", "light-sleep",
                                           "flight recorder")):
                    texts_key.append(f"{fmt_t(t)}  {line}")

            elif typ == REC_DECISION and len(p) == 22:
                (seq, rng, agl, trend, mask, dt, st, fi, fl, f2) = struct.unpack(DECISION_FMT, p)
                fired_ft = ladder[fi] if 0 <= fi < len(ladder) else ""
                dcsv.writerow([sid, t, seq, f"{rng:.2f}", f"{agl:.2f}", trend / 10.0,
                               STATES[st] if st < len(STATES) else st, f"0x{mask:04X}",
                               fi, fired_ft, dt,
                               int(bool(fl & F_VALID)), int(bool(fl & F_FRESH)),
                               int(bool(fl & F_TRACK_BREAK)), int(bool(fl & F_TRACKING)),
                               int(bool(fl & F_ARMED)), int(bool(fl & F_TONE_ACTIVE)),
                               int(bool(fl & F_TONE_ON)), int(bool(fl & F_SLEEP)),
                               int(bool(f2 & F2_STALE)), int(bool(f2 & F2_POSRATE)),
                               int(bool(f2 & F2_STALE_KICK)), trk_state(f2),
                               int(bool(f2 & F2_REENTRY)), int(bool(f2 & F2_LATE_RUNG))])
                armed_ever |= bool(fl & F_ARMED)
                tone_ever |= bool(fl & F_TONE_ON)
                if fi >= 0:
                    fired.append((t, fired_ft, agl))
                    tl.write(f"{fmt_t(t)}  * LOGIC FIRED rung {fired_ft} ft at AGL {agl:.1f}\n")
                # Timeline shows only discrete CHANGES; the CSV has every record.
                key = (st, mask, fl & ~(F_FRESH | F_VALID), f2)
                if key != prev:
                    tl.write(f"{fmt_t(t)}  > {STATES[st] if st < len(STATES) else st:<7} "
                             f"agl {agl:7.1f}  range {rng:7.1f}  trend {trend / 10.0:+6.1f}  "
                             f"mask 0x{mask:04X}  {flags_str(fl, f2)}\n")
                    prev = key

            elif typ == REC_EVENT and len(p) == 9:
                code, a, b = struct.unpack(EVENT_FMT, p)
                name = EVENTS.get(code, f"EV{code}")
                ecsv.writerow([sid, t, name, a, b])
                if code == 1:
                    reset = reset_name(a)
                    tl.write(f"{fmt_t(t)}  ! BOOT  reset reason = {reset}\n")
                elif code == 2:
                    dequeued.append((t, callout_name(a), b))
                    tl.write(f"{fmt_t(t)}  ! audio took '{callout_name(a)}' off the queue -> "
                             f"{'PLAYED' if b else 'NOT PLAYED (callouts disabled in this mode?)'}\n")
                elif code == 3:
                    discarded.append((t, callout_name(a)))
                    tl.write(f"{fmt_t(t)}  ! audio DISCARDED '{callout_name(a)}' (channel suspended)\n")
                elif code == 9:
                    missing.append((t, callout_name(a)))
                    tl.write(f"{fmt_t(t)}  ! clip for '{callout_name(a)}' has NO AUDIO DATA\n")
                elif code == 10:
                    tl.write(f"{fmt_t(t)}  ! skipped stale '{callout_name(a)}' -> "
                             f"'{callout_name(b)}' (descending faster than words)\n")
                elif code == 11:
                    why = ("it would have started late" if a == b else
                           f"'{callout_name(b)}' kept on time")
                    tl.write(f"{fmt_t(t)}  ! skipped '{callout_name(a)}' when due: {why} "
                             f"(low rungs win)\n")
                elif code == 8:
                    drops += a
                    tl.write(f"{fmt_t(t)}  ! recorder dropped {a} bytes (RAM ring full)\n")
                else:
                    tl.write(f"{fmt_t(t)}  ! {name} {a if a else ''}\n")

            elif typ == REC_AUDIO and len(p) == 12:
                fl, q, tagl, g, vg, stl, sh = struct.unpack(AUDIO_FMT, p)
                acsv.writerow([sid, t, int(bool(fl & A_RUNNING)), int(bool(fl & A_CLIP)),
                               int(bool(fl & A_CALLOUTS_EN)), int(bool(fl & A_TONE_EN)),
                               int(bool(fl & A_TONE_REQ)), int(bool(fl & A_SUSPEND_REQ)),
                               int(bool(fl & A_ALERT)), q, tagl / 10.0, g / 1000.0,
                               vg / 1000.0, stl, sh])

            elif typ == REC_RAW:
                # Samples are timestamped by the drain they belong to, i.e. the
                # NEXT marker (a long drain can span two records, hence the
                # session-wide pending list). A replay feeds each drain's samples
                # to rf_push_cm, then rf_finalize with dt = marker-to-marker.
                for item in expand_raw(t, p):
                    if item[0] == "s":
                        pending_raw.append(item[1])
                    else:
                        for cm in pending_raw:
                            rcsv.writerow([sid, item[1], "sample", cm, ""])
                        pending_raw.clear()
                        rcsv.writerow([sid, item[1], "drain_end", "", int(item[2])])

        # ---- Per-session summary -------------------------------------------
        both(f"\n=== SESSION #{sid}: {dur / 60:.1f} min, reset reason {reset or '?'}"
             f"{', %d torn sectors' % s['torn'] if s['torn'] else ''}"
             f"{', RECORDER DROPPED %d BYTES' % drops if drops else ''}")
        for k in texts_key:
            both("   " + k)
        both(f"   ladder armed at some point: {'YES' if armed_ever else 'no'}   "
             f"tone sounded: {'YES' if tone_ever else 'no'}")
        both(f"   rungs FIRED by the logic ({len(fired)}): "
             + (", ".join(f"{ft}@{agl:.0f}ft" for _, ft, agl in fired) or "none"))
        both(f"   callouts taken by audio ({len(dequeued)}): "
             + (", ".join(f"{n}{'' if b else '(NOT PLAYED)'}" for _, n, b in dequeued) or "none"))
        if discarded:
            both(f"   callouts DISCARDED while suspended: " + ", ".join(n for _, n in discarded))
        if missing:
            both(f"   clips with NO AUDIO DATA: " + ", ".join(n for _, n in missing))

    for fh in handles:
        fh.close()
    print(f"\nDecoded -> {out_dir}")
    return out_dir


# =============================================================================
#  ESP-IDF tools: the Python that has esptool, and the IDF source tree
#  The EIM installer records both in eim_idf.json (keys 'python' and 'path' of
#  the selected install), so the tool works from any Python on this machine.
# =============================================================================
EIM_JSON = os.path.join("C:" + os.sep, "Espressif", "tools", "eim_idf.json")
NVS_TOOL_REL = os.path.join("components", "nvs_flash", "nvs_partition_tool", "nvs_tool.py")


def _eim_selected():
    """The selected ESP-IDF install from EIM's eim_idf.json, or None."""
    try:
        with open(EIM_JSON, encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError):
        return None
    installs = data.get("idfInstalled") or []
    # The selected id first; a file listing one install without a selection
    # still names the only install there is.
    for inst in installs:
        if inst.get("id") == data.get("idfSelectedId"):
            return inst
    return installs[0] if installs else None


def esptool_python():
    """A Python executable that can run 'python -m esptool' (with pyserial).

    The running interpreter when it has esptool; else the ESP-IDF venv Python
    that EIM recorded. Raises SystemExit naming both places when neither works."""
    try:
        import esptool  # noqa: F401  (only probing that it imports)
        return sys.executable
    except ImportError:
        pass
    inst = _eim_selected()
    py = inst.get("python") if inst else None
    if py and os.path.isfile(py):
        # Probe it once: a venv whose packages were removed must not pass.
        ok = subprocess.call([py, "-c", "import esptool, serial"],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) == 0
        if ok:
            return py
    raise SystemExit("esptool not found: it does not import in this Python "
                     f"({sys.executable}) and the ESP-IDF Python named in {EIM_JSON} "
                     f"({py or 'none'}) cannot import it either. Run this with the "
                     "ESP-IDF Python environment.")


def idf_tree():
    """The ESP-IDF source tree ($IDF_PATH, else EIM's 'path'), for nvs_tool.py."""
    inst = _eim_selected() or {}
    for cand in (os.environ.get("IDF_PATH"), inst.get("path")):
        if cand and os.path.isfile(os.path.join(cand, NVS_TOOL_REL)):
            return cand
    raise SystemExit(f"ESP-IDF tree not found (looked for {NVS_TOOL_REL} under $IDF_PATH "
                     f"and under the install in {EIM_JSON}); it is needed to read NVS.")


# =============================================================================
#  Pulling over USB
# =============================================================================
def find_port():
    """The ESP32-S3's native USB-Serial-JTAG is VID 0x303A; COM numbers move."""
    try:
        from serial.tools import list_ports
        hits = [p.device for p in list_ports.comports() if p.vid == 0x303A]
    except ImportError:
        # No pyserial here: ask the Python that runs esptool (it has pyserial).
        probe = ("from serial.tools import list_ports\n"
                 "for p in list_ports.comports():\n"
                 "    if p.vid == 0x303A: print(p.device)\n")
        res = subprocess.run([esptool_python(), "-c", probe], capture_output=True, text=True)
        hits = res.stdout.split()
    if not hits:
        raise SystemExit("No ESP32-S3 (VID 303A) found. Plug the box in over USB, "
                         "or pass --port COMx.")
    if len(hits) > 1:
        print(f"Several candidates {hits}; using {hits[0]} (pass --port to choose).")
    return hits[0]


def pull(port, out_path):
    off, size = find_partition()
    port = port or find_port()
    # Never write over an earlier pull: an existing name gets the next _N.
    out_path = free_path(*os.path.splitext(out_path))
    print(f"Reading 'flightlog' ({size // 1024} KB at 0x{off:X}) from {port} ...")
    cmd = [esptool_python(), "-m", "esptool", "--chip", "esp32s3", "-p", port,
           "--before", "default-reset", "--after", "hard-reset",
           "read-flash", hex(off), hex(size), out_path]
    rc = subprocess.call(cmd)
    if rc != 0:
        raise SystemExit(f"esptool failed (exit {rc}). Is a serial monitor holding the port?")
    return out_path


# =============================================================================
#  The unit's own partition table (ESP-IDF binary format)
#  Mirror of C:/esp/v6.0.1/esp-idf/components/partition_table/gen_esp32part.py:
#  32-byte entries '<2sBBLL16sL' (magic aa 50, type, subtype, offset, size,
#  name, flags) from 0x8000, an MD5 row (eb eb, 14 x ff, md5 of every entry
#  before it), then a row of 32 x ff ends the table; at most 0xC00 bytes.
# =============================================================================
PT_OFFSET = 0x8000
PT_MAX_LEN = 0xC00
PT_ENTRY = struct.Struct("<2sBBII16sI")
PT_MAGIC = b"\xaa\x50"
PT_MD5_MAGIC = b"\xeb\xeb"
PT_TYPES = {0x00: "app", 0x01: "data"}
PT_SUBTYPES = {
    0x00: {0x00: "factory", 0x20: "test", **{0x10 + n: f"ota_{n}" for n in range(16)}},
    0x01: {0x00: "ota", 0x01: "phy", 0x02: "nvs", 0x03: "coredump", 0x04: "nvs_keys",
           0x05: "efuse", 0x06: "undefined", 0x80: "esphttpd", 0x81: "fat",
           0x82: "spiffs", 0x83: "littlefs", 0x90: "tee_ota"},
}


class PartitionTableError(Exception):
    """The image's partition table is missing or corrupt; nothing is sliced from it."""


def parse_partition_table(flash, base=PT_OFFSET):
    """Read the partition table out of a whole-flash image.

    Returns (partitions, md5_checked): a list of dicts (name, type, subtype,
    offset, size, flags, type_name, subtype_name) and whether the table carried
    an MD5 row that matched. Raises PartitionTableError with a plain sentence
    when the table is erased, corrupt, or points past the end of the image."""
    region = flash[base:base + PT_MAX_LEN]
    if len(region) < PT_MAX_LEN:
        raise PartitionTableError(f"the image is {len(flash)} bytes, too short to hold a "
                                  f"partition table at 0x{base:X}")
    md5 = hashlib.md5()
    parts, md5_checked = [], False
    for o in range(0, PT_MAX_LEN, PT_ENTRY.size):
        row = region[o:o + PT_ENTRY.size]
        # A row of 0xFF ends the table; at the very first row it means no table.
        if row == b"\xff" * PT_ENTRY.size:
            if not parts:
                raise PartitionTableError(f"no partition table at 0x{base:X}: the area is "
                                          "erased (a blank board, or the table was wiped)")
            return parts, md5_checked
        # The MD5 row covers every entry before it, exactly as gen_esp32part checks.
        if row[:2] == PT_MD5_MAGIC:
            if row[16:] != md5.digest():
                raise PartitionTableError(
                    f"the partition table at 0x{base:X} fails its MD5 check (stored "
                    f"{row[16:].hex()}, computed {md5.hexdigest()}): the table is corrupt, "
                    "so no partition is sliced from this image")
            md5_checked = True
            continue
        if row[:2] != PT_MAGIC:
            raise PartitionTableError(
                f"partition table entry {o // PT_ENTRY.size} at 0x{base + o:X} starts with "
                f"{row[:2].hex()} instead of aa50: the table is corrupt or this is not an "
                "ESP-IDF flash image")
        md5.update(row)
        _, typ, sub, off, size, name, flags = PT_ENTRY.unpack(row)
        name = name.split(b"\x00", 1)[0].decode("ascii", "replace")
        # Every partition must lie inside the image it was read from.
        if off + size > len(flash):
            raise PartitionTableError(
                f"partition '{name}' (0x{off:X} + 0x{size:X}) runs past the end of the "
                f"{len(flash)}-byte image: the table is corrupt or the image is truncated")
        parts.append({"name": name, "type": typ, "subtype": sub, "offset": off,
                      "size": size, "flags": flags,
                      "type_name": PT_TYPES.get(typ, f"0x{typ:02x}"),
                      "subtype_name": PT_SUBTYPES.get(typ, {}).get(sub, f"0x{sub:02x}")})
    raise PartitionTableError(f"the partition table at 0x{base:X} has no end-of-table "
                              f"marker within 0x{PT_MAX_LEN:X} bytes")


# =============================================================================
#  The app in the factory slot: its esp_app_desc_t and which build it is
#  Image layout from ESP-IDF's esp_app_format.h: a 24-byte header (magic 0xE9,
#  segment count, ..., hash_appended at byte 23), then segments of
#  (load_addr u32, length u32, data); a checksum byte padded to 16; then a
#  32-byte SHA-256 when hash_appended == 1. The first segment starts with
#  esp_app_desc_t (magic 0xABCD5432) at image offset 0x20.
# =============================================================================
APP_IMAGE_MAGIC = 0xE9
APP_DESC_MAGIC = 0xABCD5432
APP_DESC = struct.Struct("<IIII32s32s16s16s32s32s")   # magic .. app_elf_sha256
APP_DESC_OFFSET = 0x20
FW_VERSION_RE = re.compile(rb"\x00(v\d+\.\d+(?:-DEMO)?)\x00")   # config.h FIRMWARE_VERSION


def _cstr(b):
    """A NUL-padded C string field as text."""
    return b.split(b"\x00", 1)[0].decode("ascii", "replace")


def app_image_length(app):
    """Length of the ESP app image at the start of 'app' (bytes), or None."""
    if len(app) < 24 or app[0] != APP_IMAGE_MAGIC:
        return None
    nseg, hash_appended = app[1], app[23]
    pos = 24
    for _ in range(nseg):
        if pos + 8 > len(app):
            return None
        _, seg_len = struct.unpack_from("<II", app, pos)
        pos += 8 + seg_len
    pos = (pos + 16) & ~15                 # checksum byte, padded to a 16-byte boundary
    if hash_appended == 1:
        pos += 32                          # the appended SHA-256 of the image
    return pos if pos <= len(app) else None


def known_images(repo=REPO):
    """Every released LidarAGL.bin the project has evidence for, read from its README.

    docs/data/builds/<date>_<ver>/README.md: the 'Version string in the image'
    row and the `LidarAGL.bin` | `0x10000` | bytes | SHA-256 row.
    docs/data/flown_config/<date>/README.md: the flown image's row
    (`LidarAGL.bin` | N bytes ... SHA-256 `...`, contains `v1.65`)."""
    out = []
    for readme in sorted(glob.glob(os.path.join(repo, "docs", "data", "builds", "*", "README.md"))):
        with open(readme, encoding="utf-8") as f:
            text = f.read()
        ver = re.search(r"\| Version string in the image \| `([^`]+)` \|", text)
        row = re.search(r"\| `LidarAGL\.bin` \| `0x10000` \| ([\d,]+) \| `([0-9a-f]{64})` \|", text)
        if ver and row:
            out.append({"label": ver.group(1), "size": int(row.group(1).replace(",", "")),
                        "sha256": row.group(2),
                        "source": os.path.relpath(readme, repo).replace(os.sep, "/")})
    for readme in sorted(glob.glob(os.path.join(repo, "docs", "data", "flown_config", "*", "README.md"))):
        with open(readme, encoding="utf-8") as f:
            text = f.read()
        m = re.search(r"\| `LidarAGL\.bin` \| ([\d,]+) bytes[^|]*SHA-256 `([0-9a-f]{64})`, "
                      r"contains `([^`]+)`", text)
        if m:
            out.append({"label": f"{m.group(3)} as flown", "size": int(m.group(1).replace(",", "")),
                        "sha256": m.group(2),
                        "source": os.path.relpath(readme, repo).replace(os.sep, "/")})
    return out


def identify_app(app, known):
    """What sits in the app slot: header, esp_app_desc_t, version strings, known-build match."""
    ident = {"image_header_ok": len(app) > 0 and app[0] == APP_IMAGE_MAGIC}
    # esp_app_desc_t normally sits at 0x20; search the first 64 KB if it does not.
    at = APP_DESC_OFFSET
    if app[at:at + 4] != struct.pack("<I", APP_DESC_MAGIC):
        at = app.find(struct.pack("<I", APP_DESC_MAGIC), 0, 0x10000)
    if at >= 0 and at + APP_DESC.size <= len(app):
        f = APP_DESC.unpack_from(app, at)
        ident["app_desc"] = {"offset": at, "secure_version": f[1], "version": _cstr(f[4]),
                             "project_name": _cstr(f[5]), "time": _cstr(f[6]),
                             "date": _cstr(f[7]), "idf_ver": _cstr(f[8]),
                             "app_elf_sha256": f[9].hex()}
    else:
        ident["app_desc"] = None
    # The image's own length, and its hash over exactly that length.
    n = app_image_length(app)
    ident["image_len"] = n
    ident["image_sha256"] = hashlib.sha256(app[:n]).hexdigest() if n else None
    # LidarAGL's FIRMWARE_VERSION ("v1.65"), separate from the git describe in app_desc.
    body = app[:n] if n else app
    ident["firmware_versions"] = sorted({m.decode("ascii") for m in FW_VERSION_RE.findall(body)})
    # Known builds: the slot's first N bytes hash to a released image of N bytes.
    ident["matches"] = [k for k in known
                        if len(app) >= k["size"]
                        and hashlib.sha256(app[:k["size"]]).hexdigest() == k["sha256"]]
    return ident


# =============================================================================
#  The saved settings (NVS), read with ESP-IDF's own nvs_tool.py
#  Keys: firmware/esp32s3_lidaragl/main/config.h NVS_NAMESPACE / NVS_KEY_*;
#  types and meanings: firmware/esp32s3_lidaragl/main/boot_buffer.c loaders.
# =============================================================================
NVS_NAMESPACE = "lidaragl"
NVS_KEYS = [
    ("audiocfg", "u8", "audio mode (AUDIO_MODE_*)"),
    ("startalt", "u16", "callout start-altitude cap"),
    ("volofs", "u8", "voice volume cut"),
    ("tonevol", "i8", "tone volume offset"),
    ("gearchk", "u16", "gear-check altitude"),
    ("posrate", "u8", "positive-rate callout"),
    ("sinkrate", "u8", "sink-rate vario blip"),
    ("climbrate", "u8", "climb-rate vario blip"),
    ("tonestart", "u16", "tone-start altitude"),
    ("demogain", "u16", "demo AGL gain (demo builds)"),
    ("groundbuf", "blob", "boot ground-reference buffer (range_ft f32, marker u32 per entry)"),
]
# config.h AUDIO_MODE_* order and the comment above it
AUDIO_MODES = ["MONO_BOTH: callouts + tone, mono",
               "STEREO_BOTH: callouts + tone, voice right / tone left",
               "MONO_CALLOUTS: callouts only, no tone",
               "MONO_TONE: tone only, NO CALLOUTS"]


def nvs_meaning(key, value):
    """What the firmware makes of a stored value (boot_buffer.c's load functions)."""
    if key == "audiocfg":
        return (AUDIO_MODES[value] if 0 <= value < len(AUDIO_MODES)
                else "out of range: the firmware falls back to its default mode")
    if key == "volofs":
        return f"voice {-value} dB"
    if key == "tonevol":
        return f"tone {value:+d} dB"
    if key in ("posrate", "sinkrate", "climbrate"):
        return "ON" if value else "OFF"
    if key == "gearchk":
        return "OFF" if value == 0 else f"{value} ft"
    if key in ("startalt", "tonestart"):
        return "0: the firmware uses its default" if value == 0 else f"{value} ft"
    if key == "demogain":
        return "OFF" if value == 0 else f"gain {value}"
    return ""


def ground_entries(blob):
    """groundbuf blob -> [(range_ft, marker)] (boot_entry_t, boot_buffer.h)."""
    return [struct.unpack_from("<fI", blob, o) for o in range(0, len(blob) - 7, 8)]


def read_nvs(nvs_bytes, folder):
    """Save nvs.bin, dump it with nvs_tool.py to nvs.txt and nvs.json, return its entries.

    Returns (entries, error): entries is nvs_tool's minimal JSON list (namespace,
    key, encoding, data), or None with a sentence in 'error' when it fails."""
    nvs_path = os.path.join(folder, "nvs.bin")
    with open(nvs_path, "wb") as f:
        f.write(nvs_bytes)
    tool = os.path.join(idf_tree(), NVS_TOOL_REL)
    env = dict(os.environ, PYTHONIOENCODING="utf-8")
    # Text: every entry (written, erased, empty) plus the integrity check.
    txt = subprocess.run([sys.executable, tool, nvs_path, "-d", "all", "--color", "never", "-i"],
                         capture_output=True, env=env)
    with open(os.path.join(folder, "nvs.txt"), "w", encoding="utf-8") as f:
        f.write(f"# {os.path.basename(tool)} nvs.bin -d all --color never -i  (exit {txt.returncode})\n")
        f.write((txt.stdout + txt.stderr).decode("utf-8", "replace"))
    # JSON: the written key/value pairs, which config.txt is built from.
    js = subprocess.run([sys.executable, tool, nvs_path, "-f", "json", "-d", "minimal",
                         "--color", "never"], capture_output=True, env=env)
    if js.returncode != 0:
        return None, (f"nvs_tool.py could not read the partition (exit {js.returncode}): "
                      + js.stderr.decode("utf-8", "replace").strip()[-300:])
    try:
        entries = json.loads(js.stdout.decode("utf-8", "replace"))
    except ValueError as e:
        return None, f"nvs_tool.py printed no JSON ({e})"
    with open(os.path.join(folder, "nvs.json"), "w", encoding="utf-8") as f:
        json.dump(entries, f, indent=2)
    return entries, None


def config_from_nvs(entries):
    """The LidarAGL keys as {key: value}; blobs as bytes. Missing keys are absent."""
    cfg = {}
    for e in entries:
        if e.get("namespace") != NVS_NAMESPACE or e.get("state", "Written") != "Written":
            continue
        val = e.get("data")
        if e.get("encoding") in ("blob", "blob_data"):
            val = base64.b64decode(val)
        cfg[e["key"]] = val
    return cfg


def write_config_txt(path, cfg, entries, source):
    """config.txt: one line per LidarAGL key, 'key = value  what: meaning'."""
    lines = [f"LidarAGL saved settings: NVS namespace '{NVS_NAMESPACE}', read from {source}",
             "Keys: firmware/esp32s3_lidaragl/main/config.h (NVS_KEY_*); meanings: main/boot_buffer.c.",
             "'not stored' = the key is absent and the firmware uses its compiled default.",
             ""]
    for key, ctype, what in NVS_KEYS:
        if key not in cfg:
            lines.append(f"{key:<10} = not stored   ({ctype}) {what}")
        elif ctype == "blob":
            blob = cfg[key]
            lines.append(f"{key:<10} = {blob.hex()}   ({len(blob)} bytes) {what}")
            for i, (rng, marker) in enumerate(ground_entries(blob)):
                lines.append(f"{'':<13}entry {i}: range {rng:.2f} ft, marker {marker}")
        else:
            lines.append(f"{key:<10} = {cfg[key]}   ({ctype}) {what}: {nvs_meaning(key, cfg[key])}")
    # Anything else in the partition, so nothing stored there goes unseen.
    known = {k for k, _, _ in NVS_KEYS}
    others = [e for e in entries
              if not (e.get("namespace") == NVS_NAMESPACE and e.get("key") in known)]
    if others:
        lines += ["", "Other entries in the partition:"]
        lines += [f"  {e.get('namespace')}:{e.get('key')} = {e.get('data')}  ({e.get('encoding')})"
                  for e in others]
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    return lines


# =============================================================================
#  backup: the whole flash, kept and explained, before anything is flashed
#  Folder docs/data/flight_logs/<YYYY-MM-DD_HHMMSS>[_label]/ (never reused):
#    flash_full.bin   the whole flash as read (or the --from-image copy)
#    esptool_read.log esptool's own output (device runs only)
#    nvs.bin / nvs.txt / nvs.json / config.txt   the saved settings
#    summary.txt, timeline.txt, *.csv           every recorder session decoded
#    backup.json      everything below, machine-readable
#    README.md        date, port, unit, app, sessions, how to re-decode
# =============================================================================
FILE_CAP = 50 * 1024 * 1024        # docs/data/README.md: each file at most 50 MB
ESPTOOL_ID_PREFIXES = ("Connected to", "Chip type", "Chip is", "Features", "Crystal",
                       "USB mode", "MAC", "Detected flash size", "Flash size",
                       "Manufacturer", "Device")
ANSI_RE = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


def read_whole_flash(port, image_path, log_path):
    """One esptool session: read-flash 0 ALL (esptool 5.x sizes 'ALL' from the chip).

    Streams esptool's output to the console and to log_path; returns the unit
    identity lines esptool printed. Raises SystemExit if the read fails."""
    cmd = [esptool_python(), "-m", "esptool", "--chip", "esp32s3", "-p", port,
           "-b", "460800", "--before", "default-reset", "--after", "hard-reset",
           "read-flash", "0", "ALL", image_path]
    print("Reading the WHOLE flash: " + " ".join(cmd[1:]))
    env = dict(os.environ, PYTHONIOENCODING="utf-8")
    dec = codecs.getincrementaldecoder("utf-8")("replace")
    with open(log_path, "wb") as log:
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env)
        # Tee in small chunks so esptool's progress shows as it happens.
        while True:
            chunk = proc.stdout.read1(512)
            if not chunk:
                break
            log.write(chunk)
            # The console stream adds its own \r before \n; esptool's \r\n would
            # otherwise print as a blank line after every line.
            sys.stdout.write(dec.decode(chunk).replace("\r\n", "\n"))
            sys.stdout.flush()
        rc = proc.wait()
    if rc != 0 or not os.path.isfile(image_path) or os.path.getsize(image_path) == 0:
        raise SystemExit(f"\nBACKUP FAILED: esptool could not read the flash on {port} "
                         f"(exit {rc}). Nothing was written to the unit. Is the port right, "
                         "and is a serial monitor or the bench sim holding it?")
    with open(log_path, encoding="utf-8", errors="replace") as f:
        text = ANSI_RE.sub("", f.read())
    ident = []
    for line in text.splitlines():
        line = line.strip()
        if line.startswith(ESPTOOL_ID_PREFIXES) and line not in ident:
            ident.append(line)
    return ident


def _git(*args):
    """One git answer about the repo this tool lives in, or 'unknown'."""
    try:
        res = subprocess.run(["git", "-C", REPO] + list(args), capture_output=True, text=True)
        return res.stdout.strip() or "unknown"
    except OSError:
        return "unknown"


def _session_rows(sessions):
    """Per session: boot_id, records, sectors, torn sectors, span and reset reason."""
    rows = []
    for s in sessions:
        recs = s["records"]
        reset = None
        for t, typ, p in recs:
            if typ == REC_EVENT and len(p) == 9:
                code, a, _ = struct.unpack(EVENT_FMT, p)
                if code == 1:
                    reset = reset_name(a)
                    break
        span = (recs[-1][0] - recs[0][0]) / 1000.0 if recs else 0.0
        rows.append({"boot_id": s["boot_id"], "records": len(recs), "sectors": s["sectors"],
                     "torn": s["torn"], "span_s": round(span, 3), "reset_reason": reset})
    return rows


def _cap_sizes(folder):
    """Gzip any output file over 50 MB (docs/data rule); returns the names gzipped."""
    done = []
    for name in sorted(os.listdir(folder)):
        path = os.path.join(folder, name)
        if os.path.isfile(path) and os.path.getsize(path) > FILE_CAP:
            with open(path, "rb") as src, gzip.open(path + ".gz", "wb") as dst:
                shutil.copyfileobj(src, dst)
            os.remove(path)
            done.append(name)
    return done


def write_backup_readme(folder, meta):
    """README.md of a backup folder, from the facts gathered in meta."""
    L = [f"# Flash backup {os.path.basename(folder)}", "",
         "The whole flash of a LidarAGL unit, kept as evidence before anything was flashed, "
         "and what it holds: the partition table the unit carries, the firmware in its app "
         "slot, its saved settings and every flight-recorder session.", "",
         "| Item | Value |", "|---|---|",
         f"| Date | {meta['date']} |",
         f"| Command | `{meta['command']}` |",
         f"| Tool | `tools/flightlog/flightlog.py` on `{meta['git_branch']}` at `{meta['git_commit']}` |",
         f"| Source | {meta['source']} |",
         f"| Image | `flash_full.bin`, {meta['image_bytes']:,} bytes, SHA-256 `{meta['image_sha256']}` |",
         "| State | CURRENT |", ""]
    # Who the unit is (esptool's connect lines).
    L += ["## Unit", ""]
    L += [f"- {x}" for x in meta["unit"]] if meta["unit"] else \
         ["- not read: this folder was made from a saved image, not from a device"]
    L.append("")
    if meta.get("partition_error"):
        L += ["## Partition table: REFUSED", "", meta["partition_error"], "",
              "Nothing was sliced or decoded from this image. The image itself is kept unchanged.", ""]
    else:
        L += ["## Partition table (read from the unit at 0x8000)", "",
              "| Name | Type | Subtype | Offset | Size |", "|---|---|---|---|---|"]
        L += [f"| `{p['name']}` | {p['type_name']} | {p['subtype_name']} | `0x{p['offset']:X}` | "
              f"`0x{p['size']:X}` |" for p in meta["partitions"]]
        L += ["", "MD5 row: " + ("present and matching." if meta["partition_md5_checked"]
                                 else "absent, so the table could not be integrity-checked."), ""]
        app = meta.get("app")
        L += ["## Firmware in the app slot", ""]
        if not app:
            L += ["No app partition in the table.", ""]
        else:
            d = app["app_desc"] or {}
            match = ", ".join(f"{m['label']} ({m['size']:,} bytes, from `{m['source']}`)"
                              for m in app["matches"]) or "none of the released images this repo has evidence for"
            L += ["| Item | Value |", "|---|---|",
                  f"| Image header | {'valid (0xE9)' if app['image_header_ok'] else 'NOT an app image (slot erased or damaged)'} |",
                  f"| Project | {d.get('project_name', '-')} |",
                  f"| esp_app_desc version (git describe at build) | `{d.get('version', '-')}` |",
                  f"| LidarAGL version string(s) | {', '.join(app['firmware_versions']) or '-'} |",
                  f"| Compiled | {d.get('date', '-')} {d.get('time', '-')} |",
                  f"| ESP-IDF | {d.get('idf_ver', '-')} |",
                  f"| Image length / SHA-256 | {app['image_len'] or '-'} / `{app['image_sha256'] or '-'}` |",
                  f"| Matches | {match} |", ""]
        L += ["## Saved settings (NVS)", ""]
        if meta.get("nvs_error"):
            L += [meta["nvs_error"], ""]
        elif meta.get("config_lines") is not None:
            L += ["From `config.txt` (full dump: `nvs.txt`, `nvs.json`):", "", "```"]
            L += meta["config_lines"] + ["```", ""]
        else:
            L += ["No nvs partition in the table.", ""]
        L += ["## Flight recorder", ""]
        if meta.get("sessions"):
            L += [f"{len(meta['sessions'])} power-up session(s), oldest first; decoded into "
                  "`summary.txt`, `timeline.txt`, `decisions.csv`, `raw.csv`, `audio.csv`, `events.csv`.", "",
                  "| Boot id | Records | Sectors | Torn | Span, s | Reset reason |", "|---:|---:|---:|---:|---:|---|"]
            L += [f"| {s['boot_id']} | {s['records']} | {s['sectors']} | {s['torn']} | "
                  f"{s['span_s']:.1f} | {s['reset_reason'] or '?'} |" for s in meta["sessions"]]
            L.append("")
        else:
            L += [meta.get("recorder_note", "No recorder data found."), ""]
        if meta.get("gzipped"):
            L += ["Gzipped to stay under 50 MB per file: " + ", ".join(meta["gzipped"]), ""]
    L += ["## Re-decode", "", "Everything here is rebuilt from the image alone, with no device:", "", "```",
          f"python tools/flightlog/flightlog.py backup --from-image {meta['rel_image']} --out-root .tmp/redecode",
          "```", ""]
    with open(os.path.join(folder, "README.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(L))


def backup(port, label, from_image, out_root):
    """Read (or take) a whole-flash image and explain it; returns the new folder.

    Raises SystemExit when the read fails (the folder is removed: it holds no
    evidence) or when the image's partition table is refused (the folder and
    the image stay, with a README saying why)."""
    out_root = out_root or os.path.join(REPO, "docs", "data", "flight_logs")
    stamp = time.strftime("%Y-%m-%d_%H%M%S")
    tag = re.sub(r"[^A-Za-z0-9._-]+", "_", label).strip("_") if label else ""
    folder = os.path.join(out_root, stamp + (f"_{tag}" if tag else ""))
    # A backup never writes into an existing folder, not even its own twin.
    if os.path.exists(folder):
        raise SystemExit(f"{folder} already exists; a backup never writes over another. "
                         "Run it again a second later or pass another --label.")
    if from_image and not os.path.isfile(from_image):
        raise SystemExit(f"--from-image: no such file {from_image}")
    os.makedirs(folder)
    image_path = os.path.join(folder, "flash_full.bin")
    meta = {"date": datetime.datetime.now().astimezone().strftime("%Y-%m-%d %H:%M:%S %z"),
            "command": "python tools/flightlog/flightlog.py " + " ".join(sys.argv[1:]),
            "git_branch": _git("rev-parse", "--abbrev-ref", "HEAD"),
            "git_commit": _git("rev-parse", "HEAD"), "unit": []}

    # ---- 1. The image: from the device (one esptool session) or a saved file.
    if from_image:
        shutil.copyfile(from_image, image_path)
        meta["source"] = f"saved image `{os.path.abspath(from_image)}` (no device)"
    else:
        port = port or find_port()
        try:
            meta["unit"] = read_whole_flash(port, image_path, os.path.join(folder, "esptool_read.log"))
        except SystemExit:
            shutil.rmtree(folder, ignore_errors=True)   # only what this run just made
            raise
        meta["source"] = f"device on `{port}`, esptool `read-flash 0 ALL`"
    with open(image_path, "rb") as f:
        flash = f.read()
    meta["image_bytes"] = len(flash)
    meta["image_sha256"] = hashlib.sha256(flash).hexdigest()
    try:
        meta["rel_image"] = os.path.relpath(image_path, REPO).replace(os.sep, "/")
    except ValueError:                       # another drive: keep the absolute path
        meta["rel_image"] = image_path
    print(f"\nImage: {image_path}\n  {len(flash):,} bytes, SHA-256 {meta['image_sha256']}")

    # ---- 2. The unit's own partition table; a bad one stops the slicing.
    try:
        parts, md5_checked = parse_partition_table(flash)
    except PartitionTableError as e:
        meta["partition_error"] = str(e)
        write_backup_readme(folder, meta)
        _write_json(folder, meta)
        raise SystemExit(f"PARTITION TABLE REFUSED: {e}\nThe raw image is kept: {image_path}\n"
                         f"Backup folder: {folder}")
    meta["partitions"], meta["partition_md5_checked"] = parts, md5_checked
    for p in parts:
        print(f"  partition {p['name']:<10} {p['type_name']:<4} {p['subtype_name']:<9} "
              f"0x{p['offset']:06X} 0x{p['size']:06X}")

    def part(pred):
        hit = [p for p in parts if pred(p)]
        return flash[hit[0]["offset"]:hit[0]["offset"] + hit[0]["size"]] if hit else None

    # ---- 3. The app: the factory slot (else the first app partition).
    app = part(lambda p: p["type"] == 0 and p["subtype"] == 0) or part(lambda p: p["type"] == 0)
    meta["app"] = identify_app(app, known_images()) if app is not None else None
    if meta["app"]:
        a = meta["app"]
        print(f"  app: {(a['app_desc'] or {}).get('project_name', '?')} "
              f"{', '.join(a['firmware_versions']) or '?'}; matches "
              f"{', '.join(m['label'] for m in a['matches']) or 'no known image'}")

    # ---- 4. The saved settings.
    nvs = part(lambda p: p["type"] == 1 and p["subtype"] == 2)
    if nvs is not None:
        entries, err = read_nvs(nvs, folder)
        if err:
            meta["nvs_error"] = err
        else:
            cfg = config_from_nvs(entries)
            meta["config"] = {k: (v.hex() if isinstance(v, bytes) else v) for k, v in cfg.items()}
            meta["config_lines"] = write_config_txt(os.path.join(folder, "config.txt"), cfg,
                                                    entries, "the nvs partition of flash_full.bin")

    # ---- 5. The flight recorder: every session, decoded into this folder.
    rec = part(lambda p: p["name"] == "flightlog")
    if rec is None:
        meta["recorder_note"] = "No 'flightlog' partition in this unit's table."
    else:
        sessions = parse_image(rec)
        meta["sessions"] = _session_rows(sessions)
        if not sessions:
            meta["recorder_note"] = "The flightlog partition holds no recorder sector (never written, or erased)."
        else:
            decode_image(rec, 0, folder)
    meta["gzipped"] = _cap_sizes(folder)

    write_backup_readme(folder, meta)
    _write_json(folder, meta)
    return folder


def _write_json(folder, meta):
    """backup.json: the same facts as README.md, for scripts and tests."""
    slim = {k: v for k, v in meta.items() if k != "config_lines"}
    with open(os.path.join(folder, "backup.json"), "w", encoding="utf-8") as f:
        json.dump(slim, f, indent=2)


# A Windows console starts in a legacy code page; a character it cannot encode would
# raise in the middle of a print. Switch both streams to UTF-8 and replace what the
# console still cannot show, so output never stops a run.
for _stream in (sys.stdout, sys.stderr):
    if _stream is not None and hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")



def main():
    ap = argparse.ArgumentParser(description="Pull and decode the LidarAGL flight recorder.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p0 = sub.add_parser("backup", help="read the WHOLE flash, keep it and explain it "
                                       "(run this before anything is flashed)")
    p0.add_argument("--port", help="serial port (default: auto-detect VID 303A)")
    p0.add_argument("--label", help="suffix for the folder name, e.g. before_v168")
    p0.add_argument("--from-image", help="a saved whole-flash image: same steps, no device")
    p0.add_argument("--out-root", help="parent folder (default: docs/data/flight_logs)")
    p1 = sub.add_parser("pull", help="read the recorder over USB, then decode it")
    p1.add_argument("--port", help="serial port (default: auto-detect VID 303A)")
    p1.add_argument("--out", help="where to save the raw image (.bin)")
    p1.add_argument("--sessions", type=int, default=5,
                    help="decode the newest N power-up sessions (0 = all; default 5)")
    p2 = sub.add_parser("decode", help="decode a previously pulled .bin image")
    p2.add_argument("image")
    p2.add_argument("--sessions", type=int, default=5,
                    help="decode the newest N power-up sessions (0 = all; default 5)")
    a = ap.parse_args()

    if a.cmd == "backup":
        folder = backup(a.port, a.label, a.from_image, a.out_root)
        print(f"\nBackup folder: {folder}")
    elif a.cmd == "pull":
        out = a.out or os.path.join(os.getcwd(),
                                    time.strftime("flightlog_%Y%m%d_%H%M%S.bin"))
        decode(pull(a.port, out), a.sessions)
    else:
        decode(a.image, a.sessions)


if __name__ == "__main__":
    main()
