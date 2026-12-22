#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Interpreter: Python 3 (run: python <this file>)
"""
test_flightlog_backup.py -- 'flightlog.py backup --from-image' on synthetic
4 MB flash images of BOTH layouts in service, and 'flightlog.py drive' on a
synthetic USB-drive log folder, with no device.

Run:  python tools/flightlog/test_flightlog_backup.py

1. The pre-v1.70 layout (the v1.69 partitions.csv, kept below as OLD_CSV,
   byte for byte the table of commit e733666):
  0x8000    partition table: ESP-IDF's gen_esp32part.py from OLD_CSV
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

2. The v1.70 layout (firmware/esp32s3_lidaragl/partitions.csv of this tree):
  0x10000   factory: a small updater-shaped app image built here (project
            "LidarAGL_updater"), since no updater release exists yet
  0xA0000   ota_0: the REAL released v1.69 LidarAGL.bin
            (docs/data/builds/2026-12-17_v1.69/, SHA-256 da60535b...)
  0x220000  otadata: copy 0 names ota_0, VALID, with the IDF's CRC; copy 1 erased
  0x222000  flightlog: the same twin recorder head, padded to 0x1DE000
   backup must name the flight program in ota_0 AND the updater in factory, and
   decode otadata. An all-0xFF otadata (ota_data_initial.bin) must read "no entry".

3. 'drive': a LIDARAGL/LOGS/<unit>_S<session>/ folder as DESIGN.md describes
   it (flightlog.bin, nvs.bin, checksums.sha256, result.txt). A good folder is
   decoded; a flipped bit, a missing list, an unlisted recorder and a path in
   the list are each refused with nothing written.

4. recorder_region(): the 'pull' offset comes from the unit's own table, for
   both layouts.
"""

import binascii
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
V169_BIN = os.path.join(REPO, "docs", "data", "builds", "2026-12-17_v1.69", "LidarAGL.bin")
V169_SHA = "da60535b4ba1d4a6936ddea3474e81c3a3397a0bbb36903fab63fe82d37c726f"
FLASH_SIZE = 4 * 1024 * 1024            # the fitted ESP32-S3FH4R2 (README BOM row 1)

# The v1.69 partition table (firmware/esp32s3_lidaragl/partitions.csv before
# v1.70, `git show e733666:firmware/esp32s3_lidaragl/partitions.csv`): every
# unit flashed up to v1.69 carries it.
OLD_CSV = """# Name,     Type, SubType,   Offset,   Size
nvs,        data, nvs,       0x9000,   0x6000
phy_init,   data, phy,       0xf000,   0x1000
factory,    app,  factory,   0x10000,  0x1C0000
flightlog,  data, undefined, 0x1D0000, 0x230000
"""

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


def v169_image():
    """The released v1.69 flight image, in git."""
    with open(V169_BIN, "rb") as f:
        data = f.read()
    if hashlib.sha256(data).hexdigest() != V169_SHA:
        raise SystemExit(f"FAIL: {V169_BIN} is not the released v1.69 image (SHA-256 differs)")
    return data


def updater_shaped_image(version="upd-test"):
    """A minimal ESP32-S3 app image whose esp_app_desc_t names LidarAGL_updater.

    Laid out as esp_app_format.h and esptool write one: 24-byte header (magic
    0xE9, one segment, chip id 9, hash_appended 1), one segment holding a
    256-byte esp_app_desc_t, zero padding to the 16-byte boundary whose last
    byte is the checksum (0xEF XOR every segment byte), then SHA-256 of all
    of it. It stands in for an updater build, which does not exist yet."""
    desc = bytearray(256)
    struct.pack_into("<I", desc, 0, flightlog.APP_DESC_MAGIC)
    desc[16:16 + len(version)] = version.encode()
    desc[48:48 + 16] = b"LidarAGL_updater"
    desc[80:88] = b"12:00:00"
    desc[96:107] = b"Dec 22 2026"
    desc[112:118] = b"v6.0.1"
    hdr = bytearray(24)
    hdr[0], hdr[1], hdr[2], hdr[3] = 0xE9, 1, 2, 0x2F
    struct.pack_into("<H", hdr, 12, 0x0009)
    struct.pack_into("<H", hdr, 17, 99)
    hdr[23] = 1
    seg = struct.pack("<II", 0x3C000020, len(desc)) + bytes(desc)
    img = bytearray(hdr + seg)
    ck = 0xEF
    for b in desc:
        ck ^= b
    while (len(img) + 1) % 16:
        img.append(0)
    img.append(ck)
    img += hashlib.sha256(img).digest()
    return bytes(img)


def otadata_entry(seq, state):
    """One esp_ota_select_entry_t: ota_seq, seq_label[20], ota_state, crc
    (crc = esp_rom_crc32_le(UINT32_MAX, &ota_seq, 4), as app_update/otatool.py
    computes it with binascii.crc32(seq, 0xFFFFFFFF))."""
    crc = binascii.crc32(struct.pack("<I", seq), 0xFFFFFFFF) & 0xFFFFFFFF
    return struct.pack("<I20sII", seq, b"\xff" * 20, state, crc)


def run(args):
    """Run flightlog.py in a fresh interpreter; returns (exit code, output)."""
    res = subprocess.run([sys.executable, TOOL] + args, capture_output=True,
                         env=dict(os.environ, PYTHONIOENCODING="utf-8"))
    return res.returncode, (res.stdout + res.stderr).decode("utf-8", "replace")


def read_csv_parts(csv_path):
    """{name: (offset, size)} from a partitions.csv."""
    parts = {}
    with open(csv_path, encoding="utf-8") as f:
        for line in f:
            cols = [c.strip() for c in line.split("#", 1)[0].split(",")]
            if len(cols) >= 5 and cols[0]:
                parts[cols[0]] = (int(cols[3], 0), int(cols[4], 0))
    return parts


def gen_table_and_nvs(tmp, csv_path, tag):
    """(partition-table bytes, nvs bytes) from the real ESP-IDF generators."""
    idf = flightlog.idf_tree()
    py = flightlog.esptool_python()            # the ESP-IDF venv Python
    # Partition table from the given CSV.
    pt = os.path.join(tmp, f"pt_{tag}.bin")
    subprocess.run([sys.executable, os.path.join(idf, "components", "partition_table",
                                                 "gen_esp32part.py"), "-q", csv_path, pt], check=True)
    # NVS from the firmware's namespace and keys.
    rows = ["key,type,encoding,value", f"{flightlog.NVS_NAMESPACE},namespace,,"]
    types = {k: t for k, t, _ in flightlog.NVS_KEYS}
    # nvs_partition_gen encodings are the firmware's C types (u8, u16, i8).
    for key, val in NVS_VALUES.items():
        rows.append(f"{key},data,{types[key]},{val}")
    rows.append(f"groundbuf,data,hex2bin,{GROUND_BLOB.hex()}")
    nvs_csv, nvs = os.path.join(tmp, f"nvs_{tag}.csv"), os.path.join(tmp, f"nvs_gen_{tag}.bin")
    with open(nvs_csv, "w", encoding="utf-8") as f:
        f.write("\n".join(rows) + "\n")
    parts = read_csv_parts(csv_path)
    subprocess.run([py, "-m", "esp_idf_nvs_partition_gen", "generate", nvs_csv, nvs,
                    hex(parts["nvs"][1])], check=True, capture_output=True)
    with open(pt, "rb") as f:
        pt_bytes = f.read()
    with open(nvs, "rb") as f:
        nvs_bytes = f.read()
    return pt_bytes, nvs_bytes, parts


def recorder_bytes(size):
    """The twin fixture head padded with erased flash to 'size' bytes."""
    with open(FIXTURE, "rb") as f:
        rec = f.read()
    return rec + b"\xff" * (size - len(rec))


def build_image(tmp):
    """The synthetic pre-v1.70 whole-flash image; returns (bytes, partition rows, recorder)."""
    old_csv = os.path.join(tmp, "partitions_v169.csv")
    with open(old_csv, "w", encoding="utf-8") as f:
        f.write(OLD_CSV)
    pt, nvs, parts = gen_table_and_nvs(tmp, old_csv, "old")
    # Recorder: the fixture head padded with erased flash to the partition size.
    rec = recorder_bytes(parts["flightlog"][1])
    expect(hashlib.sha256(rec).hexdigest() == FIXTURE_FULL_SHA,
           "padded fixture equals the original twin recorder image (SHA-256)")
    # Lay it all out over erased flash.
    img = bytearray(b"\xff" * FLASH_SIZE)
    img[0x8000:0x8000 + len(pt)] = pt
    img[parts["nvs"][0]:parts["nvs"][0] + len(nvs)] = nvs
    app = flown_image()
    img[parts["factory"][0]:parts["factory"][0] + len(app)] = app
    img[parts["flightlog"][0]:parts["flightlog"][0] + len(rec)] = rec
    return bytes(img), parts, rec


def build_image_v170(tmp, otadata_blob):
    """The synthetic v1.70 whole-flash image; returns (bytes, partition rows, recorder, updater)."""
    pt, nvs, parts = gen_table_and_nvs(tmp, CSV, "new")
    rec = recorder_bytes(parts["flightlog"][1])
    img = bytearray(b"\xff" * FLASH_SIZE)
    img[0x8000:0x8000 + len(pt)] = pt
    img[parts["nvs"][0]:parts["nvs"][0] + len(nvs)] = nvs
    upd = updater_shaped_image()
    img[parts["factory"][0]:parts["factory"][0] + len(upd)] = upd
    app = v169_image()
    img[parts["ota_0"][0]:parts["ota_0"][0] + len(app)] = app
    img[parts["otadata"][0]:parts["otadata"][0] + len(otadata_blob)] = otadata_blob
    img[parts["flightlog"][0]:parts["flightlog"][0] + len(rec)] = rec
    return bytes(img), parts, rec, upd, nvs


# =============================================================================
#  1. The pre-v1.70 layout (every case this test had before v1.70, unchanged)
# =============================================================================
def check_old_layout(tmp):
    print("\n== pre-v1.70 layout: flight program in factory ==")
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
    expect(meta["app_slot"] == "factory" and meta["updater"] is None and "otadata" not in meta,
           "old layout: flight program read from factory, no updater, no otadata")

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
    return img


# =============================================================================
#  2. The v1.70 layout
# =============================================================================
def check_new_layout(tmp):
    print("\n== v1.70 layout: updater in factory, flight program in ota_0 ==")
    # otadata: copy 0 selects ota_0 (seq 1), VALID; copy 1 erased.
    otadata = bytearray(b"\xff" * 0x2000)
    otadata[0:32] = otadata_entry(1, 0x2)
    img, parts, rec, upd, nvs = build_image_v170(tmp, bytes(otadata))
    expect(parts["ota_0"] == (0xA0000, 0x180000) and parts["factory"] == (0x10000, 0x90000)
           and parts["otadata"] == (0x220000, 0x2000) and parts["flightlog"] == (0x222000, 0x1DE000),
           f"this tree's partitions.csv is DESIGN.md's v1.70 layout ({parts})")
    img_path = os.path.join(tmp, "flash_full_v170.bin")
    with open(img_path, "wb") as f:
        f.write(img)
    out_root = os.path.join(tmp, "out_v170")
    rc, out = run(["backup", "--from-image", img_path, "--out-root", out_root])
    expect(rc == 0, f"v1.70 backup exits 0 (got {rc})")
    folders = os.listdir(out_root) if os.path.isdir(out_root) else []
    if rc != 0 or len(folders) != 1:
        print(out[-3000:])
        FAILURES.append("v1.70 backup produced no folder")
        return img, rec, nvs
    folder = os.path.join(out_root, folders[0])
    with open(os.path.join(folder, "backup.json"), encoding="utf-8") as f:
        meta = json.load(f)
    found = {p["name"]: (p["offset"], p["size"]) for p in meta["partitions"]}
    expect(found == parts, "v1.70: partitions read from the image's own table == partitions.csv")
    expect("v1.70 layout" in meta["layout"], f"v1.70: layout named ({meta['layout']})")

    # The flight program: ota_0, the released v1.69, by hash.
    app = meta["app"]
    expect(meta["app_slot"] == "ota_0", f"v1.70: flight program read from ota_0 ({meta['app_slot']})")
    expect("v1.69" in [m["label"] for m in app["matches"]],
           f"v1.70: ota_0 matches v1.69 by SHA-256 ({[m['label'] for m in app['matches']]})")
    expect(app["image_len"] == 1103744 and app["image_sha256"] == V169_SHA,
           f"v1.70: ota_0 image length 1,103,744 and SHA-256 da60535b... ({app['image_len']})")
    expect(app["firmware_versions"] == ["v1.69"], f"v1.70: version string v1.69 ({app['firmware_versions']})")

    # The updater: factory, identified by its app description.
    u = meta["updater"]
    expect(meta["updater_slot"] == "factory", f"v1.70: updater read from factory ({meta['updater_slot']})")
    expect(u is not None and u["app_desc"]["project_name"] == "LidarAGL_updater",
           "v1.70: factory holds a LidarAGL_updater image")
    expect(u is not None and u["image_len"] == len(upd)
           and u["image_sha256"] == hashlib.sha256(upd).hexdigest(),
           "v1.70: updater image length and SHA-256 from the header walk")

    # otadata: ota_0 VALID, selected.
    od = meta.get("otadata") or {}
    expect(od.get("flight_state") == "VALID", f"v1.70: otadata says the flight program is VALID ({od.get('flight_state')})")
    expect(str(od.get("selected", "")).startswith("ota_0"), f"v1.70: otadata selects ota_0 ({od.get('selected')})")
    with open(os.path.join(folder, "README.md"), encoding="utf-8") as f:
        readme = f.read()
    expect("## Flight program (`ota_0`)" in readme and "## USB-drive updater (`factory`)" in readme
           and "## Boot selection (`otadata`)" in readme, "v1.70: README names both programs and otadata")

    # Settings and recorder are found at their v1.70 offsets.
    with open(os.path.join(folder, "config.txt"), encoding="utf-8") as f:
        text = f.read()
    expect("MONO_CALLOUTS" in text, "v1.70: config.txt decoded from nvs")
    want = flightlog.parse_image(rec)
    expect([(s["boot_id"], s["records"]) for s in meta["sessions"]] ==
           [(s["boot_id"], len(s["records"])) for s in want] and len(want) == 2,
           "v1.70: both twin sessions decoded from flightlog at 0x222000")

    # The other otadata states the updater must tell apart, decoded in-process.
    table, _ = flightlog.parse_partition_table(img)
    cases = [
        ("ota_data_initial.bin (all 0xFF)", b"\xff" * 0x2000, "no entry", "factory"),
        ("PENDING_VERIFY", otadata_entry(1, 0x1) + b"\xff" * (0x2000 - 32), "PENDING_VERIFY", "ota_0"),
        ("ABORTED", otadata_entry(1, 0x4) + b"\xff" * (0x2000 - 32), "ABORTED", "factory"),
        ("NEW in copy 1, older VALID in copy 0",
         otadata_entry(1, 0x2) + b"\xff" * (0x1000 - 32) + otadata_entry(2, 0x0) + b"\xff" * (0x1000 - 32),
         "NEW", "ota_0"),
    ]
    for name, blob, state, boots in cases:
        d = flightlog.decode_otadata(blob, table)
        expect(d["flight_state"] == state and d["selected"].startswith(boots),
               f"otadata {name}: state {d['flight_state']}, boots {d['selected']}")
    bad = bytearray(otadata_entry(1, 0x2) + b"\xff" * (0x2000 - 32))
    bad[28] ^= 0x01                         # CRC byte
    d = flightlog.decode_otadata(bytes(bad), table)
    expect(d["flight_state"] == "no entry" and d["entries"][0]["crc_ok"] is False,
           "otadata with a bad CRC counts as no entry")

    # Known images: a release folder's SHA256SUMS names the updater too.
    fake_repo = os.path.join(tmp, "fake_repo")
    rel = os.path.join(fake_repo, "docs", "data", "builds", "2026-12-22_v1.70")
    os.makedirs(rel)
    with open(os.path.join(rel, "LidarAGL_updater.bin"), "wb") as f:
        f.write(upd)
    with open(os.path.join(rel, "LidarAGL.bin"), "wb") as f:
        f.write(v169_image())
    with open(os.path.join(rel, "SHA256SUMS"), "w", encoding="utf-8", newline="\n") as f:
        f.write(f"{hashlib.sha256(upd).hexdigest()}  LidarAGL_updater.bin\n")
        f.write(f"{V169_SHA}  LidarAGL.bin\n")
    known = flightlog.known_images(fake_repo)
    by = {k["label"]: k for k in known}
    expect("updater v1.70" in by and by["updater v1.70"]["size"] == len(upd),
           f"known_images reads SHA256SUMS: updater v1.70 ({sorted(by)})")
    ident = flightlog.identify_app(img[0x10000:0x10000 + 0x90000], known)
    expect([m["label"] for m in ident["matches"]] == ["updater v1.70"],
           "the factory slot matches 'updater v1.70' from SHA256SUMS")
    return img, rec, nvs


# =============================================================================
#  3. drive: the USB-drive log folder
# =============================================================================
def write_drive_folder(root, rec, nvs, listed=("flightlog.bin", "nvs.bin"), extra_lines=()):
    """A LIDARAGL/LOGS/AB0DEF_S00042/ folder as DESIGN.md describes it."""
    folder = os.path.join(root, "LIDARAGL", "LOGS", "AB0DEF_S00042")
    os.makedirs(folder)
    files = {"flightlog.bin": rec, "nvs.bin": nvs}
    for name, data in files.items():
        with open(os.path.join(folder, name), "wb") as f:
            f.write(data)
    # sha256sum format, CRLF as a FAT drive written from any OS may hold it.
    lines = [f"{hashlib.sha256(files[n]).hexdigest()}  {n}" for n in listed] + list(extra_lines)
    with open(os.path.join(folder, "checksums.sha256"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")
    with open(os.path.join(folder, "result.txt"), "w", encoding="utf-8") as f:
        f.write("logs saved: yes\nfirmware: NOTHING (no LIDARAGL/LidarAGL.bin on the drive)\n")
    return folder


def check_drive(tmp, rec, nvs):
    print("\n== drive: logs copied off a USB drive ==")
    good = write_drive_folder(os.path.join(tmp, "drive_good"), rec, nvs)
    out_root = os.path.join(tmp, "out_drive")
    rc, out = run(["drive", good, "--out-root", out_root])
    expect(rc == 0, f"drive on a good folder exits 0 (got {rc})")
    folders = os.listdir(out_root) if os.path.isdir(out_root) else []
    expect(len(folders) == 1 and "_drive_AB0DEF_S00042" in folders[0],
           f"one folder '<stamp>_drive_AB0DEF_S00042' ({folders})")
    if rc != 0 or len(folders) != 1:
        print(out[-3000:])
        FAILURES.append("drive produced no folder")
        return
    folder = os.path.join(out_root, folders[0])
    with open(os.path.join(folder, "drive.json"), encoding="utf-8") as f:
        meta = json.load(f)
    want = flightlog.parse_image(rec)
    expect([(s["boot_id"], s["records"]) for s in meta["sessions"]] ==
           [(s["boot_id"], len(s["records"])) for s in want],
           "drive: every recorder session decoded from flightlog.bin")
    expect(meta.get("unit_id") == "AB0DEF" and meta.get("unit_session") == 42,
           "drive: unit and session read from the folder name")
    expect({f["name"] for f in meta["files"]} == {"flightlog.bin", "nvs.bin"},
           "drive: both verified files recorded")
    for name in ("flightlog.bin", "nvs.bin", "checksums.sha256", "result.txt", "summary.txt",
                 "config.txt", "README.md"):
        expect(os.path.isfile(os.path.join(folder, name)), f"drive: {name} in the output folder")
    with open(os.path.join(folder, "flightlog.bin"), "rb") as f:
        expect(f.read() == rec, "drive: flightlog.bin copied byte for byte")
    with open(os.path.join(folder, "README.md"), encoding="utf-8") as f:
        readme = f.read()
    expect("NOTHING (no LIDARAGL/LidarAGL.bin" in readme, "drive: result.txt shown in the README")
    expect("recorder_size_note" not in meta, "drive: a full-size v1.70 recorder raises no size note")
    # Passing the flightlog.bin itself works the same.
    rc, out = run(["drive", os.path.join(good, "flightlog.bin"), "--out-root", out_root, "--label", "f"])
    expect(rc == 0, f"drive on the flightlog.bin path exits 0 (got {rc})")

    # Refusals: each leaves no output folder.
    def refused(name, folder_path, needle):
        root = os.path.join(tmp, "out_refused_" + re.sub(r"\W+", "_", name))
        rc, out = run(["drive", folder_path, "--out-root", root])
        made = os.listdir(root) if os.path.isdir(root) else []
        expect(rc != 0 and "DRIVE LOGS REFUSED" in out and needle in out and not made,
               f"drive refuses {name} (exit {rc}, says '{needle}', nothing written)")

    flipped = write_drive_folder(os.path.join(tmp, "drive_flip"), rec, nvs)
    with open(os.path.join(flipped, "flightlog.bin"), "r+b") as f:
        f.seek(5000)
        b = f.read(1)
        f.seek(5000)
        f.write(bytes([b[0] ^ 0x01]))
    refused("a flipped bit in flightlog.bin", flipped, "does not match")

    nosums = write_drive_folder(os.path.join(tmp, "drive_nosums"), rec, nvs)
    os.remove(os.path.join(nosums, "checksums.sha256"))
    refused("a missing checksums.sha256", nosums, "no checksums.sha256")

    unlisted = write_drive_folder(os.path.join(tmp, "drive_unlisted"), rec, nvs, listed=("nvs.bin",))
    refused("a list without flightlog.bin", unlisted, "does not list flightlog.bin")

    gone = write_drive_folder(os.path.join(tmp, "drive_gone"), rec, nvs)
    os.remove(os.path.join(gone, "nvs.bin"))
    refused("a listed file that is missing", gone, "is not in the folder")

    path = write_drive_folder(os.path.join(tmp, "drive_path"), rec, nvs,
                              extra_lines=(f"{'0' * 64}  ../secret.bin",))
    refused("a path in the list", path, "not a file in this folder")


# =============================================================================
#  4. recorder_region: where 'pull' reads, from the unit's own table
# =============================================================================
def check_recorder_region(old_img, new_img):
    print("\n== pull: the recorder offset comes from the unit's table ==")
    table_old = old_img[0x8000:0x8000 + flightlog.PT_MAX_LEN]
    table_new = new_img[0x8000:0x8000 + flightlog.PT_MAX_LEN]
    off, size, layout = flightlog.recorder_region(table_old)
    expect((off, size) == (0x1D0000, 0x230000) and "pre-v1.70" in layout,
           f"v1.69 table: flightlog 0x{off:X} + 0x{size:X} ({layout})")
    off, size, layout = flightlog.recorder_region(table_new)
    expect((off, size) == (0x222000, 0x1DE000) and "v1.70" in layout,
           f"v1.70 table: flightlog 0x{off:X} + 0x{size:X} ({layout})")
    off, size, _ = flightlog.recorder_region(new_img)
    expect((off, size) == (0x222000, 0x1DE000), "a whole-flash image gives the same answer")
    try:
        flightlog.recorder_region(b"\xff" * flightlog.PT_MAX_LEN)
        expect(False, "an erased table is refused")
    except flightlog.PartitionTableError as e:
        expect("erased" in str(e), f"an erased table is refused ({e})")


def main():
    tmp = tempfile.mkdtemp(prefix="flightlog_backup_test_")
    try:
        old_img = check_old_layout(tmp)
        new_img, rec, nvs = check_new_layout(tmp)
        check_drive(tmp, rec, nvs)
        check_recorder_region(old_img, new_img)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    if FAILURES:
        print(f"\n{len(FAILURES)} CHECK(S) FAILED")
        sys.exit(1)
    print("\nALL CHECKS PASSED")


if __name__ == "__main__":
    main()
