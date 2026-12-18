#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Interpreter: Python 3 (run: python <this file>)
"""
test_flightlog_backup.py -- 'flightlog.py backup --from-image' on a synthetic
4 MB flash image, with no device.

Run:  python tools/flightlog/test_flightlog_backup.py

The image is built the way the unit's flash is laid out, from the real tools:
  0x8000    partition table: ESP-IDF's gen_esp32part.py from
            firmware/esp32s3_lidaragl/partitions.csv
  0x9000    nvs: ESP-IDF's nvs_partition_gen (esp_idf_nvs_partition_gen, in the
            ESP-IDF Python env) with the firmware's own namespace and keys
            (config.h NVS_KEY_*) and the values in NVS_VALUES below
  0x10000   the flown v1.65 app image (build/LidarAGL.bin of the main checkout,
            SHA-256 a772102e... per docs/data/flown_config/2026-12-09/README.md)
  0x1D0000  a twin recorder image: fixtures/twin_brownout_150_s1.flightlog.head.bin
            is the first 53,248 bytes of the T5 run
            .archive/worktrees/2026-12-17_t5/files/.nihil/build/scenario-runs/agl/
            t5_d082/brownout_150_s1.flightlog.bin (2,293,760 bytes, SHA-256
            24d0266148fa1bffba5fcc65c5997ea027c4c643eee56d1af997915cd28b9956);
            the rest of that file is erased flash (0xFF), so padding the head
            with 0xFF to 0x230000 gives the same SHA-256 back (checked below).

Then it checks what backup found against what was put in, and that a corrupt
partition table is refused with a message that says so.
"""

import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

# The reader lives next to this file; importing it only defines names.
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import flightlog

REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
TOOL = os.path.join(HERE, "flightlog.py")
CSV = os.path.join(REPO, "firmware", "esp32s3_lidaragl", "partitions.csv")
CONFIG_H = os.path.join(REPO, "firmware", "esp32s3_lidaragl", "main", "config.h")
FIXTURE = os.path.join(HERE, "fixtures", "twin_brownout_150_s1.flightlog.head.bin")
FIXTURE_FULL_SHA = "24d0266148fa1bffba5fcc65c5997ea027c4c643eee56d1af997915cd28b9956"
FLOWN_SHA = "a772102e39f19caa9a8410e3a752e4daec18c6addfa2242c21cc3e90cc6fc549"
FLASH_SIZE = 4 * 1024 * 1024            # the fitted ESP32-S3FH4R2 (README BOM row 1)

# Known values for every LidarAGL key except 'demogain', which is left out so
# the "not stored" path is checked too. Ground buffer: two boot_entry_t.
GROUND = [(1.25, 7), (1.5, 8)]
NVS_VALUES = {"audiocfg": 2, "startalt": 200, "volofs": 6, "tonevol": -4, "gearchk": 0,
              "posrate": 1, "sinkrate": 0, "climbrate": 1, "tonestart": 100}
GROUND_BLOB = b"".join(struct.pack("<fI", r, m) for r, m in GROUND)

for _stream in (sys.stdout, sys.stderr):
    if _stream is not None and hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

FAILURES = []


def expect(cond, msg):
    """Record a failed check and keep going, so one run shows every failure."""
    print(("  ok    " if cond else "  FAIL  ") + msg)
    if not cond:
        FAILURES.append(msg)


def flown_image():
    """The flown v1.65 app: build/LidarAGL.bin in the main checkout (not in git)."""
    common = subprocess.run(["git", "-C", REPO, "rev-parse", "--path-format=absolute",
                             "--git-common-dir"], capture_output=True, text=True).stdout.strip()
    for root in (REPO, os.path.dirname(common)):
        path = os.path.join(root, "build", "LidarAGL.bin")
        if os.path.isfile(path):
            with open(path, "rb") as f:
                data = f.read()
            if hashlib.sha256(data).hexdigest() == FLOWN_SHA:
                return data
    raise SystemExit("FAIL: the flown v1.65 image (build/LidarAGL.bin, SHA-256 "
                     f"{FLOWN_SHA[:16]}...) is not in {REPO} or the main checkout; "
                     "this test needs it")


def run(args):
    """Run flightlog.py in a fresh interpreter; returns (exit code, output)."""
    res = subprocess.run([sys.executable, TOOL] + args, capture_output=True,
                         env=dict(os.environ, PYTHONIOENCODING="utf-8"))
    return res.returncode, (res.stdout + res.stderr).decode("utf-8", "replace")


def build_image(tmp):
    """The synthetic whole-flash image; returns (bytes, partition rows from the CSV)."""
    idf = flightlog.idf_tree()
    py = flightlog.esptool_python()            # the ESP-IDF venv Python
    # Partition table from the firmware's own CSV.
    pt = os.path.join(tmp, "pt.bin")
    subprocess.run([sys.executable, os.path.join(idf, "components", "partition_table",
                                                 "gen_esp32part.py"), "-q", CSV, pt], check=True)
    # NVS from the firmware's namespace and keys.
    rows = ["key,type,encoding,value", f"{flightlog.NVS_NAMESPACE},namespace,,"]
    types = {k: t for k, t, _ in flightlog.NVS_KEYS}
    # nvs_partition_gen encodings are the firmware's C types (u8, u16, i8).
    for key, val in NVS_VALUES.items():
        rows.append(f"{key},data,{types[key]},{val}")
    rows.append(f"groundbuf,data,hex2bin,{GROUND_BLOB.hex()}")
    csv_path, nvs = os.path.join(tmp, "nvs.csv"), os.path.join(tmp, "nvs_gen.bin")
    with open(csv_path, "w", encoding="utf-8") as f:
        f.write("\n".join(rows) + "\n")
    parts = {}
    with open(CSV, encoding="utf-8") as f:
        for line in f:
            cols = [c.strip() for c in line.split("#", 1)[0].split(",")]
            if len(cols) >= 5 and cols[0]:
                parts[cols[0]] = (int(cols[3], 0), int(cols[4], 0))
    subprocess.run([py, "-m", "esp_idf_nvs_partition_gen", "generate", csv_path, nvs,
                    hex(parts["nvs"][1])], check=True, capture_output=True)
    # Recorder: the fixture head padded with erased flash to the partition size.
    with open(FIXTURE, "rb") as f:
        rec = f.read()
    rec += b"\xff" * (parts["flightlog"][1] - len(rec))
    expect(hashlib.sha256(rec).hexdigest() == FIXTURE_FULL_SHA,
           "padded fixture equals the original twin recorder image (SHA-256)")
    # Lay it all out over erased flash.
    img = bytearray(b"\xff" * FLASH_SIZE)
    for off, path_or_bytes in ((0x8000, pt), (parts["nvs"][0], nvs)):
        with open(path_or_bytes, "rb") as f:
            data = f.read()
        img[off:off + len(data)] = data
    app = flown_image()
    img[parts["factory"][0]:parts["factory"][0] + len(app)] = app
    img[parts["flightlog"][0]:parts["flightlog"][0] + len(rec)] = rec
    return bytes(img), parts, rec


def main():
    tmp = tempfile.mkdtemp(prefix="flightlog_backup_test_")
    try:
        img, parts, rec = build_image(tmp)
        img_path = os.path.join(tmp, "flash_full_synthetic.bin")
        with open(img_path, "wb") as f:
            f.write(img)

        # ---- The NVS key table must be the firmware's (config.h NVS_KEY_*).
        with open(CONFIG_H, encoding="utf-8") as f:
            header_keys = set(re.findall(r'#define\s+NVS_KEY_\w+\s+"(\w+)"', f.read()))
        expect(header_keys == {k for k, _, _ in flightlog.NVS_KEYS},
               f"flightlog.NVS_KEYS == config.h NVS_KEY_* {sorted(header_keys)}")

        # ---- The known-image table reads every evidence README.
        labels = [k["label"] for k in flightlog.known_images(REPO)]
        for want in ("v1.65 as flown", "v1.67", "v1.68", "v1.69"):
            expect(want in labels, f"known_images has {want} (found {labels})")

        # ---- A good image: backup --from-image.
        out_root = os.path.join(tmp, "out")
        rc, out = run(["backup", "--from-image", img_path, "--out-root", out_root, "--label", "t"])
        expect(rc == 0, f"backup --from-image exits 0 (got {rc})")
        folders = os.listdir(out_root) if os.path.isdir(out_root) else []
        expect(len(folders) == 1 and folders[0].endswith("_t"), f"one folder '<stamp>_t' ({folders})")
        if rc != 0 or len(folders) != 1:
            print(out[-3000:])
            raise SystemExit(1)
        folder = os.path.join(out_root, folders[0])
        expect(f"Backup folder: {folder}" in out, "prints the folder path at the end")
        with open(os.path.join(folder, "backup.json"), encoding="utf-8") as f:
            meta = json.load(f)
        with open(os.path.join(folder, "flash_full.bin"), "rb") as f:
            expect(f.read() == img, "flash_full.bin is the image, byte for byte")
        expect(meta["image_sha256"] == hashlib.sha256(img).hexdigest(), "image SHA-256 recorded")

        # Partitions at the CSV's offsets, read from the image's own table.
        found = {p["name"]: (p["offset"], p["size"]) for p in meta["partitions"]}
        expect(found == parts, f"partitions {found} == partitions.csv {parts}")
        expect(meta["partition_md5_checked"], "partition table MD5 row checked")

        # The app: v1.65 by hash and by its version string.
        app = meta["app"]
        expect([m["label"] for m in app["matches"]] == ["v1.65 as flown"],
               f"app matches v1.65 as flown by SHA-256 ({[m['label'] for m in app['matches']]})")
        expect(app["firmware_versions"] == ["v1.65"], f"version string v1.65 ({app['firmware_versions']})")
        expect(app["image_len"] == 1097680 and app["image_sha256"] == FLOWN_SHA,
               f"image length 1,097,680 and its SHA-256 from the header walk ({app['image_len']})")
        expect(app["app_desc"]["project_name"] == "LidarAGL", "app_desc project LidarAGL")

        # config.txt carries the generated values.
        cfg_txt = {}
        with open(os.path.join(folder, "config.txt"), encoding="utf-8") as f:
            for line in f:
                m = re.match(r"^(\w+)\s+= (.+?)\s{3}", line)
                if m:
                    cfg_txt[m.group(1)] = m.group(2)
        for key, val in NVS_VALUES.items():
            expect(cfg_txt.get(key) == str(val), f"config.txt {key} = {val} (got {cfg_txt.get(key)})")
        expect(cfg_txt.get("demogain") == "not stored", "config.txt demogain = not stored")
        expect(cfg_txt.get("groundbuf") == GROUND_BLOB.hex(), "config.txt groundbuf = the generated blob")
        with open(os.path.join(folder, "config.txt"), encoding="utf-8") as f:
            text = f.read()
        expect("MONO_CALLOUTS" in text and "positive-rate callout: ON" in text,
               "config.txt names the audio mode and the positive-rate setting")
        expect(os.path.isfile(os.path.join(folder, "nvs.txt")) and
               os.path.isfile(os.path.join(folder, "nvs.json")), "nvs.txt and nvs.json written")

        # The recorder: every twin session decoded.
        want = flightlog.parse_image(rec)
        with open(os.path.join(folder, "summary.txt"), encoding="utf-8") as f:
            summary = f.read()
        for s in want:
            expect(f"=== SESSION #{s['boot_id']}:" in summary, f"summary.txt has session #{s['boot_id']}")
        expect([(s["boot_id"], s["records"]) for s in meta["sessions"]] ==
               [(s["boot_id"], len(s["records"])) for s in want],
               f"backup.json sessions == the twin's {[(s['boot_id'], len(s['records'])) for s in want]}")
        expect(len(want) == 2, f"the fixture holds two sessions ({len(want)})")
        expect(os.path.isfile(os.path.join(folder, "README.md")), "README.md written")

        # ---- An existing folder is never written into: pin the clock so the
        # second backup would get the same name, and expect a refusal.
        real_strftime = flightlog.time.strftime
        flightlog.time.strftime = lambda fmt, *a: "2000-01-01_000000"
        try:
            dup_root = os.path.join(tmp, "out_dup")
            os.makedirs(os.path.join(dup_root, "2000-01-01_000000_t"))
            try:
                flightlog.backup(None, "t", img_path, dup_root)
                refused = ""
            except SystemExit as e:
                refused = str(e)
        finally:
            flightlog.time.strftime = real_strftime
        expect("already exists" in refused and
               os.listdir(os.path.join(dup_root, "2000-01-01_000000_t")) == [],
               "an existing folder is refused and left untouched")

        # ---- A corrupt partition table is refused with a clear message.
        bad = bytearray(img)
        bad[0x8000 + 9] ^= 0x01                # one bit of the first (nvs) entry's size field
        bad_path = os.path.join(tmp, "flash_bad_table.bin")
        with open(bad_path, "wb") as f:
            f.write(bad)
        rc2, out2 = run(["backup", "--from-image", bad_path, "--out-root",
                         os.path.join(tmp, "out_bad")])
        expect(rc2 != 0, f"corrupt table: backup exits non-zero (got {rc2})")
        expect("PARTITION TABLE REFUSED" in out2 and "MD5" in out2,
               "corrupt table: the message names the partition table and its MD5 check")
        bad_folder = os.listdir(os.path.join(tmp, "out_bad"))
        kept = os.path.join(tmp, "out_bad", bad_folder[0]) if bad_folder else ""
        expect(bool(kept) and os.path.isfile(os.path.join(kept, "flash_full.bin"))
               and not os.path.exists(os.path.join(kept, "summary.txt")),
               "corrupt table: the image is kept and nothing is decoded")
        print("\n  corrupt-table message: " + next((l for l in out2.splitlines()
                                                   if "REFUSED" in l), "(none)"))

        # ---- An erased table (a blank board) is refused too.
        blank = bytearray(img)
        blank[0x8000:0x9000] = b"\xff" * 0x1000
        blank_path = os.path.join(tmp, "flash_blank_table.bin")
        with open(blank_path, "wb") as f:
            f.write(blank)
        rc3, out3 = run(["backup", "--from-image", blank_path, "--out-root",
                         os.path.join(tmp, "out_blank")])
        expect(rc3 != 0 and "erased" in out3, f"erased table: refused, says erased (exit {rc3})")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    if FAILURES:
        print(f"\n{len(FAILURES)} CHECK(S) FAILED")
        sys.exit(1)
    print("\nALL CHECKS PASSED")


if __name__ == "__main__":
    main()
