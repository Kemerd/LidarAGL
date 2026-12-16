#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
=======================================================================================================================
 gen_gy_pcm5102.py - 1:1 model of the bought purple "GY-PCM5102" I2S DAC breakout for Nihil's board pipeline
=======================================================================================================================
 Interpreter: KiCad 10's bundled python (run via `nihil gate pcb gy_pcm5102 [place|reroute]`).
 Run:         nihil gate pcb gy_pcm5102

 Purpose
   Pipeline model of the bought GY-PCM5102 breakout (owner decision D-067) so the project's System and the wiring
   harness of interfaces/WIRING.md can attach to its pads. It is a model of an off-the-shelf module, NOT a board to
   fabricate or order.

 Sources (rows in CITATION.md; see NOTES.md beside this file for what each one settles and what stays unread)
   - [REF-015] Makerguides (secondary: community), uncredited GY-PCM5102 schematic (image-14): every part, value and
               net of this file; board photos image-12 / image-16 / image-17 / image-37 for placement.
   - [REF-005] TI PCM5102A datasheet SLAS859C: pin table (p5, PW package), Figure 33 typical application (p26),
               which gives the units the community drawing leaves off its "2.2" capacitors (2.2 uF charge pump,
               2.2 nF output shunt) and its "10" / "0.1" decoupling (uF).
   - [REF-016] mt32-pi wiki (secondary: community): H1L..H4L jumper functions.
   - [REF-017] HESTORE (secondary: distributor): 32 mm board length. Its 14 mm width disagrees with the photos'
               proportions (NOTES.md, BENCH B-MECH-02).
   - [REF-018] Microne ME6211 datasheet V30: SOT-23-5 "C" pinout (VIN 1, VSS 2, CE 3, NC 4, VOUT 5) of the
               regulator the community drawing names; the board's regulators are marked "LG33", a marking the
               datasheet does not list, so the part number is left open.
   - Owner's back photo drop-2026-12-09-204806-12bd5c.png (read only, never copied into the repository).

 Coordinates
   Board millimetres, front view, jack at the top: x right (0..17.0), y down (0..32.0). Every placed position below
   is read off Makerguides image-12 (front) or image-17 (back) at one scale, 32 mm / board length in pixels
   (0.1115 mm/px on image-12, 0.1026 mm/px on image-17); the same scale gives the 17.0 mm width.

 Reference designator block: 101..199 (second board of the future multi-board System; unique across all boards).
=======================================================================================================================
"""
from __future__ import annotations

import os
import sys

# ---- Windows console safety: UTF-8 output regardless of system code page
for _stream in (sys.stdout, sys.stderr):
    try:
        _stream.reconfigure(encoding="utf-8", errors="replace")  # type: ignore[attr-defined]
    except (AttributeError, ValueError):
        pass

# ---- resolve all paths from __file__, never from the current working directory
HERE = os.path.dirname(os.path.abspath(__file__))

import board_pipeline as bp  # noqa: E402  (injected onto sys.path by `nihil gate pcb`)

BOARD = "gy_pcm5102"
REV = "GY-PCM5102"

# =====================================================================================================================
#  Outline and pad grid (all derived from the photos at the 32 mm scale; see NOTES.md, BENCH B-MECH-02)
# =====================================================================================================================
BOARD_W_MM = 17.0           # photo width at the 32 mm scale (image-12: 152 px x 0.1115; image-17: 166 px x 0.1026)
BOARD_H_MM = 32.0           # [REF-017] length
PAD_PITCH = 2.64            # photo-derived pad pitch (left row 23.6 px, bottom row 23.8 px on image-12); 2.54 is NOT sourced
PAD_DIA = 1.80              # photo ring diameter (about 16 px on image-12)
PAD_DRILL = 1.00            # photo hole diameter (about 9 px on image-12)
LEFT_ROW_X = 1.37           # left 9-pad row centre line
LEFT_ROW_Y0 = 3.34          # top pad (LROUT, front silk "L")
BOTTOM_ROW_Y = 30.66        # bottom 6-pad row centre line
BOTTOM_ROW_X0 = 2.01        # left pad (SCK)

# ---- Stock KiCad footprints (installed with KiCad 10). Package sizes of the passives are photo estimates (NOTES.md).
FP_DAC = "Package_SO:TSSOP-20_4.4x6.5mm_P0.65mm"          # [REF-005] PW package (TSSOP-20)
FP_SOT23_5 = "Package_TO_SOT_SMD:SOT-23-5"
FP_C0402 = "Capacitor_SMD:C_0402_1005Metric"
FP_C0805 = "Capacitor_SMD:C_0805_2012Metric"
FP_R0402 = "Resistor_SMD:R_0402_1005Metric"
FP_LED0402 = "LED_SMD:LED_0402_1005Metric"
FP_RN4 = "Resistor_SMD:R_Array_Convex_4x0402"
FP_JP2 = "Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm"
FP_JP3 = "Jumper:SolderJumper-3_P1.3mm_Open_RoundedPad1.0x1.5mm"

# ---- Reusable pin tables
PINS_2 = [("1", "1", "passive"), ("2", "2", "passive")]
PINS_LED = [("1", "K", "passive"), ("2", "A", "passive")]           # KiCad: 1 = cathode, 2 = anode (LOOK-03)
PINS_JP3 = [("1", "HIGH", "passive"), ("2", "PIN", "passive"), ("3", "LOW", "passive")]


def _pcm5102a_pins() -> list[tuple[str, str, str]]:
    """
    PCM5102A, PW (TSSOP-20) pin table, numbers and names verbatim from [REF-005] p5 "Pin Functions".
    Types: P -> power_in, I -> input, O -> output, ground pins (type "-") -> power_in. LDOO and VNEG are the outputs
    of the chip's internal LDO and charge pump, so they are power_out; CAPP / CAPM are the flying-capacitor
    terminals (passive).
    """
    return [
        ("1", "CPVDD", "power_in"), ("2", "CAPP", "passive"), ("3", "CPGND", "power_in"), ("4", "CAPM", "passive"),
        ("5", "VNEG", "power_out"), ("6", "OUTL", "output"), ("7", "OUTR", "output"), ("8", "AVDD", "power_in"),
        ("9", "AGND", "power_in"), ("10", "DEMP", "input"), ("11", "FLT", "input"), ("12", "SCK", "input"),
        ("13", "BCK", "input"), ("14", "DIN", "input"), ("15", "LRCK", "input"), ("16", "FMT", "input"),
        ("17", "XSMT", "input"), ("18", "LDOO", "power_out"), ("19", "DGND", "power_in"), ("20", "DVDD", "power_in"),
    ]


def _ldo_pins() -> list[tuple[str, str, str]]:
    """'LG33' SOT-23-5 regulator, pinout as the community drawing gives it ([REF-015]) = ME6211 'C' [REF-018]."""
    return [("1", "VIN", "power_in"), ("2", "VSS", "power_in"), ("3", "CE", "input"),
            ("4", "NC", "no_connect"), ("5", "VOUT", "power_out")]


def _declare_custom_footprints(b: bp.Board) -> dict[str, str]:
    """
    The two pad rows and the 3.5 mm jack's land pattern, all read from the photos (NOTES.md). The jack is not
    identified by any source, so its pads carry numbers only and no nets (which contact each pad serves is unread).
    """
    if b is None:
        raise ValueError("_declare_custom_footprints: board instance must not be None")

    # ---- 9-pad left row (LROUT, AGND, ROUT, AGND, A3V3, FMT, XSMT, DEMP, FLT top to bottom), photo pitch
    left_pads = [
        {"num": str(i + 1), "kind": "thru_hole", "shape": "circle",
         "at": (0.0, round((i - 4) * PAD_PITCH, 4)), "size": (PAD_DIA, PAD_DIA), "drill": PAD_DRILL}
        for i in range(9)
    ]
    fp_left = b.custom_footprint(
        "GY_PCM5102_Row9", left_pads,
        descr="GY-PCM5102 9-pad row, 2.64 mm photo-derived pitch [REF-015] image-12, BENCH B-MECH-02",
        courtyard=(2.0, 8 * PAD_PITCH + 2.0), body=(1.9, 8 * PAD_PITCH + 1.9), attr="through_hole",
    )

    # ---- 6-pad bottom row (SCK, BCK, DIN, LRCK, GND, VIN left to right), photo pitch
    bottom_pads = [
        {"num": str(i + 1), "kind": "thru_hole", "shape": "circle",
         "at": (round((i - 2.5) * PAD_PITCH, 4), 0.0), "size": (PAD_DIA, PAD_DIA), "drill": PAD_DRILL}
        for i in range(6)
    ]
    fp_bottom = b.custom_footprint(
        "GY_PCM5102_Row6", bottom_pads,
        descr="GY-PCM5102 6-pad I2S / power row, 2.64 mm photo-derived pitch [REF-015] image-12, BENCH B-MECH-02",
        courtyard=(5 * PAD_PITCH + 2.0, 2.0), body=(5 * PAD_PITCH + 1.9, 1.9), attr="through_hole",
    )

    # ---- 3.5 mm jack: five SMD legs read off image-12 (pad centres relative to the footprint origin at board
    #      (11.25, 5.55)). The top legs are moved down to y = 1.45 on the board so their copper keeps the 0.30 mm
    #      edge clearance; on the photo they reach the edge. The courtyard stops 1.5 mm past the right edge, the
    #      gate's limit; the photo's barrel overhangs about 2.1 mm (NOTES.md).
    jack_pads = [
        {"num": "1", "kind": "smd", "shape": "rect", "at": (-3.89, -4.10), "size": (1.2, 2.2)},
        {"num": "2", "kind": "smd", "shape": "rect", "at": (3.64, -4.10), "size": (1.2, 2.2)},
        {"num": "3", "kind": "smd", "shape": "rect", "at": (-5.98, 4.05), "size": (1.1, 2.0)},
        {"num": "4", "kind": "smd", "shape": "rect", "at": (0.01, 4.15), "size": (1.1, 2.0)},
        {"num": "5", "kind": "smd", "shape": "rect", "at": (4.19, 4.15), "size": (1.1, 2.0)},
    ]
    fp_jack = b.custom_footprint(
        "GY_PCM5102_Jack3p5_5leg", jack_pads,
        descr="3.5 mm SMD jack of the GY-PCM5102, five legs as photographed [REF-015] image-12; maker and part unread",
        courtyard=(14.5, 10.7), body=(14.5, 8.9), attr="smd",
    )
    return {"left": fp_left, "bottom": fp_bottom, "jack": fp_jack}


# ---- The bottom pad row's nets a system may join to its own nets (a harness conductor carries ONE net, so a pad wired
#      to another board's pad must carry that board's net name; SYSTEM.md section 1). Nothing else of the board joins.
JOINABLE_NETS = ("SCK_IN", "BCK_IN", "DIN_IN", "LRCK_IN", "VIN")


def build(out_dir: str | None = None, join: dict[str, str] | None = None) -> bp.Board:
    """
    Construct and return the GY-PCM5102 Board declaration. No system-wide declarations (environment, stress,
    harnesses, scenarios), so it can be added to a multi-board System with System.add().

    join  {pad-row net: system net}: how a system wires the bottom pad row (J102) into its own nets, e.g.
          {"BCK_IN": "GP5", "VIN": "3V3"} for interfaces/WIRING.md section 2. Only JOINABLE_NETS may be joined; the
          whole net is renamed on every part it touches. None or {} (the standalone board) changes nothing.
    """
    target_dir = HERE if out_dir is None else str(out_dir)
    if not target_dir.strip():
        raise ValueError("build: out_dir must be a non-empty path string")

    # ---- the join table, checked before anything is declared: a typo must stop the run, not leave a pad unjoined
    join = dict(join or {})
    for src_net, dst_net in join.items():
        if src_net not in JOINABLE_NETS:
            raise ValueError(f"build: join key {src_net!r} is not a pad-row net of J102 ({', '.join(JOINABLE_NETS)})")
        if not isinstance(dst_net, str) or not dst_net.strip():
            raise ValueError(f"build: join[{src_net!r}] must name a net, got {dst_net!r}")

    def joined(net: str) -> str:
        """The net a pad-row net is declared on: the system's name when joined, else the board's own."""
        return join.get(net, net)

    b = bp.Board(
        BOARD,
        "GY-PCM5102 I2S DAC breakout 1:1 model of bought module",
        REV,
        target_dir,
        layers=2,               # the real module's layer count is not published; copper is Nihil's (NOTES.md)
        thickness=1.6,          # pipeline default; real thickness not measured (BENCH B-MECH-02)
        router="negotiated",
        company="Bought module model (not to order)",
    )

    # ---- Rectangular outline, square corners as photographed
    b.outline([(0.0, 0.0), (BOARD_W_MM, 0.0), (BOARD_W_MM, BOARD_H_MM), (0.0, BOARD_H_MM)])

    fps = _declare_custom_footprints(b)

    # =================================================================================================================
    #  Stage I2S_IN: 6-pad input row, 4 x 22R series array, SCK-to-GND solder jumper [REF-015] image-14
    # =================================================================================================================
    j102_pins = [("1", "SCK", "passive"), ("2", "BCK", "passive"), ("3", "DIN", "passive"),
                 ("4", "LRCK", "passive"), ("5", "GND", "passive"), ("6", "VIN", "passive")]
    b.part("J102", "I2S_PWR_6P", "PCB-PADS-6", fps["bottom"], j102_pins,
           {"1": joined("SCK_IN"), "2": joined("BCK_IN"), "3": joined("DIN_IN"), "4": joined("LRCK_IN"), "5": "GND", "6": joined("VIN")},
           height_mm=0.1, in_bom=False, note="Bottom pad row SCK, BCK, DIN, LCK, GND, VIN [REF-015] image-12/-14")
    rn_pins = [(str(n), str(n), "passive") for n in range(1, 9)]
    b.part("RN101", "4x22R", "ARRAY-4x0402-22R", FP_RN4, rn_pins,
           {"1": joined("SCK_IN"), "8": "SCK", "2": joined("BCK_IN"), "7": "BCK", "3": joined("DIN_IN"), "6": "DIN", "4": joined("LRCK_IN"), "5": "LRCK"},
           height_mm=0.35, note="Four 22R series resistors, array marked 220 in photo [REF-015] image-14")
    b.part("JP101", "SCK-GND (open)", "SOLDER-JUMPER-2", FP_JP2, PINS_2, {"1": "SCK", "2": "GND"},
           height_mm=0.05, in_bom=False,
           note="Solder jumper SCK to GND on the chip side of the 22R [REF-015] image-14/-16; drawn open, state on the fitted unit unread")

    # =================================================================================================================
    #  Stage DAC: PCM5102A with LDOO / DVDD decoupling and the charge-pump capacitors [REF-015] image-14, [REF-005]
    # =================================================================================================================
    b.part("U101", "PCM5102A", "PCM5102APWR", FP_DAC, _pcm5102a_pins(),
           {"1": "D3V3", "2": "CAPP", "3": "GND", "4": "CAPM", "5": "VNEG", "6": "OUTL", "7": "OUTR",
            "8": "A3V3", "9": "GND", "10": "DEMP", "11": "FLT", "12": "SCK", "13": "BCK", "14": "DIN",
            "15": "LRCK", "16": "FMT", "17": "XSMT", "18": "LDOO", "19": "GND", "20": "D3V3"},
           height_mm=1.2, note="Top mark PCM5102A / BB 28T / CK20G4 in photo; PW TSSOP-20 [REF-005] p5")
    b.part("C107", "10uF", "0402-10uF", FP_C0402, PINS_2, {"1": "LDOO", "2": "GND"}, height_mm=0.5, note="LDOO decoupling '10' [REF-015], uF per [REF-005] Fig. 33")
    b.part("C108", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": "LDOO", "2": "GND"}, height_mm=0.5, note="LDOO decoupling '0.1' [REF-015], uF per [REF-005] Fig. 33")
    b.part("C109", "10uF", "0402-10uF", FP_C0402, PINS_2, {"1": "D3V3", "2": "GND"}, height_mm=0.5, note="DVDD / CPVDD decoupling '10' [REF-015], uF per [REF-005] Fig. 33")
    b.part("C110", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": "D3V3", "2": "GND"}, height_mm=0.5, note="DVDD / CPVDD decoupling '0.1' [REF-015], uF per [REF-005] Fig. 33")
    b.part("C111", "2.2uF", "0402-2.2uF", FP_C0402, PINS_2, {"1": "CAPP", "2": "CAPM"}, height_mm=0.5, note="Charge-pump flying cap '2.2' [REF-015], 2.2 uF per [REF-005] Fig. 33")
    b.part("C112", "2.2uF", "0402-2.2uF", FP_C0402, PINS_2, {"1": "VNEG", "2": "GND"}, height_mm=0.5, note="VNEG cap '2.2' [REF-015], 2.2 uF per [REF-005] Fig. 33")

    # =================================================================================================================
    #  Stage REG_A: analog 3.3 V regulator 'LG33' (VIN -> A3V3), its caps, the power LED and its 1k [REF-015]
    # =================================================================================================================
    b.part("U102", "LG33 (A3V3)", "LG33-SOT23-5", FP_SOT23_5, _ldo_pins(),
           {"1": joined("VIN"), "2": "GND", "3": joined("VIN"), "5": "A3V3"}, height_mm=1.45,
           note="Marked LG33; drawing names ME6211C33M5G [REF-015], marking not in [REF-018]: part number open")
    b.part("C101", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": joined("VIN"), "2": "GND"}, height_mm=0.5, note="A-LDO input '0.1' [REF-015]")
    b.part("C102", "10uF", "0805-10uF", FP_C0805, PINS_2, {"1": "A3V3", "2": "GND"}, height_mm=1.25, note="A-LDO output '10' [REF-015]; the larger cap above the left LG33")
    b.part("C103", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": "A3V3", "2": "GND"}, height_mm=0.5, note="A-LDO output '0.1' [REF-015]")
    b.part("R103", "1k", "0402-1K", FP_R0402, PINS_2, {"1": "A3V3", "2": "LED_A"}, height_mm=0.35, note="LED resistor '1K' [REF-015], marked 102 in photo")
    b.part("D101", "LED", "0402-LED", FP_LED0402, PINS_LED, {"1": "GND", "2": "LED_A"}, height_mm=0.5, note="Power LED on A3V3 [REF-015]; colour unread")

    # =================================================================================================================
    #  Stage REG_D: digital 3.3 V regulator 'LG33' (VIN -> D3V3) and its caps [REF-015]
    # =================================================================================================================
    b.part("U103", "LG33 (D3V3)", "LG33-SOT23-5", FP_SOT23_5, _ldo_pins(),
           {"1": joined("VIN"), "2": "GND", "3": joined("VIN"), "5": "D3V3"}, height_mm=1.45,
           note="Marked LG33; drawing names ME6211C33M5G [REF-015], marking not in [REF-018]: part number open")
    b.part("C104", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": joined("VIN"), "2": "GND"}, height_mm=0.5, note="D-LDO input '0.1' [REF-015]")
    b.part("C105", "10uF", "0805-10uF", FP_C0805, PINS_2, {"1": "D3V3", "2": "GND"}, height_mm=1.25, note="D-LDO output '10' [REF-015]; the larger cap above the right LG33")
    b.part("C106", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": "D3V3", "2": "GND"}, height_mm=0.5, note="D-LDO output '0.1' [REF-015]")

    # =================================================================================================================
    #  Stage OUT: 470R + 2.2 nF output filters and the 3.5 mm jack [REF-015] image-14, [REF-005] Fig. 33
    # =================================================================================================================
    b.part("R101", "470R", "0402-470R", FP_R0402, PINS_2, {"1": "OUTL", "2": "LOUT"}, height_mm=0.35, note="Left output series '470' [REF-015], marked 471 in photo")
    b.part("R102", "470R", "0402-470R", FP_R0402, PINS_2, {"1": "OUTR", "2": "ROUT"}, height_mm=0.35, note="Right output series '470' [REF-015], marked 471 in photo")
    b.part("C113", "2.2nF", "0402-2.2nF", FP_C0402, PINS_2, {"1": "LOUT", "2": "GND"}, height_mm=0.5, note="Left output shunt '2.2' [REF-015], 2.2 nF per [REF-005] Fig. 33")
    b.part("C114", "2.2nF", "0402-2.2nF", FP_C0402, PINS_2, {"1": "ROUT", "2": "GND"}, height_mm=0.5, note="Right output shunt '2.2' [REF-015], 2.2 nF per [REF-005] Fig. 33")
    jack_pins = [(str(n), str(n), "passive") for n in range(1, 6)]
    b.part("J103", "3.5mm jack", "JACK-3.5-SMD-5LEG", fps["jack"], jack_pins, {},
           height_mm=5.0, note="LINE OUT jack; L/R/G per [REF-015] but which leg is which is unread, so no leg carries a net (NOTES.md)")

    # =================================================================================================================
    #  Stage CFG: function jumpers H1L..H4L on the back, open three-pad (HIGH = D3V3, LOW = GND) [REF-015] [REF-016]
    # =================================================================================================================
    b.part("JP102", "H1L FLT (open)", "SOLDER-JUMPER-3", FP_JP3, PINS_JP3, {"1": "D3V3", "2": "FLT", "3": "GND"}, height_mm=0.05, in_bom=False, note="H1L sets FLT [REF-015] [REF-016]; state on the fitted unit: BENCH B-DAC-01")
    b.part("JP103", "H2L DEMP (open)", "SOLDER-JUMPER-3", FP_JP3, PINS_JP3, {"1": "D3V3", "2": "DEMP", "3": "GND"}, height_mm=0.05, in_bom=False, note="H2L sets DEMP [REF-015] [REF-016]; state: BENCH B-DAC-01")
    b.part("JP104", "H3L XSMT (open)", "SOLDER-JUMPER-3", FP_JP3, PINS_JP3, {"1": "D3V3", "2": "XSMT", "3": "GND"}, height_mm=0.05, in_bom=False, note="H3L sets XSMT [REF-015] [REF-016]; state: BENCH B-DAC-01")
    b.part("JP105", "H4L FMT (open)", "SOLDER-JUMPER-3", FP_JP3, PINS_JP3, {"1": "D3V3", "2": "FMT", "3": "GND"}, height_mm=0.05, in_bom=False, note="H4L sets FMT [REF-015] [REF-016]; state: BENCH B-DAC-01")

    # =================================================================================================================
    #  Stage HDR: the 9-pad left row [REF-015] image-14 "PCB" header, front silk L G R G . 4 3 2 1
    # =================================================================================================================
    j101_pins = [("1", "LROUT", "passive"), ("2", "AGND", "passive"), ("3", "ROUT", "passive"), ("4", "AGND", "passive"),
                 ("5", "A3V3", "passive"), ("6", "FMT", "passive"), ("7", "XSMT", "passive"), ("8", "DEMP", "passive"),
                 ("9", "FLT", "passive")]
    b.part("J101", "LINE_FUNC_9P", "PCB-PADS-9", fps["left"], j101_pins,
           {"1": "LOUT", "2": "GND", "3": "ROUT", "4": "GND", "5": "A3V3", "6": "FMT", "7": "XSMT", "8": "DEMP", "9": "FLT"},
           height_mm=0.1, in_bom=False, note="Left pad row LROUT..FLT (back silk), front silk L G R G . 4 3 2 1 [REF-015]")

    # =================================================================================================================
    #  Placement (front view, jack at top). Each line: photo position at the 32 mm scale, then the reason.
    # =================================================================================================================
    # ---- Pad rows: on the photo's ring centres
    b.place("J101", LEFT_ROW_X, round(LEFT_ROW_Y0 + 4 * PAD_PITCH, 4), 0.0, "top")     # pads y 3.34 .. 24.46
    b.place("J102", round(BOTTOM_ROW_X0 + 2.5 * PAD_PITCH, 4), BOTTOM_ROW_Y, 0.0, "top")  # pads x 2.01 .. 15.21

    # ---- Jack at the top, barrel out of the right edge (image-12 front)
    b.place("J103", 11.25, 5.55, 0.0, "top")

    # ---- PCM5102A centred under the jack, pin rows top / bottom, pin 1 (dot) at top-right as photographed
    #      (rot 270 puts pins 1..10 along the top right-to-left and 11..20 along the bottom left-to-right)
    b.place("U101", 9.87, 19.18, 270.0, "top")

    # ---- The two LG33 regulators left and right of the chip, 3 legs down as photographed; which one feeds A3V3 is
    #      not readable: the left one is taken as analog (it sits beside the A3V3 pad and the AVDD side of the chip)
    b.place("U102", 4.29, 20.01, 90.0, "top")
    b.place("U103", 15.30, 20.01, 90.0, "top")     # 0.14 mm in from the photo's 15.44 for 0.30 mm copper-to-edge

    # ---- Per regulator: the larger cap above it (output 10 uF), a small cap between (output 0.1 uF), a small cap
    #      below it (input 0.1 uF); right column 0.24 mm in from the photo for copper-to-edge
    b.place("C102", 4.29, 15.00, 0.0, "top")
    b.place("C103", 4.29, 16.67, 0.0, "top")
    b.place("C101", 4.29, 23.08, 0.0, "top")
    b.place("C105", 15.20, 15.00, 0.0, "top")
    b.place("C106", 15.20, 16.67, 0.0, "top")
    b.place("C104", 15.20, 23.08, 0.0, "top")

    # ---- Row between jack and chip, left to right as photographed: cap, 471, 471, three caps, 102, LED
    #      (vertical parts). Output shunts beside the 470R, charge-pump caps over pins 2..5.
    b.place("C113", 4.99, 12.21, 90.0, "top")
    b.place("R101", 6.38, 12.21, 90.0, "top")
    b.place("R102", 7.92, 12.21, 90.0, "top")
    b.place("C114", 9.17, 12.21, 90.0, "top")
    b.place("C112", 11.54, 12.21, 90.0, "top")
    b.place("C111", 13.07, 12.21, 90.0, "top")
    b.place("R103", 14.75, 12.21, 90.0, "top")
    b.place("D101", 16.20, 12.21, 90.0, "top")    # 0.22 mm in from the photo's 16.42 for copper-to-edge

    # ---- Below the chip: the 22R array, then four caps (LDOO 10u / 0.1u under pin 18, DVDD 0.1u / 10u under pin 20)
    b.place("RN101", 8.06, 25.31, 0.0, "top")
    b.place("C107", 10.84, 25.31, 90.0, "top")
    b.place("C108", 12.10, 25.31, 90.0, "top")
    b.place("C110", 13.49, 25.31, 90.0, "top")
    b.place("C109", 15.02, 25.31, 90.0, "top")

    # ---- SCK solder jumper beside the SCK silk, bottom-left (image-16 highlights it)
    b.place("JP101", 3.18, 26.84, 0.0, "top")

    # ---- Back: H2L / H1L upper pair and H4L / H3L lower pair (image-17), three pads along the long edge
    #      (photo rows at y 20.10 and 24.00 are 3.9 mm apart; the stock footprint's courtyard is 4.6 mm long, so the
    #      rows are spread 0.4 / 0.35 mm about the same centre to 4.7 mm apart)
    b.place("JP103", 7.68, 19.70, 90.0, "bottom")   # H2L
    b.place("JP102", 7.68, 24.40, 90.0, "bottom")   # H1L
    b.place("JP105", 10.96, 19.70, 90.0, "bottom")  # H4L
    b.place("JP104", 10.96, 24.40, 90.0, "bottom")  # H3L

    # =================================================================================================================
    #  Ground: one GND net in the drawing (AGND, DGND and CPGND all on it); poured on the back
    # =================================================================================================================
    #      Solid pad connection: J101's GND pads sit on the left edge between 2.64 mm-pitch neighbours, and once the
    #      LOUT / ROUT tracks leave the pads beside them on B.Cu a thermal relief there keeps one spoke of the two DRC
    #      asks for (starved_thermal, gate run 2026-12-16). A solid join is what a bought breakout's pad does anyway.
    b.pour("GND", ("B.Cu",), inset=0.35, priority=0, connect="solid")

    # ---- I2S net class: the stock 4 x 0402 convex array has 0.15 mm between its own pads, under the 0.20 mm default
    #      net-class clearance; 0.15 mm is the board's DRC floor (JLC_RULES clearance, above JLCPCB's published 0.127 mm
    #      minimum), so these eight nets take it. No rule of the board is lowered.
    #      A pad-row net a system joins takes its system name here too; one joined to GND (the SCK strap of
    #      interfaces/WIRING.md) is ground, not an I2S line, and leaves the class.
    i2s_nets = [joined(x) for x in ("SCK_IN", "BCK_IN", "DIN_IN", "LRCK_IN")] + ["SCK", "BCK", "DIN", "LRCK"]
    b.netclass("I2S", track=0.15, clearance=0.15, via=0.6, drill=0.3,
               nets=[x for x in i2s_nets if x != "GND"])

    return b


if __name__ == "__main__":
    raise SystemExit(build().run())
