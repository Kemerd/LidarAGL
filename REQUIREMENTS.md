# LidarAGL: requirements and definition of done

Status: living document, written from the onboarding interview on 2026-12-09. The single source of truth for "what must
be true for this project to be done". Every lane works against it; the lead reconciles lane output against it.

## 0. The goal

Advisory AGL callout box for experimental aircraft (built around a Glasair III). An ESP32-S3 reads slant range from a belly-mounted LightWare SF30/C or SF30/D lidar over UART, converts it to height above ground in feet, and drives the aircraft audio panel (GMA 245 stereo aux) through a PCM5102A line-level DAC with two streams: spoken altitude callouts on the way down and a continuous presence tone whose pitch rises to the ground. One cockpit button configures it. No custom PCB: an off-the-shelf ESP32-S3 dev board, a PCM5102A breakout and the lidar on a wiring harness in a 3-D printed threaded housing with an acrylic lens, fed 5 V by a buck converter. Advisory only, not certified. It already flies; this port brings it into Nihil for a full simulated-flight test suite and a hardware bench suite, because the unit sometimes cuts out or stays silent in flight and the cause is not known.

- A wrong or late callout is worse than silence: correct, on-time numbers first
- Find why the unit cuts out or stays silent in flight
- Every change provable on the desk before a reflash, because reflashing means uninstalling the belly unit
- No EMI into the avionics: WiFi and Bluetooth off, clean audio return
- Keep it buildable from off-the-shelf boards by other builders

## 1. Constraints

| Item | Value |
|---|---|
| Budget | no new spend planned: the unit is built and flying; a replacement filtered 5 V supply is the only part on the list |
| Build quantity | 1 prototype |
| Default material for printed parts | Polymaker Fiberon PA612-CF (the starter) |
| Fastening | heat-set inserts at every repeat-service joint |
| Enclosure | sealed when it lives outdoors or near fluids, else vented |
| PCB fab and assembly | JLCPCB |
| MCU family | ESP32-S3 |
| Simulation tiers | native twin + Unreal (GPU: NVIDIA GeForce RTX 5060 Ti, 16311 MiB;NVIDIA GeForce RTX 5090, 32607 MiB;) <!-- verified 2026-12-09 --> |
| Languages | C11 (C++17 only where an SDK needs it) |

## 1b. Build spec (environment, standards, headroom)

- Environment: airborne
- Ingress and cooling: 3-D printed threaded housing with an acrylic lens disc, compression fit in one 2.5 in hole in the aircraft belly, no screws (README, Enclosure). No IP rating is stated. Cooling is passive.
- Standards it is built to: commercial

Each line is a decision in `DECISIONS.md`; the derating table of `pcb/DESIGN_STANDARDS.md`, the thermal limits
of the twin's scenarios and the enclosure rules all derive from it.

## 2. Hard rules (binding for every lane)

- Real logic in the loop: a scenario that passes in the twin runs the real firmware control code through the real
  interface; anything that cannot be closed without hardware is listed as hardware-pending.
- 1:1 simulation: the twin and every sim read the CAD exports; no hand-copied geometry or mass.
- No unfinished work presented as finished (audit gate), no fake data, no stand-in geometry named as a part.
- Protection: no one-time fuses; an eFuse with its fault and power-good lines read by firmware, else a PTC with a sense
  line; two contacts per power and ground net on every connector; TVS on connector pins; components derated
  (`pcb/DESIGN_STANDARDS.md`).
- Every number in a report comes with the command, commit and date that produced it.
- Every model, constant and algorithm cites a verified source (`CITATION.md`, `[REF-nnn]` in the code).
- Firmware is C (or C++ where an SDK needs it), never an interpreter on the target: the same sources compile for
  the board and for the twin.

## 3. Acceptance checklist

The interview answers set the first version of this list; every line is a check a gate or a bench can run.

- [ ] The flight firmware builds from the ported tree with the same sdkconfig as the flown v1.65 binary
- [ ] Every existing host test suite passes through nihil firmware test and nihil gate ci
- [ ] The real firmware logic runs in a twin against simulated flights: a normal approach from above sensor range to touchdown calls every altitude on time with no silent approach
- [ ] Lost signal, UART garbage, a supply brown-out reboot in flight and a long taxi run each have a scenario with pass or fail numbers
- [ ] The dev board, DAC, lidar and cockpit harness are declared as a system with every wire of WIRING.md
- [ ] A bench register lists the hardware checks to run on the real unit
- [ ] The README shows how to open and run the project in Nihil
