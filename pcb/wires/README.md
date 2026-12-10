# The project wire list (`pcb/wires/wire_catalog.json`, schema `hil-wire-catalog/1`)

Every wire the project buys is one entry here, and every harness conductor names one entry by id. The harness does
not retype the gauge, material, temperature rating and diameter each time, so it cannot get one of them wrong. The
interview (row 24, `references/interview.md` of the skill) asks which wire families, platings, gauges and part
numbers the project uses. The answers become entries in this file, and the `DESIGN_STANDARDS.md` section 0 row
"Project wire list" points here.

```python
# a plain harness: each conductor names its wire
sysm.harness("MOTOR_LEADS", "discrete", ends=["J1", "M1"], length_m=0.5, spec="UL1007", src="...",
             conductors=[{"id": "1", "net": "OUT1", "color": "black", "ends": {"J1": "1", "M1": "2"}, "wire": "alpha-3053"},
                         {"id": "2", "net": "OUT2", "color": "red", "ends": {"J1": "2", "M1": "1"}, "wire": "alpha-3053"}])
# a power pair: wire= replaces gauge= / insulation= / material=
sysm.harness("BATT_LEADS", "discrete", ends=["BT1", "J4"], length_m=0.3, preset="power_pair", wire="letronic-7801800",
             conductors=[...], src="...")
```

## What the pipeline does with an id

`Board.harness()` (`pcb/tools/board_pipeline.py`) resolves the id when the harness is declared, so the netlist that
`sim/circuit/tools/netlist_from_board.py` writes already carries the resolved construction:

- `conductor.material`, `conductor.gauge` (from `awg`), `conductor.area_mm2` (the entry's own, else the gauge law),
  `conductor.strands` / `strand_mm`, and `insulation.material`, `insulation.spec` (the entry's `family`),
  `insulation.t_max_c`, `insulation.v_rated_v` and `insulation.od_mm` (only when the entry has one) come from the entry;
- the conductor also gets `"wire": "<id>"` and `"wire_src": "<catalog path>: <REF ids>"`. The engine reads neither;
  they show where the numbers came from;
- a field the board also writes must equal the entry's, or the harness is refused with both values named. A field the
  entry lacks may be added by the board, except a metric `area_mm2` on a wire catalogued by its AWG;
- an unknown id is refused with the id and the catalog path;
- a `cable` entry (M27500 and similar) resolves to its `core` wire. At most `cores` conductors of one harness may name
  it, and a declared `jacket` must have the cable's jacket material. The shield block is still the harness's own,
  because the catalog records only what the public part-number pages state;
- `wire=` on the call goes with `preset="power_pair"` only. `usb_c_2_0` and the Ethernet presets size their cores
  from their specifications;
- a conductor without `wire` is declared exactly as before, and its netlist bytes do not change.

The file is `pcb/wires/wire_catalog.json` under the project root. `Board(..., wire_catalog="<path>")` or
`System(..., wire_catalog="<path>")` points one board or system at another file (a relative path resolves from the
project root). The catalog is read only when a harness names an id.

## Entry fields

| field | required | meaning |
|---|---|---|
| `id` | yes | 1-64 lowercase letters, digits, `.`, `_`, `-`; what a conductor's `wire` names |
| `type` | no | `wire` (default) or `cable` |
| `family` | yes | the standard or UL style: `SAE AS22759/16`, `UL1007`, `UL3135`, `M27500`; written to `insulation.spec` |
| `pn`, `manufacturer` | no | the exact part number (`*` marks a colour code the project picks) and maker |
| `conductor.material` | wire | `Cu`, `tinned Cu`, `Ag-plated Cu`, `Ni-plated Cu`, `Al`, `CCA` (the netlist's closed list) |
| `conductor.stranding`, `strands`, `strand_mm` | no | as the sheet prints them (`19x34`), the count, one strand's diameter |
| `awg` / `area_mm2` | wire, one of them | the gauge number; the nominal area for a metric wire |
| `ohm_per_km_20c` + `ohm_basis` | no | resistance at 20 degC: `sheet` (the wire's own table) or `awg_table` (solid annealed copper of the gauge, NBS Handbook 100 Table 11). The engine computes R from the area; this number is for review |
| `ohm_per_km_sheet_max` | no | a sheet maximum printed without a reference temperature, kept beside the 20 degC value instead of replacing it |
| `mass_g_per_m` + `mass_basis` | no | grams per metre: `sheet` (the wire's own table) or `style_sheet` (another maker's sheet for the same style and gauge, when the wire's own prints no weight). A harness's `wires.csv` takes its mass per metre from here |
| `insulation` | wire | `PVC`, `ETFE`, `PTFE`, `FEP`, `PFA`, `silicone`, `XLPE`, `PE`, `polyimide`, `none` |
| `t_max_c` | wire | the insulation's temperature rating, (30, 1000] degC: what STRESS-08 judges the wire against |
| `v_rated` | no | voltage rating, V |
| `od_mm` | no | finished outside diameter, **only when the sheet prints it with its unit**; never estimated |
| `core`, `cores`, `shield`, `jacket` | cable | the core wire's id, the number of cores, the shield and jacket as the part-number page states them |
| `src` | yes | the `CITATION.md` rows every number comes from |
| `notes` | no | which table, what was not read, any conflict between sources |

## Adding a wire

1. Find the wire's own sheet (the maker's data sheet, or a public reproduction of the slash sheet), open it, and read
   the rows you need.
2. Add a `CITATION.md` row (title, URL, the table used, `yes <date> <how>`).
3. Add the entry with only the numbers you read. A number you could not read stays out, and `notes` says so.
4. Run `python -I pcb/tools/test_system.py`. The shipped catalog is loaded and checked there.

The starter entries: SAE AS22759/16 and /32 (ETFE, tin-coated copper, 150 degC), /11 (PTFE, silver-coated copper,
200 degC), an M27500 two-core shielded cable of /32 cores, Alpha Wire UL 1007 (3050 / 3051 / 3053), Remington UL 1015
(AWG 18 / 20 / 22), Remington UL 1061 AWG 26, Letronic UL 3135 silicone (AWG 14 / 16 / 18 / 20). Each entry's
`notes` says which numbers its sources gave and which they did not.
