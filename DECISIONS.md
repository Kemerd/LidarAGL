# LidarAGL: decisions

Every decision the owner made, numbered and dated, so no agent re-asks a settled question and every later change
can point at the decision it builds on or overturns. Started from the onboarding interview on 2026-12-09.

## Rules

1. **One row per decision**, the next number, the date, the decision in one sentence with its numbers, and where it
   came from (interview, a question in `QUESTIONS.md` by its id, a review, a bench result).
2. **Never edit or delete a row.** A changed decision is a NEW row that says `supersedes D-nnn`; the old row gets
   `superseded by D-mmm` appended, nothing else.
3. **A default taken is a decision too.** When a question got no answer and the recommended default was used, the
   row says `default taken (Q-nnn)` so the owner can overturn it later.
4. **Agents read this file first** (after `README_AGENT.md`). A plan step that contradicts a decision stops and
   asks; it never quietly works around it.
5. Project decisions an agent must never take on its own: materials, fastening, sealing, clearances, connectors,
   voltages, the build spec (environment, standards, derating headroom), anything that costs money or changes the
   bill of materials. Those always go through `QUESTIONS.md`.

## Decisions

<!-- A new decision is a new row at the end of this table, which ends the file: | D-nnn | YYYY-MM-DD | <decision> (source: <interview / Q-nnn / review>) | -->

| # | Date | Decision |
|---|---|---|
| D-001 | 2026-12-09 | Main supply and the worst transient on it: One regulated 5 V rail feeds the ESP32-S3 board, the PCM5102A and the SF30 lidar over the cockpit harness. Today it comes from the aircraft bus through a buck converter at the far end of the harness (owner, 2026-12-09; the converter's part number and the bus voltage are not recorded yet); the owner plans to replace it with a better filtered USB 5 V supply. Worst transient is not measured: the firmware assumes the rail may brown out and reboot in flight (boot_buffer.c), and the SF30 is a noisy load on the shared rail (WIRING.md section 3). (source: interview) |
| D-002 | 2026-12-09 | WiFi and Bluetooth stay off by design: no EMI into the avionics (README) (source: interview) |
| D-003 | 2026-12-09 | Advisory only: a wrong or late callout is worse than silence, so correct on-time numbers come before features (README) (source: interview) |
| D-004 | 2026-12-09 | One-flash rule: reflashing means uninstalling the belly unit, so a well-founded fix is implemented now and proven on the desk, never deferred to after the next flight (source: interview) |
| D-005 | 2026-12-09 | Never erase-flash the unit: its NVS config and the flight-log partition are evidence (source: interview) |
| D-006 | 2026-12-09 | The firmware may sleep only when the sensor is dark (tracking lost), never because of altitude or cruise state (source: interview) |
| D-007 | 2026-12-09 | The fitted SF30/C speaks the legacy 2-byte Distance over Serial stream, not LWNX; the bench simulator stays LWNX (source: interview) |
| D-008 | 2026-12-09 | Commits carry the owner's name alone: no attribution lines, no co-author trailers (source: interview) |
| D-009 | 2026-12-09 | Cabling: Shield ending: One end, at the receiver: every shield grounded only where its signal arrives (source: interview) |
| D-010 | 2026-12-09 | Past work: Git repository: L:/Dev/LidarAGL (this folder; origin https://github.com/Kemerd/LidarAGL) (source: interview) |
| D-011 | 2026-12-09 | Past work: Older versions: firmware v1.61 audit fixes (flown): branch v161-audit-fixes; firmware v1.64 Kalman tracker rewrite: branch v1.64-kalman-tracker; Oshkosh pulley-rig demo build (DEMO_MODE): branch demo-mode (source: interview) |
| D-012 | 2026-12-09 | Branches: main and dev (source: interview) |
| D-013 | 2026-12-09 | Build spec: Environment: airborne (source: interview) |
| D-014 | 2026-12-09 | Build spec: Ingress and cooling: 3-D printed threaded housing with an acrylic lens disc, compression fit in one 2.5 in hole in the aircraft belly, no screws (README, Enclosure). No IP rating is stated. Cooling is passive. (source: interview) |
| D-015 | 2026-12-09 | Build spec: Standards it is built to: commercial (source: interview) |
| D-016 | 2026-12-09 | Wiring: shielded multi-conductor cable, PVC jacket (UL 2464 style, 80 degC, 300 V) (source: interview) |
| D-017 | 2026-12-09 | Firmware language: C11 (C++17 only where an SDK needs it) (source: interview) |
| D-018 | 2026-12-09 | Past work: Past work carried over: the current design with its history: boards, CAD and firmware into Corpus, the whole history of decisions, runs and reports into Memoria, twins and rigs into Replica where they still run (picked for the owner, who did not know); default taken (Q-005) (source: Q-005) |
| D-019 | 2026-12-09 | How many units: 1 prototype (picked for the owner, who did not know); default taken (Q-006) (source: Q-006) |
| D-020 | 2026-12-09 | Units: Metric (picked for the owner, who did not know); default taken (Q-007) (source: Q-007) |
| D-021 | 2026-12-09 | Fasteners: Metric (picked for the owner, who did not know); default taken (Q-008) (source: Q-008) |
| D-022 | 2026-12-09 | Fabrication: 3D printer: none: a print service prints the parts (picked for the owner, who did not know); default taken (Q-009) (source: Q-009) |
| D-023 | 2026-12-09 | Fabrication: CNC: none: a machine shop makes the parts (picked for the owner, who did not know); default taken (Q-010) (source: Q-010) |
| D-024 | 2026-12-09 | Default material for printed parts: Polymaker Fiberon PA612-CF (the starter) (picked for the owner, who did not know); default taken (Q-011) (source: Q-011) |
| D-025 | 2026-12-09 | Flame proofing: nylons are fine (picked for the owner, who did not know); default taken (Q-012) (source: Q-012) |
| D-026 | 2026-12-09 | Fastening into plastic: heat-set inserts at every repeat-service joint (picked for the owner, who did not know); default taken (Q-013) (source: Q-013) |
| D-027 | 2026-12-09 | Enclosure: sealed when it lives outdoors or near fluids, else vented (picked for the owner, who did not know); default taken (Q-014) (source: Q-014) |
| D-028 | 2026-12-09 | Mechanical clearance rule: 1.0 mm static, 3.0 mm for moving parts and cables (picked for the owner, who did not know); default taken (Q-015) (source: Q-015) |
| D-029 | 2026-12-09 | PCB fab and assembly vendor: JLCPCB (picked for the owner, who did not know); default taken (Q-016) (source: Q-016) |
| D-030 | 2026-12-09 | Board class and coating: Class 2, coated when the enclosure is vented (picked for the owner, who did not know); default taken (Q-017) (source: Q-017) |
| D-031 | 2026-12-09 | board-as-code tool: the Python generator pipeline of the skeleton (picked for the owner, who did not know); default taken (Q-018) (source: Q-018) |
| D-032 | 2026-12-09 | Simulation tiers wanted: native twin + Unreal (picked for the owner, who did not know); default taken (Q-019) (source: Q-019) |
| D-033 | 2026-12-09 | Working style: Is the GPU shared: yes, other jobs have priority (the gate then refuses to start while it sees them) (picked for the owner, who did not know); default taken (Q-020) (source: Q-020) |
| D-034 | 2026-12-09 | Machine limits: 90 % / 4 GB / 50 GB (picked for the owner, who did not know); default taken (Q-021) (source: Q-021) |
| D-035 | 2026-12-09 | Archive location for big results: V:\archive\LidarAGL (picked for the owner, who did not know); default taken (Q-022) (source: Q-022) |
| D-036 | 2026-12-09 | Storage: repo on an NVMe / SSD, `.archive` a junction or symlink to the big disk (picked for the owner, who did not know); default taken (Q-023) (source: Q-023) |
| D-037 | 2026-12-09 | Web CAD viewer: copy the viewer into the project (picked for the owner, who did not know); default taken (Q-024) (source: Q-024) |
| D-038 | 2026-12-09 | Usage tripwire: 95 (picked for the owner, who did not know); default taken (Q-025) (source: Q-025) |
| D-039 | 2026-12-09 | Branch you see: dev (picked for the owner, who did not know); default taken (Q-026) (source: Q-026) |
| D-040 | 2026-12-09 | Build spec: Temperature range, operating and storage: 0..40 operating, -20..60 storage (picked for the owner, who did not know); default taken (Q-027) (source: Q-027) |
| D-041 | 2026-12-09 | Wiring: tinned copper (picked for the owner, who did not know); default taken (Q-028) (source: Q-028) |
| D-042 | 2026-12-09 | Wiring: AWG 22 for signals, AWG 18-20 for power up to a few amps (picked for the owner, who did not know); default taken (Q-029) (source: Q-029) |
| D-043 | 2026-12-09 | Exact part numbers: none (no starter entry matches rows 24-24c) (picked for the owner, who did not know); default taken (Q-030) (source: Q-030) |
| D-044 | 2026-12-09 | Build spec: EMI / EMC: shielded motor and long sensor cables, a single-point ground plan (picked for the owner, who did not know); default taken (Q-031) (source: Q-031) |
| D-045 | 2026-12-09 | Build spec: Vibration and shock: handled and dropped (1 m onto concrete) (picked for the owner, who did not know); default taken (Q-032) (source: Q-032) |
| D-046 | 2026-12-09 | Build spec: Design headroom (derating): 50 % voltage, 70 % current, 50 % power, junctions 20 K below their maximum at the hottest ambient (picked for the owner, who did not know); default taken (Q-033) (source: Q-033) |
| D-047 | 2026-12-09 | Build spec: Field simulation in the stress gate: yes (default) (picked for the owner, who did not know); default taken (Q-034) (source: Q-034) |
| D-048 | 2026-12-09 | Cabling: Shielded leads: Sensitive, fast and long leads: analogue sensor leads, fast digital leads and any lead over 3 m are shielded; motor leads are shielded, or twisted and kept apart from signal leads (picked for the owner, who did not know); default taken (Q-035) (source: Q-035) |
| D-049 | 2026-12-09 | Cabling: Shield through a junction: Carried through: the shield is joined to itself across the junction and insulated from everything else, so it stays one shield grounded only where its ending says (picked for the owner, who did not know); default taken (Q-036) (source: Q-036) |
| D-050 | 2026-12-09 | Cabling: Twisted pairs: Power, motor and signal pairs: every supply with its return, every motor lead, and every two-wire signal lead is a twisted pair, at 8 times the pair's diameter per turn (picked for the owner, who did not know); default taken (Q-037) (source: Q-037) |
| D-051 | 2026-12-09 | Cabling: Separation: Apart: power and motor leads in bundles of their own, as far from signal leads as the layout allows, crossing them at right angles (picked for the owner, who did not know); default taken (Q-038) (source: Q-038) |
| D-052 | 2026-12-09 | Cabling: Ferrites: Only where needed: a ferrite only where a measurement or a part's sheet calls for one, on the lead it names, as close to the noise source as possible (picked for the owner, who did not know); default taken (Q-039) (source: Q-039) |
| D-053 | 2026-12-09 | Cabling: Retention: Stick-on mounts first: stick-on tie mounts with a separate tie, then screw-down mounts, then printed tie points or clamps where space demands; plenty of them: at the standard's spacing, at every bend and near every connector (picked for the owner, who did not know); default taken (Q-040) (source: Q-040) |
| D-054 | 2026-12-09 | Cabling: Look of the leads: Product-clean: a lead of several wires is one jacketed cable, with twisted pairs inside where the lead has pairs; a two-wire power lead is a twisted pair (picked for the owner, who did not know); default taken (Q-041) (source: Q-041) |
| D-055 | 2026-12-09 | Cabling: Dressing: Clean: every lead lies on the structure and is tied to it; it crosses open air only as a short, tied bridge (picked for the owner, who did not know); default taken (Q-042) (source: Q-042) |
| D-056 | 2026-12-09 | Working style: Long simulations: detached in the background at below-normal priority, with a slot and a timeout (picked for the owner, who did not know); default taken (Q-043) (source: Q-043) |
| D-057 | 2026-12-09 | Working style: Overnight runs: yes: a night chain (40-seed matrix, sweeps, renders) plus morning questions (picked for the owner, who did not know); default taken (Q-044) (source: Q-044) |
| D-058 | 2026-12-09 | Working style: Engines while you are at the machine: only when you say, or overnight (picked for the owner, who did not know); default taken (Q-045) (source: Q-045) |
| D-059 | 2026-12-09 | Working style: How results reach you: in the session, plus a morning report after a night chain (picked for the owner, who did not know); default taken (Q-046) (source: Q-046) |
| D-060 | 2026-12-09 | Working style: Questions while you are away: batch with a deadline; defaults become decisions (picked for the owner, who did not know); default taken (Q-047) (source: Q-047) |
| D-061 | 2026-12-09 | Working style: A video of every run: yes (picked for the owner, who did not know); default taken (Q-048) (source: Q-048) |
| D-062 | 2026-12-09 | Working style: Video codec: auto (picked for the owner, who did not know); default taken (Q-049) (source: Q-049) |
| D-063 | 2026-12-09 | May landing push `dev` and the `swarm/*` lane branches to your public GitHub repository (origin)? make old ackup branch pre-nihil (source: Q-050) |
| D-064 | 2026-12-09 | Which ESP32-S3 dev board is actually in the box? i just gave u a screnshot bro (source: Q-002) |
| D-065 | 2026-12-09 | Which 5 V supply should the model and the power tests use: the buck converter in the aircraft now, or the filtered USB supply you plan to fit? Only the planned USB supply (source: Q-003) |
| D-066 | 2026-12-09 | Which PCM5102A DAC board is in the box? Purple GY-PCM5102 breakout (source: Q-004) |
| D-067 | 2026-12-09 | Nihil can only declare a system that contains at least one board, and this box has none: how do you want the hardware model made? just make 1:1 clones of the baords i use.. isnt hard theyre not complex boards at all man (source: Q-051) |
| D-068 | 2026-12-09 | Have you pressed Create on Nihil's Interview screen so it writes the project skeleton into L:/Dev/LidarAGL? idk i thought u did that (source: Q-001) |
| D-069 | 2026-12-16 | When the aircraft sinks faster than the voice can keep up below 50 ft, which callouts should win? Low rungs win: skip ahead so "ten" is on time (source: Q-052) |
| D-070 | 2026-12-16 | The flown v1.65 was built with light sleep off, and the sleep-on build never actually sleeps: which should the default build be? Sleep off for now, because I thought it was causing issues (source: Q-053) |
| D-071 | 2026-12-16 | The placeholder audit flags 11 lines in the project's own code, and none of them is unfinished work: will you waive them? Uhhh idk fix them or whatever ? (source: Q-054) |
| D-072 | 2026-12-16 | `gen_clips.py --placeholder-tones` writes beeps over the real callout clips the firmware embeds: keep that mode, fence it off, or remove it? Yes we keep beeps and i think we duck them when spoken or something? or idk, if theyre placeholder them dont write into firmware or something idk (source: Q-055) |
| D-073 | 2026-12-16 | Which numbers should the simulated Glasair III fly the pattern with? POH Pattern & Approach V-Speeds  • Final Approach Speed. 95–100 mph (83–87 knots). • Maximum Gear Operating / Extended Speed (\(V_{LO}\) / \(V_{LE}\)). 140 mph (122 knots). • Maximum Flap Extension Speed (\(V_{FE}\)). 120 mph (104 knots). • Best Rate of Climb (\(V_{Y}\)). 130 mph (113 knots). • Best Angle of Climb (\(V_{X}\)). 100 mph (87 knots).  Reference Stall Speeds  • Stall Speed, Flaps Down (\(V_{SO}\)) — Gross. 78 mph (68 knots). • Stall Speed, Flaps Down (\(V_{SO}\)) — Solo. 70 mph (61 knots). • Stall Speed, Clean (\(V_{S}\)) — Solo. 74 mph (64 knots).  Operational Notes from the POH & Owners its like gear up on takeoff, after positive rate, then you fly at pattern alt at like 110 lets say, 100 before base then u keep pattern altitude until u turn final and 90 on base like 84 on final or something and sink rate whatever u need for dat (source: Q-056) |
| D-074 | 2026-12-16 | When the box restarts in flight and its sensor sees nothing but 'no return' for the first second, should it boot armed and quiet instead of saying 'please reset unit on the ground'? delegated to the agent: the owner was not sure, the agent chooses and says why (source: Q-060) |
| D-075 | 2026-12-16 | Should the sensor-fault chirp stay quiet on the ground when the data loss comes from electrical noise on the sensor line? Chirp in the air only (source: Q-061) |
| D-076 | 2026-12-16 | Boot armed and quiet on 'no return' only: a boot ground fill that gets bytes but only no-return values boots as airborne above range (armed, no 'please reset', no chirps); a silent line still alerts; 'please reset' stays for readings that disagree with the stored ground. Why: a box on the ground always sees the ground, so no-return means airborne; today an in-flight restart disarms the approach callouts (T2 finding 1) (source: Q-060) |
| D-077 | 2026-12-16 | Should the planned cockpit harness split power and the button off the audio cable, or keep the single 6-conductor shielded cable you fly now? Keep the single 6-conductor cable (source: Q-057) |
| D-078 | 2026-12-16 | Which cable should the planned harness be declared with? UL 2464 shielded, AWG 22 cores (source: Q-058) |
| D-079 | 2026-12-16 | What ambient temperature range should the box be designed for? delegated to the agent: the owner was not sure, the agent chooses and says why (source: Q-059) |
| D-080 | 2026-12-16 | Ambient range for the system declaration: 0 to 40 C, sealed, from pcb/DESIGN_STANDARDS.md section 0, the only sourced figure in the project. Why: no source gives the Glasair belly's range and none may be invented; it is recorded as the design standards' value, and a measured belly range replaces it when one exists (source: Q-059) |
| D-081 | 2026-12-16 | When v1.67 skips "twenty" so "ten" isn't late, which rule should decide whether that skip was right? delegated to the agent: the owner was not sure, the agent chooses and says why (source: Q-062) |
| D-082 | 2026-12-16 | Q-062 handed back; I chose 'Your 5 ft tolerance governs'. The twin judge adopts the firmware's own rule: a skipped rung is right when the next rung would otherwise be heard more than 5 ft late. Judge-only change in sim/twin/agl/plant/verdict.c, no firmware change, v1.67 image unchanged. Why: the 5 ft tolerance is D-069's, already in the flown logic; a looser judge would grade v1.67 on a rule it was never built to (source: Q-062) |
| D-083 | 2026-12-17 | How hot may the boards' copper run above the board? delegated to the agent: the owner was not sure, the agent chooses and says why (source: Q-063) |
| D-084 | 2026-12-17 | 10 °C above the board: the conductor temperature-rise budget for CUR-01 (pcb/DESIGN_STANDARDS.md section 0, environment(trace_rise_c=10)). Agent's choice (D-083 delegated): IPC-2152's conventional design point; these boards carry under 1 A, so the tighter budget costs no copper width; the box sits in a closed cockpit panel where ambient is already high, so headroom goes to the board, not the copper (source: Q-063) |
| D-085 | 2026-12-17 | The box model has every module and lead connected like the old build (Super Mini, GY-PCM5102, SF30, button, GMA 245, 5 V supply), but Nihil will not build it until each lead has a length and a wire. Where should those come from? u just make up a length its rly small cus it all fits in there each wire is less than a few inch maybe 1 inch lmao (source: Q-064) |
| D-086 | 2026-12-17 | The bought GY-PCM5102 DAC board passes its circuit runs, but Nihil also wants each capacitor voltage rating, resistor power rating and header current rating, and nobody publishes those for this module (its caps are unmarked). How should the model get them? iudk look online (source: Q-065) |
| D-087 | 2026-12-17 | Firmware v1.68 replaces v1.67 as the image to flash: the stuck-pattern tone, sleep that never slept, old audio on resume and the wake-edge blindness are fixed (owner: 'fix all of those firmware issues'). Image docs/data/builds/2026-12-17_v1.68 (LidarAGL.bin SHA-256 d5d466ba85fc5c69defe615a8af69a7ab4f31b46715bda068bd4ed1d4b40d243), flown sdkconfig, sleep off (D-070). Twin 113/114, sleep off 57/57 (source: owner message 2026-12-17: Ya fix all of those firmware issues man); superseded by D-088 |
| D-088 | 2026-12-17 | v1.69 replaces v1.68 as the image to flash: docs/data/builds/2026-12-17_v1.69/, LidarAGL.bin SHA-256 da60535b4ba1d4a6936ddea3474e81c3a3397a0bbb36903fab63fe82d37c726f, flown sdkconfig, sleep off, written by flash_esp32.bat. v1.68 went blind under steady line garbage (slow dark poll, every drain condemned); v1.69 polls a condemning line every 20 ms. Twin: garbage approaches silent 3/9 -> 0/9, catalogue 113/114 no pass->fail; supersedes D-087 (source: FW5 regression (twin why_garbage_pattern s3)) |
| D-089 | 2026-12-18 | How should the box take new firmware and give up its logs in the field? USB-C flash drive in the box's port (source: Q-066) |
