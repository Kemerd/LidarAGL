# LidarAGL: swarm plan (wave plan, written by the lead)

Mode: swarm. Started 2026-12-09. Token warning: a swarm day has burned 4-5 million tokens; most of it is waking agents
that carry 300-800k tokens of context. Keep lanes few, briefs exact, and stop lanes that have nothing left to do.

This file is the single source of truth for the run. The lead edits it; lanes read it. When the session has to stop,
the lead appends a "## Where I stopped" section at the bottom and the next session starts there.

## 0. Ground rules

`harness/swarm/AGENT_RULES.md` (binding), `CODING_RULES.md`, `REQUIREMENTS.md`. Machine limits: CPU cap 90 %,
4 GB RAM kept free, 50 GB disk floor. Integrator: the lead (or the lane named here).

## 1. Recon (wave 1)

| Recon file | Scope | Agent | State |
|---|---|---|---|
| `harness/swarm/recon_<area>.md` | what to verify, with file:line anchors | model | open / done |

Recon agents write VERIFIED facts only, each with a file:line anchor, a command and its output, or a datasheet
section. Opinions and plans do not belong in recon.

## 2. Teams and lanes

| Lane | Branch / worktree | Owns (files) | Goal | Acceptance numbers | Model |
|---|---|---|---|---|---|
| FW | `swarm/firmware` / `.claude/worktrees/firmware` | `firmware/esp32s3_lidaragl/**`, `emulator/**`, `tools/**`, `interfaces/WIRING.md`, `docs/LidarAGL_SPEC.md`, `docs/data/flown_config/**`, `.gitignore`, `.claude/settings.json` | The v1.65 firmware in Nihil's layout, byte-identical, built and host-tested through Nihil | flight sources: 31 files, 0 differ against `main`; `nihil firmware test esp32s3_lidaragl`: 8 of 8 suites, 0 failed; `nihil build firmware esp32s3_lidaragl`: a `LidarAGL.bin`, 0 compiler warnings; flown `sdkconfig` kept with its diff table | opus |
| TWIN | `swarm/twin` / `.claude/worktrees/twin` | `sim/**` | The whole unmodified application (`app_main.c`, `audio.c`, `sf30c.c` included) running on a lockstep host, then flown through simulated flights | T1: host library builds, ctest T1.a to T1.f pass, same trace hash on a repeat run. T2: scenario catalogue (nominal approach, lost signal, UART garbage, brown-out reboot, long taxi) on seeds 1 to 3, each verdict with its trace hash | opus |
| HW | `swarm/hw` / `.claude/worktrees/hw` | `docs/datasheets/**`, `cad/**` (the system's own files), `pcb/**` (the system declaration), `docs/bench/**`, `CITATION.md` | The box as built: ESP32-S3 Super Mini (HW-747), GY-PCM5102, SF30/C, the 5 V supply and the 6-conductor cockpit harness of `interfaces/WIRING.md`, declared, drawn and gated | H0: every fact with its primary source in `docs/datasheets/SOURCES.md`, mismatches listed. H1: system declared, each body with its source note, `nihil gate cabling` findings 0 or named, bench rows for XSMT, the 5 V rail and each soldered lead | opus |
| DOC | `swarm/doc` / `.claude/worktrees/doc` | `README.md`, `PROJECT_STRUCTURE.md` | The README shows the project runs in Nihil and no longer contradicts the wiring guide | README names the fitted board and its 4 MB flash, one UART baud that matches `config.h`, the Nihil commands that build, test and fly it; 0 broken links | sonnet |

Cards, in lane order (state: queued / running / reported / done):

| Card | Lane | What | State |
|---|---|---|---|
| FW1 | FW | Move to `firmware/esp32s3_lidaragl`, CMake host tests, target file, flown config record | landed on dev 2026-12-09 (99c1a93) |
| T1 | TWIN | Level-3 firmware host (`sim/twin/plant/fwhost/`) with its ctest suite | landed on dev 2026-12-09 (629c09c): build 0 warnings; ctest 7 pass, 5 red, each a firmware finding (F5 callouts in an unflared 2000 ft/min descent, Q-052; F6 no recorder sector after an in-flight restart; F2 sleep-on build never sleeps, Q-053; F1 UART frame errors never delivered) |
| T2 | TWIN | Plant, aircraft and sensor truth, power rail, scenario catalogue and matrix, rig, session, run videos | landed on dev 2026-12-16 (cf2bfa2): 38 scenarios x 2 builds x 3 seeds on v1.66, 26/114 PASS, 88 red kept as findings (results in docs/data/twin_catalogue/2026-12-16/); deterministic, detector_mismatch 0; CI group twin_agl red, no floors |
| T3 | TWIN | Glasair III full sortie on fwhost (owner 2026-12-16: why no callouts were heard): boot, taxi, takeoff, 1000 ft AGL pattern, full-stop landing and taxi back, touch-and-go, go-around at 100 ft, final landing and taxi back; final 2000 fpm plus a 3750 fpm gear-down idle run; v1.65 as flown and v1.66. Outputs: the headset audio (WAV), a graph of true AGL, firmware AGL and callouts, a per-rung verdict per approach | landed on dev 2026-12-16 (e8aa5ae): 24 runs (v1.65 as flown from tag pre-nihil, unedited, and v1.66; 2000 and 3750 ft/min; concrete and grass; seeds 1-3), 6 pass (all v1.66). v1.65 silently drops 30 (A) or 40 and 30 (B), ten late (3-6 ft; B after touchdown); v1.66 skips 2-3 rungs per approach with logged reasons, ten on time; sensor alarm on every climb through the ceiling (both builds, now on FW3); results docs/data/twin_sortie/2026-12-16/ |
| T4 | TWIN | v1.67 confirmed on the twin before the flash: sortie re-flown, catalogue re-run, judge uses the box's own decide-to-DAC latency | landed on dev 2026-12-17 (c58574d): sortie v1.67 10/12 (reds = case B s1 go-around sinks onto the runway, plant physics), climb alarm 4 -> 0, every ten on time; catalogue 56/114; go_around_40 s1 "twenty" waits on Q-062 |
| FW2 | FW | Fix at the cause, test first: F6 (the flight recorder opens no flash sector after an in-flight restart until 30 s parked) and F1 (`UART_FRAME_ERR` is never delivered, so the garbage-drain guard is dead code); firmware v1.66 | landed on dev 2026-12-16 (b28ebcb): host suites 8/8, 738 checks; fwhost 33/34 (T1a_parked_sleep1 red = F2, sleep-on build never sleeps; sleep is now off by default); new T1g proves F1; image build through Nihil blocked by BR-0967d4b1291c, built by the lead on IDF 6.0.1 with the flown sdkconfig (workaround, job 20261216-225944-65487f48): LidarAGL.bin 1,100,304 bytes, 0 warnings, 40% of the app partition free, light sleep off; emulator mirrored in EM1 |
| FW3 | FW | Fixes before the next flash (one-flash rule), each test-first on fwhost: the drain is read before the UART error sweep (FW2 open item); in-flight restart with only "no return" at boot boots as parked (T2 finding 1, D-076: boot armed and quiet on no-return only); D-069 skips "twenty" with 36 to 136 ms to spare (T2 finding 2); tone on the ground after a blind approach (T2 finding 4); ground-noise chirps (T2 finding 3, D-075: chirp in the air only) | landed on dev 2026-12-17 (614c62c, target build fix b439124): v1.67 with D-076, D-075, out-of-reach alert hold, flare fade from silence, drain-order fix; image built (IDF 6.0.1, flown sdkconfig, 0 warnings), archived .archive/builds/2026-12-17_v1.67/, LidarAGL.bin 1,102,160 B SHA-256 6821cdf7... |
| H0 | HW | Primary sources and mismatches (`docs/datasheets/SOURCES.md`) | landed on dev 2026-12-09 (2a5e525, with D1): 18 mismatches, 25 open items |
| H1 | HW | System declaration, 3-D bodies, cabling gate, bench register, citations | partial, landed on dev 2026-12-09 (bfe3d78): CITATION 18 rows, bench register 11 OPEN rows, body basis recorded; system declaration stopped (Nihil needs a board in a system, Q-051); no body drawn until B-MECH-01 and B-MECH-02 are measured |
| D1 | DOC | README and structure docs | landed on dev 2026-12-09 (2a5e525) |
| D2 | DOC | README section "The flight firmware on the PC" and the `sim/` row of PROJECT_STRUCTURE.md | landed on dev 2026-12-16 (5b20a7e), done by Basalt and reviewed by the lead |
| D3 | DOC | `docs/aircraft/GLASAIR_III_PROFILE.md`: the Glasair III numbers T3 flies, each with its source (D-073) | landed on dev 2026-12-16, done by Basalt and reviewed by the lead |
| D5 | DOC | `docs/data/builds/2026-12-16_v1.66/README.md`: identity of the v1.66 image to flash (commit, toolchain, sizes, SHA-256, offsets); the files are in `.archive/builds/2026-12-16_v1.66/` | landed on dev 2026-12-16, done by Basalt and reviewed by the lead |
| D6 | DOC | README "Simulated flights" subsection (the 38-flight catalogue, its two run commands, the first results) and the `sim/` row names `twin/agl/` | landed on dev 2026-12-16, done by Basalt and reviewed by the lead |
| D7 | DOC | `docs/bench/FLASH_PROCEDURE.md`: pull the recorder first, hash check, write-flash of the three regions only, never erase-flash | landed on dev 2026-12-16 (d9a5665), done by Basalt; the lead checked every offset and setting against the v1.66 evidence page |
| D8 | DOC | `docs/bench/BENCH_SESSION.md`: one printable sheet settling all 14 OPEN bench rows in one session, in work order | landed on dev 2026-12-16, done by Basalt; the lead added the in-aircraft readings before removal |
| D9 | DOC | README "How it works": v1.67 boot (D-076) and the new "When the sensor goes quiet" (D-075, out of reach) | landed on dev 2026-12-16, done by Basalt and reviewed by the lead |
| D10 | DOC | v1.67 build evidence page (`docs/data/builds/2026-12-17_v1.67/`), and the flash procedure names it as current | landed on dev 2026-12-17, done by Basalt, checked by the lead against the archive |
| CI1 | FW | The project's own share of the first CI run: 11 audit findings (`emulator/sim_glue.c` 2 high, `config.h`, `tools/gen_clips.py`, tests), 19 scripts the portability gate does not pass (`tools/bench_sim/*`, `tools/*.py`, the `.ps1` and `.sh` scripts), each fixed at the cause or named with its reason; never waived by an agent | running: the 19 scripts on a local Basalt worker (`swarm/ci1`, brief `harness/swarm/briefs/brief_CI1_portability.md`); the 11 audit findings are ordinary words in comments and two constant getters, left for the owner to judge |
| CI2 | DOC | 18 stale-doc findings (untagged claims, dead paths) in the records and docs; CITATION rows for the project's own sources | stale documents done and landed 2026-12-09 (42e6c7c, and the SOURCES tag through HW): project-own findings 0; 16 left in Nihil's staged sim tree (BR-27b7cdcf2c39); project citation rows landed with H1 |
| CI3 | FW | Audit findings (D-071): reword 9 comments whose words read as unfinished work; the 2 emulator constant getters stay as they are (BR-0c940ebab245). Bench beeps of `tools/gen_clips.py --placeholder-tones` go to `.tmp/bench_beeps/`, never the firmware clip folder (D-072) | landed on dev 2026-12-16 (53d9d6f), done by Basalt and reviewed by the lead; the 2 getter findings stay red as BR-0c940ebab245 |
| CI4 | FW | `tools/test_gen_clips.py`: a bench beep run leaves the firmware clip folder byte-identical (D-072) | landed on dev 2026-12-16 (2b85537), done by Basalt, reviewed and re-run by the lead |
| CI5 | FW | `tools/flightlog/test_flightlog_tables.py`: the flight-log reader's event codes, record types and sector magic match `flightlog_codec.h` | landed on dev 2026-12-16 (a47a40e), done by Basalt; the lead re-ran it and proved it fails when event 11 is dropped |
| EM1 | FW | Web emulator feeds v1.66's callout lead and per-rung clip lengths ("low rungs win", D-069), and resets the rate on every restart | landed on dev 2026-12-16 (b8f45fa), done by Basalt, reviewed and fixed by the lead; WASM build clean; not yet exercised in a browser |
| H2a | HW | 1:1 clone of the ESP32-S3 Super Mini (HW-747) as a board in the pipeline, `pcb/esp32s3_supermini/` (D-067) | landed on dev 2026-12-16 (d6fd6a6), red at step 8: 4 open nets (/GP18 /USBD_N /U0TXD /U0RXD), adjacent escape vias at pins 49/50 and 24/25 under the 0.50 mm hole-to-hole rule; hand copper cannot reach them (BR-a841f0cea236); placement RV-009 PASS; red at step 2 too (no part models) |
| H2b | HW | 1:1 clone of the GY-PCM5102 DAC breakout as a board, `pcb/gy_pcm5102/` (D-067) | landed on dev 2026-12-16 (d6fd6a6): routed 653 tracks / 49 vias, 0 open, final DRC 0/0/0; red only at step 2 (no part models); RV-010 PASS; 32 x 17.0 mm from both photos (the distributor says 14, B-MECH-02) |
| H2c | HW | Model of the flown buck converter module, `pcb/buck_5v/` | landed on dev 2026-12-16 (d6fd6a6): outline 17.5 x 12.3 mm and the four corner pads only, final DRC 0/0/0, red at step 2; the regulator is unread (the only source naming a chip, MP1584EN, disagrees with the 4R7 inductor; REF-021, REF-022; B-PWR-02); RV-006 PASS |
| H3 | HW | The system: the cloned boards, the SF30/C, the button and the panel, joined by the harness of `interfaces/WIRING.md`; cabling gate judged | landed on dev 2026-12-16 (12cb56d) with D-077/D-078/D-080: Alpha Wire 6342 catalogued (REF-023); still refuses to build on 12 open facts (6 lead lengths, SF30 cable, in-box wire, nominal ambient, DAC position: B-HAR-02, B-MECH-01/02); cabling gate NOT JUDGED (BR-b35ca6407957); F1-F3 red by reading, no waiver |

### File ownership rules

- One owner per file. A lane that needs a change in another lane's file writes a patch into
  `harness/swarm/handoff/<from>_to_<to>_<topic>.patch` with a one-line note and tells the lead.
- Shared interface files (`interfaces/`) change only through the "Interface additions" table below.

## 3. Interface additions

| # | Interface / file | Change | Producer lane | Consumer lanes | State |
|---|---|---|---|---|---|
| 1 | `interfaces/WIRING.md` | Two label corrections from H0: the DAC pad is `LROUT` (silk), and the Super Mini's TX/RX pads are UART0 (GPIO43/44), not the USB console | DOC | FW, HW | done on `swarm/doc` 1a1de30, also the MUSIC input naming and the edge-pad wording |

## 4. Waves

| Wave | What | Starts when | Done when |
|---|---|---|---|
| 1 | recon | now | every recon file written and read by the lead |
| 2 | plan + briefs | recon done | this file and `briefs.md` complete; owner questions batched |
| 3 | lanes work | briefs out | every lane returned its structured report |
| 4 | skeptics | a lane reports done | skeptic verdict per lane (audit `--changed-since dev`, gates re-run) |
| 5 | integration | skeptic green or red-with-note | every lane on dev; dev CI green with 0 regressions vs main; promoted |

## 5. Owner questions (batched, recommended default first)

| # | Question | Options | Default | Answer / default taken |
|---|---|---|---|---|

## 6. Board log (milestones, newest at the bottom)

| Time | Lane | Event | SHA | Numbers |
|---|---|---|---|---|
| 2026-12-10T04:54Z | lead | Project skeleton written by Create, committed on `dev`; `main` stays at v1.65 | 35aa2fa | 30 files, 45 defaults recorded as decisions |
| 2026-12-10T04:55Z | FW | FW1 reported: layout port, host tests, firmware build, flown config record | 68d3e0f | 31 flight files 0 differ; host tests 8/8, 690 checks, 0 failed; BIN 1,099,616 B (flown 1,097,680 B); flown image built with light sleep off, a fresh build turns it on |
| 2026-12-10T04:57Z | FW | `dev` merged into the lane (one `.gitignore` conflict, both sides kept) | 45e8521 | landing waits on Q-050 (push to origin) |
| 2026-12-10T04:59Z | FW | Through Nihil on the lane branch (job 20261210-045713-1eae048b): `nihil firmware test` 8 of 8 suites; `nihil build firmware` done, `LidarAGL.bin` 1,099,616 B; first `nihil gate ci` RED | 45e8521 | CI: pass 4, fail 5, build_fail 1, error 4. Nihil's own (reported BR-eea1539cf12c, BR-27b7cdcf2c39): circuit_build, twin_abi, 30 of 41 audit findings, the citation tags. The project's own: audit 11, portability 19 scripts, stale_docs 18 (cards CI1, CI2) |
| 2026-12-10T05:08Z | lead | Owner answered Q-050 (D-063): backup branch `pre-nihil` made at v1.65 and pushed; `dev` published to origin | a2e380a, 27249a8 | Q-002 to Q-004 answered too: Super Mini HW-747 (D-064), only the planned USB supply (D-065), purple GY-PCM5102 (D-066) |
| 2026-12-10T05:08Z | FW | FW1 landed on dev with merge_to_dev.sh | 99c1a93 | gate note in harness/swarm/dev_merges.log |
| 2026-12-10T05:09Z | DOC | D1 landed on dev, carrying H0 (docs/datasheets/SOURCES.md) | 2a5e525 | README, WIRING, PROJECT_STRUCTURE; 45 links checked, 0 broken |
| 2026-12-10T05:16Z | FW | CI1 part landed: 19 scripts name their interpreter, 4 print UTF-8 (done by script after the local worker exited without work; the owner said not to use Basalt for now) | 8bc9b87 | 51 lines added, 0 changed; py_compile, bash -n, test_codec pass |
| 2026-12-10T05:17Z | HW | H1 landed, partial | bfe3d78 | CITATION 18 rows; bench 11 OPEN rows, bench check gating 0; cabling gate NOT JUDGED (0 leads); Q-051 asked |

## Where I stopped
