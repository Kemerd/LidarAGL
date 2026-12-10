# The project filament list (`cad/filaments/filament_catalog.json`, schema `hil-filament-catalog/1`)

Every filament the project may print in is one entry here: what a printed part is made of, with the numbers the
mass model, the fit rules and the heat checks need, each read off the maker's technical data sheet. The interview
(question 5) recommends a material from this list and the owner's pick becomes a `DECISIONS.md` row; a CAD builder
names the entry's id in its `DESIGN` dict and takes the density from here, citing it.

The recommendation, in order: **Polymaker Fiberon PA612-CF** to start; **ABS** for prototypes; **PA12** for small
parts that need high precision (PA12-CF where stiffness matters); **PETG** is acceptable. **PLA is never used**: it
softens at a low temperature and creeps under a steady load. Plastics that are not flame-retardant are not
recommended for robotics: near batteries, motors and drivers pick a grade rated UL 94 V-0 (V-1 or V-2 at the least);
HB means the plastic burns, slowly.

## The file

```json
{
  "schema": "hil-filament-catalog/1",
  "about": "...",
  "sources": {
    "tds:polymaker-fiberon-pa612-cf15": {
      "kind": "tds", "title": "Polymaker Fiberon PA612-CF15 technical data sheet",
      "url": "https://fiberon.polymaker.com/wp-content/uploads/TDS_FIBERON-PA612-CF15_V1.1_EN.pdf", "rev": "V1.1",
      "verified": "yes 2026-11-07 PDF downloaded, text layer extracted ..."
    }
  },
  "filaments": [
    {
      "id": "polymaker-fiberon-pa612-cf15", "maker": "Polymaker", "line": "Fiberon", "name": "PA612-CF15",
      "polymer": "PA612", "filler": {"kind": "carbon fibre", "pct": 15}, "family": "PA612-CF",
      "tds": "tds:polymaker-fiberon-pa612-cf15",
      "density_g_cm3": {"value": 1.03, "method": "ISO1183, GB/T1033", "src": "tds:polymaker-fiberon-pa612-cf15"},
      "print": {"nozzle_c": {"min": 250, "max": 300, "src": "..."}, "dry": {"c": {"value": 100, "src": "..."}, "hours": {"value": 10, "src": "..."}, "src": "..."}},
      "mechanical": {"tensile_strength_mpa": [{"value": 91.9, "pm": 2.0, "dir": "xy", "condition": "dry, annealed 100°C/16h", "src": "..."}]},
      "thermal": {"hdt_c": [{"value": 114, "condition": "1.8 MPa", "src": "..."}]},
      "flammability": {"ul94": "HB", "thickness_mm": 1.5, "src": "..."},
      "price": {"value": 34.99, "currency": "USD", "kg": 0.5, "date": "2026-11-07", "snapshot": true, "src": "store:..."}
    }
  ]
}
```

Why one file with its own `sources`, unlike the wire list's `CITATION.md` ids: the catalog ships into every project,
and each project numbers its `CITATION.md` rows its own way. The source rows have the same columns as a
`CITATION.md` row (title, URL, revision, a `verified` column that starts with `yes <date> <how>`), so a project that
prefers to cite from its `CITATION.md` can copy a row across and keep the id in `src`.

## Entry fields

| field | required | meaning |
|---|---|---|
| `id` | yes | 1-64 lowercase letters, digits, `.`, `_`, `-`; what a CAD builder names |
| `maker`, `line`, `name` | maker, name | as the maker sells it: "Polymaker", "Fiberon", "PA612-CF15" |
| `polymer`, `filler` | polymer | the base polymer as the sheet names it; the reinforcement and its share (`filler.src` only when the sheet prints the share) |
| `aliases` | no | other names a slicer or store uses for the product ("eSUN ABS HS+"), read from a source; the OrcaSlicer import matches on them |
| `user_entry` | no | `true` on an entry the owner's OrcaSlicer presets created: slicer settings only, no data sheet yet |
| `family` | yes | the recommendation family: `PA612-CF`, `PA12`, `ABS`, `PETG` (what the interview groups by) |
| `tds` | no | the source id of the technical data sheet |
| `density_g_cm3` | no | the sheet's density, with its method |
| `print` | no | `nozzle_c`, `bed_c`, `chamber` (`needed`, `c`, `text`), `dry` (`c`, `hours`), `anneal`, `hardened_nozzle` (`level`: required / recommended / not required), `fan`, `speed_mm_s` |
| `mechanical` | no | lists of facts per property (`tensile_strength_mpa`, `tensile_modulus_mpa`, `elongation_pct`, `flexural_strength_mpa`, `flexural_modulus_mpa`, `impact_kj_m2`, `impact_izod_j_m`), each with `dir`: `xy` (in the layer plane), `z` (across the layers) or `unstated` (not stated, or moulded specimens) |
| `thermal` | no | `hdt_c` (one fact per load, `condition` "0.45 MPa" / "1.8 MPa"), `tg_c`, `tm_c`, `vicat_c` |
| `flammability` | yes | `ul94`: `5VA`, `5VB`, `V-0`, `V-1`, `V-2`, `HB` or `not stated`; `thickness_mm`; `basis` (a UL listing, the maker's own statement, a third-party test, the base resin's rating); `src` unless "not stated" |
| `fit` | no | `shrinkage_pct`: the shrinkage the sheet prints, one fact per row with `dir` (`xy` / `z` for a printed specimen, `unstated` for a moulded specimen or a table that does not say; the `condition` says which). The printability check (`cad/printability.py`) reads it for the fit tolerance table; an entry without it refuses a fit |
| `moisture` | no | what the sheet says (`text`) and `water_absorption_pct` |
| `price` | no | a snapshot of one store page on one day: `value`, `currency`, `kg` (spool mass), `date`, `snapshot: true`, `src` |
| `slicer` | no | the settings of an imported OrcaSlicer preset (below), never mixed with the sheet's numbers |
| `notes` | no | what the sheet does not print, misprints recorded as printed, conflicts between sources |

A fact is `{"value": n}` or `{"min": a, "max": b}`, with `pm` (the sheet's ±), `method` and `condition` as printed and
`src` naming a source row. **A number the sheet does not print is absent**, never estimated or borrowed from a
similar grade.

## Importing an OrcaSlicer preset

The Library's *Import an OrcaSlicer filament preset* (palette) and `nihil filament import <preset.json>` read one
OrcaSlicer filament preset, follow its `inherits` chain through the OrcaSlicer profile folders on this machine (the
child's vendor first, then the user's presets, then OrcaFilamentLibrary and the other vendors), merge it root first,
and write the result into the matching entry's `slicer` block: the nozzle and first-layer temperatures and the
range, the bed per plate type, the chamber, the flow ratio, the max volumetric speed, the fan, and the preset's own
density and cost. A preset that matches no entry becomes a new entry with `flammability` "not stated" and no sheet
numbers; add its data sheet before a part relies on it. A PLA preset is refused.

## Adding a filament

1. Find the maker's technical data sheet, open it, and read the rows you need.
2. Add a source row (kind `tds`, title, URL, revision, `verified` with the date and how you read it).
3. Add the entry with only the numbers you read; `notes` says what the sheet does not print.
4. An import checks the whole file and names every problem it finds (a number without a source, an unverified
   source, a backwards range, a price without its date); the shipped copy is checked by the app's tests
   (`src/shared/filaments/catalog.test.ts`).

## Import my OrcaSlicer filaments (L10.16)

The Library's *Import my OrcaSlicer filaments* (palette, and the aside of any filament page) and `nihil filament
import-all [--orca <dir>] [--dry-run]` read every preset in the user's OrcaSlicer filament folder (`user/<id>/filament`,
the `.json` files directly in it; `base/` holds the system parents OrcaSlicer flattened and is only searched for
parents), resolve each `inherits` chain, and map each preset to an entry by vendor (maker or line) and name, alias, or
name without its grade number ("PA12-CF" finds "PA12-CF10"). A preset that matches nothing becomes a user entry
(`user_entry: true`, UL 94 "not stated", a note listing what the data sheet still has to supply). The Library shows the
list first, one tick per preset; where several presets match one entry only one is ticked (the one whose density is nearest the sheet's, then the first by name); a preset whose
parent cannot be found is listed with the reason and never written. OrcaSlicer's folders are only read.

## What the catalog covers, and its gaps

A value a data sheet does not print is absent. The ones makers most often leave out: UL 94 (most entries are "not
stated"), the Z-direction strength of printed specimens, impact, water absorption, and the HDT load a sheet does not name.
Each entry's `notes` says what its own sheet lacks. Where a maker publishes no data sheet or spec table for a product,
the product is not in the catalog.
