# SF30/C guide facts — windows, beam, angle, rate and lost signal

**What it is:** every statement in LightWare's own SF30/C product guide that could make the sensor see the
ground late or not at all — windows and covers in front of the lenses, beam divergence, angle of incidence
and target reflectivity, maximum range on natural targets, update rate codes, first/last return, lost-signal
behaviour and confirmations, and anything about vibration or mounting — plus the size of the acrylic lens
disc from its drawing. One row per statement; quotes are copied exactly from the extracted guide text
(only broken line wraps joined), numbers never reworded.

**Command run (text extraction):**

```
python -I -c "import pypdf,sys; sys.stdout.reconfigure(encoding='utf-8',errors='replace'); r=pypdf.PdfReader(r'L:/Dev/LidarAGL/.tmp/research/sf30/sf30c.pdf'); print('\n'.join('=== PDF PAGE %d ===\n%s' % (i+1, (p.extract_text() or '')) for i,p in enumerate(r.pages)))"
```

The DXF was parsed with Python (group-code pairs; CIRCLE radius = group 40, centre = groups 10/20;
LWPOLYLINE/LINE extents). See the lens-disc section at the bottom.

**Date:** 2026-12-17
**State:** CURRENT
**Source:** REF-001: LightWare SF30/C product guide, L:/Dev/LidarAGL/.tmp/research/sf30/sf30c.pdf

Page numbers: the PDF page index + 1 equals the printed "Page X of 35" on every page, so the Page column
below is the printed page number of the guide (Revision 10.3, 16 March 2026).

## Guide statements

| Topic | What the guide says (quote, at most 40 words, exact text) | Page |
|---|---|---|
| Windows / exposed lenses | "The LightWare microLiDAR® sensor is designed for installation with exposed lenses." | 19 |
| Windows / behind glass | "If it is to be mounted behind glass, ensure use of non-reflective glass and mount the sensor flush with the glass to prevent false readings." | 19 |
| Windows / glass transmission | "The glass must have good transmission at 905 nm wavelength, with an anti-reflective coating optimized for this wavelength." | 19 |
| Windows / glass reflects beam | "A glass window in the sensor's line of sight will reflect some laser energy back toward the receiver, potentially resulting in false readings." | 22 |
| Windows / first-last pulse mitigates glass | "The sensor's first and last pulse detection feature can usually mitigate this issue, depending on the type of glass used." | 22 |
| Windows / protective-window mounting | "Although first and last pulse detection is helpful when the sensor needs to be positioned behind a protective window, this type of mounting is not recommended, as LightWare sensors are designed to be integrated with exposed lens elements." | 22 |
| Cover / recessed cavity | "Do not mount the sensor recessed within a cavity of the airframe. This can cause false readings in short-range distances (side lobes) or out-of-range conditions." | 19 |
| Cover / recess shape | "Mount the sensor flush with the exterior or keep the recess conical and shallow." | 19 |
| Cover / lenses exposed, sealed | "For protection against water and dust, install the sensor with only the lenses exposed, and with a watertight seal around the lens flange." | 19 |
| Lens / IP ratings of back end and lens | "The back end of the sensor has a semi-exposed PC board with IP40 ingress protection and is designed to be integrated into an airframe or enclosure, while the lens assembly is IP67 rated." | 19 |
| Lens / IP67 rated | "The lenses are IP67 rated while the rugged electronic enclosure allows for convenient access to the communications terminals." | 5 |
| Cover (physical) | not in the guide as a physical cover — searched "cover"; the word appears only in "covering any defects in material or workmanship" (warranty, p2) and "issues not covered above" (p31). Front-window guidance is the glass/window rows above. | 2, 31 |
| Beam divergence | "Beam divergence < 0.2°" | 8 |
| Optical aperture | "Optical aperture  25.0 mm / 0.98 in" | 8 |
| Beam / clear beam path | "When choosing a position, ensure that there is nothing in the path of the laser beam and that there are no shiny or highly reflective surfaces near the beam path that could result in false signals." | 19 |
| Beam / scattered light from close object | "The sensor is receiving a signal caused by scattered light from a close-by object in the vicinity of the beam, such as a desk surface, landing gear, pole, or highly reflective object." | 31 |
| Angle of incidence | "Its accuracy is not affected by the color or texture of the target surface or the laser beam's angle of incidence, and it is virtually immune to background light, wind, and noise." | 5 |
| Reflectivity / range (70% albedo) | "Range 0.2 to 100m / 0.6 to 328ft  70% albedo in sunlight conditions, 10km visibility, 0.9 x 0.9 m target size)" | 8 |
| Natural target | not in the guide — searched "natural" (0 hits). The closest statement is the range spec at "70% albedo in sunlight conditions" (p8), the guide's figure for a typical natural target. | 8 |
| Maximum range | "The LightWare SF30/C is a compact and high-performance microLiDAR® sensor designed for fast and accurate distance measurements, detecting objects up to 100 meters away." | 5 |
| Update rate (spec) | "Update rate 39 to 20,000 readings per second (customizable to suit application)" | 8 |
| Update rate (accuracy vs rate) | "Accuracy ± 5 cm / ± 2 in for update rates lower than 500 readings/s  ± 10 cm / ± 4 in for update rates higher than 500 readings/s" | 8 |
| Update rate (overview) | "The SF30/C delivers accurate readings up to 20,000 readings per second, making it ideal for IoT, robotics and real-time applications." | 5 |
| Update rate command (#R) | "#Rn: Update rate  Controls the SF30's sampling update rate. Writing this command will set the update rate." | 27 |
| Rate codes (#R values) | "Command value Update rate samples/second: 0 20010, 1 10005, 2 5002, 3 2501, 4 1250, 5 625, 6 312, 7 156, 8 78, 9 39" (the phrase "rate code" itself is not in the guide — searched "rate code", 0 hits — but these are the #R command's rate values) | 27 |
| Update rate / exposure time | "Measurement: Exposure time Controls the duration of a single measurement and limits the total measurement speed. 50μs – 25587μs (20010 to 39 readings per second)" | 16 |
| Update rate / serial port output rate | "Serial port output rate Controls the output rate of the serial port. Limited by exposure time. 39 to 20010 readings per second" | 16 |
| Update rate / altimetry (erratic readings) | "Check the update rate and ensure it is suitable for the application. (Slower update rates are advised for altimetry.)" | 31 |
| First / last return (return mode) | "Return mode Controls whether the output measurements are first or last pulse. First / Last" | 16 |
| First / last pulse processing | "This LightWare microLiDAR® sensor features first and last pulse processing, capturing both initial and final laser return signals in scenarios where multiple objects are within the sensor's line of sight." | 22 |
| First / last / separation | "It is important to note that objects must be separated by approximately five meters or more for separate return signals to be recognized." | 22 |
| First / last / altitude above ground | "First and last pulse capability allows the microLiDAR® sensor to measure its altitude above the ground while simultaneously monitoring its height above treetops or structures for collision avoidance" | 22 |
| First / last / furthest as target | "By discerning both pulses, the sensor can effectively penetrate these elements and accurately report the furthest distance as the actual target." | 22 |
| First / last / through foliage | "This feature also allows the sensor to measure the distance to objects through foliage." | 22 |
| Strongest return | not in the guide — searched "strongest" (0 hits) and "first return" / "last return" (0 hits as exact phrases). The guide's wording is "first and last pulse" / "first or last pulse", and it reports "the furthest distance as the actual target" (p22), not a "strongest" return. | 22 |
| Lost signal confirmations | "Lost signal confirmations The number of failed readings required before a loss of signal is reported, (whole number). 1 to 250" | 16 |
| Lost signal / stops communicating in flight | "Sensor stops communicating during flight • Check the power supply to the sensor. • Ensure all cable connections are properly seated and secured." | 31 |
| Out-of-range code (230) | "Sensor outputs 230 • This is an out-of-range condition. There is no measurable object within the sensor's range." | 31 |
| Vibration | not in the guide — searched "vibration" (0 hits). Mounting guidance is in the rows below. | — |
| Mounting / brackets | "There are robust mounting brackets available for the SF30/C to allow steady and precise mounting of the sensor to achieve the best results." | 5 |
| Mounting / holes, do not clamp lens tubes | "The sensor should be mounted using the mounting holes or product-specific brackets. Do not attach to or clamp the lens tubes as this may cause damage and adversely affect the laser safety rating." | 6 |
| Mounting / bracket grasps enclosure | "The mounting brackets available for the SF30C provide a convenient way to securely grasp and mount the enclosure of the sensor." | 18 |
| Mounting / securely mounted | "Make sure the sensor is securely mounted to prevent false readings or damage." | 19 |
| Mounting / line-of-sight and orientation | "The sensor requires a clear line-of-sight to measure distance to a target surface. It can be mounted with a vertical or horizontal lens orientation." | 20 |
| Mounting / angle 20°–45° | "Mount at an angle to reduce reaction lag time for terrain following. The ideal angle depends on the speed traveled and the overall system lag but should be between 20° and 45°." | 20 |
| Mounting / downward-facing for altimetry | "Mount with a downward-facing orientation for altimetry, terrain following, or precision landing applications." | 20 |
| Sunlight / optics | "The excellent optics in the SF30/C allows it to be integrated into systems that need to perform reliably, even in bright sunlight." | 5 |
| Sunlight / sensitivity offset | "Sensitivity offset Adjust the receiver sensitivity to ensure consistent reliability in excessive levels of direct sunlight. -30000 to 0" | 16 |
| Dust / rain / fog / snow | "First and last pulse capability ... enhances performance in challenging environmental conditions like dust, rain, fog, and snow." | 22 |
| Dust / lens cleaning and coating | "If the LightWare microLiDAR® lenses collect dust, use a clean, soft cloth or air compressor to remove it. The lenses are coated with an anti-reflective, non-scratch coating." | 32 |
| Dust / wipe lenses | "No regular maintenance is required, but if the lenses start collecting dust, they may be wiped with suitable lens-cleaning materials. Ensure that the device is switched off before looking into the lenses." | 6 |
| Temperature | "Operating temperature -10 to 50°C / 14 to 122°F Storage temperature –40 to 80 °C / 40 to 176 °F" | 8 |

## Acrylic lens disc size (from the drawing)

File: `cad/lidaragl_housing/acrylic_lense_54_5mm.dxf` (in the worktree). Parsed with Python (group-code
pairs). The DXF header sets `$INSUNITS = 1` (inches). It holds one CIRCLE entity and one POINT (the origin);
there are no LWPOLYLINE or LINE entities.

| Entity | Centre (drawing units) | Radius | Diameter | Diameter in mm |
|---|---|---|---|---|
| CIRCLE | (0, 0) | 1.07283 | 2.14567 | 54.5 |

Overall extents: 2.14567 × 2.14567 drawing units (the circle's bounding box), i.e. 54.5 mm × 54.5 mm.
The drawing units are inches ($INSUNITS = 1), so 2.14567 in × 25.4 = 54.5 mm, matching the file name
"54_5mm".

Thickness is not in a DXF: this is a 2-D outline of the disc (a single circle), so the acrylic thickness
is not stated by the drawing and must come from the CAD / build spec.