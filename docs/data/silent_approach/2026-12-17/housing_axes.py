# -*- coding: utf-8 -*-
# Card WHY1: measure the flown housing's axes from its CAD (cad/lidaragl_housing/*.stl, binary, mm).
#   python -I docs/data/silent_approach/2026-12-17/housing_axes.py
# Method: every triangle's unit normal and area; normals rounded to 0.02 and grouped, area-weighted; the largest
# groups are the parts' planar faces (their normal and offset printed). A face's angle to the body axis z is
# acos(|n_z|). numpy only.
import sys
from pathlib import Path
import numpy as np

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
sys.stderr.reconfigure(encoding="utf-8", errors="replace")
HOUSING = Path(__file__).resolve().parents[4] / "cad" / "lidaragl_housing"
PARTS = ["mainbody_v2_1.stl", "LenseCompressor_v2.stl", "GasketFor2in_v2.stl", "BodyCompressionNut.stl", "CapNut_v2.stl"]


def load(path):
    """Vertices (n, 3, 3), unit normals and areas of a binary STL."""
    data = path.read_bytes()
    n = int.from_bytes(data[80:84], "little")
    rec = np.frombuffer(data, dtype=np.dtype([("n", "<f4", 3), ("v", "<f4", (3, 3)), ("a", "<u2")]), count=n, offset=84)
    v = rec["v"].astype(np.float64)
    c = np.cross(v[:, 1] - v[:, 0], v[:, 2] - v[:, 0])
    area = np.linalg.norm(c, axis=1) / 2.0
    ok = area > 0
    return v[ok], c[ok] / (2.0 * area[ok, None]), area[ok]


for name in PARTS:
    v, n, area = load(HOUSING / name)
    print(f"== {name}: {len(area)} triangles, bbox {v.reshape(-1, 3).min(0).round(2)} .. {v.reshape(-1, 3).max(0).round(2)} mm")
    key = np.round(n / 0.02).astype(int)
    _, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.ravel()
    sums = np.bincount(inv, weights=area)
    for g in np.argsort(-sums)[:6]:
        m = inv == g
        nn = (n[m] * area[m, None]).sum(0)
        nn /= np.linalg.norm(nn)
        tilt = np.degrees(np.arccos(min(1.0, abs(nn[2]))))
        off = v[m].reshape(-1, 3) @ nn
        print(f"   face n=({nn[0]:+.4f} {nn[1]:+.4f} {nn[2]:+.4f})  area {sums[g]:8.1f} mm2  "
              f"angle to z {tilt:5.2f} deg  offset {off.min():.2f}..{off.max():.2f} mm")
