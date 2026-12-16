# GY-PCM5102 I2S DAC breakout: 1:1 model notes

**Status:** Model of a bought off-the-shelf module (owner decision D-067), **not a board to order or fabricate**. It exists
so the project's multi-board `System` and wiring harness (`interfaces/WIRING.md`) can attach to its pads.

## Sources

- `[REF-015]` **secondary: community**: Makerguides, uncredited GY-PCM5102 schematic (`image-14`): every part, value and
  net. Board photos `image-12` (both faces), `image-16`, `image-17` (back), `image-37` (jumper close-up): placement.
- `[REF-005]` TI PCM5102A datasheet SLAS859C: pin table (p5, PW TSSOP-20) and Figure 33 (p26), which gives the units the
  drawing leaves off: its two charge-pump "2.2" are 2.2 uF, its two output-shunt "2.2" are 2.2 nF, "10" / "0.1" are uF.
- `[REF-016]` **secondary: community**: mt32-pi wiki: H1L..H4L = FLT, DEMP, XSMT, FMT.
- `[REF-017]` **secondary: distributor**: HESTORE: 32 x 14 mm (the length is used; see the outline below).
- `[REF-018]` Microne ME6211 datasheet V30: the SOT-23-5 "C" pinout of the regulator the drawing names.
- Owner's back photo `drop-2026-12-09-204806-12bd5c.png` (read only, not copied into the repository): back silk
  LROUT, AGND, ROUT, AGND, A3V3, FMT, XSMT, DEMP, FLT; VIN, GND, LRCK, DIN, BCK, SCK; H1L..H4L; PCM5100/5101/5102 boxes.

## How the drawing was read

- The drawing's starred pins (FLT 11, DEMP 10, XSMT 17, FMT 16) are drawn with a ground or "D 3.3V" symbol and a star
  that points to its "Function Pin" box; that box shows the four three-pad jumpers with HIGH tied to the D 3.3 V bus and
  LOW to ground, and the symbols beside the pins as the factory default. The model wires each starred pin to its
  jumper's middle pad and to its row pad only, and leaves all four jumpers **open** (brief; their state on the owner's
  unit is **BENCH B-DAC-01**). The "Jumper" box on SCK (chip side of its 22R, to ground) is modelled open too.
- One ground: the drawing uses one ground symbol for AGND, DGND, CPGND and the row's AGND / GND pads.
- AVDD (8) is on the analog regulator's output (A3V3, with the 1k and LED); CPVDD (1), DVDD (20) and the jumpers' HIGH
  side are on the digital regulator's output (D3V3).

## Unread / unprinted / unmeasured

1. **Regulator part number open.** Both SOT-23-5 regulators are marked `LG33` on the photo. The drawing names
   ME6211C33M5G, but the ME6211 datasheet `[REF-018]` (V30, 27 pages, read 2026-12-16) has no marking table in its text, so
   `LG33` cannot be matched to it; the part number stays open (value `LG33`, MPN field `LG33-SOT23-5`). Pinout: the
   drawing's (VIN 1, VSS 2, CE 3, NC 4, VOUT 5). Which of the two feeds A3V3 is not readable: the left one is taken as
   analog (beside the A3V3 pad and the chip's AVDD side). Readings: **BENCH B-DAC-02**.
2. **Jack.** No source names the 3.5 mm jack. Its five SMD legs are placed from `image-12`; which leg is tip (L), ring
   (R) or sleeve (G) is unread, so **no jack leg carries a net**. LOUT / ROUT still reach the row pads LROUT / ROUT.
3. **Passive package sizes** are photo estimates at the 32 mm scale (no source gives them): small parts about
   0.7 x 1.25 mm -> 0402; the two large caps about 2.4 x 1.1 mm -> 0805; the "220" array about 2.65 x 0.84 mm ->
   4 x 0402 convex array. Which cap of each row is which value is reasoned from the pins they sit beside, not read.
4. **LED colour** unread.
4a. **Jack body:** no 3-D body is drawn (the part is not identified, so neither a stock model nor a generated one has
   dimensions to follow); its 5.0 mm height in the generator is a photo estimate for clearance checks, not a reading.
   The two pad rows are bare plated pads and need no body.
5. **Outline width.** HESTORE gives 32 x 14 mm `[REF-017]`. Both photos give a length-to-width ratio of 1.88
   (`image-12` front 287 x 152 px, `image-17` back 312 x 166 px), i.e. 17.0 mm at 32 mm; six pads across a 14 mm edge
   would also leave their rings at the board edge. The model is **32.0 x 17.0 mm** (length from `[REF-017]`, width from
   the photos at that scale). Search snippets of two listings (Newegg 2S7-090G-01FV5, Botland 29246) read "32 x 17 mm",
   but both pages refused to open (HTTP 403), so they are not cited. **BENCH B-MECH-02** settles it.
6. **Pad pitch.** The photos at the 32 mm scale give **2.64 mm** (left row 23.6 px, bottom row 23.8 px on `image-12`);
   no source gives 2.54 mm, so the model keeps the photo value. Pad ring 1.8 mm, drill 1.0 mm, also photo values.
   **BENCH B-MECH-02** (pitch over the whole row).
7. **Board thickness not measured:** pipeline default 1.6 mm. **BENCH B-MECH-02**.
8. **Back silk** (pad names, the PCM5100/5101/5102 boxes) is not drawn: the model carries the pad names in the netlist
   and on the symbols only.

## Differences from the real board, and why

- **Copper is Nihil's:** the real copper is not published. 2 layers, GND poured on the back, routed by Nihil's
  negotiated router. The real layer count is not known.
- **Jack:** top legs moved 0.9 mm in from the edge (photo: at the edge) for the 0.30 mm copper-to-edge rule (FAB-04),
  and its courtyard stops 1.5 mm past the right edge, the gate's limit; the photo's barrel overhangs about 2.1 mm.
- **Edge parts:** the right-hand regulator column and the LED sit 0.14 to 0.24 mm in from their photo positions for the
  same copper-to-edge rule; the back jumper rows are 4.7 mm apart (photo 3.9 mm) because the stock jumper courtyard is 4.6 mm long.
- **GND pour pad connection solid**, not thermal: with thermal reliefs a J101 GND pad at the left edge kept one spoke of
  the two DRC asks for (starved_thermal, first full run), because the LOUT / ROUT tracks leave the neighbouring pads on
  B.Cu. A solid join is what a breakout's header pad has in practice; it is not a rule change.
- **I2S net class 0.15 mm clearance:** the stock 4 x 0402 array has 0.15 mm between its own pads, under the 0.20 mm
  default class clearance; 0.15 mm is the board's DRC floor (above JLCPCB's published 0.127 mm), no rule is lowered.
- **Standalone circuit gate:** no part declares a simulator model, so step 2 is skipped and a full run is red by the
  method's rule (`nihil_guide` `docs/pcb/03-the-14-steps-nihil`, row 2). Models could be declared on the board without
  breaking `System.add()`; none are written for this bought module.
