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

 Circuit models (card H4; pipeline step 2 and the post-route gate of step 12)
   The two 3.3 V regulators carry the ME6211C33 model (the part [REF-015] names, numbers from its maker datasheet
   [REF-018]). Every resistor, capacitor, the LED and the two pad rows carry a model whose value is [REF-015]'s and
   whose rating follows D-086 (the owner, 2026-12-17: nobody publishes a BOM for this module, so the weakest rating a
   major maker's catalog offers for the value and package; see _D086 below, [REF-026]..[REF-030]). The PCM5102A has no
   model kind in the engine: its supply pins are drawn as two loads on D3V3 / A3V3
   from its own current table ([REF-005] p9-10), declared in declare_circuit_world() below with the ambient, the VIN
   supply and the scenarios, because those are system-wide (System.add() refuses them on a member board) and the
   LidarAGL system (pcb/lidaragl_box) imports build() alone. Parts left without a model, and the source each one lacks,
   are listed in NOTES.md ("Circuit models").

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


# =====================================================================================================================
#  D-086 ratings. Nobody publishes a BOM for the GY-PCM5102 (searched), so the owner's rule D-086 ("idk look online")
#  applies: a published rating for the exact part wins, otherwise the WEAKEST rating a major maker's catalog offers for
#  that value and package (worst case), cited to the table read. The packages are the photo estimates above. A
#  derating failure that follows is a finding about the module: the numbers are never raised to pass.
# =====================================================================================================================
_D086 = "D-086 assumption: weakest catalog rating, unmarked part"

# ---- Capacitors: the lowest rated voltage the Yageo CC general-purpose Class 2 catalog sells the value and size at,
#      read in its X5R tables [REF-027] (V.32, 4 V to 50 V) and X7R tables [REF-028] (V.29, 6.3 V to 250 V). The
#      dielectric is the one that table offers at that voltage (X5R wherever X5R reaches it; both are ceramic, so DER-01
#      derates either at 50 %).
_C_0402_100N = ("X5R", 6.3, "[REF-027] Yageo CC X5R V.32 p5 Table 4: 0402 100 nF from 6.3 V (no 4 V); [REF-028] Yageo "
                            "CC X7R V.29 p4 Table 2: 0402 100 nF from 6.3 V as well")
_C_0402_10U = ("X5R", 4.0, "[REF-027] Yageo CC X5R V.32 p5 Table 4: 0402 10 uF from 4 V; [REF-028] Yageo CC X7R V.29 p4 "
                           "Table 2 offers no 0402 10 uF")
_C_0402_2U2 = ("X5R", 4.0, "[REF-027] Yageo CC X5R V.32 p5 Table 4: 0402 2.2 uF from 4 V; [REF-028] Yageo CC X7R V.29 "
                           "p4 Table 2: from 6.3 V")
_C_0805_10U = ("X5R", 6.3, "[REF-027] Yageo CC X5R V.32 p6 Table 6: 0805 10 uF from 6.3 V (no 4 V); [REF-028] Yageo CC "
                           "X7R V.29 begins at 6.3 V")
_C_0402_2N2 = ("X7R", 6.3, "[REF-028] Yageo CC X7R V.29 p4 Table 2: 0402 2.2 nF from 6.3 V; [REF-027] Yageo CC X5R V.32 "
                           "p4 Table 2 offers no 0402 2.2 nF")


def _cap_d086(c_f: float, printed: str, rating: tuple[str, float, str]) -> dict:
    """A ceramic capacitor's model: the value [REF-015] prints, the D-086 weakest-catalog rating (dielectric, v_rated,
    table). Tolerance, ESR and the DC-bias curve belong to a part number nobody publishes, so they are absent."""
    dielectric, v_rated, table = rating
    if not (c_f > 0.0 and v_rated > 0.0 and dielectric):
        raise ValueError(f"_cap_d086: c {c_f}, rating {rating!r} out of range")
    return {"kind": "C", "c": c_f, "v_rated": v_rated, "dielectric": dielectric,
            "src": f"[REF-015] value '{printed}' (units per [REF-005] Fig. 33); v_rated {v_rated:g} V {dielectric}: "
                   f"{table}; {_D086}; tol, esr and dc_bias absent (no part number)"}


# ---- Resistors: Yageo RC_L [REF-026] V.14 p5 Table 2, power rated at 70 degC (p7; the 40 degC ambient of D-040 is
#      under it): RC0402 1/16 W, the lower of the two 0402 ratings it sells (1/16 W and 1/8 W).
_R_0402_P_W = 1.0 / 16.0


def _res_d086(r_ohm: float, printed: str) -> dict:
    """An 0402 resistor's model: the value [REF-015] prints, the D-086 weakest-catalog power rating. Tolerance and
    tempco belong to a part number nobody publishes, so they are absent (not swept)."""
    if not r_ohm > 0.0:
        raise ValueError(f"_res_d086: r {r_ohm} out of range")
    return {"kind": "R", "r": r_ohm, "p_rated_w": _R_0402_P_W,
            "src": f"[REF-015] value '{printed}'; p_rated_w 1/16 W: [REF-026] Yageo RC_L V.14 p5 Table 2 RC0402 1/16 W "
                   f"(the lower of 1/16 and 1/8 W) at 70 C; {_D086}; tol and tempco absent (no part number)"}


# ---- The two pad rows take 2.54 mm pin headers (the module is sold with them loose; the photo pitch is 2.64 mm, see
#      above). Amphenol BergStik 2.54 mm [REF-030] p2 Electrical Performance: 3 A continuous, 2 A DC max per contact
#      for a fully energized connector; the weaker figure is the rating. No pairs: a pad's far side is the harness
#      (NETLIST_SCHEMA section 9) or the scenario's source, so the contact current is judged where a conductor lands.
_HEADER_2P54 = {
    "kind": "connector", "i_rated_a": 2.0,
    "src": "[REF-030] Amphenol BergStik 2.54 mm pin headers p2 Electrical Performance: 3 A continuous, 2 A DC max per "
           f"contact fully energized (the weaker used); {_D086}; r_contact absent (not printed)",
}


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
    """
    'LG33' SOT-23-5 regulator, pinout as the community drawing gives it ([REF-015]) = ME6211 'C' [REF-018]. Its circuit
    model, abs-max windows and thermal block are _ME6211C33_MODEL / _ME6211_ABS_MAX / _ME6211_THERMAL below build().
    """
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
           height_mm=0.1, in_bom=False, note="Bottom pad row SCK, BCK, DIN, LCK, GND, VIN [REF-015] image-12/-14",
           model=dict(_HEADER_2P54))
    # ---- RN101 stays unmodelled: the engine's resistor kind "R" has two terminals and no array kind exists, so the
    #      four 22R elements cannot be declared on the one 8-pin part. Its D-086 rating is recorded for when they can:
    #      Yageo YC/TC array tables were not read; NOTES.md "D-086 ratings" lists it as open.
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
    # ---- U101 has no simulator model (no DAC kind in the engine, NETLIST_SCHEMA section 3.1). Its supply current is
    #      the load LOAD_DVDD of declare_circuit_world(), which `heats` U101, so the chip's dissipation lands in its
    #      thermal block: [REF-005] section 8.4 (PW, 20 pins) RthJA 91.2 K/W, RthJC(top) 25.3 K/W; section 8.1 / 8.3
    #      operating junction -40..130 degC. margin_c 20 K: D-046 (junctions 20 K below their maximum at the hottest
    #      ambient). Supply-pin windows: section 8.1 AVDD, CPVDD, DVDD -0.3..3.9 V.
    b.part("U101", "PCM5102A", "PCM5102APWR", FP_DAC, _pcm5102a_pins(),
           {"1": "D3V3", "2": "CAPP", "3": "GND", "4": "CAPM", "5": "VNEG", "6": "OUTL", "7": "OUTR",
            "8": "A3V3", "9": "GND", "10": "DEMP", "11": "FLT", "12": "SCK", "13": "BCK", "14": "DIN",
            "15": "LRCK", "16": "FMT", "17": "XSMT", "18": "LDOO", "19": "GND", "20": "D3V3"},
           height_mm=1.2, note="Top mark PCM5102A / BB 28T / CK20G4 in photo; PW TSSOP-20 [REF-005] p5",
           # supply pins: section 8.1 AVDD, CPVDD, DVDD -0.3..3.9 V; digital inputs: section 8.1 "Digital input voltage,
           # DVDD at 3.3 V" -0.3..3.9 V (the post-route gate judges every input once the copper makes its net modelled)
           abs_max_v={"CPVDD": {"min": -0.3, "max": 3.9}, "AVDD": {"min": -0.3, "max": 3.9},
                      "DVDD": {"min": -0.3, "max": 3.9},
                      **{p: {"min": -0.3, "max": 3.9} for p in ("DEMP", "FLT", "SCK", "BCK", "DIN", "LRCK", "FMT", "XSMT")}},
           thermal={"tj_max_c": 130.0, "rth_ja_k_per_w": 91.2, "rth_jc_k_per_w": 25.3, "margin_c": 20.0,
                    "src": "[REF-005] TI SLAS859C section 8.4 Thermal Information (PW 20 pins): RthJA 91.2, RthJC(top) "
                           "25.3 K/W; section 8.3 operating junction -40..130 C; margin_c 20 K per D-046; pad_mm2 and "
                           "c_j_per_k absent (not in the datasheet)"})
    b.part("C107", "10uF", "0402-10uF", FP_C0402, PINS_2, {"1": "LDOO", "2": "GND"}, height_mm=0.5, note="LDOO decoupling '10' [REF-015], uF per [REF-005] Fig. 33",
           model=_cap_d086(10e-6, "10", _C_0402_10U))
    b.part("C108", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": "LDOO", "2": "GND"}, height_mm=0.5, note="LDOO decoupling '0.1' [REF-015], uF per [REF-005] Fig. 33",
           model=_cap_d086(100e-9, "0.1", _C_0402_100N))
    b.part("C109", "10uF", "0402-10uF", FP_C0402, PINS_2, {"1": "D3V3", "2": "GND"}, height_mm=0.5, note="DVDD / CPVDD decoupling '10' [REF-015], uF per [REF-005] Fig. 33",
           model=_cap_d086(10e-6, "10", _C_0402_10U))
    b.part("C110", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": "D3V3", "2": "GND"}, height_mm=0.5, note="DVDD / CPVDD decoupling '0.1' [REF-015], uF per [REF-005] Fig. 33",
           model=_cap_d086(100e-9, "0.1", _C_0402_100N))
    b.part("C111", "2.2uF", "0402-2.2uF", FP_C0402, PINS_2, {"1": "CAPP", "2": "CAPM"}, height_mm=0.5, note="Charge-pump flying cap '2.2' [REF-015], 2.2 uF per [REF-005] Fig. 33",
           model=_cap_d086(2.2e-6, "2.2", _C_0402_2U2))
    b.part("C112", "2.2uF", "0402-2.2uF", FP_C0402, PINS_2, {"1": "VNEG", "2": "GND"}, height_mm=0.5, note="VNEG cap '2.2' [REF-015], 2.2 uF per [REF-005] Fig. 33",
           model=_cap_d086(2.2e-6, "2.2", _C_0402_2U2))

    # =================================================================================================================
    #  Stage REG_A: analog 3.3 V regulator 'LG33' (VIN -> A3V3), its caps, the power LED and its 1k [REF-015]
    # =================================================================================================================
    b.part("U102", "LG33 (A3V3)", "LG33-SOT23-5", FP_SOT23_5, _ldo_pins(),
           {"1": joined("VIN"), "2": "GND", "3": joined("VIN"), "5": "A3V3"}, height_mm=1.45,
           note="Marked LG33; drawing names ME6211C33M5G [REF-015], marking not in [REF-018]: part number open",
           abs_max_v=_ME6211_ABS_MAX, model=dict(_ME6211C33_MODEL), thermal=dict(_ME6211_THERMAL))
    b.part("C101", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": joined("VIN"), "2": "GND"}, height_mm=0.5, note="A-LDO input '0.1' [REF-015]",
           model=_cap_d086(100e-9, "0.1", _C_0402_100N))
    b.part("C102", "10uF", "0805-10uF", FP_C0805, PINS_2, {"1": "A3V3", "2": "GND"}, height_mm=1.25, note="A-LDO output '10' [REF-015]; the larger cap above the left LG33",
           model=_cap_d086(10e-6, "10", _C_0805_10U))
    b.part("C103", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": "A3V3", "2": "GND"}, height_mm=0.5, note="A-LDO output '0.1' [REF-015]",
           model=_cap_d086(100e-9, "0.1", _C_0402_100N))
    # ---- R103: the resistance is the drawing's "1K" (photo marking "102"); its power rating is D-086's weakest 0402
    b.part("R103", "1k", "0402-1K", FP_R0402, PINS_2, {"1": "A3V3", "2": "LED_A"}, height_mm=0.35, note="LED resistor '1K' [REF-015], marked 102 in photo",
           model=_res_d086(1000.0, "1K"))
    # ---- D101: colour and part unread, so D-086 takes the weakest 0402 LED of the Kingbright APHHS1005 sheets read
    #      [REF-029]: APHHS1005ZGC (green InGaN), DC forward current 25 mA at 25 C (p2), derated on its p3 curve to
    #      20 mA at the 40 C top of the D-040 window (the curve crosses the 40 C / 20 mA grid point); the other seven
    #      sheets give 30 mA (and APHHS1005LZGCK-V 25 mA, VF rated at 2 mA only). vf_v / if_a: VF 3.3 V typ at 20 mA
    #      (p2). n and rs fitted to the p3 forward curve, read at 2.80 V / 4.2 mA and 3.00 V / 10 mA, with the p2 row
    #      3.3 V / 20 mA (Vt = kT/q at 25 C = 25.69 mV):
    #        nVt = solution of  0.20 = nVt ln(10/4.2) + 5.8 mA rs  and  0.30 = nVt ln(20/10) + 10 mA rs
    #        rs  = 26.13 ohm,  n = 0.05586 / 0.02569 = 2.174
    #      check against points the fit did not use: 2.62 V at 0.8 mA (curve ~2.6 V), 3.44 V at 25 mA (curve end 3.45 V).
    #      Curve reading error about +-0.02 V / +-0.5 mA. On A3V3 through R103 it carries about 0.7 mA.
    b.part("D101", "LED", "0402-LED", FP_LED0402, PINS_LED, {"1": "GND", "2": "LED_A"}, height_mm=0.5, note="Power LED on A3V3 [REF-015]; colour unread",
           model={"kind": "led", "vf_v": 3.3, "if_a": 0.020, "n": 2.174, "rs": 26.13, "i_max_a": 0.020, "color": "green",
                  "src": "[REF-029] Kingbright APHHS1005ZGC V.11B p2: VF 3.3 V typ at 20 mA, IF 25 mA DC at 25 C; p3 "
                         "derating curve 20 mA at 40 C (D-040 ambient top, used as i_max_a); n 2.174 and rs 26.13 ohm "
                         "fitted to the p3 forward curve (2.80 V / 4.2 mA, 3.00 V / 10 mA) and the p2 row; the lowest "
                         f"DC current of the eight APHHS1005 (0402) sheets read; {_D086} (colour unread)"})

    # =================================================================================================================
    #  Stage REG_D: digital 3.3 V regulator 'LG33' (VIN -> D3V3) and its caps [REF-015]
    # =================================================================================================================
    b.part("U103", "LG33 (D3V3)", "LG33-SOT23-5", FP_SOT23_5, _ldo_pins(),
           {"1": joined("VIN"), "2": "GND", "3": joined("VIN"), "5": "D3V3"}, height_mm=1.45,
           note="Marked LG33; drawing names ME6211C33M5G [REF-015], marking not in [REF-018]: part number open",
           abs_max_v=_ME6211_ABS_MAX, model=dict(_ME6211C33_MODEL), thermal=dict(_ME6211_THERMAL))
    b.part("C104", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": joined("VIN"), "2": "GND"}, height_mm=0.5, note="D-LDO input '0.1' [REF-015]",
           model=_cap_d086(100e-9, "0.1", _C_0402_100N))
    b.part("C105", "10uF", "0805-10uF", FP_C0805, PINS_2, {"1": "D3V3", "2": "GND"}, height_mm=1.25, note="D-LDO output '10' [REF-015]; the larger cap above the right LG33",
           model=_cap_d086(10e-6, "10", _C_0805_10U))
    b.part("C106", "0.1uF", "0402-100nF", FP_C0402, PINS_2, {"1": "D3V3", "2": "GND"}, height_mm=0.5, note="D-LDO output '0.1' [REF-015]",
           model=_cap_d086(100e-9, "0.1", _C_0402_100N))

    # =================================================================================================================
    #  Stage OUT: 470R + 2.2 nF output filters and the 3.5 mm jack [REF-015] image-14, [REF-005] Fig. 33
    # =================================================================================================================
    b.part("R101", "470R", "0402-470R", FP_R0402, PINS_2, {"1": "OUTL", "2": "LOUT"}, height_mm=0.35, note="Left output series '470' [REF-015], marked 471 in photo",
           model=_res_d086(470.0, "470"))
    b.part("R102", "470R", "0402-470R", FP_R0402, PINS_2, {"1": "OUTR", "2": "ROUT"}, height_mm=0.35, note="Right output series '470' [REF-015], marked 471 in photo",
           model=_res_d086(470.0, "470"))
    b.part("C113", "2.2nF", "0402-2.2nF", FP_C0402, PINS_2, {"1": "LOUT", "2": "GND"}, height_mm=0.5, note="Left output shunt '2.2' [REF-015], 2.2 nF per [REF-005] Fig. 33",
           model=_cap_d086(2.2e-9, "2.2", _C_0402_2N2))
    b.part("C114", "2.2nF", "0402-2.2nF", FP_C0402, PINS_2, {"1": "ROUT", "2": "GND"}, height_mm=0.5, note="Right output shunt '2.2' [REF-015], 2.2 nF per [REF-005] Fig. 33",
           model=_cap_d086(2.2e-9, "2.2", _C_0402_2N2))
    # ---- J103 stays unmodelled: which leg is which is unread, so no leg carries a net and no contact current exists
    #      for a rating to judge (NOTES.md "D-086 ratings")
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
           height_mm=0.1, in_bom=False, note="Left pad row LROUT..FLT (back silk), front silk L G R G . 4 3 2 1 [REF-015]",
           model=dict(_HEADER_2P54))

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

    # =================================================================================================================
    #  Rail windows the circuit gate holds (STRESS-04). Board-local nets, so they stay valid inside a System.
    # =================================================================================================================
    # D3V3 feeds DVDD and CPVDD: [REF-005] section 8.3, 3.3 V DVDD 3.1 / 3.3 / 3.46 V and CPVDD 3.1 / 3.3 / 3.46 V.
    # A3V3 feeds AVDD: section 8.3, VCOM mode 3.0 / 3.3 / 3.46 V (the board ties no VREF, so VCOM mode).
    # settle_s 5 ms: the scenarios plug the supply in at 1 ms, and the PCM5102A releases its internal reset no sooner
    # than 4 ms after the I2S clocks start (section 11.4, Figure 41), which is no sooner than the rail itself, so a rail
    # inside its window from plug + 4 ms is inside it whenever the DAC can run.
    b.net_limits("D3V3", min=3.1, max=3.46, settle_s=0.005, net_class="power",
                 basis="[REF-005] SLAS859C section 8.3: DVDD (3.3 V) and CPVDD 3.1..3.46 V; settle 1 ms plug + 4 ms "
                       "reset release after the clocks start (section 11.4 Figure 41)")
    b.net_limits("A3V3", min=3.0, max=3.46, settle_s=0.005, net_class="power",
                 basis="[REF-005] SLAS859C section 8.3: AVDD (VCOM mode) 3.0..3.46 V; settle as D3V3")

    return b


# =====================================================================================================================
#  Circuit models of the two regulators (one declaration, used by U102 and U103)
# =====================================================================================================================
# Identity: the community drawing [REF-015] names both regulators ME6211C33M5G; the fitted parts are marked LG33, which
# the ME6211 datasheet [REF-018] (no marking table) can neither confirm nor rule out: BENCH B-DAC-02. The numbers are
# that part's maker datasheet, [REF-018] ME6211 V30 (in Chinese), read 2026-12-17:
#   p11 ME6211C33 table (VIN = VOUT + 1 V, CIN = CL = 1 uF, Ta 25 C): VOUT(E) x0.99..x1.01 of 3.3 V (tol 0.01);
#       IOUTMAX 500 mA typ (no separate current-limit row: the model limits at IOUTMAX; the 70 mA short-circuit current
#       is the fold-back at VOUT = 0, which this behavioural model does not draw); dropout VDIF1 120 mV typ at 100 mA
#       (no maximum printed; the board's loads stay under 100 mA, so the 100 mA row bounds them); load regulation 9 mV
#       typ over 1..100 mA, i.e. r_out = 9 mV / 99 mA = 0.091 ohm (derived); quiescent current ISS 30 typ / 60 max uA
#       (the max is used); CE "high" 1.0 V min (CE is tied to VIN on this board and not mapped as an enable).
#   p1  operating input 1.2..6.0 V (v_in_max = 6.0, the upper end of the operating range, as the example board uses
#       the recommended range).
#   p6  absolute maximum: VIN 6.5 V; VOUT and VCE Vss - 0.3 .. VIN + 0.3 V (6.8 V with VIN at its 6.5 V maximum);
#       SOT-23-5 PD 0.60 W and thetaJA 210 C/W; junction -40..150 C.
#   No PSRR corner frequency is printed (only 70 dB at 1 kHz / 62 dB at 10 kHz), so psrr_pole_hz is absent.
_ME6211C33_MODEL = {
    "kind": "ldo", "v_out": 3.3, "tol": 0.01, "dist": "uniform",
    "i_limit": 0.5, "v_dropout": 0.12, "v_in_max": 6.0, "i_q": 60e-6, "r_out_ohm": 0.009 / 0.099,
    "src": "[REF-018] Microne ME6211 V30 p11 ME6211C33 table: VOUT 3.3 V x0.99..x1.01, IOUTMAX 500 mA typ (used as "
           "the limit, no current-limit row), VDIF1 120 mV typ at 100 mA, load regulation 9 mV typ over 1..100 mA "
           "(r_out 0.091 ohm derived), ISS 60 uA max; p1 operating VIN 1.2..6.0 V; psrr_pole_hz absent (not printed); "
           "identity per [REF-015], marking LG33 unconfirmed (BENCH B-DAC-02)",
}
_ME6211_ABS_MAX = {"VIN": {"min": -0.3, "max": 6.5}, "CE": {"min": -0.3, "max": 6.8}, "VOUT": {"min": -0.3, "max": 6.8}}
# VIN min -0.3 V: the datasheet states VIN's maximum only; -0.3 V is its own VOUT / VCE floor (Vss - 0.3 V), the bound
# the engine also applies to an LDO input with none declared (regulators.cpp).
_ME6211_THERMAL = {
    "tj_max_c": 150.0, "rth_ja_k_per_w": 210.0, "margin_c": 20.0,
    "src": "[REF-018] ME6211 V30 p6: SOT-23-5 thetaJA 210 C/W, junction -40..150 C; margin_c 20 K per D-046",
}


def declare_circuit_world(b: bp.Board) -> None:
    """
    The standalone board's circuit world: ambient, the VIN supply, the PCM5102A's supply loads and the scenarios. All
    of it is system-wide (board_pipeline.SYSTEM_WIDE), so it is declared only when this file runs as the board, never
    in build(), which the LidarAGL System imports. Every number cites its source beside it.
    """
    if b is None:
        raise ValueError("declare_circuit_world: board instance must not be None")

    # ---- Ambient: D-040 / D-080 (pcb/DESIGN_STANDARDS.md section 0: 0..40 degC operating, the box sealed). No nominal
    #      ambient is decided (the System, pcb/lidaragl_box, lists AMBIENT_NOMINAL_C as the owner's figure), so the
    #      nominal is the window's top: every scenario then runs at the hottest decided ambient, never at an invented one.
    # ---- trace_rise_c: the conductor rise budget CUR-01 sizes copper at (D-084: 10 degC above the board).
    b.environment(0.0, 40.0, 40.0, "sealed",
                  src="D-040 / D-080: 0..40 C operating, sealed (pcb/DESIGN_STANDARDS.md section 0); no nominal "
                      "decided, so the window's top (40 C) is taken; trace rise 10 degC (D-084)",
                  trace_rise_c=10.0)

    # ---- VIN: the system feeds the pad row's VIN from the ESP32-S3 board's 3V3 (interfaces/WIRING.md section 3, DAC
    #      pin table "VIN -> 3V3"); the community drawing labels the host side "5V" and [REF-015] gives "3.3V to 5V".
    #      The scenarios run both ends (v is settable). An ideal source: the harness and the S3's regulator are the
    #      System's (pcb/lidaragl_box), not this board's, so no source resistance is claimed here.
    #      cc_advertise_a: the feed's own published rating (D-086 rule 1). The 3V3 pad is the output of the S3 board's
    #      ME6217C33 ([REF-011] schematic), IOUTMAX 800 mA ([REF-013] p4); within the System the ESP32-S3's own draw
    #      shares it, which the System judges.
    b.external_source("VIN_SRC", "dc_source", net="VIN", gnd="GND", v=3.3, plugged=0, cc_advertise_a=0.8,
                      src="interfaces/WIRING.md section 3 DAC pin table (VIN -> 3V3); [REF-015] Operating Conditions "
                          "'3.3V to 5V' (5.0 V set by the scenarios); ideal: the feed's impedance is the System's; "
                          "cc_advertise_a 0.8 A: the feeding ME6217C33's IOUTMAX 800 mA ([REF-011] schematic, [REF-013] p4)")

    # ---- The PCM5102A's supply as two loads, each a 0 V source behind r_src (NETLIST_SCHEMA section 4, `heats`):
    #      [REF-005] p9-10 at 3.3 V, fS 48 kHz, -1 dBFS (the larger of the two data rows): DVDD 13 mA max, AVDD + CPVDD
    #      32 mA max. The sheet does not split AVDD from CPVDD, and on this board AVDD sits on A3V3 while CPVDD sits on
    #      D3V3 with DVDD, so each rail carries the most its pins can draw: D3V3 13 + 32 = 45 mA (r_src = 3.3 / 0.045 =
    #      73.33 ohm), A3V3 32 mA (r_src = 3.3 / 0.032 = 103.1 ohm). The total drawn from VIN is therefore an upper bound
    #      (77 mA against the sheet's 45 mA). The heat: LOAD_DVDD heats U101 with 3.3 V x 45 mA = 148.5 mW, which is the
    #      sheet's own maximum dissipation (p10, DVDD 3.3 V, -1 dBFS: 148.5 mW); LOAD_AVDD heats nothing, so the
    #      chip's heat is not counted twice. Both are resistive (current falls with the rail), so a rail starting from
    #      0 V is not driven negative before its regulator is up.
    b.external_source("LOAD_DVDD", "dc_source", net="D3V3", gnd="GND", v=0.0, r_src=3.3 / 0.045, heats="U101",
                      src="[REF-005] SLAS859C p9-10 (3.3 V, 48 kHz, -1 dBFS): DVDD 13 mA max + AVDD/CPVDD 32 mA max "
                          "(CPVDD is on D3V3) = 45 mA at 3.3 V; heat 148.5 mW = the p10 maximum dissipation")
    b.external_source("LOAD_AVDD", "dc_source", net="A3V3", gnd="GND", v=0.0, r_src=3.3 / 0.032,
                      src="[REF-005] SLAS859C p10 (3.3 V, 48 kHz, -1 dBFS): AVDD/CPVDD 32 mA max, the most AVDD alone "
                          "can draw (the sheet gives no split); heats nothing (LOAD_DVDD carries the chip's heat)")

    b.scenario_dir(os.path.join(HERE, "scenarios"))


if __name__ == "__main__":
    _board = build()
    declare_circuit_world(_board)
    raise SystemExit(_board.run())
