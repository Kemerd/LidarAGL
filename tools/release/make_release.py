#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Interpreter: Python 3 (run: python <this file>)
"""
make_release.py -- assemble a LidarAGL release folder (v1.70 on: the USB-drive
updater and the flight program, D-089) from the two ESP-IDF build folders, and
check one before it is flashed.

Usage
-----
    python tools/release/make_release.py build --flight-build <dir> --updater-build <dir> --version v1.70
    python tools/release/make_release.py build ... --version v1.70 --date 2026-12-22      # folder date
    python tools/release/make_release.py build ... --version from-image --out .tmp/my_set # a bench build
    python tools/release/make_release.py verify docs/data/builds/2026-12-22_v1.70
    python tools/release/make_release.py self-test

'build' writes docs/data/builds/<date>_<version>/ (or --out), never over an
existing folder:

    bootloader.bin         0x0       the UPDATER project's bootloader (DESIGN.md:
                                     "The bootloader that is flashed is the
                                     updater project's")
    partition-table.bin    0x8000    the shared table; both builds must carry the
                                     same bytes, and its rows must be this tree's
                                     firmware/esp32s3_lidaragl/partitions.csv
    LidarAGL_updater.bin   0x10000   factory, the updater
    ota_data_initial.bin   0x220000  otadata, blank (all 0xFF): the first boot
                                     after a cable flash selects ota_0
    LidarAGL.bin           0xA0000   ota_0, the flight program
    SHA256SUMS             `sha256sum -c` format, one line per file above
    flash_args             esptool write-flash arguments, DESIGN.md's order
    release.json           what was checked, machine-readable
    usb_drive/LIDARAGL/LidarAGL.bin and LidarAGL.bin.sha256
                           copy the LIDARAGL folder to the root of a FAT32 drive
                           and the box installs the flight program from it

Checks, each a refusal with a plain sentence (nothing is written on refusal):
    - each build's project_description.json names the right project
      ("LidarAGL" / "LidarAGL_updater") and target esp32s3;
    - each app image is a complete ESP image (its own length is the file's
      length) whose appended SHA-256 matches, whose esp_app_desc_t names the
      same project, built for the ESP32-S3;
    - the flight image's LidarAGL version string (config.h FIRMWARE_VERSION) is
      the --version asked for, and is never a -DEMO build;
    - both builds made the same partition table, it passes its MD5 row, and its
      rows equal partitions.csv;
    - every file fits its slot: bootloader below the table, the table below nvs,
      the updater in factory, the flight program in ota_0, ota_data_initial the
      exact size of otadata;
    - both builds used the same flash settings (mode, frequency, size);
    - both builds were configured the v1.70 way (their config/sdkconfig.json:
      app rollback on, the 16-byte boot-record RTC area outside the CRC, the
      custom table at 0x8000): a stale git-ignored sdkconfig is refused;
    - every image, the bootloader included, passes the segment checks the
      updater makes (1..16 segments, lengths multiple of 4, checksum byte).

'verify' is what firmware/esp32s3_lidaragl/flash_esp32.bat runs before it
writes anything: SHA256SUMS must exist, list every file of the set, and every
file must match; flash_args must be exactly what this tool writes; the images
are walked again. Exit 0 only when all of it holds.

Needs only the Python standard library and tools/flightlog/flightlog.py.
"""

import argparse
import datetime
import hashlib
import json
import os
import re
import shutil
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "flightlog"))

import flightlog  # noqa: E402  (the partition-table and app-image readers live there)

# --- Windows console: UTF-8 so a message can never stop a run ---------------
for _stream in (sys.stdout, sys.stderr):
    if _stream is not None and hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

# =============================================================================
#  The release set (DESIGN.md, "Flash layout")
# =============================================================================
PARTITIONS_CSV = os.path.join(REPO, "firmware", "esp32s3_lidaragl", "partitions.csv")
FLIGHT_PROJECT = "LidarAGL"
UPDATER_PROJECT = "LidarAGL_updater"
CHIP_ID_ESP32S3 = 0x0009                 # esp_app_format.h ESP_CHIP_ID_ESP32S3
TARGET = "esp32s3"
FLASH_SETTINGS = ["--flash-mode", "dio", "--flash-freq", "80m", "--flash-size", "4MB"]

# (file name, flash offset), in the order DESIGN.md lists a cable install.
SET = [
    ("bootloader.bin", 0x0),
    ("partition-table.bin", 0x8000),
    ("LidarAGL_updater.bin", 0x10000),
    ("ota_data_initial.bin", 0x220000),
    ("LidarAGL.bin", 0xA0000),
]
SUMS_NAME = "SHA256SUMS"
FLASH_ARGS_NAME = "flash_args"
DRIVE_DIR = os.path.join("usb_drive", "LIDARAGL")
DRIVE_BIN = "LidarAGL.bin"
DRIVE_SHA = "LidarAGL.bin.sha256"
VERSION_RE = re.compile(r"^v\d+\.\d+$")


class ReleaseError(Exception):
    """A check failed; the message says which and why. Nothing was written."""


def sha256_bytes(data):
    """Lower-case hex SHA-256 of a bytes object."""
    return hashlib.sha256(data).hexdigest()


def read(path):
    """A whole file, or ReleaseError naming it."""
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError as e:
        raise ReleaseError(f"cannot read {path}: {e.strerror or e}")


def flash_args_text():
    """The exact flash_args this tool writes (and 'verify' demands)."""
    lines = [" ".join(FLASH_SETTINGS)] + [f"0x{off:X} {name}" for name, off in SET]
    return "\n".join(lines) + "\n"


def csv_rows(path=PARTITIONS_CSV):
    """{name: (type, subtype, offset, size)} from partitions.csv."""
    rows = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            cols = [c.strip() for c in line.split("#", 1)[0].split(",")]
            if len(cols) >= 5 and cols[0]:
                rows[cols[0]] = (cols[1], cols[2], int(cols[3], 0), int(cols[4], 0))
    return rows


# =============================================================================
#  Checks
# =============================================================================
def check_table(table_bytes):
    """The partition table: MD5 row good, rows equal partitions.csv.

    Returns {name: part dict} from flightlog.parse_partition_table."""
    if len(table_bytes) > flightlog.PT_MAX_LEN:
        raise ReleaseError(f"partition-table.bin is {len(table_bytes)} bytes, above the "
                           f"0x{flightlog.PT_MAX_LEN:X} the table may hold")
    blob = b"\xff" * flightlog.PT_OFFSET + table_bytes + b"\xff" * (flightlog.PT_MAX_LEN - len(table_bytes))
    try:
        parts, md5_ok = flightlog.parse_partition_table(blob, flash_end=flightlog.UNIT_FLASH_BYTES)
    except flightlog.PartitionTableError as e:
        raise ReleaseError(f"partition-table.bin: {e}")
    if not md5_ok:
        raise ReleaseError("partition-table.bin carries no MD5 row, so it cannot be integrity-checked")
    got = {p["name"]: (p["type_name"], p["subtype_name"], p["offset"], p["size"]) for p in parts}
    want = csv_rows()
    if got != want:
        raise ReleaseError("partition-table.bin is not this tree's partitions.csv:\n"
                           f"  table: {got}\n  csv:   {want}")
    for name in ("nvs", "factory", "ota_0", "otadata", "flightlog"):
        if name not in got:
            raise ReleaseError(f"the partition table has no '{name}' partition")
    by_name = {p["name"]: p for p in parts}
    # The file set's offsets must be where the table puts the slots.
    if by_name["factory"]["offset"] != dict(SET)["LidarAGL_updater.bin"] or \
       by_name["ota_0"]["offset"] != dict(SET)["LidarAGL.bin"] or \
       by_name["otadata"]["offset"] != dict(SET)["ota_data_initial.bin"]:
        raise ReleaseError("the table's factory / ota_0 / otadata offsets are not DESIGN.md's "
                           "0x10000 / 0xA0000 / 0x220000")
    return by_name


def check_app(data, name, project, slot_size):
    """One app image: complete, digest good, right chip and project, fits its slot.

    Returns facts for release.json: bytes, sha256, app_desc version, idf
    version, and the LidarAGL version strings found in it."""
    if len(data) < 24 or data[0] != flightlog.APP_IMAGE_MAGIC:
        raise ReleaseError(f"{name} is not an ESP application image (first byte is not 0xE9)")
    chip = struct.unpack_from("<H", data, 12)[0]
    if chip != CHIP_ID_ESP32S3:
        raise ReleaseError(f"{name} is built for chip id 0x{chip:04X}, not the ESP32-S3 (0x0009)")
    # The segment count first: a wrong one makes the length walk meaningless.
    if data[1] == 0 or data[1] > 16:
        raise ReleaseError(f"{name} says it has {data[1]} segments; an ESP image has 1 to 16")
    n = flightlog.app_image_length(data)
    if n is None:
        raise ReleaseError(f"{name} is {len(data):,} bytes and its segments run past the end of it: truncated")
    if n != len(data):
        raise ReleaseError(f"{name} is {len(data):,} bytes but its image ends at {n:,}: padded or not one image")
    if data[23] != 1:
        raise ReleaseError(f"{name} carries no appended SHA-256 (hash_appended != 1)")
    walk_segments(data, name)
    if hashlib.sha256(data[:-32]).digest() != data[-32:]:
        raise ReleaseError(f"{name}'s appended SHA-256 does not match the image: the file is damaged")
    if len(data) > slot_size:
        raise ReleaseError(f"{name} is {len(data):,} bytes; its slot holds {slot_size:,}")
    at = flightlog.APP_DESC_OFFSET
    if data[at:at + 4] != struct.pack("<I", flightlog.APP_DESC_MAGIC):
        raise ReleaseError(f"{name} has no esp_app_desc_t at offset 0x{at:X}")
    f = flightlog.APP_DESC.unpack_from(data, at)
    proj = flightlog._cstr(f[5])
    if proj != project:
        raise ReleaseError(f"{name} is project '{proj}', not '{project}'")
    return {"bytes": len(data), "sha256": sha256_bytes(data), "slot_bytes": slot_size,
            "app_desc_version": flightlog._cstr(f[4]), "project": proj,
            "idf_ver": flightlog._cstr(f[8]), "compiled": f"{flightlog._cstr(f[7])} {flightlog._cstr(f[6])}",
            "firmware_versions": sorted({m.decode("ascii") for m in flightlog.FW_VERSION_RE.findall(data)})}


def walk_segments(data, name):
    """The segment checks the updater's own walk makes (upd_logic.c), so a set
    this tool passes is one the box will accept from a USB drive.

    ESP-IDF 6.0.1 esp_image_format.c: 1..16 segments (ESP_IMAGE_MAX_SEGMENTS),
    every segment length a multiple of 4 (process_segment), and the checksum
    byte, the last byte of the 16-byte block after the segments, equal to
    0xEF (ESP_ROM_CHECKSUM_INITIAL) XOR every segment data byte."""
    nseg = data[1]
    if nseg == 0 or nseg > 16:
        raise ReleaseError(f"{name} says it has {nseg} segments; an ESP image has 1 to 16")
    pos, ck = 24, 0xEF
    for i in range(nseg):
        # app_image_length() has already shown every segment lies inside the file.
        seg_len = struct.unpack_from("<I", data, pos + 4)[0]
        if seg_len % 4:
            raise ReleaseError(f"{name}: segment {i} is {seg_len} bytes, not a multiple of 4")
        seg = data[pos + 8:pos + 8 + seg_len]
        # XOR of every byte, folded a word at a time (fast on a 1 MB image).
        acc = 0
        for (w,) in struct.iter_unpack("<I", seg):
            acc ^= w
        ck ^= (acc ^ (acc >> 8) ^ (acc >> 16) ^ (acc >> 24)) & 0xFF
        pos += 8 + seg_len
    at = ((pos + 16) & ~15) - 1            # the checksum byte, last of its 16-byte block
    if data[at] != ck:
        raise ReleaseError(f"{name}: checksum byte 0x{data[at]:02X} at 0x{at:X} is not the "
                           f"segments' 0x{ck:02X}: the file is damaged")


def check_bootloader(data):
    """bootloader.bin: an ESP32-S3 image that ends before the table at 0x8000."""
    if len(data) < 24 or data[0] != flightlog.APP_IMAGE_MAGIC:
        raise ReleaseError("bootloader.bin is not an ESP image (first byte is not 0xE9)")
    chip = struct.unpack_from("<H", data, 12)[0]
    if chip != CHIP_ID_ESP32S3:
        raise ReleaseError(f"bootloader.bin is built for chip id 0x{chip:04X}, not the ESP32-S3 (0x0009)")
    n = flightlog.app_image_length(data)
    if n is None or n > len(data):
        raise ReleaseError("bootloader.bin is truncated: its segments run past the end of the file")
    walk_segments(data, "bootloader.bin")


# Options both builds must carry (DESIGN.md "Who boots" and shared/boot_handoff.h,
# "WHAT EVERY BUILD THAT INCLUDES THE ESP SECTION MUST SET"), as the build's
# config/sdkconfig.json spells them (Kconfig names without CONFIG_).
REQUIRED_CONFIG = {
    "BOOTLOADER_APP_ROLLBACK_ENABLE": True,
    "BOOTLOADER_CUSTOM_RESERVE_RTC": True,
    "BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE": 16,
    "BOOTLOADER_CUSTOM_RESERVE_RTC_IN_CRC": False,
    "PARTITION_TABLE_CUSTOM": True,
    "PARTITION_TABLE_OFFSET": 0x8000,
}


def check_config(build_dir, project):
    """The configuration a build was really made with (its config/sdkconfig.json).

    An ESP-IDF build uses the project's git-ignored sdkconfig, not
    sdkconfig.defaults, so a stale one silently builds a bootloader without app
    rollback or a record area at another address. This reads what was built."""
    path = os.path.join(build_dir, "config", "sdkconfig.json")
    try:
        with open(path, encoding="utf-8") as f:
            cfg = json.load(f)
    except (OSError, ValueError) as e:
        raise ReleaseError(f"{project}: cannot read the configuration it was built with ({path}: {e})")
    bad = [f"CONFIG_{k} is {cfg.get(k, 'not set')!r}, must be {v!r}"
           for k, v in REQUIRED_CONFIG.items() if cfg.get(k, False if v is False else None) != v]
    if bad:
        raise ReleaseError(f"{project} was built with the wrong configuration (its sdkconfig is not the "
                           "v1.70 one):\n  " + "\n  ".join(bad))
    return cfg


def check_flight_version(facts, version):
    """The flight image's FIRMWARE_VERSION must be the one asked for, never -DEMO.

    'version' "from-image" takes the single version found. Returns the version."""
    found = facts["firmware_versions"]
    demo = [v for v in found if v.endswith("-DEMO")]
    if demo:
        raise ReleaseError(f"LidarAGL.bin is a DEMO build ({', '.join(demo)}): a demo image on the "
                           "aircraft drops ARM_FT to 50 ft and self-arms its AGL scaling. Rebuild "
                           "with -DDEMO_MODE=0")
    if len(found) != 1:
        raise ReleaseError(f"LidarAGL.bin carries {len(found)} LidarAGL version strings {found}; "
                           "exactly one is expected (config.h FIRMWARE_VERSION)")
    if version != "from-image" and found[0] != version:
        raise ReleaseError(f"LidarAGL.bin is {found[0]}, not the {version} asked for")
    return found[0]


def check_slot_fits(files, parts):
    """bootloader below the table, table below nvs, otadata exact."""
    boot = len(files["bootloader.bin"])
    if boot > dict(SET)["partition-table.bin"]:
        raise ReleaseError(f"bootloader.bin is {boot:,} bytes and would overrun the partition "
                           "table at 0x8000")
    table_end = dict(SET)["partition-table.bin"] + len(files["partition-table.bin"])
    if table_end > parts["nvs"]["offset"]:
        raise ReleaseError("partition-table.bin would overrun nvs")
    ota = files["ota_data_initial.bin"]
    if len(ota) != parts["otadata"]["size"]:
        raise ReleaseError(f"ota_data_initial.bin is {len(ota):,} bytes; otadata is "
                           f"{parts['otadata']['size']:,}")
    if ota != b"\xff" * len(ota):
        raise ReleaseError("ota_data_initial.bin is not blank (all 0xFF): a cable flash must leave "
                           "otadata empty so the first boot selects ota_0")


def load_build(build_dir, project):
    """project_description.json and flasher_args.json of one IDF build folder."""
    if not os.path.isdir(build_dir):
        raise ReleaseError(f"no build folder {build_dir}")
    try:
        with open(os.path.join(build_dir, "project_description.json"), encoding="utf-8") as f:
            desc = json.load(f)
        with open(os.path.join(build_dir, "flasher_args.json"), encoding="utf-8") as f:
            fargs = json.load(f)
    except (OSError, ValueError) as e:
        raise ReleaseError(f"{build_dir} is not a finished ESP-IDF build "
                           f"(project_description.json / flasher_args.json: {e})")
    if desc.get("project_name") != project:
        raise ReleaseError(f"{build_dir} is project '{desc.get('project_name')}', not '{project}'")
    if desc.get("target") != TARGET:
        raise ReleaseError(f"{build_dir} targets '{desc.get('target')}', not {TARGET}")
    settings = fargs.get("flash_settings") or {}
    got = ["--flash-mode", settings.get("flash_mode"), "--flash-freq", settings.get("flash_freq"),
           "--flash-size", settings.get("flash_size")]
    if got != FLASH_SETTINGS:
        raise ReleaseError(f"{build_dir} flash settings {got[1::2]} are not {FLASH_SETTINGS[1::2]}")
    return desc


# =============================================================================
#  build
# =============================================================================
def build(flight_dir, updater_dir, version, date, out):
    """Check both builds, then write the release folder; returns it."""
    if version != "from-image" and not VERSION_RE.match(version):
        raise ReleaseError(f"--version '{version}' is not vN.NN (or 'from-image')")
    fdesc = load_build(flight_dir, FLIGHT_PROJECT)
    udesc = load_build(updater_dir, UPDATER_PROJECT)
    # The bootloader comes from the updater build, the record area is shared:
    # both must have been configured the v1.70 way.
    check_config(updater_dir, UPDATER_PROJECT)
    check_config(flight_dir, FLIGHT_PROJECT)

    # ---- Gather the files: bootloader and blank otadata from the UPDATER build.
    files = {
        "bootloader.bin": read(os.path.join(updater_dir, "bootloader", "bootloader.bin")),
        "partition-table.bin": read(os.path.join(updater_dir, "partition_table", "partition-table.bin")),
        "LidarAGL_updater.bin": read(os.path.join(updater_dir, udesc.get("app_bin", "LidarAGL_updater.bin"))),
        "ota_data_initial.bin": read(os.path.join(updater_dir, "ota_data_initial.bin")),
        "LidarAGL.bin": read(os.path.join(flight_dir, fdesc.get("app_bin", "LidarAGL.bin"))),
    }
    flight_table = read(os.path.join(flight_dir, "partition_table", "partition-table.bin"))
    if flight_table != files["partition-table.bin"]:
        raise ReleaseError("the two builds made different partition tables: both projects must use "
                           "firmware/esp32s3_lidaragl/partitions.csv")

    # ---- Every check, before anything is written.
    parts = check_table(files["partition-table.bin"])
    check_slot_fits(files, parts)
    check_bootloader(files["bootloader.bin"])
    upd = check_app(files["LidarAGL_updater.bin"], "LidarAGL_updater.bin", UPDATER_PROJECT,
                    parts["factory"]["size"])
    fl = check_app(files["LidarAGL.bin"], "LidarAGL.bin", FLIGHT_PROJECT, parts["ota_0"]["size"])
    ver = check_flight_version(fl, version)

    # ---- The folder: never an existing one.
    if out is None:
        out = os.path.join(REPO, "docs", "data", "builds", f"{date}_{ver}")
    if os.path.exists(out):
        raise ReleaseError(f"{out} already exists; a release folder is evidence and is never written over")
    os.makedirs(os.path.join(out, DRIVE_DIR))

    # ---- The set, its sums and its flash arguments (LF line ends, plain ASCII).
    for name, _ in SET:
        with open(os.path.join(out, name), "wb") as f:
            f.write(files[name])
    sums = "".join(f"{sha256_bytes(files[name])}  {name}\n" for name, _ in SET)
    with open(os.path.join(out, SUMS_NAME), "w", encoding="ascii", newline="\n") as f:
        f.write(sums)
    with open(os.path.join(out, FLASH_ARGS_NAME), "w", encoding="ascii", newline="\n") as f:
        f.write(flash_args_text())

    # ---- The drive folder: the flight program and its .sha256 beside it.
    drive = os.path.join(out, DRIVE_DIR)
    with open(os.path.join(drive, DRIVE_BIN), "wb") as f:
        f.write(files["LidarAGL.bin"])
    with open(os.path.join(drive, DRIVE_SHA), "w", encoding="ascii", newline="\n") as f:
        f.write(f"{fl['sha256']}  {DRIVE_BIN}\n")

    # ---- What was checked, for the evidence page and for scripts.
    meta = {"version": ver, "date": date, "made": datetime.datetime.now().astimezone().isoformat(timespec="seconds"),
            "flight_build": os.path.abspath(flight_dir), "updater_build": os.path.abspath(updater_dir),
            "flight": fl, "updater": upd,
            "files": [{"name": n, "offset": f"0x{o:X}", "bytes": len(files[n]), "sha256": sha256_bytes(files[n])}
                      for n, o in SET],
            "flash_settings": FLASH_SETTINGS,
            "usb_drive": [f"{DRIVE_DIR.replace(os.sep, '/')}/{DRIVE_BIN}",
                          f"{DRIVE_DIR.replace(os.sep, '/')}/{DRIVE_SHA}"]}
    with open(os.path.join(out, "release.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(meta, f, indent=2)
    # Read back what was written: a short write must not pass silently.
    verify(out)
    return out, meta


# =============================================================================
#  verify
# =============================================================================
def verify(folder, quiet=False):
    """Check a release folder before it is flashed; raises ReleaseError if not.

    Returns {name: sha256} of the set."""
    def say(line):
        if not quiet:
            print(line)

    if not os.path.isdir(folder):
        raise ReleaseError(f"no release folder {folder}")
    sums_path = os.path.join(folder, SUMS_NAME)
    if not os.path.isfile(sums_path):
        raise ReleaseError(f"{SUMS_NAME} is missing from {folder}: nothing can be checked, so nothing is flashed")
    listed = {}
    for digest, name in flightlog.parse_sha256sums(sums_path):
        if name in listed and listed[name] != digest:
            raise ReleaseError(f"{SUMS_NAME} lists {name} twice with two hashes")
        listed[name] = digest
    files = {}
    for name, _ in SET:
        if name not in listed:
            raise ReleaseError(f"{name} is not listed in {SUMS_NAME}")
        path = os.path.join(folder, name)
        if not os.path.isfile(path):
            raise ReleaseError(f"{name} is listed in {SUMS_NAME} but missing from {folder}")
        data = read(path)
        got = sha256_bytes(data)
        if got != listed[name]:
            raise ReleaseError(f"{name} does not match {SUMS_NAME} (listed {listed[name]}, file {got}); "
                               "re-copy the folder from git, never flash a file that does not match")
        files[name] = data
        say(f"  ok       {name}  {got}")
    # flash_args must be exactly the set's offsets, so the flasher's command line
    # and this folder cannot disagree.
    fa_path = os.path.join(folder, FLASH_ARGS_NAME)
    if not os.path.isfile(fa_path):
        raise ReleaseError(f"{FLASH_ARGS_NAME} is missing from {folder}")
    if read(fa_path).decode("ascii", "replace").replace("\r\n", "\n") != flash_args_text():
        raise ReleaseError(f"{FLASH_ARGS_NAME} is not the v1.70 set's (expected:\n{flash_args_text()})")
    # The images and the table again: a release folder edited by hand is refused.
    parts = check_table(files["partition-table.bin"])
    check_slot_fits(files, parts)
    check_bootloader(files["bootloader.bin"])
    check_app(files["LidarAGL_updater.bin"], "LidarAGL_updater.bin", UPDATER_PROJECT, parts["factory"]["size"])
    fl = check_app(files["LidarAGL.bin"], "LidarAGL.bin", FLIGHT_PROJECT, parts["ota_0"]["size"])
    check_flight_version(fl, "from-image")
    # The drive copy, when present, must be the same flight program.
    drive = os.path.join(folder, DRIVE_DIR)
    if os.path.isdir(drive):
        if read(os.path.join(drive, DRIVE_BIN)) != files["LidarAGL.bin"]:
            raise ReleaseError("usb_drive/LIDARAGL/LidarAGL.bin differs from LidarAGL.bin")
        line = read(os.path.join(drive, DRIVE_SHA)).decode("ascii", "replace")
        if not line.startswith(fl["sha256"] + " "):
            raise ReleaseError("usb_drive/LIDARAGL/LidarAGL.bin.sha256 does not hold LidarAGL.bin's SHA-256")
        say("  ok       usb_drive/LIDARAGL/")
    say(f"  ok       {FLASH_ARGS_NAME}, partition table, both images ({fl['firmware_versions'][0]})")
    return listed


# =============================================================================
#  self-test: synthetic build folders around the REAL v1.69 flight image
# =============================================================================
def _make_table(rows):
    """An ESP-IDF partition table blob (gen_esp32part.py's format, MD5 row on)."""
    types = {"app": 0x00, "data": 0x01}
    subtypes = {"factory": 0x00, "ota_0": 0x10, "ota": 0x00, "phy": 0x01, "nvs": 0x02, "undefined": 0x06}
    out, md5 = b"", hashlib.md5()
    for name, (typ, sub, off, size) in rows.items():
        row = flightlog.PT_ENTRY.pack(flightlog.PT_MAGIC, types[typ], subtypes[sub], off, size,
                                      name.encode().ljust(16, b"\x00"), 0)
        md5.update(row)
        out += row
    out += flightlog.PT_MD5_MAGIC + b"\xff" * 14 + md5.digest()
    return out + b"\xff" * (flightlog.PT_MAX_LEN - len(out))


def _make_app(project, version="selftest", body=4096, version_string=None):
    """A complete ESP32-S3 app image naming 'project' (header, one segment, checksum, SHA-256)."""
    desc = bytearray(256)
    struct.pack_into("<I", desc, 0, flightlog.APP_DESC_MAGIC)
    desc[16:16 + len(version)] = version.encode()
    desc[48:48 + len(project)] = project.encode()
    desc[112:118] = b"v6.0.1"
    payload = bytes(desc) + bytes(body)
    if version_string:
        payload += b"\x00" + version_string.encode() + b"\x00"
    payload += bytes((-len(payload)) % 4)
    hdr = bytearray(24)
    hdr[0], hdr[1], hdr[2], hdr[3] = 0xE9, 1, 2, 0x2F
    struct.pack_into("<H", hdr, 12, CHIP_ID_ESP32S3)
    hdr[23] = 1
    img = bytearray(hdr + struct.pack("<II", 0x3C000020, len(payload)) + payload)
    ck = 0xEF
    for b in payload:
        ck ^= b
    while (len(img) + 1) % 16:
        img.append(0)
    img.append(ck)
    return bytes(img + hashlib.sha256(img).digest())


def _make_build(root, project, app, table, settings=("dio", "80m", "4MB"), config=None):
    """An IDF build folder as idf.py leaves one (the files this tool reads).

    'config' overrides entries of the v1.70 configuration written to
    config/sdkconfig.json (a value of None removes the entry)."""
    os.makedirs(os.path.join(root, "bootloader"))
    os.makedirs(os.path.join(root, "partition_table"))
    os.makedirs(os.path.join(root, "config"))
    cfg = dict(REQUIRED_CONFIG, IDF_TARGET=TARGET)
    for k, v in (config or {}).items():
        if v is None:
            cfg.pop(k, None)
        else:
            cfg[k] = v
    with open(os.path.join(root, "config", "sdkconfig.json"), "w", encoding="utf-8") as f:
        json.dump(cfg, f)
    with open(os.path.join(root, "project_description.json"), "w", encoding="utf-8") as f:
        json.dump({"project_name": project, "target": TARGET, "app_bin": project + ".bin"}, f)
    with open(os.path.join(root, "flasher_args.json"), "w", encoding="utf-8") as f:
        json.dump({"flash_settings": {"flash_mode": settings[0], "flash_freq": settings[1],
                                      "flash_size": settings[2]}}, f)
    with open(os.path.join(root, project + ".bin"), "wb") as f:
        f.write(app)
    with open(os.path.join(root, "bootloader", "bootloader.bin"), "wb") as f:
        f.write(_make_app("bootloader", body=1024))
    with open(os.path.join(root, "partition_table", "partition-table.bin"), "wb") as f:
        f.write(table)
    with open(os.path.join(root, "ota_data_initial.bin"), "wb") as f:
        f.write(b"\xff" * 0x2000)


def self_test():
    """Build a release from synthetic builds (real v1.69 flight image), then refuse the bad ones."""
    failures = []

    def expect(cond, msg):
        print(("  ok    " if cond else "  FAIL  ") + msg)
        if not cond:
            failures.append(msg)

    def refused(msg, fn, needle):
        try:
            fn()
            expect(False, f"{msg}: refused")
        except ReleaseError as e:
            expect(needle in str(e), f"{msg}: refused ({str(e).splitlines()[0][:110]})")

    v169 = read(os.path.join(REPO, "docs", "data", "builds", "2026-12-17_v1.69", "LidarAGL.bin"))
    table = _make_table(csv_rows())
    upd_app = _make_app(UPDATER_PROJECT, "upd-selftest")
    tmp = tempfile.mkdtemp(prefix="make_release_selftest_")
    try:
        fb, ub = os.path.join(tmp, "flight"), os.path.join(tmp, "updater")
        _make_build(fb, FLIGHT_PROJECT, v169, table)
        _make_build(ub, UPDATER_PROJECT, upd_app, table)

        # ---- A good set.
        out = os.path.join(tmp, "rel")
        folder, meta = build(fb, ub, "v1.69", "2026-12-17", out)
        expect(folder == out and meta["version"] == "v1.69", "a good pair builds a release folder")
        for name, _ in SET:
            expect(os.path.isfile(os.path.join(out, name)), f"{name} written")
        with open(os.path.join(out, SUMS_NAME), encoding="ascii") as f:
            lines = f.read().splitlines()
        expect(lines == [f"{sha256_bytes(read(os.path.join(out, n)))}  {n}" for n, _ in SET],
               "SHA256SUMS: one sha256sum line per file, in flash order")
        expect(read(os.path.join(out, FLASH_ARGS_NAME)).decode() ==
               "--flash-mode dio --flash-freq 80m --flash-size 4MB\n0x0 bootloader.bin\n"
               "0x8000 partition-table.bin\n0x10000 LidarAGL_updater.bin\n0x220000 ota_data_initial.bin\n"
               "0xA0000 LidarAGL.bin\n", "flash_args: DESIGN.md's offsets and order")
        drive_sha = read(os.path.join(out, DRIVE_DIR, DRIVE_SHA)).decode()
        expect(read(os.path.join(out, DRIVE_DIR, DRIVE_BIN)) == v169 and
               drive_sha == "da60535b4ba1d4a6936ddea3474e81c3a3397a0bbb36903fab63fe82d37c726f  LidarAGL.bin\n",
               "usb_drive/LIDARAGL holds LidarAGL.bin and its sha256sum line")
        expect(read(os.path.join(out, "bootloader.bin")) == read(os.path.join(ub, "bootloader", "bootloader.bin")),
               "the bootloader is the updater build's")
        expect(verify(out, quiet=True) is not None, "verify passes on the folder build wrote")

        # ---- verify refusals, each on a fresh copy of the good folder.
        def broken(edit):
            c = os.path.join(tmp, f"broken_{len(os.listdir(tmp))}")
            shutil.copytree(out, c)
            edit(c)
            return c

        def rm(rel):
            return lambda c: os.remove(os.path.join(c, rel))

        def flip(rel, at):
            def edit(c):
                p = os.path.join(c, rel)
                d = bytearray(read(p))
                d[at] ^= 0x01
                with open(p, "wb") as f:
                    f.write(d)
            return edit

        def drop_line(name):
            def edit(c):
                p = os.path.join(c, SUMS_NAME)
                keep = [l for l in read(p).decode().splitlines() if not l.endswith("  " + name)]
                with open(p, "w", newline="\n") as f:
                    f.write("\n".join(keep) + "\n")
            return edit

        refused("verify without SHA256SUMS", lambda: verify(broken(rm(SUMS_NAME)), True), "missing")
        refused("verify with the updater not listed", lambda: verify(broken(drop_line("LidarAGL_updater.bin")), True),
                "not listed")
        refused("verify with a flipped bit in LidarAGL.bin", lambda: verify(broken(flip("LidarAGL.bin", 5000)), True),
                "does not match")
        refused("verify with ota_data_initial.bin missing", lambda: verify(broken(rm("ota_data_initial.bin")), True),
                "missing")
        def append_flash_args(c):
            with open(os.path.join(c, FLASH_ARGS_NAME), "a", newline="\n") as f:
                f.write("0x400000 extra.bin\n")

        refused("verify with a changed flash_args", lambda: verify(broken(append_flash_args), True), "flash_args")

        # ---- build refusals.
        def pair(fapp=v169, uapp=upd_app, ftable=table, utable=table, fproj=FLIGHT_PROJECT,
                 uproj=UPDATER_PROJECT, usettings=("dio", "80m", "4MB"), fconfig=None, uconfig=None):
            root = tempfile.mkdtemp(dir=tmp)
            f, u = os.path.join(root, "f"), os.path.join(root, "u")
            _make_build(f, fproj, fapp, ftable, config=fconfig)
            _make_build(u, uproj, uapp, utable, usettings, config=uconfig)
            return f, u, os.path.join(root, "out")

        f, u, o = pair()
        refused("build into an existing folder", lambda: build(f, u, "v1.69", "x", out), "already exists")
        refused("build with the wrong version asked", lambda: build(f, u, "v1.70", "x", o), "not the v1.70")
        refused("build with the builds swapped", lambda: build(u, f, "v1.69", "x", o), "not 'LidarAGL'")
        f, u, o = pair(fapp=_make_app(FLIGHT_PROJECT, version_string="v1.70-DEMO"))
        refused("build of a DEMO flight image", lambda: build(f, u, "v1.70", "x", o), "DEMO")
        f, u, o = pair(uapp=_make_app(UPDATER_PROJECT, body=0x90000))
        refused("build with an updater too big for factory", lambda: build(f, u, "v1.69", "x", o), "slot holds")
        f, u, o = pair(fapp=v169[:-1])
        refused("build with a truncated flight image", lambda: build(f, u, "v1.69", "x", o), "truncated")
        f, u, o = pair(uapp=_make_app("LidarAGL"))
        refused("build with a flight image in the updater slot", lambda: build(f, u, "v1.69", "x", o),
                "not 'LidarAGL_updater'")
        other = dict(csv_rows())
        other["ota_0"] = ("app", "ota_0", 0xA0000, 0x170000)
        f, u, o = pair(ftable=_make_table(other))
        refused("build with two different tables", lambda: build(f, u, "v1.69", "x", o), "different partition tables")
        f, u, o = pair(ftable=_make_table(other), utable=_make_table(other))
        refused("build with a table that is not partitions.csv", lambda: build(f, u, "v1.69", "x", o),
                "not this tree's partitions.csv")
        f, u, o = pair(usettings=("qio", "80m", "4MB"))
        refused("build with other flash settings", lambda: build(f, u, "v1.69", "x", o), "flash settings")
        # ---- The configuration the builds were really made with.
        f, u, o = pair(uconfig={"BOOTLOADER_APP_ROLLBACK_ENABLE": False})
        refused("build with an updater (bootloader) configured without app rollback",
                lambda: build(f, u, "v1.69", "x", o), "BOOTLOADER_APP_ROLLBACK_ENABLE")
        f, u, o = pair(uconfig={"BOOTLOADER_APP_ROLLBACK_ENABLE": None})
        refused("build with app rollback absent from the updater's configuration",
                lambda: build(f, u, "v1.69", "x", o), "not set")
        f, u, o = pair(fconfig={"BOOTLOADER_CUSTOM_RESERVE_RTC_SIZE": 0})
        refused("build with a flight program whose boot-record area differs",
                lambda: build(f, u, "v1.69", "x", o), "RESERVE_RTC_SIZE")
        f, u, o = pair(fconfig={"BOOTLOADER_CUSTOM_RESERVE_RTC_IN_CRC": True})
        refused("build with the boot record inside the IDF's CRC", lambda: build(f, u, "v1.69", "x", o),
                "RESERVE_RTC_IN_CRC")
        root = tempfile.mkdtemp(dir=tmp)
        f, u = os.path.join(root, "f"), os.path.join(root, "u")
        _make_build(f, FLIGHT_PROJECT, v169, table)
        _make_build(u, UPDATER_PROJECT, upd_app, table)
        os.remove(os.path.join(u, "config", "sdkconfig.json"))
        refused("build whose configuration cannot be read", lambda: build(f, u, "v1.69", "x",
                os.path.join(root, "out")), "cannot read the configuration")

        # ---- The segment checks the updater's own walk makes.
        def resealed(img, edit):
            """'img' edited by 'edit', its appended SHA-256 recomputed."""
            d = bytearray(img[:-32])
            edit(d)
            return bytes(d + hashlib.sha256(d).digest())

        def bump_checksum(d):
            n = flightlog.app_image_length(bytes(d) + bytes(32)) - 32
            d[n - 1] ^= 0x01

        f, u, o = pair(fapp=resealed(v169, bump_checksum))
        refused("build with a wrong checksum byte (digest re-sealed)", lambda: build(f, u, "v1.69", "x", o),
                "checksum byte")
        f, u, o = pair(uapp=resealed(upd_app, lambda d: d.__setitem__(1, 17)))
        refused("build with 17 segments claimed", lambda: build(f, u, "v1.69", "x", o), "1 to 16")
        expect(walk_segments(v169, "v1.69") is None, "the real v1.69 image passes the segment walk")
        root = tempfile.mkdtemp(dir=tmp)
        f, u = os.path.join(root, "f"), os.path.join(root, "u")
        _make_build(f, FLIGHT_PROJECT, v169, table)
        _make_build(u, UPDATER_PROJECT, upd_app, table)
        with open(os.path.join(u, "bootloader", "bootloader.bin"), "wb") as fh:
            fh.write(b"\x00" * 4096)
        refused("build with a bootloader that is not an ESP image", lambda: build(f, u, "v1.69", "x",
                os.path.join(root, "out")), "bootloader.bin is not an ESP image")
        expect(not any(os.path.exists(os.path.join(tmp, d, "out")) for d in os.listdir(tmp)
                       if os.path.isdir(os.path.join(tmp, d))), "no refused build wrote a folder")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    if failures:
        print(f"\n{len(failures)} CHECK(S) FAILED")
        return 1
    print("\nSELF-TEST PASSED")
    return 0


def main():
    ap = argparse.ArgumentParser(description="Assemble or check a LidarAGL v1.70+ release folder.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build", help="check both builds and write the release folder")
    b.add_argument("--flight-build", required=True, help="the flight program's IDF build folder")
    b.add_argument("--updater-build", required=True, help="the updater's IDF build folder")
    b.add_argument("--version", required=True,
                   help="vN.NN the flight image must carry, or 'from-image' (a bench build)")
    b.add_argument("--date", default=datetime.date.today().isoformat(), help="folder date, YYYY-MM-DD")
    b.add_argument("--out", help="folder to write (default docs/data/builds/<date>_<version>)")
    v = sub.add_parser("verify", help="check a release folder before it is flashed")
    v.add_argument("folder")
    sub.add_parser("self-test", help="run the built-in checks (no hardware, no IDF)")
    a = ap.parse_args()
    try:
        if a.cmd == "build":
            out, meta = build(a.flight_build, a.updater_build, a.version, a.date, a.out)
            print(f"\nRelease {meta['version']} written: {out}")
            for item in meta["files"]:
                print(f"  {item['offset']:>9}  {item['name']:<22} {item['bytes']:>9,}  {item['sha256']}")
            print(f"  USB drive: copy {os.path.join(out, 'usb_drive', 'LIDARAGL')} to the root of a FAT32 drive")
        elif a.cmd == "verify":
            verify(a.folder)
            print("\nRELEASE SET OK")
        else:
            sys.exit(self_test())
    except ReleaseError as e:
        print(f"\nREFUSED: {e}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
