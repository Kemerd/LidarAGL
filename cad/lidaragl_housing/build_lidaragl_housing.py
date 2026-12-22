#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
build_lidaragl_housing.py - the owner's housing as a Nihil assembly: the latest revision of each mesh in this folder,
                            placed as the owner drew it.

Interpreter: the Python `nihil build cad` runs (cad_export.py is on its PYTHONPATH); standard library otherwise.
Run:         nihil build cad lidaragl_housing

The meshes are the design. The owner exported every part from one Autodesk model, so all of them share one frame (their
axes agree and they stack along Z) and none is moved here. Nothing is redrawn, scaled or repaired.

What is not stated, because no file of the project says it:
  - mass and material: the print material and infill are not recorded, so the rows carry no mass;
  - the acrylic lens: its outline is acrylic_lense_54_5mm.dxf, its thickness is not recorded, so it has no body here;
  - the two boards inside: their places in the housing wait on bench rows B-MECH-01 and B-MECH-02.

The SF30/C is LightWare's own model [REF-004], unmoved too: the owner drew the housing around it, so its flange already
lands on the lens compressor. Its files may not be republished and stay out of git; without them the housing builds
without the sensor and says so (cad/bodies/import_sf30.py makes them).
"""
import argparse
import math
import struct
import sys
from pathlib import Path

import cad_export as cx

HERE = Path(__file__).resolve().parent
FOLDER = "cad/lidaragl_housing"

ASSEMBLY = {
    "title": "LidarAGL housing",
    "summary": "the one-hole belly housing as the owner drew it, with the LightWare SF30/C lidar in its place",
    "system": "lidaragl_box",
    "contains": [],
    "build_base": "main_body",
}

# (part, mesh file, colour, what it is); README.md in this folder dates each revision
PARTS = [
    ("main_body", "mainbody_v2_1.stl", (0.22, 0.23, 0.25), "main body with the integral thread, v2.1"),
    ("compression_nut", "BodyCompressionNut.stl", (0.45, 0.47, 0.50), "nut that clamps the body in the 2.5 in hole"),
    ("lens_compressor", "LenseCompressor_v2.stl", (0.62, 0.64, 0.68), "ring that presses the lens on its seat, v2"),
    ("gasket", "GasketFor2in_v2.stl", (0.80, 0.35, 0.15), "gasket for a 2 in lens disc, v2"),
    ("cap_nut", "CapNut_v2.stl", (0.45, 0.47, 0.50), "cap nut that closes the top, v2"),
]

# LightWare's SF30/C: the mesh cad/bodies/import_sf30.py makes, in the maker's own frame
SF30 = "cad/bodies/vendor/LightWare_SF30C.stl"
SF30_MASS_G = 30.0      # "Weight 30 g / 1.06 oz (excluding cables)" [REF-001 p8 Table 2]
SF30_FLANGE_Z = -29.5   # the flange's underside in the maker's model [REF-004], measured on the STEP
SEAT_TOL_MM = 0.05      # the chord error the sensor's mesh is made with

# Two parts of one model share an axis: their centres in X and Y may differ by a thread start or a key, no more
AXIS_TOL_MM = 0.5


def read_mesh(path):
    """(lowest corner, highest corner, centre of volume, volume mm3) of a binary STL; a damaged file stops the build."""
    data = path.read_bytes()
    count = struct.unpack_from("<I", data, 80)[0] if len(data) >= 84 else 0
    if not count or len(data) < 84 + 50 * count:
        raise ValueError(f"{path.name}: not a whole binary STL")
    lo, hi, moment, six_v = [math.inf] * 3, [-math.inf] * 3, [0.0] * 3, 0.0
    for tri in struct.iter_unpack("<12fH", data[84:84 + 50 * count]):
        a, b, c = tri[3:6], tri[6:9], tri[9:12]
        # ---- signed volume of the tetrahedron from the origin (times six), and its first moment
        v = (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0]))
        six_v += v
        for k in range(3):
            moment[k] += v * (a[k] + b[k] + c[k])
            lo[k] = min(lo[k], a[k], b[k], c[k])
            hi[k] = max(hi[k], a[k], b[k], c[k])
    if not math.isfinite(six_v) or abs(six_v) < 1e-6:
        raise ValueError(f"{path.name}: the mesh encloses no volume")
    return lo, hi, [m / (4.0 * six_v) for m in moment], abs(six_v) / 6.0


def main():
    ap = argparse.ArgumentParser(description="The owner's housing meshes as an assembly")
    ap.add_argument("--out", default=str(HERE / "out"))
    out = Path(ap.parse_args().out).resolve()
    out.mkdir(parents=True, exist_ok=True)

    rows, boxes, problems = {}, {}, []
    for name, file, color, spec in PARTS:
        lo, hi, com, volume = read_mesh(HERE / file)
        boxes[name] = (lo, hi)
        # ---- no mass: the print material and infill are not recorded
        rows[name] = cx.part_row(None, "print material not recorded", com, color=color, volume_mm3=volume,
                                 part={"kind": "printed", "spec": spec}, stl=f"{FOLDER}/{file}", who=name)

    # ---- the lidar: mass from the product guide; the centre is the volume's, since the maker gives none
    sensor = HERE.parents[1] / SF30
    if sensor.is_file():
        lo, hi, com, volume = read_mesh(sensor)
        boxes["sf30c"] = (lo, hi)
        rows["sf30c"] = cx.part_row(SF30_MASS_G, "LightWare SF30/C, as supplied", com, color=(0.10, 0.10, 0.11),
                                    volume_mm3=volume, part={"kind": "sensor", "spec": "LightWare SF30/C lidar", "ref": "LID1"},
                                    stl=SF30, who="sf30c")
        sensor_note = "SF30/C: LightWare's own model, unmoved; its centre of mass is its volume's, not a measured one"
        gap = SF30_FLANGE_Z - boxes["lens_compressor"][1][2]
        if abs(gap) > SEAT_TOL_MM:
            problems.append(f"the SF30/C's flange sits {gap:+.2f} mm off the lens compressor")
    else:
        sensor_note = f"SF30/C NOT DRAWN: {SF30} is not on this machine; run cad/bodies/import_sf30.py"
    print(sensor_note)

    # ---- one frame: every part on the main body's axis
    centre = {n: [(lo[k] + hi[k]) / 2 for k in (0, 1)] for n, (lo, hi) in boxes.items()}
    for name in centre:
        off = math.dist(centre[name], centre["main_body"])
        if off > AXIS_TOL_MM:
            problems.append(f"{name} sits {off:.2f} mm off the main body's axis")
    checks = cx.checks_block({"common_axis": {
        "pass": not problems,
        "note": "; ".join(problems) or f"every part within {AXIS_TOL_MM} mm of the main body's axis; "
                                       "thread fit and overlap are not judged; "
                                       f"SF30/C {'seated on the lens compressor' if 'sf30c' in rows else 'not drawn'}"}}, problems)

    lows, highs = zip(*boxes.values())
    outline = [round(max(h[k] for h in highs) - min(l[k] for l in lows), 2) for k in range(3)]
    doc = cx.write_parts(str(out), rows, frame="the owner's Autodesk model frame, mm: Z along the housing's axis, "
                                               "the lens end at -Z", assembly=ASSEMBLY)
    cx.write_cad_json(str(out), "lidaragl_housing", checks, assembly=ASSEMBLY, outline_mm=outline,
                      notes=["the owner's meshes, unmoved", "no lens body: its thickness is not recorded",
                             "printed parts carry no mass: print material and infill are not recorded",
                             sensor_note])
    return cx.print_summary("lidaragl_housing", doc, checks)


if __name__ == "__main__":
    sys.exit(main())
