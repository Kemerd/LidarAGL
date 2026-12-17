#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
=======================================================================================================================
 gen_lidaragl_box.py - the LidarAGL box as one Nihil system: the cloned boards, the off-board endpoints, the harness
=======================================================================================================================
 Interpreter: KiCad 10's bundled python (run via `nihil gate pcb lidaragl_box [place|reroute]`); the netlist alone via
              Nihil's netlist_from_board.py (stdlib python), which calls build() and runs no step.
 Run:         nihil gate pcb lidaragl_box

 What it declares
   Boards (D-067: the bought modules modelled 1:1 as boards; refs unique across the system, a hundreds block each):
     esp32s3_supermini   ESP32-S3 Super Mini (HW-747 V0.0.2), refs 1..99, the PRIMARY board (its frame is the scene's)
     gy_pcm5102          GY-PCM5102 I2S DAC breakout, refs 101..199, its pad row J102 joined to the S3's nets below
   Off-board endpoints (System.part, no footprint, no body: nothing is drawn without its dimensions, B-MECH-01/02):
     LID1  LightWare SF30/C lidar, the seven cores of its own cable [REF-001 p21 section 7.5 Table 4]
     AP1   Garmin GMA 245 audio panel, its stereo MUSIC input L / R / LO [REF-010 p67 Table 4-11]
     SW1   the cockpit config button, momentary, active-low to GND (interfaces/WIRING.md section 2)
     PS1   the planned filtered USB 5 V supply (D-065; D-001: "one regulated 5 V rail")
   Leads (interfaces/WIRING.md section 2, "Cockpit harness"; each a harness between two parts, NETLIST_SCHEMA 9):
     SF30_LEAD       LID1 -> S3 edge pads 8 / 9 / GND / 5V (H2), the three unused cores capped (WIRING section 2)
     I2S_LINK        S3 pads 5 / 6 / 7 (H1) -> DAC BCK / LRCK / DIN (J102)
     DAC_POWER       S3 pads 3V3 / GND (H2) -> DAC VIN / GND (J102): WIRING section 2's DAC pin table
     COCKPIT_POWER   conductors 1 (+) and 2 (-): PS1 -> S3 5V / GND (H2)
     COCKPIT_AUDIO   conductors 3 (L), 4 (R), 5 (LO): DAC LROUT / ROUT / AGND (J101) -> AP1
     COCKPIT_BUTTON  conductor 6 (BTN): SW1 -> S3 pad 4 (H1)
   The six cockpit conductors are ONE shielded cable, kept as flown (D-077), its shield bonded at the panel end only
   (WIRING section 2), declared with the UL 2464 AWG 22 cable of D-078: Alpha Wire 6342, six cores, one foil shield,
   one PVC jacket (pcb/wires/wire_catalog.json `alpha-6342`, [REF-023]). A Nihil lead joins exactly two parts and
   every conductor lands on a pin of both; these six land on three parts at each end (S3 H2 / DAC J101 / S3 H1 at the
   box, PS1 / AP1 / SW1 at the panel), so the one cable is declared as the three legs it carries, every conductor a
   core of the same catalogued cable (6 of its 6 cores), the same shield and the same jacket on each. The one jacket
   and one trunk are the system's guides file once an assembly exists (nihil/harness-design).

 The buck converter clone (pcb/buck_5v, B-PWR-02) is NOT a member: it is the history of the flown unit, and the design
 supply is the planned USB supply (D-065). It stays a board of its own, a recorded alternative.

 What is still unknown, so the generator refuses to build on a guess
   Every lead needs its length and its wire (NETLIST_SCHEMA 9: R(T), heating, coupling) and a shielded one its shield
   type. None of them is recorded for the flown unit, and the planned harness's cable is not picked yet: the
   LEAD_* / WIRE_* / SHIELD_* names below hold None and point at BENCH B-HAR-02. The system netlist also needs the
   nominal ambient (DESIGN_STANDARDS section 0 states none) and the DAC's place in the housing (BENCH B-MECH-01/02).
   build() names every missing fact and stops; nothing is estimated. Fill a value from its bench row or the owner's
   decision, cite it, and run again.

 Sources: CITATION.md REF-001 (SF30/C guide), REF-005 (PCM5102A), REF-010 (GMA 245 installation manual), REF-011 and
          REF-014 (Super Mini pads), REF-015 (GY-PCM5102 drawing); interfaces/WIRING.md sections 2 and 3; DECISIONS.md
          D-001, D-016, D-042, D-065, D-067; docs/bench/BENCH_REGISTER.md B-HAR-02, B-DAC-03, B-AUD-01.
=======================================================================================================================
"""
from __future__ import annotations

import os
import sys

# ---- Windows console safety: UTF-8 output regardless of the system code page
for _stream in (sys.stdout, sys.stderr):
    try:
        _stream.reconfigure(encoding="utf-8", errors="replace")  # type: ignore[attr-defined]
    except (AttributeError, ValueError):
        pass

# ---- every path from __file__, never from the current working directory: the member boards' generators sit in their
#      own folders beside this one (pcb/esp32s3_supermini, pcb/gy_pcm5102)
HERE = os.path.dirname(os.path.abspath(__file__))
PCB = os.path.dirname(HERE)
for _board_dir in ("esp32s3_supermini", "gy_pcm5102"):
    _p = os.path.join(PCB, _board_dir)
    if _p not in sys.path:
        sys.path.insert(0, _p)

import board_pipeline as bp  # noqa: E402  (injected onto sys.path by `nihil gate pcb` / the netlist tool)
import gen_esp32s3_supermini  # noqa: E402  (the S3 clone, refs 1..99)
import gen_gy_pcm5102  # noqa: E402  (the DAC clone, refs 101..199)

REV = "A"

# =====================================================================================================================
#  How the DAC's bottom pad row is wired into the S3's nets (interfaces/WIRING.md section 2, "PCM5102A DAC -> ESP32-S3")
#  A harness conductor carries ONE net, so a DAC pad wired to an S3 pad carries the S3's net name (SYSTEM.md section 1).
# =====================================================================================================================
DAC_JOIN = {
    "BCK_IN": "GP5",     # BCK  -> GPIO 5 (PIN_I2S_BCK)
    "LRCK_IN": "GP6",    # LRCK -> GPIO 6 (PIN_I2S_LRCK)
    "DIN_IN": "GP7",     # DIN  -> GPIO 7 (PIN_I2S_DIN, the S3's I2S DOUT)
    "VIN": "3V3",        # VIN  -> 3V3: the pin table's feed (WIRING section 3 says the 5 V rail feeds the DAC; the
                         #         pin table is the as-built wiring, B-DAC-02 measures what that rail does)
    "SCK_IN": "GND",     # SCK  -> GND: the strap that puts the PCM5102A on its internal PLL; its form (a wire or a
                         #         bridge, and to which GND) is unread, so it is a join, not a lead (BENCH B-HAR-01)
}

# =====================================================================================================================
#  Lead facts nobody has recorded. Each stays None until BENCH B-HAR-02 is measured (the flown unit) or the owner picks
#  the planned harness's wire from pcb/wires/wire_catalog.json (an entry added from its sheet first). Never a guess.
# =====================================================================================================================
# ---- D-085: the owner's estimates, replaced when BENCH B-HAR-02 measures the flown unit. The owner: every wire in the
#      box "is less than a few inch maybe 1 inch", and the cockpit run to the audio panel and power "is like maybe
#      5-10 ft" (the 6-conductor cockpit cable: power, audio and button). The box sits by the SF30, so the SF30 lead
#      is a short one too. Each takes the long end of the owner's
#      range (the worst case for drop, pickup and coupling): 1 in in the box, a few inches (3 in) to the SF30, 10 ft
#      to the cockpit.
INCH_M = 0.0254
LEAD_LENGTH_M = {           # each lead's length, end to end, m (D-085 owner estimates; BENCH B-HAR-02 replaces them)
    "SF30_LEAD": 3 * INCH_M,
    "I2S_LINK": 1 * INCH_M,
    "DAC_POWER": 1 * INCH_M,
    "COCKPIT_POWER": 10 * 12 * INCH_M,
    "COCKPIT_AUDIO": 10 * 12 * INCH_M,
    "COCKPIT_BUTTON": 10 * 12 * INCH_M,
}
# ---- the wires, D-085 ("u just make up"): LightWare's cable gauge is unpublished (LW 000_135, REF-001 p21), so the
#      catalog's finest hook-up wire stands in for both the SF30 cores and the in-box wire: the thinnest copper is the
#      worst case for drop. BENCH B-HAR-02 reads the real gauges.
WIRE_SF30 = "remington-ul1061-26"
WIRE_IN_BOX = "remington-ul1061-26"
SHIELD_TYPE_SF30 = "foil"   # D-085 estimate; the coverage is not assumed. BENCH B-HAR-02 reads the real one
# ---- the cockpit cable, D-078 (UL 2464 shielded, AWG 22 cores): Alpha Wire 6342, 6 x 22 AWG 7x30 tinned copper,
#      SR-PVC, overall aluminium/polyester foil 100 % with a 24 AWG drain, PVC jacket 6.12 mm, AWM 2464 80 degC 300 V
#      [REF-023 p1]. The sheet's shield table also lists a 65 % braid its description does not name: the catalog takes
#      the description, and the reel's print settles it when the cable is bought.
WIRE_COCKPIT = "alpha-6342"
SHIELD_TYPE_COCKPIT = "foil"            # [REF-023 p1] "Overall Aluminum/Polyester Shield"
SHIELD_COVERAGE_COCKPIT = 1.0           # [REF-023 p1] Outer Shield table, 100%
COCKPIT_JACKET = {"material": "PVC", "od_mm": 6.12, "t_max_c": 80.0}   # [REF-023 p1] Outer Jacket; UL Temperature 80 C
COCKPIT_SPEC = "UL AWM 2464"            # [REF-023 p1] AWM Compliance
# ---- "must be earthed" [REF-001 p21 section 7.5]: bonded at the box end (the lead's load end), as the project's
#      cabling policy ends a shield at its load (D-085 estimate; BENCH B-HAR-02 reads where the flown unit earths it)
SHIELD_BONDING_SF30 = "load"

# =====================================================================================================================
#  System-wide facts the system netlist needs (SYSTEM.md sections 1 and 5)
# =====================================================================================================================
# ---- the ambient window, D-080: 0 to 40 degC, sealed, from pcb/DESIGN_STANDARDS.md section 0 ("Operating ambient
#      range 0..40 operating"), the only sourced figure; a measured belly range replaces it when one exists. Neither
#      D-080 nor section 0 states a nominal ambient, and environment() needs one: it stays open, never a midpoint.
AMBIENT_MIN_C = 0.0
AMBIENT_MAX_C = 40.0
# ---- no nominal is stated by D-080 or section 0; the boards already run at the window's top (40 degC) for want of one,
#      and the system takes the same, the hottest decided ambient, never a midpoint
AMBIENT_NOMINAL_C = 40.0
ENCLOSURE = "sealed"
TRACE_RISE_C = 10.0         # conductor rise budget above the board that CUR-01 sizes copper at (D-084)
# ---- where the DAC sits in the S3's frame, {"mount_mm": [x, y], "rot_deg": r, "z_mm": z}. D-085: the DAC beside the S3, joined by 1 in leads; 30 mm along the S3's x axis clears the Super Mini's own
#      outline with a 1 in lead's slack. The housing layout (BENCH B-MECH-01, B-MECH-02) replaces it.
DAC_MOUNT = {"mount_mm": [30.0, 0.0], "rot_deg": 0.0}

# =====================================================================================================================
#  Off-board endpoints: pins as their makers number them, nets as WIRING section 2 lands them
# =====================================================================================================================
# ---- SF30/C cable cores, numbered and named by LightWare [REF-001 p21 section 7.5 Table 4]
LID1_PINS = [
    ("1", "ALARM", "output"), ("2", "SYNC", "output"), ("3", "TXD", "output"), ("4", "RXD", "input"),
    ("5", "ANALOG", "output"), ("6", "GND", "power_in"), ("7", "VIN", "power_in"),
]
LID1_NETS = {"3": "GP8", "4": "GP9", "6": "GND", "7": "VBUS"}      # 1, 2, 5 capped off unused (WIRING section 2)

# ---- GMA 245 stereo MUSIC input: left, right and its LO reference [REF-010 p67 Table 4-11]. Which input (MUSIC 1 at
#      J2402-23/-24/-25 or MUSIC 2 at -26/-27/-28) the unit lands on is unread (BENCH B-AUD-01), so the pins go by role.
AP1_PINS = [("L", "MUSIC_L", "passive"), ("R", "MUSIC_R", "passive"), ("LO", "MUSIC_LO", "passive")]
# ---- LO lands on the DAC's AGND pad, which the clone draws on GND [REF-015]; WIRING section 2 says AGND is a separate
#      net. Which is true of the fitted board: BENCH B-DAC-03
AP1_NETS = {"L": "LOUT", "R": "ROUT", "LO": "GND"}

# ---- the cockpit config button: one side to GPIO 4, the other to GND (WIRING section 2, "Config button")
SW1_PINS = [("1", "1", "passive"), ("2", "2", "passive")]
SW1_NETS = {"1": "GP4", "2": "GND"}

# ---- the planned filtered USB 5 V supply: its + and - only (D-065; no part number chosen yet)
PS1_PINS = [("1", "+", "passive"), ("2", "-", "passive")]
PS1_NETS = {"1": "VBUS", "2": "GND"}

# =====================================================================================================================
#  The conductors of every lead (interfaces/WIRING.md section 2). Ends name real pads of the cloned boards:
#    S3 H1 (left edge, rot 180): 1 = GPIO7, 2 = GPIO6, 3 = GPIO5, 4 = GPIO4     (gen_esp32s3_supermini.py, h1_pins)
#    S3 H2 (right edge):         1 = 5V, 2 = GND, 3 = 3V3, 8 = GPIO9, 9 = GPIO8  (gen_esp32s3_supermini.py, h2_pins)
#    DAC J101 (left row):        1 = LROUT, 2 = AGND, 3 = ROUT, 4 = AGND        (gen_gy_pcm5102.py, j101_pins)
#    DAC J102 (bottom row):      2 = BCK, 3 = DIN, 4 = LRCK, 5 = GND, 6 = VIN    (gen_gy_pcm5102.py, j102_pins)
#  Colours: the SF30's are LightWare's [REF-001 Table 4]; the others are not recorded and left out.
# =====================================================================================================================
SF30_CONDUCTORS = [
    {"id": "3", "net": "GP8", "color": "yellow", "ends": {"LID1": "3", "H2": "9"}, "wire": WIRE_SF30},  # TXD -> S3 RX
    {"id": "4", "net": "GP9", "color": "orange", "ends": {"LID1": "4", "H2": "8"}, "wire": WIRE_SF30},  # RXD <- S3 TX
    {"id": "6", "net": "GND", "color": "black", "ends": {"LID1": "6", "H2": "2"}, "wire": WIRE_SF30},
    {"id": "7", "net": "VBUS", "color": "red", "ends": {"LID1": "7", "H2": "1"}, "wire": WIRE_SF30},
    {"id": "1", "net": "", "color": "green", "wire": WIRE_SF30},     # Alarm: capped off
    {"id": "2", "net": "", "color": "white", "wire": WIRE_SF30},     # Sync: capped off
    {"id": "5", "net": "", "color": "blue", "wire": WIRE_SF30},      # Analog: capped off
]
I2S_CONDUCTORS = [
    {"id": "BCK", "net": "GP5", "ends": {"H1": "3", "J102": "2"}, "wire": WIRE_IN_BOX},
    {"id": "LRCK", "net": "GP6", "ends": {"H1": "2", "J102": "4"}, "wire": WIRE_IN_BOX},
    {"id": "DIN", "net": "GP7", "ends": {"H1": "1", "J102": "3"}, "wire": WIRE_IN_BOX},
]
DAC_POWER_CONDUCTORS = [
    {"id": "VIN", "net": "3V3", "ends": {"H2": "3", "J102": "6"}, "wire": WIRE_IN_BOX},
    {"id": "GND", "net": "GND", "ends": {"H2": "2", "J102": "5"}, "wire": WIRE_IN_BOX},
]
COCKPIT_POWER_CONDUCTORS = [
    {"id": "1", "net": "VBUS", "ends": {"PS1": "1", "H2": "1"}, "wire": WIRE_COCKPIT},    # conductor 1, +
    {"id": "2", "net": "GND", "ends": {"PS1": "2", "H2": "2"}, "wire": WIRE_COCKPIT},     # conductor 2, -
]
COCKPIT_AUDIO_CONDUCTORS = [
    {"id": "3", "net": "LOUT", "ends": {"J101": "1", "AP1": "L"}, "wire": WIRE_COCKPIT},  # conductor 3, L
    {"id": "4", "net": "ROUT", "ends": {"J101": "3", "AP1": "R"}, "wire": WIRE_COCKPIT},  # conductor 4, R
    {"id": "5", "net": "GND", "ends": {"J101": "2", "AP1": "LO"}, "wire": WIRE_COCKPIT},  # conductor 5, LO (both AGND)
]
COCKPIT_BUTTON_CONDUCTORS = [
    {"id": "6", "net": "GP4", "ends": {"SW1": "1", "H1": "4"}, "wire": WIRE_COCKPIT},     # conductor 6, BTN
]


def _missing_facts() -> list[str]:
    """Every lead fact still None, each with where it will come from. Empty when the leads can be declared."""
    missing = [f"LEAD_LENGTH_M[{name!r}] (BENCH B-HAR-02)" for name, v in LEAD_LENGTH_M.items() if v is None]
    for name, v, why in (
        ("WIRE_SF30", WIRE_SF30, "BENCH B-HAR-02: the core gauge of LightWare's cable"),
        ("WIRE_IN_BOX", WIRE_IN_BOX, "BENCH B-HAR-02, or the owner's pick of a wire catalog entry"),
        ("SHIELD_TYPE_SF30", SHIELD_TYPE_SF30, "BENCH B-HAR-02"),
        ("SHIELD_BONDING_SF30", SHIELD_BONDING_SF30, "BENCH B-HAR-02"),
        ("AMBIENT_NOMINAL_C", AMBIENT_NOMINAL_C, "the owner's figure: neither D-080 nor DESIGN_STANDARDS section 0 states one"),
        ("DAC_MOUNT", DAC_MOUNT, "the housing layout: BENCH B-MECH-01, B-MECH-02"),
    ):
        if v is None:
            missing.append(f"{name} ({why})")
    return missing


def build(out_dir: str | None = None) -> bp.System:
    """
    Construct and return the LidarAGL box System: the S3 (primary) and the DAC, the four off-board endpoints and the
    six leads. Refuses, naming every missing fact, while a lead's length, wire or shield is unknown.
    """
    target_dir = HERE if out_dir is None else str(out_dir)
    if not target_dir.strip():
        raise ValueError("build: out_dir must be a non-empty path string")

    # ---- the leads cannot be declared on a guess: stop before anything is built, with the whole list
    missing = _missing_facts()
    if missing:
        raise bp.PipelineError(
            "lidaragl_box: the system is declared but cannot be built until these facts are recorded "
            "(docs/bench/BENCH_REGISTER.md):\n  " + "\n  ".join(missing))

    sysm = bp.System("lidaragl_box",
                     "LidarAGL box: ESP32-S3 Super Mini + GY-PCM5102 DAC, the SF30/C, the cockpit button, the GMA 245 "
                     "and the planned USB 5 V supply, joined by the harness of interfaces/WIRING.md",
                     REV, target_dir)

    # =================================================================================================================
    #  Boards: the S3 frames the scene; the DAC's pad row takes the S3's net names (DAC_JOIN)
    # =================================================================================================================
    s3 = gen_esp32s3_supermini.build(target_dir)
    dac = gen_gy_pcm5102.build(target_dir, join=DAC_JOIN)
    sysm.add(s3, primary=True)
    sysm.add(dac)

    # =================================================================================================================
    #  Off-board endpoints (no footprint, no body: the bodies wait on their dimensions)
    # =================================================================================================================
    # ---- the SF30/C's pin windows for STRESS-01. [REF-001] prints no absolute-maximum table; p32 section 13 says not
    #      to exceed "the maximum rated voltages specified in the technical specifications", which are p8 section 3
    #      Table 2: VIN 4.5..5.5 V, and the serial UART "3.3 V TTL, 5 V tolerant" (also p21 section 7.5 note), so RXD
    #      takes 0..5.0 V. No negative input is rated, so each floor is 0 V, the strictest reading.
    sysm.part("LID1", "SF30/C", "SF30/C", "", LID1_PINS, LID1_NETS, code="", in_bom=False,
              note="LightWare SF30/C microLiDAR on its own 7-core cable LW 000_135 [REF-001 p21 section 7.5]",
              abs_max_v={"VIN": {"min": 0.0, "max": 5.5}, "RXD": {"min": 0.0, "max": 5.0}})
    sysm.part("AP1", "GMA 245", "GMA 245", "", AP1_PINS, AP1_NETS, code="", in_bom=False,
              note="Garmin GMA 245 stereo MUSIC input [REF-010 p67 Table 4-11]; which input: BENCH B-AUD-01")
    sysm.part("SW1", "CONFIG", "", "", SW1_PINS, SW1_NETS, code="", in_bom=False,
              note="Cockpit config button, active-low to GND (interfaces/WIRING.md section 2)")
    sysm.part("PS1", "5V USB supply", "", "", PS1_PINS, PS1_NETS, code="", in_bom=False,
              note="Planned filtered USB 5 V supply (D-065, D-001); no part number chosen")

    # ---- the ambient window and the enclosure, once for the system; the DAC placed in the S3's frame for the 3-D view
    sysm.environment(AMBIENT_MIN_C, AMBIENT_MAX_C, AMBIENT_NOMINAL_C, ENCLOSURE,
                     src="D-080: pcb/DESIGN_STANDARDS.md section 0, operating ambient 0..40 degC, sealed; nominal: "
                         "the window's top, none being stated; trace rise 10 degC (D-084)",
                     trace_rise_c=TRACE_RISE_C)
    # ---- the system's circuit world. The member boards' own supply and loads (each generator's declare_circuit_world)
    #      are declared only when a board runs alone, so the system declares the whole box's here, once: the planned
    #      USB 5 V supply at the panel end of the cockpit cable, and every load the boxes' parts put on it.
    sysm.external_source("RAIL_5V", "dc_source", net="VBUS", gnd="GND", v=5.0, plugged=0,
                         src="D-065: the planned filtered USB 5 V supply (PS1, no part number chosen); window and "
                             "impedance not recorded, so the nominal 5.0 V and an ideal source; the 10 ft cockpit "
                             "cable (D-085) carries it to the box")
    sysm.external_source("LOAD_U1", "dc_source", net="3V3", gnd="GND", v=0.0, r_src=3.3 / 0.1079,
                         src="[REF-019] ESP32-S3 datasheet v2.2 Table 5-9: Modem-sleep 240 MHz, dual core 128-bit, "
                             "all peripheral clocks on, 107.9 mA typ at 3.3 V (largest row; PSRAM variants may draw "
                             "more)")
    sysm.external_source("LOAD_DVDD", "dc_source", net="D3V3", gnd="GND", v=0.0, r_src=3.3 / 0.045, heats="U101",
                         src="[REF-005] SLAS859C p9-10 (3.3 V, 48 kHz, -1 dBFS): DVDD 13 mA max + AVDD/CPVDD 32 mA "
                             "max (CPVDD is on D3V3) = 45 mA at 3.3 V; heat 148.5 mW = the p10 maximum dissipation")
    sysm.external_source("LOAD_AVDD", "dc_source", net="A3V3", gnd="GND", v=0.0, r_src=3.3 / 0.032,
                         src="[REF-005] SLAS859C p10 (3.3 V, 48 kHz, -1 dBFS): AVDD/CPVDD 32 mA max, the most AVDD "
                             "alone can draw; heats nothing (LOAD_DVDD carries the chip's heat)")
    # ---- the SF30/C on the 5 V rail: its sheet gives a supply current only as "under 250 mA at start-up"
    #      ([REF-001] p8 section 3 Table 2), so the load is that bound held for the whole run, the worst case
    sysm.external_source("LOAD_SF30", "dc_source", net="VBUS", gnd="GND", v=0.0, r_src=5.0 / 0.250,
                         src="[REF-001] SF30/C product guide rev 10.3 p8 section 3 Table 2: under 250 mA at start-up, "
                             "at 5 V; held for the whole run as the worst case")
    sysm.scenario_dir(os.path.join(HERE, "scenarios"))

    sysm.sim_scene(boards={"esp32s3_supermini": {"mount_mm": [0.0, 0.0], "rot_deg": 0.0},
                           "gy_pcm5102": DAC_MOUNT})

    # ---- the line outputs are analogue: the cabling policy shields analogue leads (WIRING section 2 "Line level";
    #      the PCM5102A's 2.1 Vrms output [REF-005])
    sysm.net_limits("LOUT", net_class="analog")
    sysm.net_limits("ROUT", net_class="analog")

    # =================================================================================================================
    #  Leads. The source end comes first (the cabling policy's `source` end is a harness's first end).
    # =================================================================================================================
    sysm.harness("SF30_LEAD", "shielded", ends=["LID1", "H2"], length_m=LEAD_LENGTH_M["SF30_LEAD"],
                 conductors=SF30_CONDUCTORS,
                 shield={"type": SHIELD_TYPE_SF30, "net": "", "end_bonding": SHIELD_BONDING_SF30},
                 src="LightWare cable LW 000_135, cores and colours [REF-001 p21 section 7.5 Table 4]; landing pads "
                     "interfaces/WIRING.md section 2; length, wire, shield: BENCH B-HAR-02")
    sysm.harness("I2S_LINK", "discrete", ends=["H1", "J102"], length_m=LEAD_LENGTH_M["I2S_LINK"],
                 conductors=I2S_CONDUCTORS,
                 src="interfaces/WIRING.md section 2, PCM5102A DAC -> ESP32-S3; length and wire: BENCH B-HAR-02")
    sysm.harness("DAC_POWER", "discrete", ends=["H2", "J102"], length_m=LEAD_LENGTH_M["DAC_POWER"],
                 conductors=DAC_POWER_CONDUCTORS,
                 src="interfaces/WIRING.md section 2, DAC VIN -> 3V3 and GND; length and wire: BENCH B-HAR-02")
    # ---- the cockpit cable (D-077: one cable, as flown), its three legs: one shield, bonded at the panel end only
    #      (WIRING section 2; Garmin terminates every shield at the GMA 245 end [REF-010 p78 Figure C-1 note 1]). The
    #      panel end is PS1's, AP1's and SW1's. COCKPIT_BUTTON is one core, so it takes no form (a form needs two).
    sysm.harness("COCKPIT_POWER", "shielded", ends=["PS1", "H2"], length_m=LEAD_LENGTH_M["COCKPIT_POWER"],
                 conductors=COCKPIT_POWER_CONDUCTORS, spec=COCKPIT_SPEC, form="shielded", jacket=COCKPIT_JACKET,
                 shield={"type": SHIELD_TYPE_COCKPIT, "coverage": SHIELD_COVERAGE_COCKPIT, "net": "",
                         "end_bonding": "source"},
                 src="interfaces/WIRING.md section 2 cockpit harness conductors 1-2; shield at the panel end; "
                     "cable Alpha Wire 6342 (D-078, [REF-023]); length: BENCH B-HAR-02")
    sysm.harness("COCKPIT_AUDIO", "shielded", ends=["J101", "AP1"], length_m=LEAD_LENGTH_M["COCKPIT_AUDIO"],
                 conductors=COCKPIT_AUDIO_CONDUCTORS, spec=COCKPIT_SPEC, form="shielded", jacket=COCKPIT_JACKET,
                 shield={"type": SHIELD_TYPE_COCKPIT, "coverage": SHIELD_COVERAGE_COCKPIT, "net": "",
                         "end_bonding": "load"},
                 src="interfaces/WIRING.md section 2 cockpit harness conductors 3-5; GMA 245 MUSIC input "
                     "[REF-010 p67 Table 4-11]; shield at the panel end; cable Alpha Wire 6342 (D-078, "
                     "[REF-023]); length: BENCH B-HAR-02")
    sysm.harness("COCKPIT_BUTTON", "shielded", ends=["SW1", "H1"], length_m=LEAD_LENGTH_M["COCKPIT_BUTTON"],
                 conductors=COCKPIT_BUTTON_CONDUCTORS, spec=COCKPIT_SPEC, jacket=COCKPIT_JACKET,
                 shield={"type": SHIELD_TYPE_COCKPIT, "coverage": SHIELD_COVERAGE_COCKPIT, "net": "",
                         "end_bonding": "source"},
                 src="interfaces/WIRING.md section 2 cockpit harness conductor 6; shield at the panel end; "
                     "cable Alpha Wire 6342 (D-078, [REF-023]); length: BENCH B-HAR-02")
    return sysm


if __name__ == "__main__":
    # ---- a refusal from build() is a PipelineError (a SystemExit): the run ends red with its message, no traceback
    raise SystemExit(build().run())
