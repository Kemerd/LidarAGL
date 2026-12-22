#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
import_sf30.py - turns LightWare's published SF11/SF30 STEP into the mesh the housing assembly draws.

Interpreter: the CadQuery Python (`nihil tools` names it, "CadQuery venv").
Run:         <CadQuery python> cad/bodies/import_sf30.py <LightWare-SF11_SF30-CAD.zip>

The zip is the maker's own [REF-004]. Its terms do not allow republishing the model and this repository is public, so
the STEP and the mesh stay on this machine: vendor/ is git-ignored apart from its note. The maker's site answers
scripts with a block page, so the zip is downloaded by hand in a browser.
"""
import hashlib
import io
import sys
import zipfile
from pathlib import Path

VENDOR = Path(__file__).resolve().parent / "vendor"
# The zip read on 2026-12-09 (CITATION.md REF-004). Another file is another revision: look at it before trusting it.
ZIP_SHA256 = "cf2b8fea2de0eb4e31d364384160573714a05a7fb8b03c43502a07801d525518"
# Outline printed in the product guide [REF-001 p18 Figure 14]: width, height, length in the STEP's own axes, mm
GUIDE_MM = (56.5, 30.0, 50.0)
# Chord error of the mesh and its angle: 0.05 mm is under the smallest gap measured in the housing (0.10 mm)
MESH_TOL_MM, MESH_TOL_RAD = 0.05, 0.5


def main():
    # The Windows console may be on a legacy code page
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    if len(sys.argv) != 2 or not Path(sys.argv[1]).is_file():
        print("usage: import_sf30.py <LightWare-SF11_SF30-CAD.zip>")
        return 2

    # ---- 1. The right file, or nothing is written
    data = Path(sys.argv[1]).read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    if digest != ZIP_SHA256:
        print(f"refused: SHA-256 {digest} is not the file REF-004 records ({ZIP_SHA256})")
        return 1
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        names = [n for n in z.namelist() if n.lower().endswith(".step")]
        if len(names) != 1:
            print(f"refused: expected one STEP in the zip, found {names}")
            return 1
        VENDOR.mkdir(exist_ok=True)
        step = VENDOR / "LightWare_SF30C.step"
        step.write_bytes(z.read(names[0]))

    # ---- 2. Read it and hold it against the product guide's outline before anything uses it
    import cadquery as cq
    shape = cq.importers.importStep(str(step)).val()
    box = shape.BoundingBox()
    size = (box.xlen, box.ylen, box.zlen)
    if any(abs(a - b) > 0.1 for a, b in zip(size, GUIDE_MM)):
        print(f"refused: the model is {size} mm, the product guide says {GUIDE_MM}")
        return 1

    # ---- 3. The mesh, in the maker's own frame: nothing moved, scaled or simplified
    stl = VENDOR / "LightWare_SF30C.stl"
    shape.exportStl(str(stl), MESH_TOL_MM, MESH_TOL_RAD)
    print(f"{stl.name}: {stl.stat().st_size:,} bytes, {size[0]:.2f} x {size[1]:.2f} x {size[2]:.2f} mm")
    return 0


if __name__ == "__main__":
    sys.exit(main())
