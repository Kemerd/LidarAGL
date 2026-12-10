#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
=======================================================================================================================
 fastening.py - the project's fastener and hole standard, for CAD builders: every hole, head seat, nut pocket and
                insert bore a builder cuts is asked of this module, never typed in as a bare diameter.

 Interpreter: the CAD environment's Python (stdlib only here; CadQuery is the builder's business).
 Paths: the project root is the first folder above the builder that holds .nihil/; the standard is its
        .nihil/fastening.json (nihil-fastening/1); the fastener table is Nihil's
        pcb/library/threads/fastener_systems.json (hil-fastener-systems/1), found through NIHIL_FASTENER_TABLE, the
        CAD job's PYTHONPATH (the shipped cad/ folder sits beside pcb/), or an install above this file.

 It is the twin of src/shared/hardware/fastening.ts in Nihil: the same two files, the same rules, the same numbers
 (a test in Nihil runs both over the same requests). A number neither file has is a gap: the call that needs it
 raises FasteningGap with the reason, and nothing is filled in.

 Use, in a builder:

     import fastening
     FX = fastening.load(__file__)                          # the project's standard and the table
     clip = FX.part("car_ctrl_clip_1", "PETG", up="+z")     # one part: its material, the face up on the bed
     h = clip.hole("clearance", "M3", face="+z", feature="clip screw")
     body = body.cut(cyl(..., h.model_d))                   # what the CAD draws
     h.finished_d                                           # what it is after its finish (drilled out to 3.4)
     cs = clip.hole("clearance", "M3", face="+z", seat=("countersink", "countersunk"), feature="lid screw")
     cs.seat.model_d, cs.seat.depth, cs.seat.angle
     screw = FX.screw("M3x10", head="button")               # head and key from the standard's tables
     screw.spec("A2 stainless")                             # "ISO 7380-1 M3x10 button head screw, A2 stainless"
     row["fastening"] = clip.block()                        # the holes and the print requirements, into parts.json

 A part of an assembly cad/filaments/print_choice.json names takes that assembly's print settings and the part's
 recorded orientation from there: FX.part("car_ctrl_clip_1", "PA612-CF15", assembly="rc_car") (the print block then
 counts its walls in those layers and lines, and says where a feature's wish and the part's orientation disagree).

 An exception in the standard keeps a part's own drawn number where it is not the standard's (model_mm, depth_mm,
 seat_mm, seat_depth_mm), with its reason: the builder draws h.model_d, h.depth, h.seat.model_d, h.seat.depth as
 always, and the record says which number is the part's own and why.

 The size strings ("M3", "M3x10", "#4-40 x 3/8") are what `nihil fasteners convert` rewrites when a project changes
 system: every hole and seat follows, because they are derived here from the size.
=======================================================================================================================
"""
from __future__ import annotations

import json
import math
import os
import re
import sys
from decimal import ROUND_HALF_UP, Decimal
from fractions import Fraction

FASTENING_SCHEMA = "nihil-fastening/1"
TABLE_SCHEMA = "hil-fastener-systems/1"
PART_SCHEMA = "nihil-part-fastening/1"
TABLE_REL = os.path.join("pcb", "library", "threads", "fastener_systems.json")

HOLE_KINDS = ("clearance", "tapped", "self_tap", "heat_insert")
SEAT_KINDS = ("counterbore", "countersink", "spotface")
FINISHES = ("as_made", "drill_out", "ream", "tap_after", "countersink_after")
PROCESSES = ("fdm", "sla", "machined-metal", "sheet", "molded", "pcb", "bought")
CLASSES = ("steel", "aluminium", "brass", "plastic", "elastomer", "laminate")
FITS = ("close", "normal", "loose")
FACES = ("+x", "-x", "+y", "-y", "+z", "-z")
HEAD_WORDS = {"socket_cap": "socket head cap", "button": "button head", "pan": "pan head", "countersunk": "countersunk"}


class FasteningGap(ValueError):
    """A number the hole needs is a declared gap, or a name is not in the tables: the reason says which."""


def r4(x: float) -> float:
    """Four decimals, rounded half up as the TypeScript twin's Math.round does (so both print the same number)."""
    return math.floor(x * 1e4 + 0.5) / 1e4


# ---------------------------------------------------------------------------------------------------------------------
#  Finding the files
# ---------------------------------------------------------------------------------------------------------------------
def project_root(start: str) -> str:
    """The first folder at or above `start` that holds .nihil/ (the project); the start's folder when none does."""
    here = os.path.abspath(start if os.path.isdir(start) else os.path.dirname(start))
    probe = here
    while True:
        if os.path.isdir(os.path.join(probe, ".nihil")):
            return probe
        up = os.path.dirname(probe)
        if up == probe:
            return here
        probe = up


def table_path() -> str:
    """Where the fastener table is: the environment's word, the CAD job's path, or an install above this file."""
    env = os.environ.get("NIHIL_FASTENER_TABLE")
    if env and os.path.isfile(env):
        return env
    # ---- the CAD job puts the shipped cad/ folder on PYTHONPATH, and pcb/ is its sibling
    for p in sys.path:
        if not p:
            continue
        cand = os.path.normpath(os.path.join(p, "..", TABLE_REL))
        if os.path.isfile(cand):
            return cand
    # ---- a checkout or an install above this file (the template inside the install, the demo inside the repo)
    probe = os.path.dirname(os.path.abspath(__file__))
    while True:
        cand = os.path.join(probe, "pipeline", TABLE_REL)
        if os.path.isfile(cand):
            return cand
        up = os.path.dirname(probe)
        if up == probe:
            break
        probe = up
    raise FasteningGap("the fastener table (pcb/library/threads/fastener_systems.json) was not found: run the builder "
                       "through Nihil, or set NIHIL_FASTENER_TABLE to the file")


def _read_json(path: str) -> dict:
    """A JSON object from a UTF-8 file (a BOM is allowed), or FasteningGap naming the file."""
    try:
        with open(path, encoding="utf-8-sig") as fh:
            doc = json.load(fh)
    except (OSError, ValueError) as exc:
        raise FasteningGap(f"{path} cannot be read: {exc}")
    if not isinstance(doc, dict):
        raise FasteningGap(f"{path} is not a JSON object")
    return doc


# ---------------------------------------------------------------------------------------------------------------------
#  Reading the standard (the same rules as parseFastening)
# ---------------------------------------------------------------------------------------------------------------------
def known(raw, missing: str) -> dict:
    """One number of the file: a bare number is a decision, {value, basis} keeps its basis, {gap} is a gap."""
    if isinstance(raw, bool):
        return {"gap": missing}
    if isinstance(raw, (int, float)):
        return {"value": float(raw), "basis": "decision"} if math.isfinite(raw) else {"gap": missing}
    if not isinstance(raw, dict):
        return {"gap": missing}
    if isinstance(raw.get("gap"), str) and raw["gap"].strip():
        return {"gap": raw["gap"].strip()}
    v = raw.get("value")
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
        return {"gap": missing}
    basis = raw.get("basis") if raw.get("basis") in ("source", "measured") else "decision"
    out = {"value": float(v), "basis": basis}
    if isinstance(raw.get("src"), str):
        out["src"] = raw["src"]
    return out


def system_of(raw) -> str | None:
    """metric or sae from a file word; the words people use for inch screws read as sae."""
    if not isinstance(raw, str):
        return None
    v = raw.strip().lower()
    if v in ("inch", "imperial", "unified", "uts"):
        return "sae"
    return v if v in ("metric", "sae") else None


class Standard:
    """The project's .nihil/fastening.json, read with the same defaults and the same gaps as the app."""

    def __init__(self, doc: dict, table: dict, root: str):
        self.root = root
        self.table = table
        self.sources = dict(doc.get("sources") or {})
        self.fasteners = system_of(doc.get("fasteners")) or "metric"
        self.drill_out_printed = doc.get("drill_out_printed") if isinstance(doc.get("drill_out_printed"), bool) else True
        self.processes = {}
        for name, p in (doc.get("processes") or {}).items():
            if not isinstance(p, dict):
                continue
            at = f"processes.{name}"
            under = p.get("hole_undersize_mm") if isinstance(p.get("hole_undersize_mm"), dict) else {}
            self.processes[name] = {
                "printed": p.get("printed") is True,
                "undersize": {
                    "vertical": known(under.get("vertical"), f"{at}: how a vertical hole comes out is not measured"),
                    "horizontal": known(under.get("horizontal"), f"{at}: how a horizontal hole comes out is not measured"),
                },
                "drill_stock": known(p.get("drill_stock_mm"), f"{at}: no drill stock is stated"),
                "nozzle": known(p.get("nozzle_mm"), f"{at}: no nozzle is stated (cad/filaments/print_choice.json print.nozzle_mm)"),
                "layer": known(p.get("layer_mm"), f"{at}: no layer height is stated (cad/filaments/print_choice.json print.layer_mm)"),
                "line": known(p.get("line_mm"), f"{at}: no line width is stated (cad/filaments/print_choice.json print.line_mm)"),
            }
        self.materials = {}
        for name, m in (doc.get("materials") or {}).items():
            if isinstance(m, dict) and m.get("process") in PROCESSES and m.get("class") in CLASSES:
                self.materials[name] = {"process": m["process"], "class": m["class"]}
        holes = doc.get("holes") if isinstance(doc.get("holes"), dict) else {}

        def kind(k):
            return holes.get(k) if isinstance(holes.get(k), dict) else {}

        def finish_of(k):
            v = kind(k).get("finish")
            return v if v in FINISHES else None

        cl = kind("clearance")
        self.clearance_fit = cl.get("fit") if cl.get("fit") in FITS else "normal"
        self.clearance_precision = [f for f in cl.get("precision", ["close"]) if f in FITS] if isinstance(cl.get("precision", ["close"]), list) else ["close"]
        self.finish = {k: finish_of(k) for k in ("clearance", "tapped", "self_tap", "heat_insert", "counterbore")}
        self.tapped_model_at = "major" if kind("tapped").get("model_at") == "major" else "tap_drill"
        st = kind("self_tap")
        self.self_tap_pilot = known(st.get("pilot_d"), "no pilot diameter is stated for self-tapping screws: name the screw series and its maker's boss table")
        self.self_tap_boss = known(st.get("boss_d"), "no boss diameter is stated for self-tapping screws")
        hi = kind("heat_insert")
        self.insert_series = hi.get("series").strip() if isinstance(hi.get("series"), str) and hi.get("series").strip() else None
        self.melt_pocket = known(hi.get("melt_pocket_mm"), "no melt pocket is stated under heat-set inserts")
        self.counterbore_recess = known(kind("counterbore").get("recess_mm"), "no counterbore recess is stated")
        self.countersink_recess = known(kind("countersink").get("recess_mm"), "no countersink recess is stated")
        self.countersink_after = kind("countersink").get("after_print") is not False
        self.spotface_depth = known(kind("spotface").get("depth_mm"), "no spotface depth is stated: give it per joint")
        eng = doc.get("engagement") if isinstance(doc.get("engagement"), dict) else {}
        tmd = eng.get("tapped_min_d") if isinstance(eng.get("tapped_min_d"), dict) else {}
        self.tapped_min_d = {c: known(tmd.get(c), f"no thread engagement is stated for {c}") for c in CLASSES}
        self.self_tap_d = known(eng.get("self_tap_d"), "no self-tap engagement target is stated")
        pr = doc.get("print_rules") if isinstance(doc.get("print_rules"), dict) else {}
        self.seat_margin = known(pr.get("seat_top_layers_margin"), "no top-layer margin over a seat is stated")
        self.thread_margin = known(pr.get("thread_perimeter_margin_mm"), "no perimeter margin round a thread is stated")
        self.insert_floor = known(pr.get("insert_floor_layers"), "no floor under an insert pocket is stated")
        self.exceptions = []
        for e in doc.get("exceptions") or []:
            if isinstance(e, dict) and isinstance(e.get("part"), str) and e["part"].strip() and isinstance(e.get("reason"), str) and e["reason"].strip():
                self.exceptions.append(e)
        # ---- what cad/filaments/print_choice.json records per assembly, read once each (print_choice)
        self._choices = {}

    # ---- the table -------------------------------------------------------------------------------------------------
    def size(self, size: str) -> dict:
        """The table row of a size ("M3", "#4-40", "#10-32 UNF"), or FasteningGap."""
        want = _norm(re.sub(r"\s*[x×].*$", "", str(size or ""), flags=re.I))
        for r in self.table.get("sizes", []):
            if _norm(r["size"]) == want or _norm(r["designation"]) == want:
                return r
        raise FasteningGap(f"{size} is not a size of the fastener table")

    def material(self, material: str) -> tuple:
        """(name, rule) of a material, matched exactly and then without case, or FasteningGap."""
        m = str(material or "").strip()
        if m in self.materials:
            return m, self.materials[m]
        for k in self.materials:
            if k.lower() == m.lower():
                return k, self.materials[k]
        raise FasteningGap(f'material "{material}" is not in .nihil/fastening.json materials: add it with its process and class')

    def part(self, name: str, material: str, up: str | None = None, settings: dict | None = None, assembly: str | None = None):
        """
        One part: its name (as in parts.json), its material, and the face up on the print bed when it is known.
        `assembly` names its assembly in cad/filaments/print_choice.json: the settings the call leaves out are that
        assembly's print settings, and an orientation recorded there for this part is its face up, recorded as the
        choice (with the record's basis) that a feature wishing for another face is weighed against.
        """
        chosen = None
        if assembly:
            rec = self.print_choice(assembly)
            if settings is None:
                settings = rec["settings"]
            o = rec["orientation"].get(name)
            if o is not None and up is None:
                up = o["up"]
                chosen = (o["up"], f"as printed (cad/filaments/print_choice.json): {o['basis'] or 'the recorded orientation'}")
        p = Part(self, name, material, up, settings)
        if chosen:
            p.choose_up(*chosen)
        return p

    def print_choice(self, assembly: str) -> dict:
        """
        What the project records for printing an assembly's parts (cad/filaments/print_choice.json `assemblies[<id>]`):
        {"settings": the stated nozzle_mm / layer_mm / line_mm, "orientation": {part: {"up", "basis"}}}. An assembly the
        file does not name, or no file, is both empty, and the print block says what it could not count without them.
        """
        key = str(assembly or "").strip()
        if key in self._choices:
            return self._choices[key]
        path = os.path.join(self.root, "cad", "filaments", "print_choice.json")
        rec = {}
        if key and os.path.isfile(path):
            doc = _read_json(path)
            got = (doc.get("assemblies") or {}).get(key) if isinstance(doc.get("assemblies"), dict) else None
            rec = got if isinstance(got, dict) else {}
        # ---- the settings: a stated positive number each, anything else left out (the print block names it a gap)
        pr = rec.get("print") if isinstance(rec.get("print"), dict) else {}
        settings = {}
        for k in ("nozzle_mm", "layer_mm", "line_mm"):
            v = pr.get(k)
            if isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) and v > 0:
                settings[k] = float(v)
        # ---- the orientation as printed: a face each, with the basis the printability check gave it
        orientation = {}
        for name, o in (rec.get("orientation") or {}).items() if isinstance(rec.get("orientation"), dict) else ():
            if isinstance(o, dict) and o.get("up") in FACES:
                orientation[name] = {"up": o["up"], "basis": str(o.get("basis") or "").strip()}
        self._choices[key] = {"settings": settings, "orientation": orientation}
        return self._choices[key]

    def screw(self, spec: str, head: str = "socket_cap"):
        """A screw by size and length ("M3x10", "#4-40 x 3/8") and head kind: its head and key from the table."""
        return Screw(self, spec, head)

    def nut(self, size: str) -> dict:
        """The hex nut of a size: standard, across_flats_mm, thickness_mm, tool; FasteningGap when the table has none."""
        r = self.size(size)
        if not r.get("nut"):
            raise FasteningGap(f"{size} nut: {_gap_of(r, 'nut')}")
        return dict(r["nut"], size=r["size"])

    def washer(self, size: str) -> dict:
        """The plain washer of a size: standard, inner_d_mm, outer_d_mm, thickness_mm."""
        r = self.size(size)
        if not r.get("washer"):
            raise FasteningGap(f"{size} washer: {_gap_of(r, 'washer')}")
        return dict(r["washer"], size=r["size"])

    def insert(self, size: str) -> dict:
        """The heat-set insert of the project's series: hole_mm, length_mm, outer_d_mm, min_wall_mm, lib."""
        r = self.size(size)
        if not self.insert_series:
            raise FasteningGap("no heat-set insert series is named in the fastening standard (holes.heat_insert.series)")
        ins = r.get("insert")
        if not ins or ins.get("series") != self.insert_series:
            raise FasteningGap(f"the fastener table has no {self.insert_series} insert for {r['size']} ({_gap_of(r, 'insert')})")
        return dict(ins, size=r["size"])

    # ---- the resolver (resolveHole) ---------------------------------------------------------------------------------
    def resolve(self, kind: str, fastener: str, material: str, fit: str | None = None, finish: str | None = None,
                axis: str | None = None, face: str | None = None, depth: float | None = None, seat=None,
                part: str | None = None, feature: str | None = None, count: int = 1) -> dict:
        """One hole, as resolveHole answers it: a dict with model_d_mm, finished_d_mm, finish, tool, seat, ... ."""
        if kind not in HOLE_KINDS:
            raise FasteningGap(f'"{kind}" is not a hole kind ({", ".join(HOLE_KINDS)})')
        row = self.size(fastener)
        mat_name, mat = self.material(material)
        proc = self.processes.get(mat["process"])
        printed = bool(proc and proc["printed"])
        citations, gaps, notes = [], [], []
        exc = None
        if part:
            for e in self.exceptions:
                if e["part"] == part and (e.get("feature") is None or e.get("feature") == feature):
                    exc = e
                    break
        use_fit = None
        if kind == "clearance":
            use_fit = (exc or {}).get("fit") if (exc or {}).get("fit") in FITS else (fit if fit in FITS else self.clearance_fit)
        asked = finish if finish in FINISHES else None
        use_finish = (exc or {}).get("finish") if (exc or {}).get("finish") in FINISHES else (asked or self.rule_finish(kind, use_fit, printed))
        engagement = wall = radial = None
        depth_mm = float(depth) if isinstance(depth, (int, float)) and depth > 0 else None
        tool = None
        if kind == "clearance":
            finished = (row.get("clearance_mm") or {}).get(use_fit)
            if finished is None:
                raise FasteningGap(f"{row['size']} has no {use_fit} clearance hole in the table")
            citations.append(self._cite(row, f"clearance_mm.{use_fit}"))
            drill = (row.get("clearance_drill") or {}).get(use_fit)
            tool = _drill_word(drill, finished)
        elif kind == "tapped":
            which = "hard" if mat["class"] == "steel" else "soft"
            finished = (row.get("tap_drill_mm") or {}).get(which)
            if finished is None:
                raise FasteningGap(f"{row['size']} has no {which}-material tap drill in the table")
            citations.append(self._cite(row, f"tap_drill_mm.{which}"))
            tool = f"{_drill_word((row.get('tap_drill') or {}).get(which), finished)}, {row['designation']} tap"
            radial = r4((row["major_d_mm"] - finished) / 2)
            e = self.tapped_min_d.get(mat["class"]) or {"gap": f"no thread engagement is stated for {mat['class']}"}
            if "value" in e:
                engagement = r4(e["value"] * row["major_d_mm"])
                src = (self.sources.get(e.get("src")) or {}).get("title", e.get("src")) if e.get("src") else e.get("basis", "decision")
                citations.append(f"engagement {_g(e['value'])} x D in {mat['class']}: {src}")
            else:
                gaps.append(e["gap"])
        elif kind == "self_tap":
            if "value" not in self.self_tap_pilot:
                raise FasteningGap(f"self-tap pilot: {self.self_tap_pilot['gap']}")
            finished = r4(self.self_tap_pilot["value"] * row["major_d_mm"])
            citations.append(f"pilot {_g(self.self_tap_pilot['value'])} x D: {self.self_tap_pilot.get('basis', 'decision')}")
            radial = r4((row["major_d_mm"] - finished) / 2)
            tool = _drill_word(None, finished)
            if "value" in self.self_tap_d:
                engagement = r4(self.self_tap_d["value"] * row["major_d_mm"])
            else:
                gaps.append(self.self_tap_d["gap"])
        else:
            ins = self.insert(row["size"])
            finished = ins["hole_mm"]
            wall = ins["min_wall_mm"]
            citations += [self._cite(row, "insert.hole_mm"), self._cite(row, "insert.length_mm"), self._cite(row, "insert.min_wall_mm")]
            if "value" not in self.melt_pocket:
                raise FasteningGap(f"insert depth: {self.melt_pocket['gap']}")
            depth_mm = r4(ins["length_mm"] + self.melt_pocket["value"])
            citations.append(f"melt pocket {_mm(self.melt_pocket['value'])} under the insert: {self.melt_pocket.get('basis', 'decision')}")
            tool = "soldering iron with an insert tip"
            notes.append(f"{row['size']} insert {ins['lib']}: {_mm(ins['length_mm'])} long, {_mm(ins['hole_mm'])} hole, {_mm(ins['min_wall_mm'])} wall")
        model = finished
        grown = 0.0                                  # what the process is measured to lose, drawn over (as made, printed)
        if use_finish in ("drill_out", "ream") or (use_finish == "tap_after" and printed):
            stock = (proc or {}).get("drill_stock") or {"gap": "no drill stock is stated"}
            if "value" not in stock:
                raise FasteningGap(f"{use_finish.replace('_', ' ')} in {mat['process']}: {stock['gap']}")
            model = r4(finished - stock["value"])
            citations.append(f"drill stock {_mm(stock['value'])} ({stock.get('basis', 'decision')}): modelled under the tool so it cuts all round")
        elif printed:
            ax = axis if axis in ("vertical", "horizontal") else "vertical"
            u = proc["undersize"][ax]
            if "value" in u:
                model = r4(finished + u["value"])
                grown = u["value"]
                citations.append(f"{ax} hole undersize {_mm(u['value'])} ({u['basis']})")
            else:
                gaps.append(f"{u['gap']}: the hole is modelled at its finished size and may come out small")
        if kind == "tapped" and not printed and self.tapped_model_at == "major":
            model = row["major_d_mm"]
            notes.append(f"drawn at the major diameter {_mm(row['major_d_mm'])} (a cosmetic thread); drilled {_mm(finished)} and tapped")
        kept = _kept(exc, "model_mm")
        if kept is not None:
            notes.append(f"exception: modelled at {_mm(kept)} instead of {_mm(model)} ({exc['reason']})")
            model = kept
            # ---- as made, the hole is what is drawn (less what the process is measured to lose): its size follows
            if use_finish == "as_made":
                finished = r4(kept - grown)
        seat_out = None
        if seat:
            s_kind, s_head, s_washer = (tuple(seat) + (False,))[:3] if not isinstance(seat, dict) else (seat.get("kind"), seat.get("head"), seat.get("washer", False))
            seat_out, more = self._seat(row, s_kind, s_head, bool(s_washer), use_fit or self.clearance_fit, printed, proc, depth_mm)
            citations += more
            # ---- an exception keeps the seat as the part draws it: its diameter (what is made, when it is cut as made)
            #      and its depth, each with the reason
            s_d, s_z = _kept(exc, "seat_mm"), _kept(exc, "seat_depth_mm")
            if s_d is not None:
                notes.append(f"exception: the {seat_out['kind']} drawn {_mm(s_d)} across instead of {_mm(seat_out['model_d_mm'])} ({exc['reason']})")
                seat_out["model_d_mm"] = s_d
                if seat_out["finish"] == "as_made":
                    seat_out["finished_d_mm"] = s_d
            if s_z is not None:
                notes.append(f"exception: the {seat_out['kind']} drawn {_mm(s_z)} deep instead of {_mm(seat_out['depth_mm'])} ({exc['reason']})")
                seat_out["depth_mm"] = s_z
        # ---- an exception keeps the hole's drawn depth (a blind hole, an insert's pocket)
        kept_depth = _kept(exc, "depth_mm")
        if kept_depth is not None:
            notes.append(f"exception: drawn {_mm(kept_depth)} deep instead of {_mm(depth_mm) if depth_mm is not None else 'through'} ({exc['reason']})")
            depth_mm = kept_depth
        out = {
            "ok": True, "kind": kind, "fastener": row["size"], "system": row["system"], "material": mat_name, "process": mat["process"],
            "printed": printed, "finish": use_finish, "model_d_mm": r4(model), "finished_d_mm": r4(finished),
            "citations": citations, "gaps": gaps, "notes": notes,
        }
        if use_fit:
            out["fit"] = use_fit
        if depth_mm is not None:
            out["depth_mm"] = depth_mm
        if tool:
            out["tool"] = tool
        if engagement is not None:
            out["engagement_min_mm"] = engagement
        if wall is not None:
            out["wall_min_mm"] = wall
        if radial is not None:
            out["thread_radial_mm"] = radial
        if seat_out:
            out["seat"] = seat_out
        if exc is not None:
            out["exception"] = exc
        return out

    def rule_finish(self, kind: str, fit: str | None, printed: bool) -> str:
        """The finish a hole takes by the project's rule (ruleFinish)."""
        own = self.finish.get(kind)
        if own:
            return own
        if kind == "tapped":
            return "tap_after"
        if kind == "clearance":
            return "drill_out" if printed and self.drill_out_printed and fit in self.clearance_precision else "as_made"
        return "as_made"

    def _seat(self, row, kind, head_kind, washer, fit, printed, proc, depth_mm):
        """A head seat (resolveSeat): counterbore, countersink or spotface."""
        if kind not in SEAT_KINDS:
            raise FasteningGap(f'"{kind}" is not a seat ({", ".join(SEAT_KINDS)})')
        head = (row.get("heads") or {}).get(head_kind)
        if not head:
            raise FasteningGap(f"{row['size']} {str(head_kind).replace('_', ' ')} head: {_gap_of(row, 'heads.' + str(head_kind)) if _gap_of(row, 'heads.' + str(head_kind)) != 'a declared gap' else 'not in the table'}")
        if head.get("dia_mm") is None or head.get("height_mm") is None:
            raise FasteningGap(f"{row['size']} {head_kind} head: the table prints no diameter or height")
        cites = [self._cite(row, f"heads.{head_kind}.dia_mm"), self._cite(row, f"heads.{head_kind}.height_mm")]
        clear = (row.get("clearance_mm") or {}).get(fit)
        if clear is None:
            raise FasteningGap(f"{row['size']} has no {fit} clearance hole to size the seat by")
        room = r4(clear - row["major_d_mm"])
        if kind == "countersink":
            if head_kind != "countersunk":
                raise FasteningGap("a countersink seats a countersunk (flat) head")
            angle = head.get("angle_deg")
            if angle is None:
                raise FasteningGap(f"{row['size']} countersunk head: the table prints no included angle")
            cites.append(self._cite(row, f"heads.{head_kind}.angle_deg"))
            if "value" not in self.countersink_recess:
                raise FasteningGap(f"countersink: {self.countersink_recess['gap']}")
            tan = math.tan(angle * math.pi / 360)
            finished = r4(head["dia_mm"] + 2 * self.countersink_recess["value"] * tan)
            after = printed and self.drill_out_printed and self.countersink_after
            stock = None
            if after:
                st = (proc or {}).get("drill_stock") or {}
                if "value" not in st:
                    raise FasteningGap(f"countersink after print: {st.get('gap', 'no drill stock is stated')}")
                stock = st["value"]
            seat = {"kind": "countersink", "head": "countersunk", "standard": head["standard"], "model_d_mm": r4(finished - (stock or 0)),
                    "finished_d_mm": finished, "depth_mm": r4((finished - clear) / 2 / tan), "angle_deg": angle,
                    "finish": "countersink_after" if after else "as_made", "head_d_mm": head["dia_mm"], "head_h_mm": head["height_mm"]}
            if after:
                seat["tool"] = f"{_g(angle)} degree countersink bit"
            return seat, cites
        if kind == "counterbore":
            if head_kind == "countersunk":
                raise FasteningGap("a counterbore seats a cylindrical head (socket cap, button, pan), not a countersunk one")
            if "value" not in self.counterbore_recess:
                raise FasteningGap(f"counterbore: {self.counterbore_recess['gap']}")
            w = row.get("washer") if washer else None
            if washer and not w:
                raise FasteningGap(f"{row['size']} washer: {_gap_of(row, 'washer')}")
            over = max(head["dia_mm"], w["outer_d_mm"]) if w else head["dia_mm"]
            finished = r4(over + room)
            seat = {"kind": "counterbore", "head": head_kind, "standard": head["standard"], "model_d_mm": finished, "finished_d_mm": finished,
                    "depth_mm": r4(head["height_mm"] + (w["thickness_mm"] if w else 0) + self.counterbore_recess["value"]),
                    "finish": self.finish.get("counterbore") or "as_made", "head_d_mm": head["dia_mm"], "head_h_mm": head["height_mm"]}
            return seat, cites
        d = depth_mm if depth_mm else self.spotface_depth.get("value")
        if d is None:
            raise FasteningGap(f"spotface: {self.spotface_depth['gap']}")
        w = row.get("washer") if washer else None
        over = max(head["dia_mm"], w["outer_d_mm"]) if w else head["dia_mm"]
        finished = r4(over + room)
        return {"kind": "spotface", "head": head_kind, "standard": head["standard"], "model_d_mm": finished, "finished_d_mm": finished,
                "depth_mm": d, "finish": "as_made", "head_d_mm": head["dia_mm"], "head_h_mm": head["height_mm"]}, cites

    def _cite(self, row: dict, key: str) -> str:
        """The source line of one number of a size row (cite)."""
        sid = row.get("src", {}).get(key)
        d = row.get("derived", {}).get(key)
        if sid:
            return f"{row['size']} {key}: {(self.table.get('sources', {}).get(sid) or {}).get('title', sid)}"
        if d:
            return f"{row['size']} {key}: {d['how']} (from {', '.join(d['from'])})"
        return f"{row['size']} {key}"


# ---------------------------------------------------------------------------------------------------------------------
#  A part, its holes and its print requirements
# ---------------------------------------------------------------------------------------------------------------------
class Hole:
    """A resolved hole: model_d (what the CAD draws), finished_d, depth, finish, tool, seat (or None)."""

    def __init__(self, req: dict, res: dict):
        self.req = req
        self.res = res
        self.model_d = res["model_d_mm"]
        self.finished_d = res["finished_d_mm"]
        self.depth = res.get("depth_mm")
        self.finish = res["finish"]
        self.tool = res.get("tool")
        self.seat = Seat(res["seat"]) if res.get("seat") else None


class Seat:
    """A resolved head seat: model_d, finished_d, depth, angle (countersink), finish, tool."""

    def __init__(self, s: dict):
        self.data = s
        self.kind = s["kind"]
        self.model_d = s["model_d_mm"]
        self.finished_d = s["finished_d_mm"]
        self.depth = s["depth_mm"]
        self.angle = s.get("angle_deg")
        self.finish = s["finish"]
        self.tool = s.get("tool")


class Part:
    """One part's holes, gathered so the builder can write its `fastening` block (holes and print requirements)."""

    def __init__(self, std: Standard, name: str, material: str, up: str | None, settings: dict | None):
        self.std = std
        self.name = name
        self.material = material
        self.up = up if up in FACES else None
        self.settings = dict(settings or {})
        self.features = []
        self.chosen = None

    def hole(self, kind: str, fastener: str, face: str | None = None, fit: str | None = None, finish: str | None = None,
             depth: float | None = None, seat=None, feature: str | None = None, count: int = 1, axis: str | None = None) -> Hole:
        """Resolve one hole (or `count` like holes) of this part and remember it for the part's block."""
        if face is not None and face not in FACES:
            raise FasteningGap(f'face "{face}" is not one of {", ".join(FACES)}')
        # ---- the hole's axis to the bed follows from its face and the part's up, when both are known
        if axis is None and face and self.up:
            axis = "vertical" if face[1] == self.up[1] else "horizontal"
        req = {"kind": kind, "fastener": fastener, "material": self.material, "part": self.name}
        for k, v in (("fit", fit), ("finish", finish), ("axis", axis), ("face", face), ("depth_mm", depth), ("feature", feature)):
            if v is not None:
                req[k] = v
        if seat:
            req["seat"] = seat if isinstance(seat, dict) else {"kind": seat[0], "head": seat[1], "washer": bool(seat[2]) if len(seat) > 2 else False}
        req["count"] = int(count) if isinstance(count, int) and count > 0 else 1
        res = self.std.resolve(kind, fastener, self.material, fit=fit, finish=finish, axis=axis, face=face, depth=depth,
                               seat=req.get("seat"), part=self.name, feature=feature, count=req["count"])
        self.features.append((req, res))
        return Hole(req, res)

    def choose_up(self, up: str, reason: str) -> None:
        """Settle an orientation conflict: the face up on the bed and why (written into the print block)."""
        if up not in FACES or not str(reason or "").strip():
            raise FasteningGap("an orientation choice needs a face (+x ... -z) and a reason")
        self.chosen = {"up": up, "reason": str(reason).strip()}

    def block(self) -> dict:
        """The part's parts.json `fastening` block (partFastening)."""
        holes = []
        for req, res in self.features:
            h = {"feature": req.get("feature") or res["kind"], "kind": res["kind"], "fastener": res["fastener"], "material": res["material"],
                 "process": res["process"], "count": req["count"]}
            if res.get("fit"):
                h["fit"] = res["fit"]
            h.update({"finish": res["finish"], "model_d_mm": res["model_d_mm"], "finished_d_mm": res["finished_d_mm"]})
            for k in ("depth_mm",):
                if res.get(k) is not None:
                    h[k] = res[k]
            for k in ("face", "axis"):
                if req.get(k):
                    h[k] = req[k]
            if res.get("tool"):
                h["tool"] = res["tool"]
            if res.get("seat"):
                h["seat"] = res["seat"]
            if res.get("exception"):
                h["exception"] = res["exception"]["reason"]
            if res.get("gaps"):
                h["gaps"] = res["gaps"]
            holes.append(h)
        out = {"schema": PART_SCHEMA, "holes": holes}
        if any(res["printed"] for _, res in self.features):
            out["print"] = print_requirements(self.std, self.features, self.settings, self.chosen)
        return out


def print_requirements(std: Standard, features: list, settings: dict | None = None, chosen: dict | None = None) -> dict:
    """The merge of what a part's features ask of its print (printRequirements): strictest wins, reasons kept."""
    block = {"orientation": {"reason": []}, "walls": {}, "supports": {"needed": False, "where": [], "reason": []}, "notes": [], "gaps": []}
    printed = [(q, r) for q, r in features if r.get("printed")]
    if not printed:
        block["notes"].append("not a printed part: its holes ask nothing of a print")
        return block
    settings = settings or {}
    proc = std.processes.get(printed[0][1]["process"]) or {}
    layer = settings.get("layer_mm", (proc.get("layer") or {}).get("value"))
    line = settings.get("line_mm", (proc.get("line") or {}).get("value"))

    def take(key, n, why):
        cur = block["walls"].get(key)
        if cur is None:
            block["walls"][key] = {"min": n, "reason": [why]}
        else:
            cur["min"] = max(cur["min"], n)
            cur["reason"].append(why)

    wishes = []
    for req, hole in printed:
        name = f"{req.get('feature') or hole['kind']} ({hole['fastener']})"
        seat = hole.get("seat")
        if seat:
            if req.get("face"):
                wishes.append({"up": req["face"], "reason": f"{name}: the {seat['kind']} on {req['face']} prints clean facing up"})
            else:
                block["notes"].append(f"{name}: the {seat['kind']} names no face, so it asks for no orientation")
            if layer is None:
                block["gaps"].append(f"{name}: no layer height stated, so the top layers under the seat are not counted")
            elif "value" not in std.seat_margin:
                block["gaps"].append(f"{name}: {std.seat_margin['gap']}")
            else:
                n = math.ceil(seat["depth_mm"] / layer - 1e-9) + std.seat_margin["value"]
                take("top_layers_min", _num(n), f"{name}: {_mm(seat['depth_mm'])} deep {seat['kind']} cut in solid layers ({_mm(layer)} layers, {_g(std.seat_margin['value'])} more)")
        if hole["kind"] in ("tapped", "self_tap") and hole.get("thread_radial_mm") is not None:
            if line is None:
                block["gaps"].append(f"{name}: no line width stated, so the perimeters round the thread are not counted")
            elif "value" not in std.thread_margin:
                block["gaps"].append(f"{name}: {std.thread_margin['gap']}")
            else:
                n = math.ceil((hole["thread_radial_mm"] + std.thread_margin["value"]) / line - 1e-9)
                take("perimeters_min", _num(n), f"{name}: {_mm(hole['thread_radial_mm'])} of thread and {_mm(std.thread_margin['value'])} more in perimeters ({_mm(line)} lines)")
        if hole["kind"] == "heat_insert" and hole.get("wall_min_mm") is not None:
            if line is None:
                block["gaps"].append(f"{name}: no line width stated, so the insert's wall is not counted in perimeters")
            else:
                take("perimeters_min", _num(math.ceil(hole["wall_min_mm"] / line - 1e-9)), f"{name}: the insert maker's {_mm(hole['wall_min_mm'])} wall in perimeters ({_mm(line)} lines)")
            if "value" not in std.insert_floor:
                block["gaps"].append(f"{name}: {std.insert_floor['gap']}")
            else:
                take("top_layers_min", _num(std.insert_floor["value"]), f"{name}: {_g(std.insert_floor['value'])} solid layers floor the insert's pocket")
            if req.get("face"):
                wishes.append({"up": req["face"], "reason": f"{name}: the insert goes in from {req['face']}, pressed down onto the bed"})
        if req.get("axis") == "horizontal" and hole["finish"] == "as_made" and (hole.get("fit") == "close" or hole["kind"] == "self_tap"):
            block["notes"].append(f"{name}: a horizontal precision hole prints oval: drill it out or model it as a teardrop")
    faces = []
    for w in wishes:
        if w["up"] not in faces:
            faces.append(w["up"])
    if len(faces) == 1:
        block["orientation"]["up"] = faces[0]
        block["orientation"]["reason"] = [w["reason"] for w in wishes]
    elif len(faces) > 1:
        block["orientation"]["conflict"] = {"wishes": wishes, "options": [
            "print with one face up and supports under the seats that face down",
            "print with one face up and cut the seats that face down after printing (countersink or counterbore bit)",
            "split the part so each piece has its seats on one face",
        ]}
        block["orientation"]["reason"] = [w["reason"] for w in wishes]
    if chosen and chosen.get("up") in FACES and str(chosen.get("reason", "")).strip():
        block["orientation"]["up"] = chosen["up"]
        block["orientation"]["chosen"] = {"up": chosen["up"], "reason": str(chosen["reason"]).strip()}
        for w in wishes:
            if w["up"] != chosen["up"]:
                block["supports"]["needed"] = True
                block["supports"]["where"].append(w["reason"].split(":")[0])
                block["supports"]["reason"].append(f"{w['reason'].split(':')[0]}: faces {w['up']}, not up ({str(chosen['reason']).strip()})")
    return block


class Screw:
    """A screw of the table by size, length and head: what a builder draws it with and how its part row names it."""

    def __init__(self, std: Standard, spec: str, head: str):
        m = _size_re(spec)
        if not m:
            raise FasteningGap(f'"{spec}" names no size and length ("M3x10", "#4-40 x 3/8")')
        self.size, self.length_text, self.length = m
        self.row = std.size(self.size)
        if head not in HEAD_WORDS:
            raise FasteningGap(f'head "{head}" is not one of {", ".join(HEAD_WORDS)}')
        h = (self.row.get("heads") or {}).get(head)
        if not h:
            raise FasteningGap(f"{self.size} {head.replace('_', ' ')} head: {_gap_of(self.row, 'heads.' + head)}")
        self.head_kind = head
        self.standard = h["standard"]
        self.d = self.row["major_d_mm"]
        self.pitch = self.row["pitch_mm"]
        self.head_d = h.get("dia_mm")
        self.head_h = h.get("height_mm")
        self.key = h.get("key")
        self.angle = h.get("angle_deg")

    def text(self) -> str:
        """The size and length as the system writes it: "M3x10", "#4-40 x 3/8"."""
        return f"{self.size}x{self.length_text}" if self.row["system"] == "metric" else f"{self.size} x {self.length_text}"

    def spec(self, material_words: str) -> str:
        """The part row's spec: "ISO 7380-1 M3x10 button head screw, A2 stainless"."""
        return f"{self.standard} {self.text()} {HEAD_WORDS[self.head_kind]} screw, {material_words}"


# ---------------------------------------------------------------------------------------------------------------------
#  Small words
# ---------------------------------------------------------------------------------------------------------------------
def _norm(s: str) -> str:
    """A size word for comparison: no series word, no spaces, upper case."""
    return re.sub(r"\s+", "", re.sub(r"\s*(UNC|UNF)$", "", str(s).strip(), flags=re.I)).upper()


def _kept(exc, key: str):
    """The number an exception keeps under `key` (a drawn size, mm: over 0 and under 1000), or None."""
    v = exc.get(key) if isinstance(exc, dict) else None
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) or not 0 < v < 1000:
        return None
    return float(v)


def _gap_of(row: dict, key: str) -> str:
    """The table's own words for a gap of a row."""
    for g in row.get("gaps", []):
        if g.get("key") == key:
            return g.get("read", "a declared gap")
    return "a declared gap"


def _g(x) -> str:
    """A number as the TypeScript twin prints it in words (no trailing zeros)."""
    if isinstance(x, float) and x.is_integer():
        return str(int(x))
    return f"{x:g}" if isinstance(x, float) else str(x)


def _num(x):
    """A whole count as an int, so the JSON both twins write is the same."""
    return int(x) if float(x).is_integer() else x


def _mm(x) -> str:
    """
    A length in a hole's record (its notes, citations and tool, written into parts.json), spelled as the TypeScript
    twin's formatLength spells millimetres for a file: three decimals, more under 1 mm to keep two significant digits
    (six at most), trailing zeros trimmed, then " mm". The rounding is JavaScript's toFixed: the exact binary value,
    a tie away from zero.
    """
    v = float(x)
    a = abs(v)
    # ---- the decimals: three, or enough for two significant digits of a small value
    d = 3 if not a > 0 or a >= 1 else min(6, max(3, math.ceil(-math.log10(a)) + 1))
    t = str(Decimal(v).quantize(Decimal(1).scaleb(-d), rounding=ROUND_HALF_UP))
    # ---- trailing zeros and a bare point off; a negative zero reads as zero
    if "." in t:
        t = t.rstrip("0").rstrip(".")
    if t == "-0":
        t = "0"
    return f"{t} mm"


def _drill_word(designation, mm: float) -> str:
    """The drill a hole is made with: "3.4 mm drill", or "#30 drill (3.264 mm)"."""
    if designation and str(designation).endswith("mm"):
        return f"{designation} drill"
    if designation:
        return f"{designation} drill ({_mm(mm)})"
    return f"{_mm(mm)} drill"


def _size_re(spec: str):
    """(size, length text, length mm) of "M3x10" or "#4-40 x 3/8", or None."""
    s = str(spec or "").strip()
    m = re.fullmatch(r"(M\d+(?:\.\d+)?)\s*[x×]\s*(\d+(?:\.\d+)?)", s, flags=re.I)
    if m:
        return m.group(1).upper(), m.group(2), float(m.group(2))
    m = re.fullmatch(r"(#\d{1,2}|\d{1,2}/\d{1,2})-(\d{2,3})(?:\s*(?:UNC|UNF))?\s*[x×]\s*(\d+[-\s]\d+/\d+|\d+/\d+|\d*\.\d+|\d+)", s, flags=re.I)
    if m:
        text = m.group(3).strip()
        parts = re.fullmatch(r"(\d+)[-\s](\d+)/(\d+)", text)
        inches = float(int(parts.group(1)) + Fraction(int(parts.group(2)), int(parts.group(3)))) if parts else float(Fraction(text)) if "/" in text else float(text)
        return f"{m.group(1)}-{m.group(2)}", text, r4(inches * 25.4)
    return None


def load(builder_file: str, standard_file: str | None = None) -> Standard:
    """The project's standard, for the builder at `builder_file`: .nihil/fastening.json of its project, and the table."""
    root = project_root(builder_file)
    path = standard_file or os.path.join(root, ".nihil", "fastening.json")
    if not os.path.isfile(path):
        raise FasteningGap(f"{path} does not exist: Settings > Fasteners and holes > Restore defaults writes it")
    doc = _read_json(path)
    if doc.get("schema") not in (None, FASTENING_SCHEMA):
        raise FasteningGap(f"{path}: schema is not {FASTENING_SCHEMA}")
    table = _read_json(table_path())
    if table.get("schema") != TABLE_SCHEMA:
        raise FasteningGap(f"the fastener table is not {TABLE_SCHEMA}")
    return Standard(doc, table, root)


# ---------------------------------------------------------------------------------------------------------------------
#  Command line: resolve one hole and print it as JSON (what Nihil's parity test calls)
# ---------------------------------------------------------------------------------------------------------------------
def main(argv=None) -> int:
    """`python fastening.py --standard F --requests R.json`: every request resolved, as one JSON list on stdout."""
    import argparse
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except (AttributeError, ValueError):
            pass
    ap = argparse.ArgumentParser(description="Resolve holes through the project's fastening standard.")
    ap.add_argument("--standard", required=True, help="a nihil-fastening/1 file")
    ap.add_argument("--requests", required=True, help="a JSON list of hole requests (the HoleRequest shape)")
    a = ap.parse_args(argv)
    std = load(a.standard, a.standard)
    out = []
    for req in _read_json_list(a.requests):
        try:
            res = std.resolve(req.get("kind"), req.get("fastener"), req.get("material"), fit=req.get("fit"), finish=req.get("finish"),
                              axis=req.get("axis"), face=req.get("face"), depth=req.get("depth_mm"), seat=req.get("seat"),
                              part=req.get("part"), feature=req.get("feature"), count=req.get("count", 1))
            out.append({k: v for k, v in res.items() if k not in ("citations", "notes", "gaps", "exception")})
        except FasteningGap as exc:
            out.append({"ok": False, "why": str(exc)})
    print(json.dumps(out, ensure_ascii=False))
    return 0


def _read_json_list(path: str) -> list:
    """A JSON list from a file (the parity test's requests)."""
    with open(path, encoding="utf-8-sig") as fh:
        doc = json.load(fh)
    return doc if isinstance(doc, list) else []


if __name__ == "__main__":
    sys.exit(main())
