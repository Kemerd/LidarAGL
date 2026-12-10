# README for an agent seeing this repository for the first time

You are working on LidarAGL: Advisory AGL callout box for experimental aircraft (built around a Glasair III). An ESP32-S3 reads slant range from a belly-mounted LightWare SF30/C or SF30/D lidar over UART, converts it to height above ground in feet, and drives the aircraft audio panel (GMA 245 stereo aux) through a PCM5102A line-level DAC with two streams: spoken altitude callouts on the way down and a continuous presence tone whose pitch rises to the ground. One cockpit button configures it. No custom PCB: an off-the-shelf ESP32-S3 dev board, a PCM5102A breakout and the lidar on a wiring harness in a 3-D printed threaded housing with an acrylic lens, fed 5 V by a buck converter. Advisory only, not certified. It already flies; this port brings it into Nihil for a full simulated-flight test suite and a hardware bench suite, because the unit sometimes cuts out or stays silent in flight and the cause is not known.

This page is the ten-minute orientation. The binding rules are in `harness/swarm/AGENT_RULES.md` (live, not tracked),
`CODING_RULES.md` and the owner's instructions. When they disagree, the owner wins.

Read in this order: this page, `DECISIONS.md` (what is settled, never re-ask it), `QUESTIONS.md` (what is open:
do not decide those yourself), `REQUIREMENTS.md`, the plan's "Where I stopped" section, `CITATION.md` before you
touch a model.

**Hard rule: show the owner, never point.** Never tell the owner to open, look at or check a file, a folder or a path
(a picture, a video, a report, a board) unless they asked you for the path. A choice between options is `nihil_ask`
with one picture per option, each its own image, short labels and your recommendation as the `default`; something to
see is `nihil_view`, or `nihil_media` `tag` on what it is about. Numbers go in a decision matrix (`nihil_ask` `matrix`),
a write-up in your report (`nihil_report`), a Markdown file to read in a question's `refs`: Nihil shows all three. A
picture in your worktree is fine: `nihil_ask` copies it.
WRONG: "Open docs/data/x/options.png to compare A, B and C, and tell me which one."
RIGHT: `nihil_ask` with options `[{label: "A Tri-Blade", picture: "docs/data/x/a.png", default: true},
{label: "B Chevron", picture: "docs/data/x/b.png"}, {label: "C Lattice", picture: "docs/data/x/c.png"}]`: the
recommendation is the option marked `default`, put first.

**Hard rule: Nihil's engines are the only simulators.** Every simulation runs on Nihil's engines through `nihil_run`
and the domain tools: circuits on the circuit engine (transient, DC, and a scenario's `ac`, `loop`, `inject`, `noise`
and `poles` lines), fields on `nihil_cfd`, `nihil_fea`, `nihil_mag`, `nihil_optics` and `nihil_soft`. Never install,
import, call, script or wrap an outside simulator or solver (SPICE of any kind: ngspice, KiCad's `ngspice.dll`,
PySpice, LTspice, Xyce, QSPICE; OpenFOAM, CalculiX, Elmer, FEMM), and never write your own. Post-processing Nihil's
results (an FFT, a limit line, a plot) is fine. What the engines cannot do: stop that piece, one `nihil_ask` with your
recommendation, and `nihil_suggest`.
WRONG: "Nihil has no AC analysis, so I wrote a Python driver that runs KiCad's ngspice.dll through ctypes."
RIGHT: an `ac` line in the board's scenario, run with `nihil_run` and read with `nihil_job` `analyses`.

## 1. Where you work

- The main checkout belongs to the owner. Never edit its working tree, never stash or autostash in it.
- Work in a git worktree: `.claude/worktrees/<name>` on a branch `swarm/<name>`, based on `dev` (single-session
  mode: one worktree, one branch). Base one on `main` only to fix a released version; that fix still lands on `dev`.
- Two shared branches: `dev` receives every lane as it goes, red gates included (`harness/swarm/merge_to_dev.sh`);
  `main` only moves by a fast-forward from `dev` when the CI matrix on dev is green with zero regressions against the
  last main report (`harness/swarm/promote_dev.sh`, integrator only). A lane never merges into `main` and never
  pushes it.
- Hard rule: commit after every step that works, and land it on `dev` the moment it compiles:
  `bash <project>/harness/swarm/merge_to_dev.sh <you> --gate-note "<what is red or unfinished>"`, run in your
  worktree (setting: branch-model). Red tests and an unfinished design go in the note; they never hold a landing
  back. Never wait to be told, never hold more than about an hour of committed work off `dev`, never leave commits
  only on your machine.
- Pictures and videos your work makes (renders, screenshots, plots, run videos) are committed in a tracked folder
  under `docs/`, never left only in `.tmp/`.
- Pings: when you leave long work running (a render, a sim, a build), ask once "Want me to ping you when the render
  is done?"; only on a yes, `nihil_ask` `ping` `set` (with the nihil_run job id, so Nihil fires it), else `done` when
  it ends. Never set one the owner did not ask for.
- Never force-push. Never commit `*.kicad_prl`, a file over 50 MB, or a blob over 100 MB.

## 2. Where things live

See `PROJECT_STRUCTURE.md`. In short: code and small tracked results in the repo trees; scratch in `.tmp/` (yours to
fill, not to keep: results leave it only through Nihil's archive move, Data > Archive or `nihil archive retain`);
expensive results in the archive (`.archive/`, linked to `V:\archive\LidarAGL` on the big disk); live coordination
(plan, board log, locks, resume documents) in `harness/`.

## 3. How work is gated

Every gate is a Nihil command. Start it as a job with `nihil_run` (in a terminal, `nihil` runs it directly); run in
your worktree, it gates your worktree.

- `nihil gate ci` runs the CI groups (`audit`, `pcb`, `twin`, `circuit`, and the project's own test extensions);
  before a promotion, compare against the last main report:
  `nihil gate ci --compare <main ci_report.json> --fail-on regressions` (0 regressions).
- `nihil gate ci --only audit_placeholders`: no new unfinished-work findings against the tracked baseline.
- `nihil gate ci --only portability`: every script states its interpreter, prints UTF-8, anchors its paths on its own
  location.
- Boards (`nihil gate pcb <board>`): ERC 0 errors / 0 warnings, DRC 0 violations / 0 unconnected / 0 parity at KiCad's
  default severities, every purchased line verified live, fab set + STEP + results JSON (`pcb/DESIGN_STANDARDS.md`;
  the steps: `nihil_guide` id `docs/pcb/03-the-14-steps`).
- Every part change: a mass / station / CG table before and after (`nihil build cad <assembly>` runs the builder and
  the weight-and-balance check). Every fit or clash decision: PNGs in `docs/cad_decisions/<date>/<topic>/`.
- A constant only a bench can settle: a row in `docs/bench/BENCH_REGISTER.md`, cited in code as
  "design value, BENCH B-xx-nn".
- The digital twin: `nihil gate ci --only twin` (build, host suites, the scenario matrix over seeds, determinism, the
  C ABI from Python). A firmware change is not done until its scenarios pass in the twin.
- A model or constant from a paper, a standard or a datasheet: a verified row in `CITATION.md` and `[REF-nnn]` in
  the code (`nihil gate ci --only citations`).

## 4. Machine safety

- Heavy jobs run as Nihil jobs, never in your own shell: `nihil_run` (in a terminal, `nihil job start <job.json>`)
  waits for a machine slot of the job's kind and gives it back when the job ends. The gate keeps 4 GB
  free and starts nothing above 90 % CPU.
- Long jobs run detached, so they outlive Nihil and your session: `nihil_run` with `detach: true`, or
  `nihil job start <chain.json> --detach`. Follow one with `nihil_job` (in a terminal, `nihil job tail <id>`) until it
  says done or failed, so you hear of success and of failure.
- Never kill a process you did not start; kill your own only by exact PID. Never `find` over a drive root.
- Check free disk space before big builds (keep at least 50 GB free).
- GPU work (Isaac Sim, CUDA sweeps, ML) only with `HIL_GPU=1` set for that one job, and only after `nihil gpu check` says
  open (exit 0; exit 3 is closed, with the reason; `--json` for a machine-readable answer), or through
  `nihil gpu run -- <tool> <args>`, which asks the same check and runs the tool on the CPU, with the reason, when the
  GPU is closed. One GPU job at a time; never start Unreal or Isaac while the owner works at the machine unless they
  said so.

## 5. When the session has to stop

If the usage tripwire raises the handoff flag (`HANDOFF_NOW`; the tripwire's message names the folder it is in), stop
starting work, commit and push, release your slots (a Nihil job gives its slot back when it ends or is stopped) and
write a resume document under `harness/swarm/resume_<date>/`. The next session reads the newest resume documents and
the plan's "Where I stopped" section first.

## 6. First commands

Each line runs as written in Git Bash and in PowerShell. `nihil` is on the PATH of a terminal Nihil opened and of an
agent Nihil launched.

```
git worktree list                                  # what exists
nihil status                                       # lanes, waves and cards as the plan says them, open questions
cat harness/swarm/PLAN.md                          # the current plan and its "Where I stopped" section
ls harness/swarm                                   # the resume_<date>/ folders: read the newest first
nihil gate ci --only audit                         # a fast smoke test of the gates (as a job: nihil_run)
```

## 7. Staying current with the method (template updates)

This project was made from the project template that ships with Nihil. `harness/TEMPLATE_VERSION.json` records the
version it came from and, per template file, what was shipped, so an update can tell files nobody touched from files
the project made its own.

- Nihil offers template updates itself, on the Data tab (Data > Updates): when the Nihil installed here ships a newer
  template, it says so there and sorts every template file into new, update (untouched here, safe), merge by hand
  (changed on both sides) and nothing to do. The owner reviews and applies it there; it never overwrites a file the
  project changed.
- Never run an update script, and never copy template files into the project from anywhere else (another project, a
  download, the method's repository).
- When the owner asks you to merge a "merge by hand" file: in a worktree on a fresh branch, never the owner's main
  checkout, read its diff (Data > Updates shows it), keep the project's customisations and take the template's
  improvement. A filled-in Markdown template (project name, decisions) keeps its own values. When unsure, ask. Run
  `nihil gate ci --only audit` and the groups the touched files belong to; commit as one change ("Update the project
  templates to <version>"); report what changed and what is left to decide. The owner marks the file merged on the
  Data tab.
