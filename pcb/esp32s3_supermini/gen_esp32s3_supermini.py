#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
=======================================================================================================================
 gen_esp32s3_supermini.py - 1:1 clone of the bought ESP32-S3 Super Mini (HW-747 V0.0.2) for Nihil's board pipeline
=======================================================================================================================
 Interpreter: KiCad 10's bundled python (run via `nihil gate pcb esp32s3_supermini [place|reroute]`).
 Run:         nihil gate pcb esp32s3_supermini

 Purpose
   Faithful pipeline model of the bought ESP32-S3 Super Mini module ("Super Mini / ESP32-S3 / HW-747 V0.0.2",
   chip ESP32-S3FH4R2) used in the LidarAGL box (owner decision D-067). This is a model of an off-the-shelf module so
   the project's System and wiring harness (interfaces/WIRING.md) can attach to its pads; it is NOT a custom board
   to fabricate or order.

 Sources (every citation row is verified in CITATION.md)
   - [REF-019] Espressif Systems, ESP32-S3 Series Datasheet v2.2: Table 2-1 pinout (56 + EP), Figure 7-2 QFN56
               7x7 mm EP 5.6x5.6 mm package specific to ESP32-S3FH4R2.
   - [REF-011] DeepBlueMbedded (secondary: community), 2024-10-08 schematic (sch-1..sch-7): every part, value, and net.
   - [REF-012] ESP32.co.uk (secondary: community): notes 22.5 x 18 mm length disagreement (bench row B-MECH-01).
   - [REF-013] Microne ME6217 Series datasheet V02: SOT-23-5 3.3 V LDO pinout and limits.
   - [REF-014] 9veedz MIT KiCad footprint ESP32-S3-SuperMini.kicad_mod (Copyright (c) 2026 9veedz, MIT License):
               18.0 x 23.5 mm outline, 2.54 mm edge-pad pitch, 15.24 mm row spacing, back test-pad grid.
   - [REF-020] Infineon BAT60B datasheet v01_01: SOD-323 Schottky battery diode ratings.

 Circuit models (card H4; pipeline step 2 and the post-route gate of step 12)
   The power path carries models where every required key has a source: the ME6217C33 regulator PU2 ([REF-013]), the
   BAT60B diode PD1 ([REF-020]), the capacitors, resistors and the RF supply inductor whose values and voltage ratings
   [REF-011] prints (sch-2..sch-5). The ESP32-S3 runs ESP-IDF, which does not run hosted, and there is no esp32s3 chip
   table: the chip is drawn as its supply load from [REF-019] Table 5-9, declared in declare_circuit_world() with the
   ambient, the 5 V supply and the scenarios (system-wide items, refused by System.add() on a member board; the LidarAGL
   system imports build() alone). Parts left without a model, and the source each lacks, are in NOTES.md.

 Reference designator block: 1..99 (primary board in the future multi-board System; unique across all boards).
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

BOARD = "esp32s3_supermini"
REV = "HW747-V0.0.2"

# ---- Outline dimensions [REF-011], [REF-014] (length 23.5 mm vs 22.5 mm [REF-012], BENCH B-MECH-01)
BOARD_W_MM = 18.0
BOARD_H_MM = 23.5

# ---- 6-layer stackup (F.Cu, In1.Cu GND plane, In2.Cu / In3.Cu signal, In4.Cu 3V3 plane, B.Cu): 0.4 mm QFN-56 fan-out
#      plus 2.4 GHz RF (FAB-03); the real module's layer count is not published (copper is Nihil's, see NOTES.md)
# ---- Thickness 1.6 mm is the pipeline default; real thickness not measured yet (BENCH B-MECH-01).
# ---- Design rules: JLCPCB multilayer standard capability (jlcpcb.com/capabilities/pcb-capabilities: 0.09 mm / 3.5 mil
#      min track/space, 0.15 mm min multilayer via drill / 0.25 mm pad, 0.20 mm multilayer via-to-track, 0.50 mm
#      different-net hole-to-hole; IPC-6012 Class 2 min annular ring 0.05 mm, DESIGN_STANDARDS.md FAB-01 & FAB-04).
#      Using 0.10 mm track/space and 0.30 / 0.15 mm vias (0.075 mm annular ring, 1.5x Class 2 min) stays strictly above
#      JLCPCB's multilayer capability floors while allowing dense +45 deg 0.40 mm pitch QFN-56 fanout.
BOARD_RULES = {
    "track": 0.10,              # >= JLCPCB multilayer 0.09 mm min (FAB-04); clean diagonal escape from 0.4 mm QFN-56
    "clearance": 0.10,          # >= JLCPCB multilayer 0.09 mm min (FAB-04); +0.15 mm margin on 0.40 mm QFN-56
    "via": 0.30,                # 0.15 mm drill + 2 * 0.075 mm annular ring (JLCPCB multilayer min 0.15 / 0.25 mm)
    "drill": 0.15,              # JLCPCB published multilayer standard drill minimum (0.15 mm)
    "min_via": 0.30,            # DRC floor matching router via size (>= JLCPCB 0.25 mm min)
    "min_drill": 0.15,          # DRC floor matching router drill size (>= JLCPCB 0.15 mm min)
    "min_annular": 0.075,       # >= IPC-6012 Class 2 0.05 mm & JLCPCB multilayer 0.05 mm (FAB-01)
    "hole_to_hole": 0.50,       # JLCPCB published different-net hole-to-hole minimum (unchanged)
    "hole_clearance": 0.20,     # JLCPCB published multilayer via-to-track minimum (0.20 mm)
    "edge": 0.30,               # FAB-04 / JLCPCB routed outline copper clearance
    "default_track": 0.10,      # signal track width for dense 0.4 mm QFN escape (>= 0.09 mm JLCPCB multilayer min)
    "default_clearance": 0.10,  # signal clearance matching 0.4 mm pitch QFN-56 (>= 0.09 mm JLCPCB multilayer min)
}

# ---- Negotiated router settings: deterministic PathFinder routing on 6 layers (In1.Cu GND plane, In4.Cu 3V3 plane,
#      F.Cu / In2.Cu / In3.Cu / B.Cu signal layers). Fine 0.025 mm grid eliminates orthogonal rasterization conflicts
#      on the +45 deg rotated 0.40 mm pitch QFN-56 pads while routing the tightest QFN pin banks first.
ROUTER_CFG = {
    "grid": 0.025,              # 0.025 mm grid cleanly resolves +45 deg rotated 0.40 mm QFN-56 pads (16 cells/pitch)
    "margin": 0.005,            # guard margin above 0.10 mm DRC clearance without pinching 0.40 mm QFN escape
    "via_cost": 48.0,           # scale via cost with 0.025 mm grid (1.2 mm eq.) so fanout spreads before dropping vias
    "plane_layers": ["In1.Cu", "In4.Cu"],   # unbroken GND plane (In1.Cu, EMC-01) and 3V3 power plane (In4.Cu)
    "routing_layers": ["F.Cu", "In2.Cu", "In3.Cu", "B.Cu"],
    # ---- Route order: the six nets of U1's lower-right pin row (pins 19..27) that the 2026-12-10 run left open
    #      (/USBD_N, /USBD_P, /GP14, /GP15, /GP21 and the /3V3 plane via of U1.20) claim their via sites first;
    #      the rest of that row and the left-edge GPIOs follow.
    "order": [
        "^/USBD_.*", "^/GP14$", "^/GP15$", "^/GP21$", "^/3V3$", "^/GP1[6-8]$", "^/GP[0-7]$", "^/U0RXD$",
        "^/GP45$", "^/XTAL_.*", "^/LNA_IN$", "^/ANT_FEED$",
    ],
    # ---- Only GND waits: by default every plane net joins late, which left U1.20's /3V3 plane via (the one pin of
    #      the In4.Cu plane inside that crowded pin row) to find every nearby via site already taken.
    "late_nets": ["^/GND$"],
    "keepouts": [{"around": ["CY1"], "margin": 0.2, "layers": ["F.Cu"]}],
    # ---- Negotiation length: the router's own defaults (stall kick at 40 rounds, patience 120). A 10-round patience
    #      was tried on 2026-12-16 and cut the negotiation short (best 15 to 18 conflicts against 6 with the longer
    #      search); the method's 10-pass stop rule is applied to the router's passes, read from the gate log.
}

# ---- Stock KiCad footprints (verified installed in KiCad 10 with matching 3-D STEP models)
FP_MCU = "Package_DFN_QFN:QFN-56-1EP_7x7mm_P0.4mm_EP5.6x5.6mm"     # [REF-019] Fig 7-2 (ESP32-S3FH4R2 bigger EPAD)
FP_USBC = "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12"
FP_SOT23_5 = "Package_TO_SOT_SMD:SOT-23-5"
FP_SOD323 = "Diode_SMD:D_SOD-323"
FP_XTAL = "Crystal:Crystal_SMD_2016-4Pin_2.0x1.6mm"
FP_SW = "Button_Switch_SMD:SW_SPST_CK_KXT3"                        # 3.0 x 2.0 x 0.6 mm tactile switch [REF-011] sch-4
FP_WS2812 = "LED_SMD:LED_WS2812B-2020_PLCC4_2.0x2.0mm"             # 2.0 x 2.0 mm RGB LED [REF-011] sch-6
FP_LED0402 = "LED_SMD:LED_0402_1005Metric"
FP_ANT = "RF_Antenna:Johanson_2450AT18x100"                        # 2.4 GHz ceramic chip antenna
FP_R0201 = "Resistor_SMD:R_0201_0603Metric"
FP_R0603 = "Resistor_SMD:R_0603_1608Metric"
FP_C0201 = "Capacitor_SMD:C_0201_0603Metric"
FP_C0402 = "Capacitor_SMD:C_0402_1005Metric"
FP_C0603 = "Capacitor_SMD:C_0603_1608Metric"
FP_L0201 = "Inductor_SMD:L_0201_0603Metric"

# ---- Reusable passive 2-pin tables
PINS_2 = [("1", "1", "passive"), ("2", "2", "passive")]
PINS_DIODE = [("1", "K", "passive"), ("2", "A", "passive")]        # KiCad convention: 1=cathode, 2=anode (LOOK-03)

# ---- D-086 contact ratings (the owner, "idk look online"): [REF-011] prints no connector part, so each takes the
#      WEAKEST rating a major maker's catalog gives for its kind (worst case). No pairs: a contact's far side is the
#      harness (NETLIST_SCHEMA section 9) or the scenario's source, so a contact current is judged where a conductor lands.
_D086 = "D-086 assumption: weakest catalog rating, unmarked part"
# ---- USB2, a 16-pin USB 2.0 Type-C receptacle: GCT USB4105 [REF-031] p2 section 4.1 rates VBUS 5.00 A collectively
#      (A4, A9, B4, B9), GND 6.25 A collectively, VCONN 1.25 A and "0.25A for all other pins, per pin" (the USB Type-C
#      specification R2.0 [REF-032] section 3.7.8.4 p122 tests every compliant receptacle at the same figures). The model
#      takes one rating for every contact, so the part's weakest contact rating, 0.25 A, is used.
_USBC_16P = {
    "kind": "connector", "i_rated_a": 0.25,
    "src": "[REF-031] GCT USB4105 Rev A3 p2 section 4.1: 0.25 A per pin for all but VBUS (5.00 A collectively), GND "
           "(6.25 A collectively) and VCONN (1.25 A); the weakest contact rating used for every contact; " + _D086 +
           "; r_contact absent (only the 40 mOhm LLCR maximum is printed)",
}
# ---- H1 / H2 take 2.54 mm pin headers (the module is sold with them loose): Amphenol BergStik 2.54 mm [REF-030] p2
#      Electrical Performance, 3 A continuous, 2 A DC max per contact for a fully energized connector; the weaker is used.
_HEADER_2P54 = {
    "kind": "connector", "i_rated_a": 2.0,
    "src": "[REF-030] Amphenol BergStik 2.54 mm pin headers p2 Electrical Performance: 3 A continuous, 2 A DC max per "
           "contact fully energized (the weaker used); " + _D086 + "; r_contact absent (not printed)",
}


# =====================================================================================================================
#  Circuit models (card H4). Every number cites its source; a value the sources do not print is absent, never filled.
# =====================================================================================================================
def _cap(c_f: float, v_rated: float, tol: float, printed: str, sheet: str) -> dict:
    """
    A ceramic capacitor's model from the value, voltage and tolerance the schematic prints beside it ([REF-011]).
    The dielectric and the DC-bias curve are not printed (no part numbers), so they are absent: STRESS-04 cannot see
    the capacitance a Class II ceramic loses under bias until the fitted parts are identified.
    """
    if not (c_f > 0.0 and v_rated > 0.0 and 0.0 < tol < 1.0):
        raise ValueError(f"_cap: c {c_f}, v_rated {v_rated}, tol {tol} out of range")
    return {"kind": "C", "c": c_f, "v_rated": v_rated, "tol": tol, "dist": "uniform",
            "src": f"[REF-011] DeepBlueMbedded schematic {sheet}: printed '{printed}'; dielectric and dc_bias curve "
                   f"absent (no part number printed)"}


def _res(r_ohm: float, tol: float, printed: str, sheet: str) -> dict:
    """A resistor's model from the value and tolerance [REF-011] prints; power rating and tempco are not printed."""
    if not (r_ohm > 0.0 and 0.0 < tol < 1.0):
        raise ValueError(f"_res: r {r_ohm}, tol {tol} out of range")
    return {"kind": "R", "r": r_ohm, "tol": tol, "dist": "uniform",
            "src": f"[REF-011] DeepBlueMbedded schematic {sheet}: printed '{printed}'; p_rated_w and tempco absent "
                   f"(no part number printed)"}


# ---- PU2 ME6217C33M5G, [REF-013] Microne ME6217 V02 (read 2026-12-17):
#      p4 Electrical Characteristics (VIN = VOUT + 1 V, CIN = CL = 10 uF, Ta 25 C): VOUT(E) x0.99..x1.01 (tol 0.01);
#         IOUTMAX 800 mA typ at VIN >= VOUT + 1 V (no separate current-limit row: the model limits there; the 350 mA
#         short-circuit current is the fold-back at VOUT = 0, which this behavioural model does not draw); dropout
#         VDIF 180 mV max at 300 mA for 3.0 V <= VOUT <= 5.5 V (the max is used); load regulation 50 mV max over
#         1..300 mA, i.e. r_out = 50 mV / 299 mA = 0.167 ohm (derived, the max); ISS1 130 uA max (no load); VIN 2.0..6.5 V
#         (v_in_max = 6.5, the upper end of the operating range); CE "high" 1.5 V min (CE is tied to VIN and not mapped).
#      p2 Absolute Maximum Ratings: VIN 7.0 V; VOUT and VCE Vss - 0.3 .. VIN + 0.3 V (7.3 V with VIN at its maximum);
#         power dissipation given for SOT-89-5 only (1000 mW): no SOT-23-5 dissipation, no thetaJA, no junction maximum,
#         so V02 alone gives PU2 no thermal block; V05 [REF-025] does (below).
#      No PSRR corner is printed (65 dB at 1 kHz only), so psrr_pole_hz is absent.
_ME6217C33_MODEL = {
    "kind": "ldo", "v_out": 3.3, "tol": 0.01, "dist": "uniform",
    "i_limit": 0.8, "v_dropout": 0.18, "v_in_max": 6.5, "i_q": 130e-6, "r_out_ohm": 0.050 / 0.299,
    "src": "[REF-013] Microne ME6217 V02 p4: VOUT x0.99..x1.01, IOUTMAX 800 mA typ (used as the limit, no "
           "current-limit row), VDIF 180 mV max at 300 mA (3.0-5.5 V parts), load regulation 50 mV max over 1..300 mA "
           "(r_out 0.167 ohm derived), ISS1 130 uA max, VIN 2.0..6.5 V; psrr_pole_hz absent (not printed)",
}
# ---- Microne's later revision, ME6217 V05 [REF-025] p4 Absolute Maximum Ratings, prints VIN 6.5 V (V02: 7.0 V) and
#      the SOT-23-5 thermal data V02 lacks: thetaJA 210 C/W, junction -40..150 C, PD 0.6 W. The stricter VIN of the two
#      revisions is the limit (the fitted part's revision is unread), and the thermal block comes from V05.
_ME6217_ABS_MAX = {"VIN": {"min": -0.3, "max": 6.5}, "CE": {"min": -0.3, "max": 6.8}, "VOUT": {"min": -0.3, "max": 6.8}}
_ME6217_THERMAL = {
    "tj_max_c": 150.0, "rth_ja_k_per_w": 210.0, "margin_c": 20.0,
    "src": "[REF-025] ME6217 V05 p4: SOT-23-5 thetaJA 210 C/W, junction -40..150 C; margin_c 20 K per D-046",
}
# VIN min -0.3 V: the sheet states VIN's maximum only; -0.3 V is its own VOUT / VCE floor (Vss - 0.3 V), the bound the
# engine also applies to an LDO input with none declared (regulators.cpp).

# ---- PD1 BAT60B, [REF-020] Infineon BAT60B v01_01 p2 DC Characteristics, typical forward voltage 0.24 / 0.32 / 0.40 /
#      0.48 V at 10 / 100 / 500 / 1000 mA (pulsed, Ta 25 C). The SPICE junction's is / n / rs are fitted to the 10, 100
#      and 1000 mA rows (arithmetic on the table, Vt = kT/q at 25 C = 25.69 mV):
#        rs  = ((0.48 - 0.32) - (0.32 - 0.24)) / (0.9 - 0.09) = 0.0988 ohm
#        n   = ((0.32 - 0.24) - 0.09 rs) / (ln 10 x Vt) = 1.202
#        is  = 0.01 / exp((0.24 - 0.01 rs) / (n Vt)) = 4.354e-6 A
#      check against the row the fit did not use: 0.409 V at 500 mA (table typ 0.40 V). The fitted is (4.4 uA) agrees with
#      the sheet's reverse current, 5 uA typ at VR = 5 V. p1 Maximum Ratings: IF 3 A, Ptot 1350 mW (TS <= 28 C),
#      Tj 150 C, VR 10 V (STRESS-01 window of the pin pair: the cathode may sit up to 10 V above the anode).
_BAT60B_MODEL = {
    "kind": "diode", "is_a": 4.354e-6, "n": 1.202, "rs": 0.0988, "i_max_a": 3.0, "p_max_w": 1.35,
    "src": "[REF-020] Infineon BAT60B v01_01 p2 typ VF 0.24/0.32/0.48 V at 10/100/1000 mA (is, n, rs fitted to these "
           "three rows; 0.409 V at 500 mA against 0.40 typ); p1 IF 3 A, Ptot 1350 mW; reverse current 5 uA typ at 5 V "
           "matches the fitted is",
}


def _esp32s3_pins() -> list[tuple[str, str, str]]:
    """
    Return the full 57-pin table of the ESP32-S3FH4R2 (QFN-56 + exposed GND pad 57).
    Pin numbers and names come verbatim from [REF-019] Table 2-1 (pages 16-17).
    VDD_SPI (pin 29) is declared power_out because the chip's internal regulator drives it
    to power the in-package 4 MB flash and 2 MB PSRAM.
    """
    return [
        ("1", "LNA_IN", "passive"),
        ("2", "VDD3P3", "power_in"),
        ("3", "VDD3P3", "power_in"),
        ("4", "CHIP_PU", "input"),
        ("5", "GPIO0", "bidirectional"),
        ("6", "GPIO1", "bidirectional"),
        ("7", "GPIO2", "bidirectional"),
        ("8", "GPIO3", "bidirectional"),
        ("9", "GPIO4", "bidirectional"),
        ("10", "GPIO5", "bidirectional"),
        ("11", "GPIO6", "bidirectional"),
        ("12", "GPIO7", "bidirectional"),
        ("13", "GPIO8", "bidirectional"),
        ("14", "GPIO9", "bidirectional"),
        ("15", "GPIO10", "bidirectional"),
        ("16", "GPIO11", "bidirectional"),
        ("17", "GPIO12", "bidirectional"),
        ("18", "GPIO13", "bidirectional"),
        ("19", "GPIO14", "bidirectional"),
        ("20", "VDD3P3_RTC", "power_in"),
        ("21", "XTAL_32K_P", "bidirectional"),
        ("22", "XTAL_32K_N", "bidirectional"),
        ("23", "GPIO17", "bidirectional"),
        ("24", "GPIO18", "bidirectional"),
        ("25", "GPIO19", "bidirectional"),
        ("26", "GPIO20", "bidirectional"),
        ("27", "GPIO21", "bidirectional"),
        ("28", "SPICS1", "bidirectional"),
        ("29", "VDD_SPI", "power_out"),
        ("30", "SPIHD", "bidirectional"),
        ("31", "SPIWP", "bidirectional"),
        ("32", "SPICS0", "bidirectional"),
        ("33", "SPICLK", "bidirectional"),
        ("34", "SPIQ", "bidirectional"),
        ("35", "SPID", "bidirectional"),
        ("36", "SPICLK_N", "bidirectional"),
        ("37", "SPICLK_P", "bidirectional"),
        ("38", "GPIO33", "bidirectional"),
        ("39", "GPIO34", "bidirectional"),
        ("40", "GPIO35", "bidirectional"),
        ("41", "GPIO36", "bidirectional"),
        ("42", "GPIO37", "bidirectional"),
        ("43", "GPIO38", "bidirectional"),
        ("44", "MTCK", "bidirectional"),
        ("45", "MTDO", "bidirectional"),
        ("46", "VDD3P3_CPU", "power_in"),
        ("47", "MTDI", "bidirectional"),
        ("48", "MTMS", "bidirectional"),
        ("49", "U0TXD", "bidirectional"),
        ("50", "U0RXD", "bidirectional"),
        ("51", "GPIO45", "bidirectional"),
        ("52", "GPIO46", "bidirectional"),
        ("53", "XTAL_N", "passive"),
        ("54", "XTAL_P", "passive"),
        ("55", "VDDA", "power_in"),
        ("56", "VDDA", "power_in"),
        ("57", "GND", "power_in"),
    ]


def _declare_custom_footprints(b: bp.Board) -> dict[str, str]:
    """
    Declare custom footprints for the module's PCB-integrated edge header pads and back test pads.
    Pad spacing and diameters follow [REF-014] (MIT, 9veedz) and the owner's front/back reference photo.
    Edge castellations are modeled as 1.0 mm plated through-holes on the exact 15.24 mm x 2.54 mm grid
    so copper keeps the 0.30 mm board-edge clearance (FAB-04) without relaxing DRC.
    """
    if b is None:
        raise ValueError("build_custom_footprints: board instance must not be None")

    # ---- 9-pad edge header row: 2.54 mm pitch, pins 1..9 from y = -10.16 to +10.16 mm
    edge_pads = [
        {"num": str(i + 1), "kind": "thru_hole", "shape": "circle",
         "at": (0.0, round(-10.16 + 2.54 * i, 4)), "size": (1.65, 1.65), "drill": 1.0}
        for i in range(9)
    ]
    fp_edge9 = b.custom_footprint(
        "SuperMini_Edge9", edge_pads,
        descr="9-pad 2.54 mm edge header row for ESP32-S3 Super Mini [REF-014]",
        courtyard=(1.80, 22.20), body=(1.70, 22.00), attr="through_hole",
    )

    # ---- 2.4 GHz ceramic chip antenna land pattern (3.2 x 1.6 mm body, 2 end pads, tight courtyard for 18 mm board)
    ant_pads = [
        {"num": "1", "kind": "smd", "shape": "roundrect", "at": (-1.45, 0.0), "size": (0.90, 1.60)},
        {"num": "2", "kind": "smd", "shape": "roundrect", "at": (1.45, 0.0), "size": (0.90, 1.60)},
    ]
    fp_ant = b.custom_footprint(
        "ANT_C3_3216", ant_pads,
        descr="2.4 GHz ceramic chip antenna ANT-C3 (3.2 x 1.6 mm) [REF-011] sch-4",
        courtyard=(4.10, 2.00), body=(3.20, 1.60), attr="smd",
        model_3d="pcb/esp32s3_supermini/3d/ANT_C3.step",
    )

    # ---- 8-pad back-side SMD GPIO test-pad column (1.80 mm pitch, 1.15 mm circular mask-defined connect lands)
    back8_pads = [
        {"num": str(i + 1), "kind": "connect", "shape": "circle",
         "at": (0.0, round(-6.30 + 1.80 * i, 4)), "size": (1.15, 1.15)}
        for i in range(8)
    ]
    fp_back8 = b.custom_footprint(
        "SuperMini_Back8", back8_pads,
        descr="8-pad 1.8 mm pitch back-side GPIO test-pad column [REF-014]",
        courtyard=(1.40, 13.40), body=(1.20, 13.80), attr="smd",
    )

    # ---- 4-pad back-side SMD GPIO test-pad column (1.80 mm pitch: GPIO38..35)
    back4_pads = [
        {"num": str(i + 1), "kind": "connect", "shape": "circle",
         "at": (0.0, round(-2.70 + 1.80 * i, 4)), "size": (1.15, 1.15)}
        for i in range(4)
    ]
    fp_back4 = b.custom_footprint(
        "SuperMini_Back4", back4_pads,
        descr="4-pad 1.8 mm pitch back-side GPIO test-pad column [REF-014]",
        courtyard=(1.40, 6.40), body=(1.20, 6.60), attr="smd",
    )

    # ---- Back-side B+ / B- battery solder pads (2.0 x 2.0 mm roundrect connect lands, 3.5 mm pitch)
    # ---- KiCad's B.Cu flip mirrors local Y (not local X); placing at rot=180 on bottom puts pad 1 (B+)
    # ---- at +1.75 mm from center (right/5V side from front, left on back photo) and pad 2 (B-) at -1.75 mm.
    bat_pads = [
        {"num": "1", "kind": "connect", "shape": "roundrect", "at": (-1.75, 0.0), "size": (2.0, 2.0)},
        {"num": "2", "kind": "connect", "shape": "roundrect", "at": (1.75, 0.0), "size": (2.0, 2.0)},
    ]
    fp_bat = b.custom_footprint(
        "SuperMini_BatPads", bat_pads,
        descr="Back-side B+ / B- battery solder pads [REF-014]",
        courtyard=(5.70, 2.30), body=(5.50, 2.00), attr="smd",
    )

    return {"edge9": fp_edge9, "ant": fp_ant, "back8": fp_back8, "back4": fp_back4, "bat": fp_bat}


def build(out_dir: str | None = None) -> bp.Board:
    """
    Construct and return the complete ESP32-S3 Super Mini (HW-747 V0.0.2) Board declaration.
    Contains no system-wide declarations (environment, stress, harnesses, scenarios) so it can be
    added directly to a multi-board System via System.add().
    """
    target_dir = HERE if out_dir is None else str(out_dir)
    if not target_dir.strip():
        raise ValueError("build: out_dir must be a non-empty path string")

    b = bp.Board(
        BOARD,
        "ESP32-S3 Super Mini (HW-747 V0.0.2) 1:1 clone of bought module",
        REV,
        target_dir,
        layers=6,
        thickness=1.6,          # default rigid thickness; real board thickness unmeasured (BENCH B-MECH-01)
        rules=BOARD_RULES,
        router="negotiated",
        router_config=ROUTER_CFG,
        company="Bought module model (not to order)",
    )

    # ---- Rectangular 18.0 x 23.5 mm outline [REF-011], [REF-014] (square corners per owner's photo)
    b.outline([(0.0, 0.0), (BOARD_W_MM, 0.0), (BOARD_W_MM, BOARD_H_MM), (0.0, BOARD_H_MM)])

    # ---- Attach 3-D STEP models for stock footprints lacking bundled KiCad 3-D files
    b.footprint_model(FP_USBC, "pcb/esp32s3_supermini/3d/USB_C_16P_TopMnt.step")
    b.footprint_model(FP_WS2812, "pcb/esp32s3_supermini/3d/WS2812B-2020.step")
    b.footprint_model(FP_SW, "pcb/esp32s3_supermini/3d/SW_3x2x0p6.step")

    fps = _declare_custom_footprints(b)

    # =================================================================================================================
    #  Stage 1: USB-C receptacle, CC pull-downs, USB 22R series resistors, VBUS detect divider, BAT60B diode [REF-011]
    # =================================================================================================================
    # ---- Every contact is passive: a receptacle passes its conductors through and has no voltage window of its own
    #      (STRESS-01 asks one of every power_in / bidirectional pin on a modelled net, and the `connector` model below
    #      puts these nets in the circuit); the electrical roles are the chip's and the host's.
    usbc_pins = [
        ("A1", "GND", "passive"), ("A4", "VBUS", "passive"), ("A5", "CC1", "passive"),
        ("A6", "DP1", "passive"), ("A7", "DN1", "passive"), ("A8", "SBU1", "passive"),
        ("A9", "VBUS", "passive"), ("A12", "GND", "passive"),
        ("B1", "GND", "passive"), ("B4", "VBUS", "passive"), ("B5", "CC2", "passive"),
        ("B6", "DP2", "passive"), ("B7", "DN2", "passive"), ("B8", "SBU2", "passive"),
        ("B9", "VBUS", "passive"), ("B12", "GND", "passive"),
        ("SH", "SHIELD", "passive"),
    ]
    b.part(
        "USB2", "USB-C 16P", "TYPE-C-16P", FP_USBC, usbc_pins,
        {
            "A1": "GND", "A12": "GND", "B1": "GND", "B12": "GND", "SH": "GND",
            "A4": "VBUS", "A9": "VBUS", "B4": "VBUS", "B9": "VBUS",
            "A5": "CC1", "B5": "CC2",
            "A6": "USB_DP", "B6": "USB_DP",
            "A7": "USB_DN", "B7": "USB_DN",
        },
        height_mm=3.2, note="16-pin USB-C receptacle; VBUS wired directly to 5V pad with no diode [REF-011] B-PWR-03",
        model=dict(_USBC_16P),
    )
    b.part("UR1", "5.1k", "0201-5.1K-5%", FP_R0201, PINS_2, {"1": "CC1", "2": "GND"}, height_mm=0.25, note="USB-C CC1 pull-down [REF-011] sch-2")
    b.part("UR4", "5.1k", "0201-5.1K-5%", FP_R0201, PINS_2, {"1": "CC2", "2": "GND"}, height_mm=0.25, note="USB-C CC2 pull-down [REF-011] sch-2")
    b.part("UR2", "22R", "0201-22R-5%", FP_R0201, PINS_2, {"1": "USB_DN", "2": "USBD_N"}, height_mm=0.25, note="USB D- series resistor [REF-011] sch-2")
    b.part("UR3", "22R", "0201-22R-5%", FP_R0201, PINS_2, {"1": "USB_DP", "2": "USBD_P"}, height_mm=0.25, note="USB D+ series resistor [REF-011] sch-2")
    b.part("PR1", "100k", "0201-100K-5%", FP_R0201, PINS_2, {"1": "VBUS", "2": "GP3"}, height_mm=0.25, note="VBUS detect divider upper leg to USB_IN/GP3 [REF-011] sch-2/sch-4",
           model=_res(100e3, 0.05, "SMD 0201 100K 5%", "sch-2"))
    b.part("PR2", "100k", "0201-100K-5%", FP_R0201, PINS_2, {"1": "GP3", "2": "GND"}, height_mm=0.25, note="VBUS detect divider lower leg [REF-011] sch-2",
           model=_res(100e3, 0.05, "SMD 0201 100K 5%", "sch-2"))
    b.part("PD1", "BAT60B", "BAT60B", FP_SOD323, PINS_DIODE, {"1": "VBUS", "2": "BAT"}, height_mm=1.0, note="Battery-to-VBUS Schottky diode [REF-011] sch-2 [REF-020]",
           model=dict(_BAT60B_MODEL))

    # =================================================================================================================
    #  Stage 2: 3.3 V LDO regulator (ME6217C33M5G) and decoupling [REF-011] sch-3, [REF-013]
    # =================================================================================================================
    me6217_pins = [
        ("1", "VIN", "power_in"), ("2", "VSS", "power_in"), ("3", "CE", "input"),
        ("4", "NC", "no_connect"), ("5", "VOUT", "power_out"),
    ]
    b.part(
        "PU2", "ME6217C33M5G", "ME6217C33M5G", FP_SOT23_5, me6217_pins,
        {"1": "VBUS", "2": "GND", "3": "VBUS", "5": "3V3"},
        height_mm=1.2, note="3.3 V 800 mA LDO [REF-011] sch-3 [REF-013]",
        abs_max_v=_ME6217_ABS_MAX, model=dict(_ME6217C33_MODEL), thermal=dict(_ME6217_THERMAL),
    )
    b.part("PC7", "1uF", "0201-1uF-10V", FP_C0201, PINS_2, {"1": "VBUS", "2": "GND"}, height_mm=0.35, note="LDO input cap [REF-011] sch-3",
           model=_cap(1e-6, 10.0, 0.20, "SMD 0201 1uF 10V 20%", "sch-3"))
    b.part("PC3", "22uF", "0603-22uF-10V", FP_C0603, PINS_2, {"1": "3V3", "2": "GND"}, height_mm=0.9, note="LDO output bulk cap [REF-011] sch-3",
           model=_cap(22e-6, 10.0, 0.20, "SMD 0603 22uF 10V 20%", "sch-3"))

    # =================================================================================================================
    #  Stage 3: Li-ion battery charger (TP4054), charge LED, PROG resistors [REF-011] sch-5
    # =================================================================================================================
    tp4054_pins = [
        ("1", "CHRG", "open_collector"), ("2", "GND", "power_in"), ("3", "BAT", "power_out"),
        ("4", "VCC", "power_in"), ("5", "PROG", "passive"),
    ]
    b.part(
        "TP1", "TP4054", "TP4054", FP_SOT23_5, tp4054_pins,
        {"1": "CHRG_N", "2": "GND", "3": "BAT", "4": "VBUS", "5": "CHRG_PROG"},
        height_mm=1.2, note="Single-cell Li-ion charger, top mark LTH7 in photo [REF-011] sch-5",
        # supply-pin windows for STRESS-01: NanJing Top Power's own TP4054 sheet [REF-024] p2 Absolute Maximum Ratings,
        # VCC -0.3..10 V and BAT -0.3..7 V. The LTH7 mark's maker is unread, and TP4054 second sources print other
        # limits (one shows VCC 9 V): the original maker's sheet is the basis until the bench reads the part.
        abs_max_v={"VCC": {"min": -0.3, "max": 10.0}, "BAT": {"min": -0.3, "max": 7.0}},
    )
    b.part("PC2", "10uF", "0402-10uF-16V", FP_C0402, PINS_2, {"1": "BAT", "2": "GND"}, height_mm=0.55, note="Charger BAT output cap [REF-011] sch-5",
           model=_cap(10e-6, 16.0, 0.10, "SMD 0402 10UF 16V 10%", "sch-5"))
    b.part("PR6", "1k", "0201-1K-5%", FP_R0201, PINS_2, {"1": "VBUS", "2": "CHRG_LED_A"}, height_mm=0.25, note="Charge LED current limiter [REF-011] sch-5",
           model=_res(1e3, 0.05, "SMD 0201 1K 5%", "sch-5"))
    b.part("PD4", "Blue LED", "0402-LED-BLUE", FP_LED0402, PINS_DIODE, {"1": "CHRG_N", "2": "CHRG_LED_A"}, height_mm=0.5, note="Blue charge status LED [REF-011] sch-5")
    b.part("PR3", "10k", "0201-10K-5%", FP_R0201, PINS_2, {"1": "CHRG_PROG", "2": "GND"}, height_mm=0.25, note="100 mA charge current set resistor [REF-011] sch-5")
    b.part("PR4", "0R (NC)", "0603-0R-DNP", FP_R0603, PINS_2, {"1": "CHRG_PROG", "2": "CHRG_BOOST"}, height_mm=0.1, in_bom=False, note="DNP BOOST charge-rate jumper [REF-011] sch-5")
    b.part("PR5", "1.5k", "0201-1.5K-5%", FP_R0201, PINS_2, {"1": "CHRG_BOOST", "2": "GND"}, height_mm=0.25, note="300 mA BOOST charge resistor [REF-011] sch-5")

    # =================================================================================================================
    #  Stage 4: ESP32-S3FH4R2 MCU, 40 MHz crystal, BOOT/RST buttons, reset RC, UART0 TX 499R, decoupling [REF-011] sch-4
    # =================================================================================================================
    u1_nets = {
        "1": "LNA_IN", "2": "VDD_3V3", "3": "VDD_3V3", "4": "RESET",
        "5": "GP0", "6": "GP1", "7": "GP2", "8": "GP3", "9": "GP4", "10": "GP5",
        "11": "GP6", "12": "GP7", "13": "GP8", "14": "GP9", "15": "GP10", "16": "GP11",
        "17": "GP12", "18": "GP13", "19": "GP14", "20": "3V3",
        "21": "GP15", "22": "GP16", "23": "GP17", "24": "GP18",
        "25": "USBD_N", "26": "USBD_P", "27": "GP21",
        # pins 28, 30..35 are internal QSPI flash/PSRAM signals (unconnected externally)
        "29": "VDD_SPI",
        "36": "GP48", "37": "GP47", "38": "GP33", "39": "GP34", "40": "GP35",
        "41": "GP36", "42": "GP37", "43": "GP38", "44": "GP39", "45": "GP40",
        "46": "3V3", "47": "GP41", "48": "GP42",
        "49": "U0TXD", "50": "U0RXD", "51": "GP45", "52": "GP46",
        "53": "XTAL_N", "54": "XTAL_P", "55": "3V3", "56": "3V3", "57": "GND",
    }
    b.part(
        "U1", "ESP32-S3FH4R2", "ESP32-S3FH4R2", FP_MCU, _esp32s3_pins(), u1_nets,
        height_mm=0.85, note="QFN-56 7x7 mm EP 5.6x5.6 mm, 4 MB flash + 2 MB PSRAM [REF-019] Fig 7-2",
        # supply-pin windows: [REF-019] Table 5-1 "Input power pins" -0.3..3.6 V (STRESS-01 judges them: the pins sit on
        # the modelled 3V3 / VDD_3V3 nets even though the chip itself has no circuit model)
        # Every input / bidirectional pin (CHIP_PU, the GPIOs the edge pads bring into the circuit, UART0): Table 5-1
        # rates no I/O pin, so each window is the widest the sheet prints for an input, Table 5-4 VIL min -0.3 V .. VIH
        # max VDD + 0.3 V (VIL_nRST / VIH_nRST for CHIP_PU), at VDD 3.3 V (every domain here is on 3V3) = 3.6 V
        abs_max_v={**{p: {"min": -0.3, "max": 3.6} for p in ("VDD3P3", "VDD3P3_RTC", "VDD3P3_CPU", "VDDA")},
                   **{name: {"min": -0.3, "max": 3.6} for _num, name, kind in _esp32s3_pins()
                      if kind in ("input", "bidirectional")}},
    )

    xtal_pins = [("1", "X1", "passive"), ("2", "GND1", "passive"), ("3", "X2", "passive"), ("4", "GND2", "passive")]
    b.part("CY1", "40MHz", "SMD2016-40MHz", FP_XTAL, xtal_pins, {"1": "XTAL_N", "2": "GND", "3": "XTAL_P", "4": "GND"}, height_mm=0.5, note="40 MHz main crystal [REF-011] sch-4")
    b.part("CC12", "15pF", "0201-15pF-16V", FP_C0201, PINS_2, {"1": "XTAL_P", "2": "GND"}, height_mm=0.35, note="Crystal load cap [REF-011] sch-4")
    b.part("CC13", "15pF", "0201-15pF-16V", FP_C0201, PINS_2, {"1": "XTAL_N", "2": "GND"}, height_mm=0.35, note="Crystal load cap [REF-011] sch-4")

    b.part("K1", "BOOT", "SW-3x2x0.6", FP_SW, PINS_2, {"1": "GP0", "2": "GND"}, height_mm=0.6, note="BOOT button pulling GPIO0 low [REF-011] sch-4")
    b.part("K2", "RST", "SW-3x2x0.6", FP_SW, PINS_2, {"1": "RESET", "2": "GND"}, height_mm=0.6, note="RESET button pulling CHIP_PU low [REF-011] sch-4")
    # ---- R2 / C2: the CHIP_PU power-on delay (10 kohm x 1 uF); the scenarios check it against [REF-019] Table 2-13
    b.part("R2", "10k", "0201-10K-5%", FP_R0201, PINS_2, {"1": "3V3", "2": "RESET"}, height_mm=0.25, note="CHIP_PU pull-up [REF-011] sch-4",
           model=_res(10e3, 0.05, "SMD 0201 10K 5%", "sch-4"))
    b.part("C2", "1uF", "0201-1uF-16V", FP_C0201, PINS_2, {"1": "RESET", "2": "GND"}, height_mm=0.35, note="CHIP_PU RC power-on reset cap [REF-011] sch-4",
           model=_cap(1e-6, 16.0, 0.10, "SMD 0201 1uF 16V 10%", "sch-4"))
    b.part("UR26", "499R", "0201-499R-5%", FP_R0201, PINS_2, {"1": "U0TXD", "2": "U0_TXD"}, height_mm=0.25, note="UART0 TX series resistor [REF-011] sch-4")

    # ---- MCU supply decoupling and RF VDD3P3 pi-filter [REF-011] sch-4
    b.part("UC1", "100nF", "0201-100nF-10V", FP_C0201, PINS_2, {"1": "3V3", "2": "GND"}, height_mm=0.35, note="3V3 decoupling [REF-011] sch-4",
           model=_cap(100e-9, 10.0, 0.10, "SMD 0201 100nF 10V 10%", "sch-4"))
    b.part("UC2", "100nF", "0201-100nF-10V", FP_C0201, PINS_2, {"1": "3V3", "2": "GND"}, height_mm=0.35, note="3V3 decoupling [REF-011] sch-4",
           model=_cap(100e-9, 10.0, 0.10, "SMD 0201 100nF 10V 10%", "sch-4"))
    b.part("UC5", "10uF", "0402-10uF-10V", FP_C0402, PINS_2, {"1": "3V3", "2": "GND"}, height_mm=0.55, note="3V3 bulk decoupling [REF-011] sch-4",
           model=_cap(10e-6, 10.0, 0.20, "SMD 0402 10uF 10V 20%", "sch-4"))
    # ---- L2: [REF-011] prints the inductance only ("SMD 0201 2.0nH"); DCR, saturation current and tolerance unprinted
    b.part("L2", "2.0nH", "0201-2.0nH", FP_L0201, PINS_2, {"1": "VDD_3V3", "2": "3V3"}, height_mm=0.35, note="RF VDD3P3 filter inductor [REF-011] sch-4",
           model={"kind": "L", "l": 2.0e-9,
                  "src": "[REF-011] DeepBlueMbedded schematic sch-4: printed 'SMD 0201 2.0nH'; dcr, i_sat and tolerance "
                         "absent (not printed)"})
    b.part("UC12", "1uF", "0201-1uF-10V", FP_C0201, PINS_2, {"1": "VDD_3V3", "2": "GND"}, height_mm=0.35, note="RF VDD3P3 decoupling [REF-011] sch-4",
           model=_cap(1e-6, 10.0, 0.10, "SMD 0201 1UF 10V 10%", "sch-4"))
    b.part("UC14", "1uF", "0201-1uF-10V", FP_C0201, PINS_2, {"1": "3V3", "2": "GND"}, height_mm=0.35, note="3V3 decoupling beside L2 [REF-011] sch-4",
           model=_cap(1e-6, 10.0, 0.20, "SMD 0201 1UF 10V 20%", "sch-4"))
    b.part("UC16", "1uF", "0201-1uF-10V", FP_C0201, PINS_2, {"1": "3V3", "2": "GND"}, height_mm=0.35, note="3V3 decoupling [REF-011] sch-4",
           model=_cap(1e-6, 10.0, 0.20, "SMD 0201 1UF 10V 20%", "sch-4"))
    b.part("UC17", "100nF", "0201-100nF-16V", FP_C0201, PINS_2, {"1": "VDD_SPI", "2": "GND"}, height_mm=0.35, note="VDD_SPI internal flash rail decoupling [REF-011] sch-4")

    # =================================================================================================================
    #  Stage 5: 2.4 GHz ceramic chip antenna (ANT-C3) and RF matching pi-network [REF-011] sch-4
    #  NOTE: L1, UC6, and UC7 have NO printed values in [REF-011] sch-4 (listed as unread in NOTES.md; never invented).
    # =================================================================================================================
    ant_pins = [("1", "FEED", "passive"), ("2", "NC", "no_connect")]
    b.part("A1", "ANT-C3", "ANT-C3", fps["ant"], ant_pins, {"1": "ANT_FEED"}, height_mm=1.2, note="2.4 GHz ceramic chip antenna marked C3 in photo [REF-011] sch-4")
    b.part("L1", "UNPRINTED", "RF-MATCH-L1", FP_L0201, PINS_2, {"1": "ANT_FEED", "2": "LNA_IN"}, height_mm=0.35, note="RF match series element; value unprinted in [REF-011] sch-4 (see NOTES.md)")
    b.part("UC7", "UNPRINTED", "RF-MATCH-UC7", FP_C0201, PINS_2, {"1": "ANT_FEED", "2": "GND"}, height_mm=0.35, note="RF match antenna shunt; value unprinted in [REF-011] sch-4 (see NOTES.md)")
    b.part("UC6", "UNPRINTED", "RF-MATCH-UC6", FP_C0201, PINS_2, {"1": "LNA_IN", "2": "GND"}, height_mm=0.35, note="RF match IC shunt; value unprinted in [REF-011] sch-4 (see NOTES.md)")

    # =================================================================================================================
    #  Stage 6: WS2812 RGB LED and red indicator LED sharing GPIO48 [REF-011] sch-6
    # =================================================================================================================
    ws_pins = [("1", "GND", "power_in"), ("2", "DO", "output"), ("3", "VDD", "power_in"), ("4", "DI", "input")]
    # ---- LE1 VDD window (D-086: [REF-011] names "WS2812" in a 2.0 x 2.0 mm package, variant unread). Worldsemi's three
    #      2020 WS2812 sheets [REF-033] (WS2812B-2020 V1.5, WS2812C-2020, WS2812-2020 V1.0) all print, under "Absolute
    #      Maximum Ratings", power supply voltage VDD +3.7~+5.3 V: the maximum 5.3 V is the window's top. The 3.7 V is the
    #      supply range's floor, not a damage limit (a powered-off part at 0 V is not over-stressed, and V1.3 of the
    #      WS2812B-2020 sheet adds "power reverse connection will not be damaged"), so the window's bottom is the sheets'
    #      own floor for the part's other input, VI -0.3 V (VSS - 0.3 V). That 3V3 (3.28 V) runs the part below its
    #      3.7 V supply floor is a finding (NOTES.md "D-086 ratings"), which this window cannot judge.
    b.part("LE1", "WS2812", "WS2812-0807", FP_WS2812, ws_pins, {"1": "GND", "3": "3V3", "4": "GP48"}, height_mm=0.8, note="Addressable RGB LED on GPIO48 [REF-011] sch-6",
           abs_max_v={"VDD": {"min": -0.3, "max": 5.3}})
    b.part("WSR1", "10k (NC)", "0201-10K-DNP", FP_R0201, PINS_2, {"1": "3V3", "2": "GP48"}, height_mm=0.1, in_bom=False, note="DNP GPIO48 pull-up [REF-011] sch-6")
    b.part("R1", "1k", "0201-1K-5%", FP_R0201, PINS_2, {"1": "GP48", "2": "LED1_A"}, height_mm=0.25, note="Red LED current limiter [REF-011] sch-6")
    b.part("LED1", "Red LED", "0402-LED-RED", FP_LED0402, PINS_DIODE, {"1": "GND", "2": "LED1_A"}, height_mm=0.5, note="Plain red LED on GPIO48 [REF-011] sch-6")

    # =================================================================================================================
    #  Stage 7: Edge header pads (H1, H2) and back-side test / battery pads (J3..J6) [REF-011] sch-7, [REF-014]
    # =================================================================================================================
    h1_pins = [
        ("1", "GPIO7", "passive"), ("2", "GPIO6", "passive"), ("3", "GPIO5", "passive"),
        ("4", "GPIO4", "passive"), ("5", "GPIO3", "passive"), ("6", "GPIO2", "passive"),
        ("7", "GPIO1", "passive"), ("8", "RX", "passive"), ("9", "TX", "passive"),
    ]
    b.part(
        "H1", "EDGE_L_9P", "PCB-EDGE-9P", fps["edge9"], h1_pins,
        {"1": "GP7", "2": "GP6", "3": "GP5", "4": "GP4", "5": "GP3", "6": "GP2", "7": "GP1", "8": "U0RXD", "9": "U0_TXD"},
        height_mm=0.1, in_bom=False, note="Left edge 2.54 mm pads TX, RX, 1..7 [REF-011] sch-7 [REF-014]",
        model=dict(_HEADER_2P54),
    )

    h2_pins = [
        ("1", "5V", "passive"), ("2", "GND", "passive"), ("3", "3V3", "passive"),
        ("4", "GPIO13", "passive"), ("5", "GPIO12", "passive"), ("6", "GPIO11", "passive"),
        ("7", "GPIO10", "passive"), ("8", "GPIO9", "passive"), ("9", "GPIO8", "passive"),
    ]
    b.part(
        "H2", "EDGE_R_9P", "PCB-EDGE-9P", fps["edge9"], h2_pins,
        {"1": "VBUS", "2": "GND", "3": "3V3", "4": "GP13", "5": "GP12", "6": "GP11", "7": "GP10", "8": "GP9", "9": "GP8"},
        height_mm=0.1, in_bom=False, note="Right edge 2.54 mm pads 5V, GND, 3V3, 13..8 [REF-011] sch-7 [REF-014]",
        model=dict(_HEADER_2P54),
    )

    # ---- Back GPIO pad columns matching the photo silkscreen order (top to bottom) [REF-011] [REF-014]
    j3_pins = [
        ("1", "GPIO34", "passive"), ("2", "GPIO33", "passive"), ("3", "GPIO21", "passive"), ("4", "GPIO18", "passive"),
        ("5", "GPIO17", "passive"), ("6", "GPIO16", "passive"), ("7", "GPIO15", "passive"), ("8", "GPIO14", "passive"),
    ]
    b.part(
        "J3", "BACK_PADS_34_14", "PCB-TP-8", fps["back8"], j3_pins,
        {"1": "GP34", "2": "GP33", "3": "GP21", "4": "GP18", "5": "GP17", "6": "GP16", "7": "GP15", "8": "GP14"},
        height_mm=0.05, in_bom=False, note="Back test-pad column 34,33,21,18,17,16,15,14 [REF-014]",
    )

    j4_pins = [
        ("1", "GPIO38", "passive"), ("2", "GPIO37", "passive"), ("3", "GPIO36", "passive"), ("4", "GPIO35", "passive"),
    ]
    b.part(
        "J4", "BACK_PADS_38_35", "PCB-TP-4", fps["back4"], j4_pins,
        {"1": "GP38", "2": "GP37", "3": "GP36", "4": "GP35"},
        height_mm=0.05, in_bom=False, note="Back test-pad column 38,37,36,35 [REF-014]",
    )

    j5_pins = [
        ("1", "GPIO48", "passive"), ("2", "GPIO47", "passive"), ("3", "GPIO46", "passive"), ("4", "GPIO45", "passive"),
        ("5", "GPIO42", "passive"), ("6", "GPIO41", "passive"), ("7", "GPIO40", "passive"), ("8", "GPIO39", "passive"),
    ]
    b.part(
        "J5", "BACK_PADS_48_39", "PCB-TP-8", fps["back8"], j5_pins,
        {"1": "GP48", "2": "GP47", "3": "GP46", "4": "GP45", "5": "GP42", "6": "GP41", "7": "GP40", "8": "GP39"},
        height_mm=0.05, in_bom=False, note="Back test-pad column 48,47,46,45,42,41,40,39 per back photo silk [REF-011] [REF-014]",
    )

    bat_pins = [("1", "+", "passive"), ("2", "-", "passive")]
    b.part(
        "J6", "BAT_PADS", "PCB-BAT-2", fps["bat"], bat_pins,
        {"1": "BAT", "2": "GND"},
        height_mm=0.05, in_bom=False, note="Back B+ / B- battery pads [REF-011] sch-5 [REF-014]",
    )

    # =================================================================================================================
    #  Hand placement (every coordinate matched to the owner's HW-747 V0.0.2 front/back photo and [REF-014] pad grid)
    # =================================================================================================================
    # ---- Perimeter edge headers: rows 15.24 mm apart (x = 9.00 +/- 7.62 mm), centered vertically [REF-014]
    b.place("H1", 1.38, 11.75, 180.0, "top")       # rot=180 puts pin 9 (TX) at top y=1.59, pin 1 (7) at bottom y=21.91
    b.place("H2", 16.62, 11.75, 0.0, "top")        # rot=0 puts pin 1 (5V) at top y=1.59, pin 9 (8) at bottom y=21.91

    # ---- USB-C top-edge center, mouth pointing up (-Y, rot=180); courtyard overhang 1.45 mm (<= 1.50 mm gate limit)
    b.place("USB2", 9.00, 2.70, 180.0, "top")

    # ---- Top-left corner GPIO48 plain red LED + 1k resistor (marked "48" beside TX/RX in photo)
    # ---- rot=270 puts anode (pad 2) facing south toward R1 with room for LOOK-03 +/- signs above and below
    b.place("LED1", 3.00, 2.15, 270.0, "top")
    b.place("R1", 3.00, 4.95, 90.0, "top")

    # ---- Top-right corner blue charge LED + 1k resistor (marked "BAT" beside 5V/GND in photo)
    # ---- rot=270 puts anode (pad 2) facing south toward PR6 with room for LOOK-03 +/- signs above and below
    b.place("PD4", 15.00, 2.15, 270.0, "top")
    b.place("PR6", 15.00, 4.95, 90.0, "top")

    # ---- Front BOOT (left), 40 MHz crystal + load caps (center), and RST (right) right below USB-C pins
    # ---- CY1 at rot=180 uncrosses XTAL_P (left -> CC12 -> U1.54) and XTAL_N (right -> CC13 -> U1.53)
    b.place("K1", 4.65, 9.28, 0.0, "top")
    b.place("CY1", 9.00, 9.35, 180.0, "top")
    b.place("CC12", 7.80, 11.15, 0.0, "top")
    b.place("CC13", 10.20, 11.15, 0.0, "top")
    b.place("K2", 13.35, 9.28, 0.0, "top")

    # ---- ESP32-S3FH4R2 rotated +45 deg CCW (pin 1 dot at 9 o'clock, Espressif logo top-left per photo)
    # ---- 2026-12-16: moved from (9.22, 17.65) by (-0.48, -0.28) toward the photo's chip centre (about 9.15, 15.6).
    # ---- Cause named from the renders of the two red routes: the lower-right pin row (pins 15..28: GP10..GP21,
    # ---- USB D-/D+ and the U1.20 3V3 pin) had a ring of via sites only ~1 mm deep between its pad ends and the
    # ---- bottom edge / H2 / UC1 / WSR1, and the upper-left row (GP39..GP42, UART0, XTAL) had back-side parts (PC3,
    # ---- L2) and UR26 sitting in its via ring. The move deepens the lower-right ring by 0.54 mm; it is as far as the
    # ---- stock courtyards of TP1, PU2, UR26 and CC12 / CC13 allow. PC3, L2, UC5 and UR26 leave the upper-left ring.
    b.place("U1", 8.74, 17.37, 45.0, "top")

    # ---- 3.3 V LDO ME6217C33 left of U1 (rot=270 matches photo 3-pins-top and clears H1.4 silk), PC7/PC3 directly behind on B.Cu
    b.place("PU2", 4.04, 12.66, 270.0, "top")
    b.place("PC7", 5.50, 11.30, 0.0, "bottom")
    b.place("PC3", 5.85, 9.95, 0.0, "bottom")        # 2026-12-16: out of U1's upper-left via ring, still behind PU2's output corner

    # ---- TP4054 charger ("LTH7") right of U1 (photo right SOT-23-5), BAT output cap PC2 below it (pad 1 BAT up)
    b.place("TP1", 13.96, 12.66, 90.0, "top")
    b.place("PC2", 15.10, 15.85, 270.0, "top")

    # ---- WS2812 RGB LED lower-right of U1 (marked "48" beside pin 10 in photo) + DNP pull-up WSR1 (3V3 up, GP48 down)
    b.place("LE1", 14.15, 21.75, 0.0, "top")
    b.place("WSR1", 15.15, 19.25, 270.0, "top")

    # ---- Red ceramic chip antenna (bottom-left per photo) + planar Z-path RF pi-matching network right above feed pad
    b.place("A1", 4.45, 22.25, 0.0, "top")
    b.place("UC7", 2.85, 20.15, 90.0, "top")
    b.place("L1", 3.65, 20.15, 90.0, "top")
    b.place("UC6", 4.45, 20.15, 270.0, "top")

    # ---- MCU UART0 TX 499R, reset RC (R2, C2 behind U1.4), and decoupling caps near U1 supply corners (clear of back silk)
    b.place("UR26", 3.00, 6.85, 90.0, "top")         # 2026-12-16: out of U1's upper-left via ring, beside H1's TX pad it feeds
    b.place("R2", 11.40, 12.00, 0.0, "top")
    # ---- 2026-12-16 review RV-004: nothing behind U1's exposed pad (its shadow is the GND via field, and a supply via
    #      there would short to the EP on F.Cu). Each 0201 now sits radially in the band behind its own pin, between the
    #      EP edge and the pin row's escape-via ring, GND end inward; the move positions are U1-frame (u, v) offsets.
    b.place("C2", 5.59, 18.89, 45.0, "bottom")       # behind U1.4 CHIP_PU (u -3.30, v -1.15)
    b.place("UC1", 15.15, 17.65, 90.0, "top")
    b.place("UC2", 3.00, 16.05, 90.0, "top")
    b.place("UC16", 10.65, 20.13, 135.0, "bottom")   # 2026-12-16 RV-004: behind U1.20 VDD3P3_RTC (u -0.60, v 3.30)
    b.place("UC17", 11.80, 17.25, 0.0, "bottom")

    # ---- Back-side GPIO test-pad columns and B+/B- battery pads (rot=180 on bottom accounts for KiCad Y-mirror so
    # ---- pad 1 sits at top for J3/J4/J5 and B+ sits on the 5V/right-from-front side matching the back photo)
    b.place("J3", 14.55, 14.00, 180.0, "bottom")
    b.place("J4", 12.00, 10.50, 180.0, "bottom")
    b.place("J5", 3.35, 14.00, 180.0, "bottom")
    b.place("J6", 9.00, 1.95, 180.0, "bottom")

    # ---- Back-side BAT60B diode (1.1 mm below J6 for +/- signs), USB CC/series resistors aligned straight south
    # ---- without X-crossing (CC2 left, D-/D+ center, CC1 right), VBUS divider, and east-side charger PROG network
    b.place("PD1", 9.00, 5.15, 0.0, "bottom")
    b.place("UR4", 7.45, 7.35, 270.0, "bottom")
    b.place("UR2", 8.45, 7.35, 270.0, "bottom")
    b.place("UR3", 9.45, 7.35, 270.0, "bottom")
    b.place("UR1", 10.45, 7.35, 270.0, "bottom")
    b.place("PR1", 8.15, 9.25, 0.0, "bottom")       # 2026-12-16 RV-008: 0.5 mm down, widens the USB via channel under the UR row
    b.place("PR2", 9.85, 9.25, 0.0, "bottom")       # 2026-12-16 RV-008: 0.5 mm down, widens the USB via channel under the UR row
    b.place("PR4", 9.50, 11.00, 0.0, "bottom")       # 2026-12-16 RV-004: off U1's upper-right via ring, above its top corner
    b.place("PR3", 13.27, 9.20, 90.0, "bottom")      # 2026-12-16 review: behind TP1 in the J4-J3 gap, off U1's back
    b.place("PR5", 13.27, 11.00, 90.0, "bottom")     # 2026-12-16 review: behind TP1 in the J4-J3 gap, off U1's back
    b.place("L2", 5.17, 16.27, 135.0, "bottom")      # 2026-12-16 RV-004: behind U1.55/56 VDDA side (u -1.75, v -3.30)
    b.place("UC12", 4.99, 18.29, 45.0, "bottom")     # 2026-12-16 RV-004: behind U1.2/3 VDD3P3 (u -3.30, v -2.00)
    b.place("UC14", 5.70, 15.74, 135.0, "bottom")    # 2026-12-16 RV-004: beside L2, behind the upper-left row (u -1.00, v -3.30)
    b.place("UC5", 7.08, 13.73, 135.0, "bottom")     # 2026-12-16 RV-004/RV-007: radial behind U1.46 VDD3P3_CPU (u 1.40, v -3.75)

    # =================================================================================================================
    #  Net classes, planes, thermal GND vias, and antenna keepout (EMC-01, EMC-05)
    # =================================================================================================================
    # ---- POWER track 0.15 mm enters 0.40 mm QFN-56 pads cleanly; In1.Cu (GND) and In4.Cu (3V3) are dedicated inner
    #      planes (EMC-01). Design current (CUR-01, the most any one net carries continuously) is VBUS's, every
    #      continuous load summed from its sheet: the ESP32-S3 107.9 mA ([REF-019] Table 5-9, the largest row), the
    #      PCM5102A board fed from this 3V3 in the box 45 mA (DVDD 13 + AVDD/CPVDD 32 mA max, [REF-005] p9-10) and the
    #      TP4054 charging at 110 mA (PR3 10 kohm [REF-011] sch-5; IBAT 90/100/110 mA at RPROG 10k, [REF-024] p3):
    #      0.263 A. 3V3 carries the first two, BAT the third, GND returns them all. The LDO's 0.8 A IOUTMAX is a fault
    #      limit, not a continuous load.
    #      At D-084's 10 degC rise, 1.25 x 0.263 A needs about 0.33 mm on an inner 0.5 oz layer (k = 0.024) but well under
    #      0.15 mm on outer copper (k = 0.048), and the track cannot widen into the 0.4 mm QFN pitch. So POWER tracks stay
    #      on F.Cu / B.Cu; the GND and 3V3 planes on In1.Cu / In4.Cu still carry the bulk current inside.
    b.netclass("POWER", track=0.15, clearance=0.10, via=0.30, drill=0.15, nets=["VBUS", "3V3", "GND", "BAT", "VDD_3V3"],
               current_a=0.1079 + 0.045 + 0.110, layers=("F.Cu", "B.Cu"))
    b.netclass("USB", track=0.10, clearance=0.10, via=0.30, drill=0.15, nets=["USB_DP", "USB_DN", "USBD_P", "USBD_N"])
    b.netclass("RF", track=0.15, clearance=0.10, via=0.30, drill=0.15, nets=["LNA_IN", "ANT_FEED"])

    # ---- Thermal / return-path GND stitching vias inside U1.57 (5.6 x 5.6 mm EP at 8.74, 17.37), positioned in open
    #      pockets between back-side decoupling caps (UC14, UC16, C2, UC17) so EP ties directly to In1.Cu GND plane.
    b.stitch("GND", [(8.02, 18.12), (8.77, 17.37), (9.37, 16.57)], via=0.35, drill=0.15)   # moved with U1 by (-0.48, -0.28)

    # ---- Unbroken GND reference plane on In1.Cu and 3V3 plane on In4.Cu; no copper pours under the 2.4 GHz chip antenna (EMC-05)
    b.pour("GND", ("In1.Cu",), inset=0.35, priority=0, clearance=0.15, min_width=0.12, thermal_gap=0.15, thermal_width=0.20)
    b.pour("3V3", ("In4.Cu",), inset=0.35, priority=0, clearance=0.15, min_width=0.12, thermal_gap=0.15, thermal_width=0.20)
    b.keepout(
        [(2.50, 21.15), (7.10, 21.15), (7.10, 23.35), (2.50, 23.35)],
        src="DESIGN_STANDARDS.md EMC-05 / ceramic chip antenna clearance on inner and bottom copper",
        layers=("In1.Cu", "In2.Cu", "In3.Cu", "In4.Cu", "B.Cu"),
    )

    # ---- Board identification silkscreen matching back photo (kept clear of pads)
    b.silk_text("HW-747 V0.0.2", 9.0, 21.6, side="bottom", h=0.8)
    b.silk_text("ESP32-S3", 9.0, 20.1, side="bottom", h=0.8)

    # =================================================================================================================
    #  Rail window the circuit gate holds (STRESS-04). A board-local net, so it stays valid inside a System.
    # =================================================================================================================
    # 3V3 feeds VDDA, VDD3P3, VDD3P3_RTC and VDD3P3_CPU: [REF-019] Table 5-2 recommended input 3.0 / 3.3 / 3.6 V.
    # settle_s 2 ms: the scenarios plug the supply in at 1 ms. The chip must see its rails stable for tSTBL = 50 us
    # ([REF-019] Table 2-13) before CHIP_PU rises; the scenarios check that CHIP_PU is still below the reset level
    # (VIL_nRST max, 0.25 x VDD, Table 5-4) at 2.05 ms, so a rail inside its window from 2 ms on is inside it whenever
    # the chip can leave reset.
    b.net_limits("3V3", min=3.0, max=3.6, settle_s=0.002, net_class="power",
                 basis="[REF-019] ESP32-S3 datasheet v2.2 Table 5-2: VDDA / VDD3P3 / VDD3P3_RTC / VDD3P3_CPU 3.0..3.6 V; "
                       "settle 2 ms, the chip held in reset past it (Table 2-13 tSTBL, Table 5-4 VIL_nRST)")

    return b


def declare_circuit_world(b: bp.Board) -> None:
    """
    The standalone board's circuit world: ambient, the 5 V supply, the ESP32-S3's supply load and the scenarios. All of
    it is system-wide (board_pipeline.SYSTEM_WIDE), so it is declared only when this file runs as the board, never in
    build(), which the LidarAGL System imports. Every number cites its source beside it.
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

    # ---- The 5 V supply on the 5V pad, which [REF-011] wires straight to USB VBUS (no diode, BENCH B-PWR-03): D-001,
    #      one regulated 5 V rail feeds the S3 board over the harness. Its window and source impedance are not recorded
    #      (D-001: the converter's part number is not recorded), so the source is the nominal 5.0 V, ideal; the harness
    #      is the System's (pcb/lidaragl_box). A USB host on the same net is the same node (VBUS); no USB source model is
    #      declared because the box runs from the harness rail.
    # ---- cc_advertise_a (D-086): the rail's converter has no recorded rating (D-001), so the source is held to the
    #      least a source of the kind the module is built for must supply. Its USB-C port is a USB 2.0 sink with 5.1k Rd
    #      pull-downs and no CC sensing ([REF-011] sch-2), and its 5V pad is that VBUS: a USB Type-C source then owes it
    #      Default USB Power, "500 mA for USB 2.0 ports" ([REF-032] section 4.6.2.1 p218). D-001 also plans a USB 5 V
    #      supply to replace the converter.
    b.external_source("RAIL_5V", "dc_source", net="VBUS", gnd="GND", v=5.0, plugged=0, cc_advertise_a=0.5,
                      src="D-001 (DECISIONS.md): one regulated 5 V rail feeds the ESP32-S3 board; window and impedance "
                          "not recorded, so the nominal 5.0 V and an ideal source; cc_advertise_a 0.5 A: USB Type-C "
                          "R2.0 [REF-032] section 4.6.2.1 Default USB Power for a USB 2.0 port, the module being a USB 2.0 "
                          "Rd-only sink ([REF-011] sch-2); D-086 assumption: weakest rating of the source kind, converter "
                          "unrecorded")

    # ---- The ESP32-S3 as its supply load: a 0 V source behind r_src on 3V3 (NETLIST_SCHEMA section 4). [REF-019]
    #      Table 5-9 (3.3 V supply, 25 C), Modem-sleep (Wi-Fi clock-gated: D-002 keeps the radios off) at 240 MHz (the
    #      firmware's audio lock forces CPU_FREQ_MAX, audio.c), dual core running 128-bit instructions with every
    #      peripheral clock on: 107.9 mA typ, the largest row of the table. r_src = 3.3 V / 0.1079 A = 30.58 ohm. The
    #      table is typical only (no maximum is printed) and its note says PSRAM variants such as the fitted FH4R2 may
    #      draw more, so this load is the sheet's largest stated figure, not a bound. It heats nothing: [REF-019] gives
    #      no junction-to-ambient resistance and no junction maximum for the chip, so U1 has no thermal block (a source
    #      may heat only a part that has one).
    b.external_source("LOAD_U1", "dc_source", net="3V3", gnd="GND", v=0.0, r_src=3.3 / 0.1079,
                      src="[REF-019] ESP32-S3 datasheet v2.2 Table 5-9: Modem-sleep 240 MHz, dual core 128-bit, all "
                          "peripheral clocks on, 107.9 mA typ at 3.3 V (largest row; PSRAM variants may draw more)")

    b.scenario_dir(os.path.join(HERE, "scenarios"))


if __name__ == "__main__":
    _board = build()
    declare_circuit_world(_board)
    raise SystemExit(_board.run())
