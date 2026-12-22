# LidarAGL housing (the owner's CAD)

The flown box's housing, as the owner drew it. Brought in on 2026-12-17 from the owner's folder
`C:\Users\Donny\Documents\3d_proj\lidarAGL` (all 16 files, unchanged, file dates kept), at the owner's request.
Nihil has no command-line import for a plain folder of meshes (its import is the window's drag-and-drop), so the
files were copied as they are.

The design: one-hole mount through a 2.5 in hole, held by an integral-thread compression fitting, about 70 mm tall
(README.md, "Mounting — one hole, no screws"). The laser looks out through an acrylic lens disc.

| File | Part | Last saved |
|---|---|---|
| mainbody_v2_1.stl / .3mf | main body, latest revision | 2026-07-13 / 07-14 |
| mainbody_v2.stl | main body v2 | 2026-07-13 |
| mainbody_v1.stl / .3mf | main body v1 | 2026-06-01 |
| CapNut_v2.stl | cap nut, latest | 2026-07-15 |
| CapNut.stl | cap nut v1 | 2026-06-01 |
| BodyCompressionNut.stl | compression nut that clamps the body in the panel hole | 2026-06-01 |
| LenseCompressor_v2.stl | lens compressor, latest | 2026-07-14 |
| LenseCompressor.stl | lens compressor v1 | 2026-06-01 |
| GasketFor2in_v2.stl | gasket, latest | 2026-07-15 |
| GasketFor2in.stl / .3mf | gasket v1 | 2026-06-02 |
| secondarybodies.3mf | the secondary bodies as one print plate | 2026-06-02 |
| acrylic_lense_54_5mm.dxf, acrylic_lense.dwf | the 54.5 mm acrylic lens disc, cut outline | 2026-06-01 |

The STLs are binary, exported from Autodesk (header `ATF 15.8`). The latest revision of each part is the one with
the highest version suffix; older revisions are kept as the owner kept them.

## As an assembly

`nihil build cad lidaragl_housing` reads the latest revision of each mesh where the owner drew it: all of them share
one model frame, so no part is moved. The lens is the 2 in disc the owner fitted with the
gasket (their word, 2026-12-22), drawn to fill the gasket's pocket: 50.8 mm across, 1.0 mm deep. The full-size 54.5 mm
disc has 1.60 mm between the body's seat and the lens compressor, which is where 1/16 in sheet (1.59 mm) fits. Neither
thickness has been measured on a real disc. The masses (print material and infill not
recorded) and the boards' places inside (BENCH B-MECH-01, B-MECH-02) are left out, not estimated. The SF30/C is LightWare's own
model, where the housing was drawn around it; its files are git-ignored (`cad/bodies/BODY_BASIS.md`, section 3), and a
machine without them builds the housing without the sensor. Thread fit and
overlap are not judged.

What the build guide finds, all from the drawing as it stands:

- the cap nut (z 47.48 to 61.00) is drawn 23.48 mm above the top of the main body (z 24.00), touching nothing: its
  seated height is not recorded;
- the compression nut, the lens compressor and the gasket have no straight way in. Parts that screw in read this way,
  because the guide casts straight paths; the order of the lens end is not recorded.

## Measured sizes

Bounding box and enclosed volume of each STL, as `python -I cad/lidaragl_housing/measure_meshes.py` prints them;
units taken as mm.

| file | triangles | x mm | y mm | z mm | volume cm3 |
|---|---|---|---|---|---|
| BodyCompressionNut.stl | 32014 | 76.20 | 87.99 | 9.53 | 17.78 |
| CapNut.stl | 32306 | 76.20 | 87.99 | 13.53 | 33.73 |
| CapNut_v2.stl | 32904 | 76.20 | 87.99 | 13.53 | 32.77 |
| GasketFor2in.stl | 2958 | 56.77 | 56.62 | 8.14 | 0.64 |
| GasketFor2in_v2.stl | 2966 | 56.75 | 56.62 | 8.14 | 0.64 |
| LenseCompressor.stl | 3584 | 56.70 | 56.69 | 28.34 | 31.87 |
| LenseCompressor_v2.stl | 3594 | 56.50 | 56.50 | 28.34 | 31.41 |
| mainbody_v1.stl | 164680 | 80.24 | 71.75 | 86.99 | 59.37 |
| mainbody_v2.stl | 164680 | 80.24 | 71.75 | 86.99 | 59.37 |
| mainbody_v2_1.stl | 181804 | 80.24 | 71.75 | 86.99 | 59.42 |
