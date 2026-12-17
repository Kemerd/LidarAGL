# 5 V step-down (buck) module: outline-and-pads model notes

**Status:** Model of a bought off-the-shelf module (owner decision D-067), **not a board to order or fabricate**. It
gives the project's multi-board `System` and wiring harness (`interfaces/WIRING.md`) the four pads to attach to. The
regulator is **unread**; the module's circuit is not drawn.

## Sources

- The owner's product photo, shown on 2026-12-09 (a seller's picture of the module type, not of the fitted unit). It is
  not in the project; its description is recorded in `docs/bench/BENCH_REGISTER.md` B-PWR-02: outline
  17.5 x 12.3 x 4.3 mm as dimensioned, an SO-8 switching regulator whose marking does not resolve, a shielded inductor
  marked `4R7`, one small diode marked `PG`, ceramic capacitors, a few 0402 / 0603 parts, no trimmer, back silk
  IN+, IN-, OUT+, OUT- with an arrow from IN to OUT, four plated corner pads.
- `[REF-021]` **secondary: seller**: VXB product page of a module with the same 17.5 x 12.3 x 4.3 mm outline, fixed
  5 V out, "MP1584EN based". Its photos were not compared with the owner's.
- `[REF-022]` MPS MP1584 datasheet Rev. 1.0, read to test the seller's claim against the photo's parts.

## Why the regulator stays unread

1. The only source that names a chip for this outline is a seller page `[REF-021]`; nothing shows that its module is
   the one in the owner's photo, or the one fitted in the aircraft.
2. The photo's parts do not match that chip's own circuit: the MP1584 is non-synchronous and needs an external Schottky
   catch diode on SW (`[REF-022]` p4 pin table, p11 Table 2), and its 5 V output uses a 15 to 22 uH inductor
   (`[REF-022]` p13 Table 3; the p15 Figure 4 5 V circuit uses 15 uH). The module's inductor is marked `4R7` (4.7 uH).
   The one small diode, marked `PG`, could be a catch diode or something else: its part is not identified.
3. So no regulator is named and no schematic is drawn from a guess (brief H2c). The owner reads the SO-8 marking on the
   fitted module: **BENCH B-PWR-02**.

## What is modelled

- Outline **17.5 x 12.3 mm**, square corners (corner radius not given). Overall height **4.3 mm** (recorded in the
  generator as `MODULE_H_MM`; no part body carries it, since no part position is readable).
- Four plated corner pads, each its own part named as the silk names it: `J201` IN+, `J202` IN-, `J203` OUT+,
  `J204` OUT- (pin 1 of each, named IN+, IN-, OUT+, OUT-). No pad carries a net: with the circuit unread nothing on
  the board joins them, and the design check refuses a net with one pin. The harness names the pad by part and pin.

## Unread / unmeasured

1. **Regulator** (SO-8): marking, part number, output setting, input range. **B-PWR-02**.
2. **Every other part** (the `4R7` inductor, the `PG` diode, the capacitors and resistors): positions and packages are
   not readable without the photo, so none is placed; values other than the inductor's marking are unread.
3. **Pads:** ring 1.6 mm, drill 0.8 mm, centres 1.2 mm in from both edges are reasoned, not read; which corner carries
   which name (IN on the left, OUT on the right, + at the top) is reasoned from the silk arrow, not read.
   **B-PWR-02** (photograph the back; measure the pads).
4. **IN- to OUT-:** not joined. A non-isolated buck usually joins them, but no source says so here.
   **B-PWR-02** (DMM continuity IN- to OUT-, unit unpowered).
5. **Board thickness** not measured: pipeline default 1.6 mm. **B-PWR-02**.

## Differences from the real board, and why

- No circuit, no parts other than the four pads, no copper: the regulator and the photo's part positions are unread
  (above). The model is enough for the harness to attach to the pads and for the System to place the outline.
- **Standalone circuit gate:** no part declares a simulator model, so step 2 is skipped and a full run is red by the
  method's rule (`nihil_guide` `docs/pcb/03-the-14-steps-nihil`, row 2).
