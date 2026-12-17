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

## Circuit models (card H4, 2026-12-17)

Step 2 and the post-route gate of step 12 judge the board on Nihil's circuit engine. Models sit only where every
required key has a primary source; nothing is filled from memory or from a typical value without its table.

| Part | Model | Source |
|---|---|---|
| U102, U103 (regulators, marked LG33) | `ldo`: 3.3 V ±1 %, limit 500 mA (IOUTMAX), dropout 120 mV, r_out 0.091 Ω, Iq 60 µA, VIN ≤ 6.0 V; abs max VIN 6.5 V; thermal θJA 210 K/W, Tj 150 °C, margin 20 K | `[REF-018]` ME6211 V30 p1, p6, p11, the part `[REF-015]` names; the marking is unconfirmed (**BENCH B-DAC-02**) |
| R103 (LED resistor) | `R` 1 kΩ (no tolerance, rating or tempco: unread) | `[REF-015]` image-14 "1K", photo "102" |
| U101 PCM5102A | no kind in the engine: supply pins drawn as loads, `LOAD_DVDD` 45 mA on D3V3 (heats U101, 148.5 mW = the sheet's maximum dissipation) and `LOAD_AVDD` 32 mA on A3V3; thermal RθJA 91.2, RθJC(top) 25.3 K/W, Tj 130 °C, margin 20 K | `[REF-005]` §8.1, §8.3, §8.4, §8.5 p9-10 (AVDD and CPVDD are given together only, so each rail carries the most its pins can draw) |

The world of the standalone board (ambient 0..40 °C sealed per D-040 / D-080, the VIN supply, the two loads, the
scenarios) is declared in `declare_circuit_world()`, which only the board's own run calls: `System.add()` refuses those
items on a member board, and `pcb/lidaragl_box` imports `build()` alone. The rail windows (`net_limits` D3V3 3.1..3.46 V,
A3V3 3.0..3.46 V, `[REF-005]` §8.3) are board-local and stay in `build()`.

Scenarios (`scenarios/MATRIX.txt`): `power_up_3v3` (the system's feed: VIN from the S3's 3V3, both regulators in
dropout), `power_up_5v` (top of the module's "3.3V to 5V"), `brownout` (VIN lost for 5 ms, D-001), `hot_ambient` (300 s
at 40 °C with VIN 5.0 V). Limits: the `[REF-005]` §8.3 windows; DER-01 (80 % of a semiconductor's absolute-maximum
voltage, `pcb/DESIGN_STANDARDS.md`) on the regulator inputs; D-046 (70 % current, 50 % power, junctions 20 K below their
maximum) on the regulator output current, dissipation and every junction; capacitor voltage derating is the engine's
STRESS-03 (50 % for ceramics, the same as D-046).

**Parts with no model, and the source each lacks** (each is a `needs_model` finding of the engine's load report where
it touches a modelled net):

| Part | Missing source |
|---|---|
| JP101..JP105 (solder jumpers, open) | no part; their state on the fitted unit is **BENCH B-DAC-01** |
| RN101 (4 x 22R array) | the engine's `R` kind has two terminals and no array kind exists; on the I2S nets, which no modelled part drives |
| J103 (3.5 mm jack) | which leg is which is unread, so no leg carries a net and no contact current exists to rate |

**D-086 ratings (2026-12-17).** Nobody publishes a BOM for this module, so the owner's rule D-086 gives every other
passive, the LED and the pad rows a rating: a published rating for the exact part wins, otherwise the weakest a major
maker's catalog offers for the value and (photo-estimated) package, each labelled "D-086 assumption: weakest catalog
rating, unmarked part" in its `src`. Capacitors (values `[REF-015]`): the lowest voltage the Yageo CC X5R / X7R tables
sell — 0402 100 nF 6.3 V X5R (C101, C103, C104, C106, C108, C110), 0402 10 µF 4 V X5R (C107, C109), 0402 2.2 µF 4 V X5R
(C111, C112), 0805 10 µF 6.3 V X5R (C102, C105) `[REF-027]`, 0402 2.2 nF 6.3 V X7R (C113, C114) `[REF-028]`. Resistors
R101–R103: Yageo RC0402 1/16 W `[REF-026]`. D101: Kingbright APHHS1005ZGC, the lowest DC current of the eight 0402
APHHS1005 sheets read, 20 mA at 40 °C on its derating curve, VF 3.3 V at 20 mA, n and rs fitted to its curve `[REF-029]`.
J101 / J102: 2.54 mm header contact, Amphenol BergStik 2 A per contact fully energized `[REF-030]`. VIN_SRC: the feeding
3V3 pad's regulator, ME6217C33 IOUTMAX 0.8 A (`[REF-011]`, `[REF-013]` p4, published). A capacitor that fails DER-01 at
these ratings is a finding about the module (its ratings are unknown), never a reason to raise the number.

What the gate cannot show: the regulators' start-up time and PSRR corner (not printed in `[REF-018]`); the capacitors'
DC-bias loss and their voltage derating (no ratings known); the DAC's own behaviour (no device kind: only its supply
current and heat); the real VIN feed impedance (the System's harness and the S3's regulator, `pcb/lidaragl_box`).
Hardware-pending: B-DAC-02 (regulator marking, A3V3 / D3V3 voltages at VIN = 3.3 V and 5 V on the bench).

**Gate results, 2026-12-17** (the board's own generator run as a Nihil job, job 20261217-095424-7359c3d3, because
`nihil gate pcb gy_pcm5102` runs the `lidaragl_box` system: Nihil bug BR-f5c44ad5c6e4, workaround in
`docs/data/h4_circuit_gate/2026-12-17/`): step 2 evaluated, 5/5 runs pass (D3V3 3.176 V / A3V3 3.177 V at VIN 3.3 V,
3.296 V / 3.297 V at 5 V; Tj U101 59.4 C, U102 55.4 C, U103 56.3 C at 40 C ambient), STRESS-01, 04, 08 pass;
**red**: STRESS-02, 03, 05 not evaluated, because no part carries a sourced rating they judge (no capacitor voltage
rating, resistor power rating, connector or source current rating on this module). The pipeline stops there, so step
12 is not reached; the routed board's final DRC is H2's, unchanged. The post-route gate run by hand on H2's routed board
(job 20261217-102110-facbdc3d): 5/5 runs pass, STRESS-01 failed on the PCM5102A inputs with no abs_max_v (added since
from `[REF-005]` §8.1, not re-run).
