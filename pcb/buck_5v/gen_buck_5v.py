#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
=======================================================================================================================
 gen_buck_5v.py - outline-and-pads model of the 5 V step-down (buck) module the unit flies on today
=======================================================================================================================
 Interpreter: KiCad 10's bundled python (run via `nihil gate pcb buck_5v [place|reroute]`).
 Run:         nihil gate pcb buck_5v

 Purpose
   Pipeline model of the bought 5 V buck module (owner decision D-067) so the project's System and the wiring
   harness of interfaces/WIRING.md can attach to its four pads. It is a model of an off-the-shelf module, NOT a board
   to fabricate or order.

 What is modelled, and why only that
   - The regulator is UNREAD: the owner's product photo does not resolve its marking (BENCH B-PWR-02). One seller
     page of a module with the same 17.5 x 12.3 x 4.3 mm outline names MP1584EN [REF-021], but that does not show it
     is the fitted module's chip, and the photo's parts disagree with that chip's own application circuit (NOTES.md).
     No regulator is named and no schematic is drawn from a guess.
   - The photo itself is not in the project (it was shown to the lead, then described in the brief and in
     docs/bench/BENCH_REGISTER.md B-PWR-02), so no part position can be read from it. The inductor, diode and
     capacitors the description lists are therefore not placed either: their places and packages are unread.
   - What is modelled: the 17.5 x 12.3 mm outline and the four plated corner pads IN+, IN-, OUT+, OUT- that the
     harness solders to. Pad size, drill, corner inset and which corner carries which name are reasoned, not read
     (NOTES.md, BENCH B-PWR-02).

 Coordinates
   Board millimetres, back silk read with IN on the left and OUT on the right (the photo's arrow runs IN to OUT):
   x right (0..17.5), y down (0..12.3).

 Reference designator block: 201..299 (third board of the future multi-board System; unique across all boards).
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

BOARD = "buck_5v"
REV = "BUCK-5V"

# =====================================================================================================================
#  Outline (owner's product photo as dimensioned, BENCH B-PWR-02; the same figure on the seller page [REF-021])
# =====================================================================================================================
BOARD_W_MM = 17.5           # long side, IN end to OUT end
BOARD_H_MM = 12.3           # short side
MODULE_H_MM = 4.3           # overall height on the photo (tallest part above the board), recorded for the System

# ---- Corner pads: reasoned values, not read (no dimension of the pads is given on the photo or the seller page)
PAD_DIA = 1.60              # plated ring diameter
PAD_DRILL = 0.80            # hole diameter
PAD_INSET = 1.20            # pad centre in from both edges of its corner


def _declare_custom_footprints(b: bp.Board) -> str:
    """One plated round corner pad; the four corner parts share it."""
    if b is None:
        raise ValueError("_declare_custom_footprints: board instance must not be None")
    return b.custom_footprint(
        "BUCK_5V_CornerPad", [{"num": "1", "kind": "thru_hole", "shape": "circle", "at": (0.0, 0.0),
                               "size": (PAD_DIA, PAD_DIA), "drill": PAD_DRILL}],
        descr="Plated corner pad of the 5 V buck module; ring, drill and inset reasoned, BENCH B-PWR-02",
        courtyard=(2.0, 2.0), body=(1.7, 1.7), attr="through_hole",
    )


def build(out_dir: str | None = None) -> bp.Board:
    """
    Construct and return the buck module Board declaration. No system-wide declarations (environment, stress,
    harnesses, scenarios), so it can be added to a multi-board System with System.add().
    """
    target_dir = HERE if out_dir is None else str(out_dir)
    if not target_dir.strip():
        raise ValueError("build: out_dir must be a non-empty path string")

    b = bp.Board(
        BOARD,
        "5 V step-down module outline and pads model of bought module",
        REV,
        target_dir,
        layers=2,               # real layer count not known; there is no copper to route in this model
        thickness=1.6,          # pipeline default; real thickness not measured (BENCH B-PWR-02)
        router="negotiated",
        company="Bought module model (not to order)",
    )

    # ---- Rectangular outline as dimensioned on the photo (corner radius not given: square)
    b.outline([(0.0, 0.0), (BOARD_W_MM, 0.0), (BOARD_W_MM, BOARD_H_MM), (0.0, BOARD_H_MM)])

    fp_pad = _declare_custom_footprints(b)

    # =================================================================================================================
    #  Stage PADS: the four corner pads. Each pad is its own part so the harness names it by its silk (J201.1 = IN+).
    #  No pad carries a net: with the circuit unread nothing on this board joins them (the design check refuses a
    #  one-pin net), and whether IN- and OUT- are one node is not read (B-PWR-02, DMM continuity IN- to OUT-).
    # =================================================================================================================
    corner = [
        # ref    silk    harness-side name   x                         y
        ("J201", "IN+", "VIN_P", PAD_INSET, PAD_INSET),
        ("J202", "IN-", "VIN_N", PAD_INSET, BOARD_H_MM - PAD_INSET),
        ("J203", "OUT+", "VOUT_P", BOARD_W_MM - PAD_INSET, PAD_INSET),
        ("J204", "OUT-", "VOUT_N", BOARD_W_MM - PAD_INSET, BOARD_H_MM - PAD_INSET),
    ]
    for ref, silk, _net, _x, _y in corner:
        # ---- one pin, named as the back silk names the pad; passive so ERC does not ask for a driver
        b.part(ref, silk, f"PAD-{silk}", fp_pad, [("1", silk, "passive")], {},
               height_mm=0.1, in_bom=False,
               note=f"Corner pad {silk} on the back silk (owner's product photo, B-PWR-02); which corner is unread")

    # ---- Placement: one pad per corner, IN on the left, OUT on the right, + at the top (reasoned, unread)
    for ref, _silk, _net, x, y in corner:
        b.place(ref, round(x, 4), round(y, 4), 0.0, "top")

    return b


if __name__ == "__main__":
    raise SystemExit(build().run())
