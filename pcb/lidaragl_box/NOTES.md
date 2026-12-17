# LidarAGL box system (pcb/lidaragl_box)

**Status:** the box as one Nihil `System` (gen_lidaragl_box.py), the join of two bought modules and four
off-board endpoints, not a board to order or fabricate. The modules are modelled 1:1 as boards (owner decision
D-067): the ESP32-S3 Super Mini (HW-747 V0.0.2, refs 1..99, the primary board whose frame is the scene's) and the
GY-PCM5102 I2S DAC breakout (refs 101..199). The endpoints are the LightWare SF30/C lidar (LID1), the cockpit
config button (SW1), the Garmin GMA 245 audio panel (AP1) and the planned filtered USB 5 V supply (PS1, D-065),
joined by six leads, every pad and net as interfaces/WIRING.md section 2 lands them. The six cockpit conductors
are one shielded cable kept as flown (D-077): Alpha Wire 6342, six cores, one foil shield bonded at the panel end
only (D-078).

## Leads

One row per `sysm.harness(...)` call in gen_lidaragl_box.py; the source end comes first (the cabling policy's
`source` end is a harness's first end).

| Lead | Ends | Kind | Length | Wire | Length source |
|---|---|---|---|---|---|
| SF30_LEAD | LID1→H2 | shielded | 0.0762 m (3 in) | remington-ul1061-26 | D-085 owner estimate; B-HAR-02 replaces it |
| I2S_LINK | H1→J102 | discrete | 0.0254 m (1 in) | remington-ul1061-26 | D-085 owner estimate; B-HAR-02 replaces it |
| DAC_POWER | H2→J102 | discrete | 0.0254 m (1 in) | remington-ul1061-26 | D-085 owner estimate; B-HAR-02 replaces it |
| COCKPIT_POWER | PS1→H2 | shielded | 3.048 m (120 in) | alpha-6342 | D-085 owner estimate; B-HAR-02 replaces it |
| COCKPIT_AUDIO | J101→AP1 | shielded | 3.048 m (120 in) | alpha-6342 | D-085 owner estimate; B-HAR-02 replaces it |
| COCKPIT_BUTTON | SW1→H1 | shielded | 3.048 m (120 in) | alpha-6342 | D-085 owner estimate; B-HAR-02 replaces it |

Every length is the D-085 owner estimate at the long end of the owner's range (1 in in the box, 3 in to the SF30,
10 ft to the cockpit); BENCH B-HAR-02 measures the flown unit and replaces the lengths, the wires and the SF30's
shield. The SF30's cores and the in-box leads stand in with `remington-ul1061-26` (LightWare's cable gauge is
unpublished, D-085); the three cockpit legs are the one Alpha Wire 6342 cable (D-078, [REF-023]).

## Supply and loads

The five `sysm.external_source(...)` calls; RAIL_5V is the box's only supply, plugged 0 until a scenario plugs it.

| Source | Net | Value | Reference (its `src`) |
|---|---|---|---|
| RAIL_5V | VBUS | 5.0 V (ideal source) | D-065 (planned filtered USB 5 V supply, PS1) |
| LOAD_U1 | 3V3 | 0 V, r_src 3.3/0.1079 Ω | [REF-019] ESP32-S3 datasheet v2.2 Table 5-9 |
| LOAD_DVDD | D3V3 | 0 V, r_src 3.3/0.045 Ω, heats U101 | [REF-005] PCM5102A datasheet SLAS859C p9-10 |
| LOAD_AVDD | A3V3 | 0 V, r_src 3.3/0.032 Ω | [REF-005] PCM5102A datasheet SLAS859C p10 |
| LOAD_SF30 | VBUS | 0 V, r_src 5.0/0.250 Ω | [REF-001] SF30/C product guide rev 10.3 p8 section 3 Table 2 |

Each `LOAD_*` is a dc_source at 0 V: a resistive draw whose `r_src` is the rail voltage over its reference current.

## Scenarios

| Scenario | What it does (from its header comment) | Seeds |
|---|---|---|
| power_up | the whole box from cold: RAIL_5V at the panel end; 3V3 feeds the DAC; SF30/C draws its 250 mA bound | 2 |
| brownout | the 5 V drops out 5 ms and returns (fault profile); rails hold in window and out of reset after | 1 |
| hot_ambient | 300 s at 40 C (D-080), every load on; STRESS-08 judges the regulators' and the DAC's junctions | 1 |

Seeds from scenarios/MATRIX.txt; nothing is random, the two power_up seeds prove the runs repeat.

## Gate results, 2026-12-17

Job 20261217-191403-afa8173b (`nihil gate pcb lidaragl_box`; results in lidaragl_box_results.json): 4/4 scenario
runs pass; STRESS-01, 02, 04, 05, 08 pass; STRESS-06 and 07 not evaluated (no bus, no questions). **Red** at step
2 on STRESS-03: the GY-PCM5102's capacitors at their D-086 weakest-catalog ratings — C109 (4 V X5R) sees 3.15 V
against a 2.0 V limit, and the 6.3 V capacitors on the 3.3 V rails exceed 3.15 V. This is a risk of the module if
it fits parts that weak, cleared only by reading the real parts at the bench.

## Open

- **BENCH B-HAR-02** — the flown unit's lead lengths, wires and the SF30's shield type and bonding: it replaces
  every D-085 length estimate and the `remington-ul1061-26` stand-in wire (docs/bench/BENCH_REGISTER.md).
- **BENCH B-MECH-01 / B-MECH-02** — the housing sizes and the DAC's place in the housing; the model's `DAC_MOUNT`
  is a D-085 estimate (the DAC beside the S3, 30 mm along its x axis) until they settle it.
- **BENCH B-DAC-03** — whether the fitted DAC's AGND is separate or on GND: WIRING.md section 2 says AGND is a
  separate net, the clone draws J101 pads 2 and 4 on GND; the wiring audit (docs/data/wiring_audit/2026-12-17)
  found it the one mismatch of its 18 rows.
- **BENCH B-AUD-01** — which GMA 245 MUSIC input (MUSIC 1 or MUSIC 2) the unit lands on; the model's pins go by
  role until it is read.