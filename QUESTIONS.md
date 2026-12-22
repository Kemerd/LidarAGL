# Questions for the owner

Open questions live here, not in chat scrollback. An agent that needs a project decision writes the question here,
asks it through the question dialog (batched, at most four at a time, the recommended default first), and carries on
with other work. When the answer comes, or when the deadline passes and the default is taken, the question closes
and a row goes into `DECISIONS.md`.

## How to write a question

- **Id** `Q-nnn` (next free number, never reused).
- **The question** in one sentence a person can answer without opening the code.
- **Options**, with the recommended one first and marked, each with its consequence in numbers (cost, mass, time,
  margin): "PETG (recommended): 0 USD, creeps above 60 degC; PA12-CF: +40 USD per set, holds 120 degC".
- **Why it matters / what it blocks**: the plan step or lane that waits on it.
- **Deadline / default rule**: when the agent will take the default if nobody answers (overnight runs take it at
  once and record it).
- **Status**: `open` -> `answered` (with the answer) or `default taken`, and the `D-nnn` it became.

## Open

| Id | Asked | Question | Options (recommended first) | Blocks | Default by | Status |
|---|---|---|---|---|---|---|

## Closed

| Id | Asked | Question | Answer | Decision | Closed |
|---|---|---|---|---|---|
| Q-005 | 2026-12-09 | How much of the past work is carried over, and into where? | default taken: the current design with its history: boards, CAD and firmware into Corpus, the whole history of decisions, runs and reports into Memoria, twins and rigs into Replica where they still run | D-018 | 2026-12-09 |
| Q-006 | 2026-12-09 | How many units: 1 prototype, 5-10 pilot units, 100+? | default taken: 1 prototype | D-019 | 2026-12-09 |
| Q-007 | 2026-12-09 | how the project measures things: millimetres, inches, or inches with metric where a process needs it | default taken: Metric | D-020 | 2026-12-09 |
| Q-008 | 2026-12-09 | which screws the project is built with: metric (M3) or SAE inch sizes (#4-40) | default taken: Metric | D-021 | 2026-12-09 |
| Q-009 | 2026-12-09 | Which 3D printer do you have? | default taken: none: a print service prints the parts | D-022 | 2026-12-09 |
| Q-010 | 2026-12-09 | Do you have a CNC machine? | default taken: none: a machine shop makes the parts | D-023 | 2026-12-09 |
| Q-011 | 2026-12-09 | Default material for printed parts | default taken: Polymaker Fiberon PA612-CF (the starter) | D-024 | 2026-12-09 |
| Q-012 | 2026-12-09 | what you want for flame proofing of printed parts | default taken: nylons are fine | D-025 | 2026-12-09 |
| Q-013 | 2026-12-09 | Fastening into plastic | default taken: heat-set inserts at every repeat-service joint | D-026 | 2026-12-09 |
| Q-014 | 2026-12-09 | Enclosure | default taken: sealed when it lives outdoors or near fluids, else vented | D-027 | 2026-12-09 |
| Q-015 | 2026-12-09 | Mechanical clearance rule | default taken: 1.0 mm static, 3.0 mm for moving parts and cables | D-028 | 2026-12-09 |
| Q-016 | 2026-12-09 | PCB fab and assembly vendor | default taken: JLCPCB | D-029 | 2026-12-09 |
| Q-017 | 2026-12-09 | Board class and coating | default taken: Class 2, coated when the enclosure is vented | D-030 | 2026-12-09 |
| Q-018 | 2026-12-09 | whether the team already describes boards in a board-as-code tool (SKiDL, atopile, circuit-synth) | default taken: the Python generator pipeline of the skeleton | D-031 | 2026-12-09 |
| Q-019 | 2026-12-09 | Simulation tiers wanted | default taken: native twin + Unreal | D-032 | 2026-12-09 |
| Q-020 | 2026-12-09 | Is the GPU shared (other people's jobs, an ML job, games)? | default taken: yes, other jobs have priority (the gate then refuses to start while it sees them) | D-033 | 2026-12-09 |
| Q-021 | 2026-12-09 | Machine limits | default taken: 90 % / 4 GB / 50 GB | D-034 | 2026-12-09 |
| Q-022 | 2026-12-09 | Archive location for big results | default taken: V:\archive\LidarAGL | D-035 | 2026-12-09 |
| Q-023 | 2026-12-09 | Storage layout | default taken: repo on an NVMe / SSD, `.archive` a junction or symlink to the big disk | D-036 | 2026-12-09 |
| Q-024 | 2026-12-09 | Web CAD viewer | default taken: copy the viewer into the project | D-037 | 2026-12-09 |
| Q-025 | 2026-12-09 | Usage tripwire | default taken: 95 | D-038 | 2026-12-09 |
| Q-026 | 2026-12-09 | Which branch does your own checkout show: dev, with every lane's work the moment it lands, or main, with only what was promoted? | default taken: dev | D-039 | 2026-12-09 |
| Q-027 | 2026-12-09 | Temperature range, operating and storage | default taken: 0..40 operating, -20..60 storage | D-040 | 2026-12-09 |
| Q-028 | 2026-12-09 | Conductor plating | default taken: tinned copper | D-041 | 2026-12-09 |
| Q-029 | 2026-12-09 | Gauges you stock | default taken: AWG 22 for signals, AWG 18-20 for power up to a few amps | D-042 | 2026-12-09 |
| Q-030 | 2026-12-09 | Exact part numbers (or "add your own") | default taken: the starter entries matching 24-24c, any part number not in the list is added from its datasheet before the first harness uses it | D-043 | 2026-12-09 |
| Q-031 | 2026-12-09 | EMI / EMC | default taken: shielded motor and long sensor cables, a single-point ground plan | D-044 | 2026-12-09 |
| Q-032 | 2026-12-09 | Vibration and shock | default taken: handled and dropped (1 m onto concrete) | D-045 | 2026-12-09 |
| Q-033 | 2026-12-09 | Design headroom (derating) | default taken: 50 % voltage, 70 % current, 50 % power, junctions 20 K below their maximum at the hottest ambient | D-046 | 2026-12-09 |
| Q-034 | 2026-12-09 | Field simulation in the stress gate: simulate ESD strikes (IEC 61000-4-2, through the routed board's extracted parasitics) and emissions (radiated through the field solver, conducted through a LISN on each supply lead: FCC 15.109 / 15.107 or a CISPR 32 class, or a DO-160G category from your own limit table) in every post-route circuit run? It costs minutes per board per run on the CPU; a GPU shortens the emissions part. | default taken: yes | D-047 | 2026-12-09 |
| Q-035 | 2026-12-09 | which leads get a shielded cable | default taken: Sensitive, fast and long leads: analogue sensor leads, fast digital leads and any lead over 3 m are shielded, motor leads are shielded, or twisted and kept apart from signal leads | D-048 | 2026-12-09 |
| Q-036 | 2026-12-09 | how a shield carries through a junction or a splice | default taken: Carried through: the shield is joined to itself across the junction and insulated from everything else, so it stays one shield grounded only where its ending says | D-049 | 2026-12-09 |
| Q-037 | 2026-12-09 | which leads are twisted pairs | default taken: Power, motor and signal pairs: every supply with its return, every motor lead, and every two-wire signal lead is a twisted pair, at 8 times the pair's diameter per turn | D-050 | 2026-12-09 |
| Q-038 | 2026-12-09 | whether power and motor leads are kept apart from signal leads | default taken: Apart: power and motor leads in bundles of their own, as far from signal leads as the layout allows, crossing them at right angles | D-051 | 2026-12-09 |
| Q-039 | 2026-12-09 | where ferrites go | default taken: Only where needed: a ferrite only where a measurement or a part's sheet calls for one, on the lead it names, as close to the noise source as possible | D-052 | 2026-12-09 |
| Q-040 | 2026-12-09 | how leads are held down, and what is tried first | default taken: Stick-on mounts first: stick-on tie mounts with a separate tie, then screw-down mounts, then printed tie points or clamps where space demands, plenty of them: at the standard's spacing, at every bend and near every connector | D-053 | 2026-12-09 |
| Q-041 | 2026-12-09 | the look of the leads | default taken: Product-clean: a lead of several wires is one jacketed cable, with twisted pairs inside where the lead has pairs, a two-wire power lead is a twisted pair | D-054 | 2026-12-09 |
| Q-042 | 2026-12-09 | how the leads are dressed | default taken: Clean: every lead lies on the structure and is tied to it, it crosses open air only as a short, tied bridge | D-055 | 2026-12-09 |
| Q-043 | 2026-12-09 | Long simulations (seed sweeps, Unreal or Isaac runs, Monte Carlo) | default taken: detached in the background at below-normal priority, with a slot and a timeout | D-056 | 2026-12-09 |
| Q-044 | 2026-12-09 | Overnight runs | default taken: yes: a night chain (40-seed matrix, sweeps, renders) plus morning questions | D-057 | 2026-12-09 |
| Q-045 | 2026-12-09 | Engines while you are at the machine | default taken: only when you say, or overnight | D-058 | 2026-12-09 |
| Q-046 | 2026-12-09 | How results reach you | default taken: in the session, plus a morning report after a night chain | D-059 | 2026-12-09 |
| Q-047 | 2026-12-09 | Questions while you are away | default taken: batch with a deadline, defaults become decisions | D-060 | 2026-12-09 |
| Q-048 | 2026-12-09 | Should every simulation run be rendered to a video, so you see what it did and not only its numbers? | default taken: yes | D-061 | 2026-12-09 |
| Q-049 | 2026-12-09 | Which codec do those videos use? | default taken: auto | D-062 | 2026-12-09 |
| Q-050 | 2026-12-09 | May landing push `dev` and the `swarm/*` lane branches to your public GitHub repository (origin)? | make old ackup branch pre-nihil | D-063 | 2026-12-09 |
| Q-002 | 2026-12-09 | Which ESP32-S3 dev board is actually in the box? | i just gave u a screnshot bro | D-064 | 2026-12-09 |
| Q-003 | 2026-12-09 | Which 5 V supply should the model and the power tests use: the buck converter in the aircraft now, or the filtered USB supply you plan to fit? | Only the planned USB supply | D-065 | 2026-12-09 |
| Q-004 | 2026-12-09 | Which PCM5102A DAC board is in the box? | Purple GY-PCM5102 breakout | D-066 | 2026-12-09 |
| Q-051 | 2026-12-09 | Nihil can only declare a system that contains at least one board, and this box has none: how do you want the hardware model made? | just make 1:1 clones of the baords i use.. isnt hard theyre not complex boards at all man | D-067 | 2026-12-09 |
| Q-001 | 2026-12-09 | Have you pressed Create on Nihil's Interview screen so it writes the project skeleton into L:/Dev/LidarAGL? | idk i thought u did that | D-068 | 2026-12-09 |
| Q-052 | 2026-12-09 | When the aircraft sinks faster than the voice can keep up below 50 ft, which callouts should win? | Low rungs win: skip ahead so "ten" is on time | D-069 | 2026-12-16 |
| Q-053 | 2026-12-09 | The flown v1.65 was built with light sleep off, and the sleep-on build never actually sleeps: which should the default build be? | Sleep off for now, because I thought it was causing issues | D-070 | 2026-12-16 |
| Q-054 | 2026-12-16 | The placeholder audit flags 11 lines in the project's own code, and none of them is unfinished work: will you waive them? | Uhhh idk fix them or whatever ? | D-071 | 2026-12-16 |
| Q-055 | 2026-12-16 | `gen_clips.py --placeholder-tones` writes beeps over the real callout clips the firmware embeds: keep that mode, fence it off, or remove it? | Yes we keep beeps and i think we duck them when spoken or something? or idk, if theyre placeholder them dont write into firmware or something idk | D-072 | 2026-12-16 |
| Q-056 | 2026-12-16 | Which numbers should the simulated Glasair III fly the pattern with? | POH Pattern & Approach V-Speeds  • Final Approach Speed. 95–100 mph (83–87 knots). • Maximum Gear Operating / Extended Speed (\(V_{LO}\) / \(V_{LE}\)). 140 mph (122 knots). • Maximum Flap Extension Speed (\(V_{FE}\)). 120 mph (104 knots). • Best Rate of Climb (\(V_{Y}\)). 130 mph (113 knots). • Best Angle of Climb (\(V_{X}\)). 100 mph (87 knots).  Reference Stall Speeds  • Stall Speed, Flaps Down (\(V_{SO}\)) — Gross. 78 mph (68 knots). • Stall Speed, Flaps Down (\(V_{SO}\)) — Solo. 70 mph (61 knots). • Stall Speed, Clean (\(V_{S}\)) — Solo. 74 mph (64 knots).  Operational Notes from the POH & Owners its like gear up on takeoff, after positive rate, then you fly at pattern alt at like 110 lets say, 100 before base then u keep pattern altitude until u turn final and 90 on base like 84 on final or something and sink rate whatever u need for dat | D-073 | 2026-12-16 |
| Q-060 | 2026-12-16 | When the box restarts in flight and its sensor sees nothing but 'no return' for the first second, should it boot armed and quiet instead of saying 'please reset unit on the ground'? | delegated to the agent | D-074 | 2026-12-16 |
| Q-061 | 2026-12-16 | Should the sensor-fault chirp stay quiet on the ground when the data loss comes from electrical noise on the sensor line? | Chirp in the air only | D-075 | 2026-12-16 |
| Q-057 | 2026-12-16 | Should the planned cockpit harness split power and the button off the audio cable, or keep the single 6-conductor shielded cable you fly now? | Keep the single 6-conductor cable | D-077 | 2026-12-16 |
| Q-058 | 2026-12-16 | Which cable should the planned harness be declared with? | UL 2464 shielded, AWG 22 cores | D-078 | 2026-12-16 |
| Q-059 | 2026-12-16 | What ambient temperature range should the box be designed for? | delegated to the agent | D-079 | 2026-12-16 |
| Q-062 | 2026-12-16 | When v1.67 skips "twenty" so "ten" isn't late, which rule should decide whether that skip was right? | delegated to the agent | D-081 | 2026-12-16 |
| Q-063 | 2026-12-17 | How hot may the boards' copper run above the board? | delegated to the agent | D-083 | 2026-12-17 |
| Q-064 | 2026-12-17 | The box model has every module and lead connected like the old build (Super Mini, GY-PCM5102, SF30, button, GMA 245, 5 V supply), but Nihil will not build it until each lead has a length and a wire. Where should those come from? | u just make up a length its rly small cus it all fits in there each wire is less than a few inch maybe 1 inch lmao | D-085 | 2026-12-17 |
| Q-065 | 2026-12-17 | The bought GY-PCM5102 DAC board passes its circuit runs, but Nihil also wants each capacitor voltage rating, resistor power rating and header current rating, and nobody publishes those for this module (its caps are unmarked). How should the model get them? | iudk look online | D-086 | 2026-12-17 |
| Q-066 | 2026-12-18 | How should the box take new firmware and give up its logs in the field? | USB-C flash drive in the box's port | D-089 | 2026-12-18 |

## Question details

The context, options and references of questions asked with them. The tables above stay the record.

### Q-001: Press Create to write the project skeleton

The interview is fully answered (18 rows from you and the repo, 45 recommended answers marked as picked for you). Nihil writes the skeleton itself from the app: I am not allowed to run a scaffold by hand.

- Open **Interview** in Atlas, go to the last step (**What Nihil writes**) and press **Create**.
- It never overwrites a file you already have (README.md, .gitignore stay yours).
- It adds `.nihil/project.json`, DECISIONS.md, QUESTIONS.md, CITATION.md, the bench register and `harness/swarm/` with the merge scripts.

Until it exists, `nihil gate ci`, `nihil build firmware` and landing on `dev` cannot run. Lane FW (moving the firmware into `firmware/esp32s3_lidaragl/`) is already working in its own worktree and does not need it yet.

Options:

- `done` **Done, the skeleton is written** (default): I carry on with the plan, CI and the next lanes.
- `stuck` **The screen does not offer Create**: Tell me what it shows and I file it as a Nihil bug and find the supported way.

### Q-002: Which ESP32-S3 board is in the unit

I need the exact board to bring in its real 3-D body and pinout; I will not guess it.

- `interfaces/WIRING.md` says a **mini ESP32-S3 board with only GPIO 1 to 13 broken out** plus 5V / GND / 3V3 and TX / RX.
- `partitions.csv` and the flown `sdkconfig` say **4 MB flash**.
- The README's bill of materials still says a DevKitC-1 with 8 MB or more, which does not match the two lines above.

Options:

- `supermini` **ESP32-S3 Super Mini (ESP32-S3FH4R2, 4 MB flash, 2 MB PSRAM)** (default): The generic 18-pin thumbnail board: 5V, GND, 3V3, GPIO 1 to 13, TX, RX. Matches WIRING.md and the 4 MB partition table.
- `zero` **Waveshare ESP32-S3-Zero**: Castellated mini board, 4 MB flash, more pins than 1 to 13.
- `devkitc` **Espressif ESP32-S3-DevKitC-1**: The full-size 44-pin board the README names.
- `other` **Another board**: Tell me the name or a link and I use that.

### Q-003: Which 5 V supply to model

You said the far end of the harness has a buck converter today and that you plan to replace it with a better filtered USB supply. The supply is my first hardware suspect for the cut-outs: the S3, the DAC and the SF30 share one rail, and a rail that dips resets the S3 or corrupts the lidar's serial stream.

For whichever is modelled I need its part number (and for the buck, whether the aircraft bus is 14 V or 28 V); I will ask for that next.

Options:

- `both` **Both: the buck as it flies today, and the USB supply as the fix** (default): The twin replays the same flights on each rail, so the swap is proven on the desk before you touch the aircraft.
- `buck` **Only the buck that is in the aircraft now**: Models the unit exactly as flown.
- `usb` **Only the planned USB supply**: Skips the buck; nothing then explains flights already flown on it.

### Q-004: Which PCM5102A board

`interfaces/WIRING.md` describes the purple GY-PCM5102 clone (XSMT muted by default, four solder jumpers on the back). Your bench photo shows a small red board with a cable leaving it, which may be a different one.

Options:

- `gy` **Purple GY-PCM5102 breakout** (default): The one WIRING.md describes: SCK to GND, XSMT jumper to H, 4-pin LOUT / AGND / ROUT / AGND header.
- `other` **A different PCM5102A board**: Tell me the name or a link and I use that.

### Q-050: Push dev and lane branches to GitHub?

Nothing has been pushed so far. `main` is untouched at v1.65 and stays that way until a promotion.

What a push would publish on the public repo:
- the new layout (`firmware/esp32s3_lidaragl/`, `interfaces/`, `docs/`)
- a copy of the flown `sdkconfig` (checked: no credentials in it)
- the files Nihil's Create wrote (`AGENT_RULES.md`, `README_AGENT.md`, `CODING_RULES.md`, the harness scripts, the filament and wire catalogs, `DECISIONS.md`, `QUESTIONS.md`)

I would push: you already keep `demo-mode`, `v1.64-kalman-tracker` and `v161-audit-fixes` there. The Nihil template files going public is your call as its developer, so I will not push without your yes. Until you answer, lanes stay finished but un-landed on their own local branches.

Options:

- `local` **Keep it local for now** (default): Nothing leaves this machine. Lanes stay un-landed on their own branches until you say otherwise.
- `push` **Yes, push dev and the lane branches**: Lanes land on dev through merge_to_dev.sh as Nihil intends; main still moves only on a promotion.
- `nolanes` **Push dev only, not the lane branches**: Needs a change to the landing script, which pushes both today; lanes wait until that exists.

### Q-051: How to model a box with no PCB

What the hardware lane found:
- A harness is declared only through `System.harness()` or `Board.harness()` in a board generator, and the pipeline refuses a system with no board ("no board was added").
- `nihil_things` lists no system, harness or part for this project, and `nihil gate cabling` reads NOT JUDGED.
- The CAD-only harness route needs an assembly builder, 3-D route points and the cable's mass per metre, none of which exist yet.

Read by hand against your cabling policy, WIRING.md already breaks it in two places: +5 V and GND share one jacket and shield with the audio and button conductors (policy: power apart, power twisted), and the shield is bonded at the panel end, which is the receiving end for audio but the source end for power.

A carrier board would also remove the hand-soldered joints on the Super Mini's edge pads, one of the open suspects for the cut-outs, and gives the planned USB supply's filter a place to live.

Options:

- `nihil` **Teach Nihil module-only systems** (default): I file it as a suggestion for Nihil; the wire-list model waits until Nihil can declare bought modules joined by a harness. Nothing about the aircraft unit changes.
- `carrier` **Design a small carrier PCB**: A real board the Super Mini and the GY-PCM5102 plug into, with the sensor and cockpit connectors and the 5 V filter. Goes through Nihil's 14-step board pipeline; replaces the hand wiring; costs a fab order and a rebuild of the unit.
- `cad` **CAD-only harness**: Build the housing as a Nihil assembly and route the wires in 3-D. Needs the housing's CAD and caliper numbers for both boards first; the cabling gate still does not read it.

Refs: `interfaces/WIRING.md`, `docs/bench/BENCH_REGISTER.md`, `docs/datasheets/SOURCES.md`

### Q-052: Callouts in a fast, unflared descent

The real v1.65 firmware, run on the new PC host through a 2000 ft/min descent held all the way to the ground (no flare):
- 300, 200, 100, 50 and 40 are spoken on time.
- "Thirty" is decided on time (aircraft at 36 ft) and then dropped: the voice was still busy, and the newest rung wins.
- "Ten" starts at 3 ft above the ground. On time would have been between 5.5 and 17 ft.

Why: at that sink rate a 10 ft rung passes every 0.3 s, and each spoken clip lasts 0.43 to 0.55 s.

This is a test with no flare. In a normal landing the sink rate near 10 ft is far lower, and nothing here shows the flown unit mis-speaking in a real flare. I have no recorded approach to check that against yet.

Options:

- `flare` **Keep the logic, test a real flared approach** (default): audio.c stays as flown. The twin gets an approach with a flare as its pass or fail case; the no-flare descent stays as a recorded stress case that shows this behaviour.
- `lowwins` **Low rungs win: skip ahead so "ten" is on time**: Change the callout logic: a rung is skipped when speaking it would make a lower one late. At 2000 ft/min you would hear fewer numbers, each on time. A flight-behaviour change to test hard before a flash.
- `short` **Shorter clips below 50 ft**: Re-cut the 40 to 10 clips to about 0.25 s so every rung fits. Needs new audio and your ear on how they sound.

Refs: `sim/twin/plant/fwhost/README.md`, `firmware/esp32s3_lidaragl/main/audio.c`

### Q-053: Light sleep: what the default build does

Two facts from this port:
- The firmware on the aircraft was built with `SLEEP_MODE_ENABLE=0`. A fresh build defaults to 1, so today a new build is not the build that flew.
- With sleep on, the host counted 0 light-sleep entries in 120 s parked. While audio is suspended its task still wakes every 20 ms (2 ticks), and the chip needs 3 idle ticks before it sleeps. So the sleep-on build draws about what the sleep-off build does, with the audio channel suspended.

Light-sleep wake edges are also what put garbage on the sensor's UART in the v1.59 investigation, and the box runs from aircraft power.

Options:

- `off` **Default to sleep off, as flown** (default): A fresh build equals the flown configuration. The sleep code stays in the source behind the switch, untouched.
- `fix` **Fix it so light sleep really happens, keep it on**: The suspended audio task waits on a wake-up instead of polling. Then sleep on wake edges is real again and has to be proven clean on the UART before a flight.
- `remove` **Sleep off, and take the sleep code out**: Less code in the flight image and one fewer build variant. A larger change to a flown source file.

Refs: `firmware/esp32s3_lidaragl/main/config.h`, `docs/data/flown_config/2026-12-09/README.md`

### Q-054: The 11 audit findings in your own code

Each line was checked by Basalt and then by me against the code around it:
- `emulator/sim_glue.c:300`, `:307` (flagged high, "fake success"): two getters that hand the web emulator's menu its two tone-start options, 200 ft and 100 ft. Returning a constant is their whole job.
- `config.h:227` "fake": says a stuck byte pattern cannot *fake* physical reachability.
- `test_flight.c:768`, `test_range_filter.c:524`, `:1234` "assumed": history of rejected approaches, or says the opposite ("rather than assumed away").
- `emulator/sim.js:905` "stand-in": a working approximation of the duck envelope, described as one.
- `tools/bench_sim/test_codec.py` "eyeballed", `tools/qc/qc_sim.py` "guessed" ("rather than sleeping a guessed interval"), `tools/gen_clips.py:272` "fake" ("refuse rather than ship fake speech").
- `tools/gen_clips.py:188` "placeholder": a real, labelled bench mode, see the next question.

A 12th finding, `emulator/package/sim.js`, is a git-ignored packaged copy: that is Nihil counting ignored output (BR-27b7cdcf2c39), not yours to waive.

Options:

- `waive` **Waive all 11, with the reasons above** (default): You sign them in Nihil; the audit suite goes green on the project's own share.
- `reword` **Reword the comments instead**: Change the words so the scanner stops matching. It hides the scanner's view rather than answering it, and touches flown source comments.
- `leave` **Leave them red for now**: The CI stays red on this suite.

Refs: `emulator/sim_glue.c`, `firmware/esp32s3_lidaragl/main/config.h`, `tools/gen_clips.py`

### Q-055: The beep mode in gen_clips.py

The mode is deliberate and loudly labelled ("PLACEHOLDER BEEPS, not spoken numbers ... bench testing only"). But it writes into `firmware/esp32s3_lidaragl/assets/clips/`, the same folder the firmware build embeds. One bench run, then a build and a flash, and the aircraft says beeps instead of numbers.

The spoken clips today come from the WAVs in `assets/original_audio/`, so nobody needs the beep mode to build.

Options:

- `fence` **Fence it: beeps go to their own folder** (default): The mode writes to a bench-only folder the firmware build never reads. Nothing is lost.
- `remove` **Remove the mode**: No beep clips at all; the tool only makes real speech or refuses.
- `keep` **Keep it as it is**: The warning stays the only guard.

Refs: `tools/gen_clips.py`

### Q-056: Glasair III numbers for the full-sortie sim

I found no Glasair III POH online: no published rotation, approach or pattern speeds. For the AGL callouts, what matters is the **vertical** profile (sink rate, pattern height, flare, go-around height). Ground speed only changes how far the lidar sweeps over the ground between samples.

Default profile:
- **Takeoff:** rotate at 65 KIAS (an owners' forum post), climb at 2000 fpm (cited figures range from 2140 fpm at gross to 2990 fpm solo).
- **Pattern:** 1000 ft AGL, which is well above the SF30/C's ~328 ft ceiling, so the sensor goes blind on every circuit, as in your flights.
- **Final:** 2000 fpm (your own number). A second run at 3750 fpm models gear-down idle.
- **Flare:** starts at 20 ft.
- **Go-around:** at 100 ft.
- **Touch-and-go:** about 5 s of ground roll.

The sortie: boot on the ramp, taxi, takeoff, pattern, full-stop landing and taxi back, a touch-and-go, a go-around, then a final landing and taxi back. It is flown on the unmodified firmware, both v1.65 as flown (sleep off) and v1.66, and the result is the audio the box would have put in your headset.

Options:

- `cited` **Fly these numbers** (default): Your 2000 fpm and 3500-4000 fpm, the cited climb and stall figures, 1000 ft pattern, go-around at 100 ft
- `poh` **I'll give my POH numbers**: Reply with pattern altitude, approach speed and sink rate, rotation speed, flare and go-around heights; the sim waits for them

Refs: T3

### Q-057: Cockpit harness: one cable or split

The cabling check compares your harness with your cabling rules (`cabling` in .nihil/project.json). The cable as flown breaks three of them:
- **F1, F2:** the power and button shields are bonded at the panel end, which is their source end. The rules say the load end.
- **F3:** power runs in the same jacket and shield as the audio. The rules say keep power bundles apart from signal.

The audio pair already conforms: it is shielded and bonded at the GMA 245, its load end.

Splitting matches Garmin's own example of a separate cable per music input. Keeping the single cable means a waiver for F1 to F3, signed with your name and a reason. Only you can sign one.

Options:

- `split` **Split: audio cable + separate power/button cable** (default): Conforms to your cabling rules; two cables through the firewall/belly instead of one
- `keep` **Keep the single 6-conductor cable**: As flown; needs your waiver of F1-F3 with your reason, typed in your answer

Refs: H3, `interfaces/WIRING.md`, D-065

### Q-058: Cable for the planned harness

The system refuses to build until each lead has a wire type, a shield type and a length. The lengths come from the flown unit: new bench row B-HAR-02, measured with a tape. The cable type for the **planned** harness is your choice. My recommendation is a UL 2464-style jacketed, foil-and-drain shielded multi-conductor with AWG 22 cores, after D-016 and D-042. Its catalog row comes from the maker's datasheet.

Options:

- `ul2464` **UL 2464 shielded, AWG 22 cores** (default): Jacketed and shielded multi-conductor, the product-clean look your cabling rules ask for
- `other` **I'll name the cable**: Type the maker and part number in your answer

Refs: H3, D-016, D-042

### Q-059: Ambient temperature for the box

The system declaration needs a nominal ambient temperature. The only figure in the project is the design standards' **0 to 40 °C, sealed** (`pcb/DESIGN_STANDARDS.md` §0). The box rides in the Glasair's belly, which is unheated, so the real range is likely wider. I have no source for it, so I won't invent one.

Options:

- `std` **Use 0 to 40 °C from the design standards** (default): Has a source in the project; may be narrower than the belly sees
- `own` **I'll give the belly range**: Type the minimum and maximum in °C in your answer

Refs: H3, `pcb/DESIGN_STANDARDS.md`

### Q-060: Restart in flight with the sensor out of range

The new flight-scenario catalogue found this, and it's the strongest candidate yet for your **cut-outs**.

**What happens now:**
- The box restarts in flight, from a brown-out or a supply glitch.
- Above ~330 ft the SF30 returns only its 'no return' value during the 1 s ground fill at boot.
- The firmware reads that as a parked box with a bad calibration. It logs `SENSOR SILENT`, plays two chirps and the ~4 s 'please reset unit on the ground', and starts in GROUND.
- In the sim the voice played at 469 ft after a 600 ft reset. In one brown-out at 150 ft it ran from 19 ft through touchdown, and **no callout below 200 ft played**.

**The fix I recommend:** a box sitting on the ground always sees the ground, at mount height. A stream of 'no return' values therefore means 'airborne above range', not 'parked'. So:
- boot armed and quiet on 'no return' only;
- keep the sensor-fault alert for a really silent line, where no bytes arrive at all;
- keep 'please reset' only for readings that disagree with the stored ground.

Options:

- `arm` **Boot armed and quiet on 'no return' only** (default): A restart above the sensor's range comes back calling the approach; a dead (silent) sensor still alerts
- `keep` **Keep today's behaviour**: Any restart without a ground reading boots parked with the 'please reset' voice

Refs: T2, `docs/data/twin_catalogue/2026-12-16/results.md`

### Q-061: Sensor chirp from line noise on the ground

Since v1.66 a read that carries a UART framing error is thrown away (F1). In the taxi scenarios, a noisy line on the ground made the 'sensor not working' chirp repeat 11 to 13 times in 3 minutes while the sensor itself was fine.

In the air, the same loss means missing callouts, so the alert there is right. On the ground it is just noise in your headset while you taxi.

Options:

- `air` **Chirp in the air only** (default): Ground (parked/taxi) data loss from line noise is logged in the recorder but not chirped
- `always` **Chirp everywhere, as now**: Every stale-data stretch chirps, ground included

Refs: T2, `docs/data/twin_catalogue/2026-12-16/results.md`

### Q-062: Which rule decides a skipped "twenty"?

In one simulated go-around from 40 ft (seed 1), v1.67 skips "twenty" because, by your 5 ft heard tolerance, saying it would make "ten" late. The simulator's judge uses a looser line, under which "twenty" would still have finished 29-36 ms before "ten"'s deadline, so it marks the skip wrong. It's the last unexplained red in the 114 simulated flights. Either way, "ten" plays on time.

Options:

- `fw5ft` **Your 5 ft tolerance governs** (default): The judge adopts the firmware's rule (a word is late once the aircraft is 5 ft past its height when it is heard). The run turns green with no firmware change.
- `judge` **The judge's looser line governs**: The firmware is changed to say "twenty" in this case, so "ten" gets less margin. This needs a firmware change, re-testing and another image before the flash.

### Q-063: Copper temperature rise budget

DESIGN_STANDARDS section 0, row *Conductor temperature rise budget*, is still empty. CUR-01 sizes every power net from it (IPC-2152 / IPC-2221B fit), so:
- the ESP32-S3 Super Mini clone now stops at step 1 of its gate (its POWER nets carry `current_a`, which needs the budget);
- the box system will stop on the same check once its members are gated.
The post-route thermal simulation of the real copper stays the check that counts either way.

Options:

- `10` **10 °C above the board** (default): Usual conservative budget; on these small, low-current boards it costs only trace width.
- `20` **20 °C above the board**: Narrower power traces pass; hotter copper inside a closed box decided up to 40 °C ambient.
- `30` **30 °C above the board**: Loosest common figure; only worth it where board space forces thin traces, not the case on these clones.

Refs: `pcb/DESIGN_STANDARDS.md`, H4, D-046

### Q-064: Box harness facts

Missing: the length of the 6 leads (SF30, I2S link, DAC power, cockpit power, cockpit audio, button), the in-box hook-up wire gauge, the SF30 cable shield type and bonding, a nominal cabin temperature, and where the DAC sits relative to the S3. None of these change the firmware: the twin already flies the real v1.67 firmware without them. They only let the system-level harness, EMC and 3-D checks run.

Options:

- `type` **I will type rough lengths now** (default): Answer with Other: e.g. SF30 1.5 m, I2S 0.08 m, DAC power 0.08 m, cockpit power 1 m, audio 1 m, button 1 m, in-box wire 26 AWG, cabin 25 C. Marked as owner estimates, replaced at the bench.
- `bench` **Wait for the bench session**: I measure the flown unit (B-HAR-02, B-MECH-01/02); the system stays unbuilt until then.

### Q-065: GY-PCM5102 part ratings

Only the stress checks STRESS-02/03/05 need these. They cannot change anything you do: you cannot swap parts on a bought module. They only say whether the module runs its own parts near their limits. Firmware work does not depend on them.

Options:

- `worst` **Assume the weakest common rating for each package** (default): 0402 caps 6.3 V, 0805 caps 10 V, 0402 resistors 1/16 W, 2.54 mm header pins 1 A; marked as assumptions. If a cap then fails derating on 3.3 V, that is reported as a known risk of the module, not a fix.
- `bench` **Leave them red until a measurement**: The DAC board stays red on those three checks.

### Q-066: How should the box take new firmware without coming out of the wing?

Whatever is chosen needs one last USB-cable flash to install (do it with v1.69, so this is the last trip home). Both use a small permanent updater kept separate from the main firmware: it is never overwritten in the field, checks the new image's hash before writing, and if the new firmware fails to start the box falls back to the updater, so a bad file cannot brick it. Logs are always copied off before anything is written. Cost either way: the flight recorder shrinks from about 2.2 MB to about 1.2 MB to make room. Facts: the Super Mini's USB-C VBUS is tied straight to the box's 5 V (B-PWR-03), so a plugged-in drive does get power; the S3 has Wi-Fi, now compiled out.

Options:

- `wifi` **Phone over Wi-Fi (recommended)** (default): On the ground, hold the config button at power-up: the box starts its own Wi-Fi network for 10 min. Your phone opens a page, downloads the logs, uploads the new .bin. Radio off at every other time. Nothing to reach on the unit, no new wiring. Needs the wing and housing not to block 2.4 GHz (fiberglass passes it; metal would not).
- `usb_drive` **USB-C flash drive in the box's port**: Your idea: plug a FAT32 USB-C drive in, power up; the box copies its logs to the drive, then flashes firmware.bin if one is there. Only works if you can reach the Super Mini's USB-C socket with the unit installed.
- `both` **Both**: Wi-Fi first, drive as a backup. Most flash used, most code to prove.
