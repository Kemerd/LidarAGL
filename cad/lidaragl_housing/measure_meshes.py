#!/usr/bin/env python3
"""Measure the owner's housing STL meshes that sit in this folder.

For every binary ``*.stl`` beside this script (sorted by name) the script
reads the mesh, computes the bounding box and the enclosed volume, and prints
one Markdown table row per file so the numbers can be pasted straight into
README.md.

Units: a binary STL carries no unit of its own. These files were exported
from Autodesk (header ``ATF 15.8``), so their coordinates are taken as
millimetres throughout. Sizes print in mm; the volume is the enclosed
volume in mm^3 divided by 1000, printed in cm^3.

Standard library only (struct, pathlib, sys, math): no numpy, no packages.
"""

import math
import struct
import sys
from pathlib import Path

# Windows consoles default to a legacy code page; force UTF-8 so the table
# prints cleanly no matter what the file names or the console encoding are.
sys.stdout.reconfigure(encoding="utf-8")

# One binary STL triangle record is exactly 50 bytes:
#   3 floats  normal          (12 bytes)
#   9 floats  the 3 vertices  (36 bytes)  little-endian
#   1 uint16  attribute tag   ( 2 bytes)
# struct.Struct("<12fH") unpacks all of it in one call.
_TRIANGLE = struct.Struct("<12fH")

# Everything a binary STL spends before the first triangle record:
#   80 bytes  header text
#    4 bytes  uint32 triangle count
_HEADER_BYTES = 84

# One triangle record is 12 floats (48 bytes) plus the uint16 tag (2 bytes).
_RECORD_BYTES = 50


def measure_stl(path):
    """Measure one binary STL file.

    Returns the Markdown table row for the file as a string, or ``None``
    when the file is not a well-formed binary STL (the reason is printed
    and the caller simply moves on to the next file).

    The bounding box is the min/max of every vertex coordinate; the volume
    is the signed tetrahedron sum over all triangles (the divergence
    theorem), halved of its sign and divided by 6.
    """
    try:
        # Read the whole file at once: the biggest mesh here is ~9 MB, so
        # one read is cheaper than a stream of small ones.
        data = path.read_bytes()
    except OSError:
        print(f"{path.name}: not a binary STL")
        return None

    # --- header and triangle count -------------------------------------
    # A file too short to hold the 84-byte preamble cannot be an STL at all.
    if len(data) < _HEADER_BYTES:
        print(f"{path.name}: not a binary STL")
        return None

    # The uint32 at byte 80 is the triangle count the rest of the file must
    # honour: 84 + 50 * count bytes, to the byte.
    (count,) = struct.unpack_from("<I", data, 80)
    if len(data) != _HEADER_BYTES + _RECORD_BYTES * count:
        print(f"{path.name}: not a binary STL")
        return None

    # --- scan every triangle once --------------------------------------
    # Walking the records once keeps min/max and the volume sum in single
    # precision-free floats; no per-vertex storage is needed.
    min_x = min_y = min_z = math.inf
    max_x = max_y = max_z = -math.inf
    volume_six = 0.0  # 6 * signed volume, accumulated triangle by triangle

    offset = _HEADER_BYTES
    for _ in range(count):
        # Unpack one record: normal (skipped), then vertices a, b, c, tag.
        _nx, _ny, _nz, ax, ay, az, bx, by, bz, cx, cy, cz, _tag = (
            _TRIANGLE.unpack_from(data, offset)
        )
        offset += _RECORD_BYTES

        # Bounding box: grow the six extremes with this triangle's corners.
        if ax < min_x:
            min_x = ax
        if ax > max_x:
            max_x = ax
        if ay < min_y:
            min_y = ay
        if ay > max_y:
            max_y = ay
        if az < min_z:
            min_z = az
        if az > max_z:
            max_z = az

        # Divergence theorem: the signed volume of the tetrahedron
        # (origin, a, b, c) is dot(a, cross(b, c)) / 6. Cross product of
        # b and c first, then the dot with a; the sum over a closed mesh
        # is 6 * the enclosed volume (sign depends on winding).
        cross_x = by * cz - bz * cy
        cross_y = bz * cx - bx * cz
        cross_z = bx * cy - by * cx
        volume_six += ax * cross_x + ay * cross_y + az * cross_z

    # --- sizes and volume ----------------------------------------------
    size_x = max_x - min_x
    size_y = max_y - min_y
    size_z = max_z - min_z

    # Absolute value: the winding direction of the export decides the sign
    # of the sum, not the size of the solid. mm^3 -> cm^3 is / 1000.
    volume_cm3 = abs(volume_six) / 6.0 / 1000.0

    # One Markdown row: sizes to 0.01 mm, volume to 0.01 cm^3.
    return (
        f"| {path.name} | {count} "
        f"| {size_x:.2f} | {size_y:.2f} | {size_z:.2f} "
        f"| {volume_cm3:.2f} |"
    )


def main():
    """Print the header and one table row per STL in this script's folder."""
    # The script measures the meshes beside it, wherever it is run from.
    folder = Path(__file__).resolve().parent

    # Sorted by name, so the table order is stable run to run.
    stl_files = sorted(folder.glob("*.stl"), key=lambda p: p.name)

    # Table header and separator first, exactly as the plan's table shape.
    print("| file | triangles | x mm | y mm | z mm | volume cm3 |")
    print("|---|---|---|---|---|---|")

    for path in stl_files:
        row = measure_stl(path)
        if row is not None:
            print(row)


if __name__ == "__main__":
    main()