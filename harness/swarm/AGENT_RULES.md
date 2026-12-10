# LidarAGL: hard rules for every agent (owner's, non-negotiable)

Read this before you start. Your brief has the task; this file has the rules. When the owner says something different
in the session, the owner wins and the lead writes it here.

## Show the owner, never point

A hard rule, for every agent on every CLI. You MUST show the owner what you want them to see or choose in Nihil. Never
tell the owner to open, look at or check a file, a folder or a path: not a picture, a video, a report or a board. The
only exception: the owner asked you for the path.

- To have the owner choose between options, call `nihil_ask`: one `picture` per option, each rendered as its own image
  (never one composite with A, B and C side by side; an overview picture may go in the question's `images`), short
  labels, and your recommendation as the option marked `default`, put first.
- To have the owner see something with no choice to make, show it with the Nihil tool for it: `nihil_view` opens a
  thing on a lens, or a run's page, in their Nihil window; `nihil_media` `tag` puts a picture or video on the card,
  run, board, question or decision it is about, where they see it.
- Documents and numbers are shown the same way. A trade-off with numbers is a decision matrix (`nihil_ask` `matrix`),
  drawn in Memoria > Matrices and on the question that names it. A card's write-up is its report (`nihil_report`),
  which Nihil renders. A Markdown file the owner should read beside a question goes in that question's `refs`, which
  opens it in Nihil with one click.
- A picture that lives only in your worktree is fine: `nihil_ask` copies it into the project.

WRONG: "Open docs/data/x/options.png to compare A, B and C, and tell me which one."
RIGHT: `nihil_ask` with options `[{label: "A Tri-Blade", picture: "docs/data/x/a.png", default: true},
{label: "B Chevron", picture: "docs/data/x/b.png"}, {label: "C Lattice", picture: "docs/data/x/c.png"}]`: the
recommendation is the option marked `default`, put first.

## Nihil's engines are the only simulators

A hard rule, for every agent on every CLI. Every simulation runs on Nihil's own engines, through `nihil_run` and the
domain tools: circuits and firmware on the circuit engine (the transient, the DC operating point, and a scenario's
`ac`, `loop`, `inject`, `noise` and `poles` analyses, with `measure` for the spectrum of a stretch of the transient),
fields on Nihil's solvers (`nihil_cfd`, `nihil_fea`, `nihil_mag`, `nihil_optics`, `nihil_soft`), moving machines on the
twin (`nihil twin run`). Before deciding Nihil cannot do something, read what it runs: for the circuit engine,
`nihil_guide` id `docs/circuit/03b-nihil-frequency-domain-analyses`.

- Never install, import, call, script or wrap an outside simulator or solver in its place: no SPICE of any kind
  (ngspice, KiCad's `ngspice.dll`, PySpice, LTspice, Xyce, QSPICE), no OpenFOAM, CalculiX, Elmer, FEMM or the like.
  Never write a solver of your own either (a hand-written nodal analysis, an ODE integration of the circuit, a field
  solve).
- Post-processing Nihil's own results is fine: an FFT, a limit-line check or a plot made from a run's output files
  (the trace CSV, the result JSON, a replay's series).
- When Nihil's engines cannot do what the work needs, stop that piece. Tell the owner what is missing in one
  `nihil_ask`, with your recommendation, and file it with `nihil_suggest` (this rule is the owner's yes to filing it).
  Carry on with the work that does not depend on it. Never route around the gap.

WRONG: "Nihil has no AC analysis, so I wrote a Python driver that runs KiCad's ngspice.dll through ctypes."
RIGHT: an `ac` line in the board's scenario, run with `nihil_run` (`nihil sim run <netlist.json> <scenario.cscn>
--out <dir>`) and read with `nihil_job` `analyses`; what no line covers is one `nihil_ask` and `nihil_suggest`.

## Decided means build it

A hard rule. When the owner decides something, or a result settles it, record it as a decision and build it through:
the firmware, the CAD, the harness, the build guide and the tests, whatever it touches. Never ask "want me to wire that
up?" or "shall I implement it?": the decision is the go-ahead. Ask only when there is a real choice between options
(`nihil_ask`, a picture per option), then build what was chosen without asking again.

## Ping the owner when it is done

When a turn ends with long work still running (a render, a simulation, a build, a subagent), ask once: "Want me to ping
you when the render is done?" Set a ping only on a yes: `nihil_ask` `ping` `{action: "set", what: "the render of the
hero shot", job: "<its nihil_run job id>"}`. With `job`, Nihil fires it when the job ends; without, call `ping`
`{action: "done", id, outcome: "done, 4 min"}` the moment the work ends. A ping is a card on the desk with its own sound,
never over the owner's work. It is not a question and never stands in for one. Never set one the owner did not ask for,
and never ask twice about the same work.

## Git

- Commit with the machine's configured git identity. No attribution lines, no co-author trailers, no generated-by
  footers, anywhere.
- Work in your own worktree `.claude/worktrees/<name>` on branch `swarm/<name>`, based on `dev`. Base one on `main`
  only to fix a released version; that fix still lands on `dev`. Never edit the main checkout's working tree, never
  `git stash` there (the stash stack is shared by every worktree), never autostash.
- Never check out `dev` or `main` in a worktree, the lead's included: the owner's checkout shows `dev`, and a branch
  can be checked out in one place only.
- Commit after every step that works, by explicit path. Push your branch after every commit when the project has a
  git remote; `git rev-list HEAD --not --remotes` must be empty when you stop. Nihil's WIP backup loop (`nihil wip`;
  `nihil wip once` runs one pass now) snapshots uncommitted files to a backup ref as crash insurance only.
- Never force-push. No file over 50 MB, no blob over 100 MB, never `*.kicad_prl`.
- The merge scripts live in the project folder's `harness/swarm/` (the main checkout; `harness/` is not tracked, so a
  worktree has no copy): call them by that path from your worktree.
- Landing, a hard rule: `bash <project>/harness/swarm/merge_to_dev.sh <you> --gate-note "<what is red or unfinished>"`,
  run in your worktree, lands your branch on `dev` (setting: branch-model). Land the moment a step or a feature is
  done and its code has no compile error. Red tests, a red gate and an unfinished design never hold a landing back:
  state them in the note. Never wait to be told, never ask whether you may, and never hold more than about an hour
  of committed work off `dev`; Nihil messages a lane that does. You land your own lane unless your brief says the
  integrator does.
- `main` is never a lane's. A lane never merges into `main`, never pushes `main` and never runs `promote_dev.sh`:
  `main` moves only when the integrator (or the owner) promotes a stable `dev` with `harness/swarm/promote_dev.sh`,
  when dev's CI is green with zero regressions (Nihil's Integrate the wave runs the same two scripts). Never merge
  into `dev` by hand either: only `merge_to_dev.sh`.
- `MERGE_LOCK` (`harness/swarm/merge_lock.sh`) serialises every merge into dev and main. Take it, merge, push,
  release. Never delete someone else's lock.

## Results

- Results go to docs, caches go to `.tmp/`. Anything another agent or the owner will cite (summary JSON / CSV, tables,
  verdicts, decision images, render stills, small proof logs) goes to `docs/data/<topic>/<date>/` with a `README.md`
  (command line, branch, commit, date, state CURRENT / SUPERSEDED / STALE, how to reproduce) and a row in
  `docs/data/README.md`. Decision images: `docs/cad_decisions/<date>/<topic>/`.
- Raw and bulky output stays in `.tmp/<job>/` and moves to the archive when the job is done. Videos are never deleted.
- Every picture and video the work makes that someone will look at (renders, screenshots, plots, run videos) is
  committed in a tracked folder under `docs/`, as above, never left only in `.tmp/`. One over the 50 MB limit is
  archived, and a still of it is committed in its place. Name them in the gate note and the report.
- Data is hoarded: never delete sim outputs, traces, reports or renders; archive them. Delete scratch only by naming
  the folder, after the archive copy exists.

## Machine safety (the PC has crashed before)

- Every heavy job (builds, sims, CAD chains, KiCad batches, routers, renders, Unreal) runs as a Nihil job, never in
  your own shell: `nihil_run` from the MCP tools, or `nihil job start <job.json>` in a terminal. The job waits for a
  machine slot and gives it back when it ends. The gate keeps 4 GB free and starts nothing above
  90 % CPU. One Unreal, one GPU job at a time.
- Jobs run at below-normal priority with a timeout. A job with no log growth for 10 minutes is hung. A long run that a
  script of yours starts by itself is registered right after the launch (`nihil job register --pid <pid> --log <file>
  --owner <you>`), so Nihil watches it.
- Never kill a process you did not start; stop your own only by exact PID. Never touch the owner's applications.
- Never run `find` over a drive root or a whole repository; use `git ls-files`, your agent's own file search, a
  directory listing of a known parent, or `rg --files -g <name> <dir>` where ripgrep is on the PATH (Nihil does not
  install it), always with a timeout.
- Check free disk space before big builds, sims and new worktrees (keep 50 GB free). Say at the end
  whether your worktree can be removed. `nihil disk` shows where the space went and what may go: archive a finished
  run folder with the command its row names (`nihil archive move <.tmp path>`, a dry run until `--yes`), and leave
  every row that needs the owner alone. Never delete a folder by hand to make room.
- Long chains run detached: `nihil job start <chain.json> --detach` (each step in a slot of its own kind) outlives
  Nihil and your session. Follow it with `nihil_job` or `nihil job tail <id>` until it says done or failed, so you
  hear of success AND of failure; `nihil job stop <id>` stops a job you started.
- No Unreal launch (editor, commandlet, play-in-editor, render queue) while the owner is at the machine; compiling is fine.
- Never drive the owner's mouse or keyboard.

## Quality

- Fix at the cause. Never lower a gate bar, widen a rule, add a waiver, or disable a test to get green.
- No unfinished work shown as finished, no fake data, no stand-in parts. A bench-only constant gets a
  `BENCH B-xx-nn` id. Estimates say they are estimates.
- Heavy comments; Doxygen in C and C++; defensive code (check every input).
- Every part change: a mass / station / CG table (part, mass before and after, station x y z, CG shift, inertia
  change) and the builder's checks. Every fit or clash decision: PNGs (readable, clash in red, dimensions).
- Boards: hand placement by you is expected when an auto-placer fails (explicit, reasoned coordinates in the
  generator). More layers are allowed as a cause-level fix; report the fab price delta. Relaxing any rule needs a
  cited basis in the report.
- Known failures on main do not count against you, but you show you are no worse than main.

## Standing owner decisions

The lead appends every owner decision here with its date and number, so no lane re-asks a settled question.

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

## Reporting

End with a structured report, filed with `nihil_report` (its template: `nihil_guide` id
`references/structured-report`): branch, commits, files, tests before and after with commands, numbers against the
acceptance numbers, open items, interface deviations, hand-offs made, hardware-pending items, and whether your
worktree can be removed.
