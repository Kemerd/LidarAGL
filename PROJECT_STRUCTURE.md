# Project structure: where code, data and scratch live

This page says where every kind of file belongs, so the root stays clean and no result is ever lost.
`README.md` is the human entry point, `README_AGENT.md` the agent entry point, `REQUIREMENTS.md` the definition of
done, `CODING_RULES.md` the coding rules, `DECISIONS.md` every owner decision (numbered, never edited),
`QUESTIONS.md` the open questions to the owner, `CITATION.md` the verified source of every model and constant.

## 1. The three storage tiers

| Tier | Path | Tracked | What goes there | Lifetime |
|---|---|---|---|---|
| Repository | the trees below | yes | source, generators and their exported JSON / STL / STEP, PCB projects and fab sets, docs, small results (`docs/data/<topic>/<date>/`, each file <= 50 MB, no blob > 100 MB) | forever (git history) |
| Scratch | `.tmp/` in the main checkout and in every worktree | no | build trees, CI output, render frames, sim run folders, routing work folders, logs: anything a job produces while it runs | until the result is archived; then cheap-to-remake intermediates are deleted BY NAME, never with a sweeping remove |
| Archive | `V:\archive\LidarAGL`, reached as `.archive/` in the main checkout (a directory junction or symlink, ignored) | no | everything expensive that is not in git: videos (never deleted), sim and twin run outputs, renders, datasets, routing outputs, research PDFs (`research/`), old scratch trees, data from removed worktrees (`worktrees/<name>/`) | forever |

Live coordination files are not scratch and never sit in `.tmp/`: they live in `harness/` (ignored, section 4).

`.gitignore` anchors `/harness/` and `/archive/` to the root, so only those two folders are ignored: a bare name would
match at any depth. An assembly's `cad/<asm>/harness/` (its wire list, routes and harness guides) is tracked with the
assembly. Nihil's records in `.nihil/` are tracked, the archive of waves, commits, plans and imports in `.nihil/archive/`
among them; only `.nihil/inbox/`, `.nihil/build/`, `.nihil/journal/` and the whole-history store
`.nihil/archive/history/` (derived and large) stay on one machine.

**Disks.** Keep the repository on an NVMe or SSD (builds, the twin, CAD and the engines are I/O bound) and put the
archive on the biggest disk: a complex project fills hundreds of GB over a few weeks of traces, renders, videos and
datasets. Link it once per checkout, never copy it:

```
mklink /J .archive "<archive drive>\archive\<project>"          # Windows (cmd; a junction needs no admin rights)
ln -s /mnt/big/archive/<project> .archive         # Linux / macOS
```

Results leave `.tmp/` only through Nihil's archive move: Data > Archive (or Archive this run on a run's tab) for a
folder and a topic you name, `nihil archive retain` for the runs past the project's hot window. Either copies, checks
every SHA-256, writes a `MANIFEST.json` (source, sizes, hashes, commit, date) and only then removes the source.
Data > Archive also shows what `.tmp/` holds and the free space on both disks.

## 2. Repository trees

| Tree | Contents |
|---|---|
| `firmware/` | one folder per microcontroller target: `esp32s3_lidaragl/` (ESP-IDF, ESP32-S3) holds `main/` (the flight code), `host_tests/` (builds and runs the pure modules on the PC), `assets/` (`clips/` the embedded PCM voice clips, `original_audio/` the source WAVs), `partitions.csv` (the v1.70 table, shared with the updater), `sdkconfig.defaults` and `nihil.target.json`; `esp32s3_lidaragl_updater/` (ESP-IDF, ESP32-S3) is the USB-drive updater that sits in the `factory` partition (D-089): `DESIGN.md` (the contract), `main/` (the updater; `upd_logic.*` is its pure, host-tested decision logic), `bootloader_components/` (the bootloader override that chooses who boots), `shared/boot_handoff.h` (the boot record the bootloader, the updater and the flight program share) |
| `emulator/` | the web emulator: the firmware's pure logic modules compiled to WebAssembly (`build_wasm.ps1`, `sim_glue.c`, `sim.js`, `index.html`, `run_emulator.bat`) |
| `sim/` | the project's simulations: `twin/plant/fwhost/` runs the unmodified flight firmware on the PC (a deterministic kernel and models of the chip's peripherals, with its own CMake build and ctest suite); `twin/agl/` flies that firmware through the 38-flight scenario catalogue and judges its audio |
| `cad/` | CadQuery builders, one folder per assembly, each with `parts/` plug-ins and its exports (`<asm>_cad.json`, `parts.json`, `articulation.json`, `stl/`, `step/`) |
| `pcb/` | one folder per board: its generator script (`gen_<board>.py`), `kicad/` project, `<board>_results.json`, `stages.json` and `NOTES.md`; the boards: `esp32s3_supermini/` (1:1 clone of the ESP32-S3 Super Mini HW-747 the box flies, with `3d/` part bodies), `gy_pcm5102/` (1:1 clone of the purple GY-PCM5102 DAC breakout), `buck_5v/` (outline and pads of the flown 5 V buck module); `lidaragl_box/`: the system, which joins the boards to the SF30/C, the button, the panel and the cockpit harness; `wires/` (the project's wire list); `DESIGN_STANDARDS.md` (the rule book). The board pipeline ships with Nihil: `nihil gate pcb <board>` runs it |
| `docs/` | design notes (`LidarAGL_SPEC.md`, `LESSONS.md`), `aircraft/` (the aircraft profiles the simulated flights fly, such as `GLASAIR_III_PROFILE.md`), `bench/` (procedures, `BENCH_REGISTER.md`, `BENCH_SESSION.md`, `FLASH_PROCEDURE.md`, `USB_UPDATE_CHECKLIST.md`), `cad_decisions/<date>/<topic>/` (fit and clash PNGs), `data/<topic>/<date>/` (tracked results; `data/builds/<date>_<version>/` is the identity page of each firmware image to flash; from v1.70 a release folder made by `tools/release/make_release.py`, with five files, `SHA256SUMS`, `flash_args`, `release.json` and the `usb_drive/` copy), `datasheets/` (with `SOURCES.md`), `reviews/` |
| `tools/` | the project's own scripts (`wav_to_pcm.py` and `gen_clips.py` for the voice clips, `bench_sim/` the bench serial simulator, `flightlog/` the flight-recorder reader (a USB drive's log folder too: `flightlog.py drive`), `release/make_release.py` the release-folder builder and checker, `qc/` boot and sim checks, `port/build_history.py` the work before Nihil written as past work), and the audit's control files (`audit_baseline.json`, `audit_waivers.json` and the like; `.nihil/audit/` is read first). The checks and the CI runner ship with Nihil (`nihil gate ci`), and so does the 3-D view of the CAD (Nihil's CAD lens, `nihil render <assembly> --view cad --out <png>`) |
| `interfaces/` | the contracts between parts: the pin map and wiring (`WIRING.md`) |

Root files: `README.md`, `README_AGENT.md`, `PROJECT_STRUCTURE.md`, `REQUIREMENTS.md`, `CODING_RULES.md`,
`DECISIONS.md`, `QUESTIONS.md`, `CITATION.md`, `LICENSE.md`, `DISCLAIMER.md`, the README images (`banner.jpg`, `16_9_photo.png`, `photo.png`), `.gitignore`, `.gitattributes`. Anything else at the root is a mistake to be filed into a tree above.

## 3. Rules for results

- A number that goes into a report lives in git: `docs/data/<topic>/<date>/` (CSV / JSON / MD). Its `README.md`
  states the command line, branch, commit, date and state (CURRENT / SUPERSEDED / STALE). The raw run goes to the
  archive. A sim or study job ends by writing its digest (one CSV row per run) there; a raw run folder with no
  digest is unfinished work.
- Fit and clash decisions come with PNGs in `docs/cad_decisions/<date>/<topic>/`.
- Every board change regenerates its fab set under `pcb/<board>/fab/` and its results JSON.
- `*.kicad_prl` (KiCad per-user state) is never committed.
- Files the twin and the sims read (parameters generated from CAD) are regenerated and committed together with the
  CAD change that moved them.

## 4. `harness/`: live coordination (ignored)

`harness/swarm/` holds the active plan (`PLAN.md`), the milestone log (`BOARD.md`), `AGENT_RULES.md`, `machine.env`
(machine limits), the merge and backup scripts (`merge_lock.sh`, `merge_to_dev.sh`, `promote_dev.sh`,
`wip_backup.sh`) and the resume documents (`resume_<date>/`). The scripts are copies of the ones Nihil ships; a fault
in one is Nihil's to fix (`nihil_report_bug`), never patched in the copy alone. Machine slots, detached jobs and their
watch are Nihil's job service (`nihil_run`, `nihil_job`), and the usage tripwire's hook and status line live in
Nihil's app data unless the project carries its own copy.

Only the root `harness/` is ignored (`/harness/` in `.gitignore`). A `harness/` folder inside an assembly is not live
coordination: it is the assembly's cabling and it is tracked.

## 5. Worktrees

Agent lanes work in `.claude/worktrees/<name>` on branches `swarm/<name>`. Before a worktree is removed, its
uncommitted work is committed and pushed on its own branch and its ignored outputs are archived to
`.archive/worktrees/<name>/`. Check free disk space before creating worktrees: each one is a full checkout.
