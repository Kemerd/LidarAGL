# Operating lessons

Things that cost real time once and now have a guard. Each row says what to do, why, which setting or gate holds the
line, and the day it was recorded. A lesson with "rule only" in the last column has no guard yet: a reviewer is the
guard, so read it before you start. When this project learns its own lesson, add a row; if you can turn it into a
setting or a gate, do that and name it here. A row that names a count or a limit carries a `verified` date, and the
stale-doc check (`nihil gate ci --only stale_docs`) turns it red when that date gets old.

## Machine and processes

| Lesson | Why | Enforced by | Recorded |
|---|---|---|---|
| One engine host (Unreal, Isaac) at a time, and keep a memory floor free before it starts. | Two editors on one machine swap to disk and take every other job down with them. | Machine slots: one each for `unreal`, `ubt`, `gpu`, `isaac`; Setup, Machine budget, "RAM kept free". | 2026-11-08 |
| Never build a host module while the editor that loaded it is running. | The editor holds the DLL open; the linker fails late or leaves a half-written binary. | Rule only; the `ubt` slot keeps two builds apart but not a build and an open editor. | 2026-11-08 |
| Render offscreen on shared GPUs with the lowest shader model the scene needs (`-sm5` for Unreal). | A shared GPU has no spare for a window nobody watches; the higher shader model compiles for minutes. | Rule only; the launcher's headless flags carry it for the actions it starts. | 2026-11-08 |
| Run ESP-IDF builds from PowerShell with the IDF environment exported, not from a POSIX shell. | The export script sets paths the toolchain needs; a Git Bash session mixes path styles and fails in the linker. | Rule only. | 2026-11-08 |
| Never run `find` over a large repository in Git Bash; use the Glob and Grep tools. | On Windows it walks every junction and archive and takes minutes. | Rule only. | 2026-11-08 |
| A job that takes a slot must exit when the process that asked for it dies. | An orphaned waiter keeps its place in the queue and stalls every job behind it for hours. | A slot whose owner pid is dead is reclaimed by whoever sees it first. | 2026-11-08 |
| Warn on the disk floor before a fan-out of builds, simulations or worktrees. | Ten agents filling a drive at once corrupt each other's outputs. | Setup, Machine budget, "Disk floor": jobs and new worktrees are refused below it. | 2026-11-08 |

## Git and storage

| Lesson | Why | Enforced by | Recorded |
|---|---|---|---|
| Never `git pull --autostash` in a checkout other people or agents edit. | The stash stack is shared by every worktree; autostash silently takes other agents' edits away. | Rule only (stated in the agent rules). | 2026-11-08 |
| Push every green merge at once. | Machines crash; commits that exist only locally die with them. | Rule only (stated in the agent rules). | 2026-11-08 |
| No file over 50 MB in git, no blob over 100 MB. <!-- verified 2026-11-08 --> | Hosts refuse blobs above 100 MB and a repository never forgets one. | The archive tier: big results leave the working tree through the archive tool; rule only for the commit itself. | 2026-11-08 |
| Heavy data moves to the archive when the work is done, with a verification, and only then leaves the working drive. | Deleting before the copy is checked is how results get lost. | The archive tool verifies before it removes; Setup, storage tiers. | 2026-11-08 |

## Boards and CAD

| Lesson | Why | Enforced by | Recorded |
|---|---|---|---|
| Never call `Remove()` on a footprint through the KiCad Python API; regenerate the board instead. | Freeing a C++ object under a live wrapper corrupts the board file, sometimes much later. | The board pipeline edits text before loading and regenerates; the placement and final DRC catch a corrupted file. | 2026-11-08 |

## Agents, tokens and decisions

| Lesson | Why | Enforced by | Recorded |
|---|---|---|---|
| At 95 % of the weekly usage limit, stop starting work and write the resume documents. <!-- verified 2026-11-08 --> | A session cut off mid-task leaves no record of where it stopped. | The usage tripwire raises the handoff flag and the resume documents are written (Handoff). | 2026-11-08 |
| Batch decisions to the owner with the recommended default first; if nobody answers, take the default and record that it was taken. | One question per interruption trains everyone to ignore them; a blocked agent costs more than a recorded default. | `QUESTIONS.md` and `DECISIONS.md`: the default and the date go in the row. | 2026-11-08 |

## Design practice (see `pcb/DESIGN_STANDARDS.md`)

| Lesson | Why | Enforced by | Recorded |
|---|---|---|---|
| Sim first, ready to make: nothing waits for hardware. Missing boards, CAD and firmware are designed to fabrication-ready with a BOM and an assembly guide, and every virtual test can run on the real article through the same API. | A design that is only ready when the bench is ready is never ready. | The pipeline gates; hardware-pending items are listed in the report, never hidden. | 2026-11-08 |
| Function first, then weight: never drop a function to save mass. Add it, then take the mass out elsewhere with a ledger row. | A saved gram that costs a function is a regression with good press. | The mass ledger; rule only for the order of the two steps. | 2026-11-08 |
| Every gram goes in the ledger, and every consumer is judged in watts and every leg in watt-hours, never in bare amps. | Amps hide the voltage they were drawn at; grams that are not listed come back at weigh-in. | The mass ledger and the energy budget of the circuit gate. | 2026-11-08 |
| A change without a measured delta is an opinion: run an A/B in the unit that matters, and keep a decision image for every fit decision. | Without the number nobody can tell the next change from this one. | The A/B and decision-image records; reviewed by the skeptic pass. | 2026-11-08 |
| Every parameter the simulation or the design assumes but nobody measured gets a bench register row with a test method and a pass range. Open rows block "hardware ready". | An assumption with no row is a guess that looks like a number. | The bench register and the placeholder audit's `design value, BENCH` rule. | 2026-11-08 |
| Track every known effect (harmonics, reactions, flex, backlash, gravity sag, thermal drift) in the twin, cancel it in the controller, and give each its own A/B. | A model that leaves out a known effect hides the error it will show on the bench. | Rule only; the twin's scenario matrix is where each effect gets its row. | 2026-11-08 |
| Articulated parts are mirror-symmetric about the pivot axis, and decision images are drawn in the joint frame with the shaft shown. | Asymmetry about a pivot loads the bearing; an image without the shaft cannot be judged. | Rule only; the CAD fit check reports the pose it was run in. | 2026-11-08 |
| Lids sit inside a lip on a ledge with the gasket in the lip, inserts go into thick walls, and a lid never sits on top of a wall. | A lid on a wall has no seal and no alignment; an insert in a thin wall pulls out. | `lid_in_lip(spec)` in the CAD plug-in contract (`cad_plugins.py`), called from a part's `checks(ctx)`; the decision image is the run's picture of the lid at its ledge. | 2026-11-08 |
| Ties go through plain holes or U-channels, never bosses; a tie is a visible solid with mass; keep it clear of bends and solder joints; model bundles per wire. | A boss snaps in the first drop test; an unmodelled tie is unaccounted mass and an unchecked chafe point. | Rule only; the harness model carries ties and bundles as parts. | 2026-11-08 |
| Print materials come from a catalogue with density keys and cited datasheet rows (filled nylons, foaming TPU, multi-material interlocks). | A density typed from memory is the commonest error in a mass ledger. | The materials catalogue and the citation gate. | 2026-11-08 |
| Accountability: before and after photos of every job, reports on disk, a hot window with an archive behind it, and maintenance records that are never auto-deleted. | A record that expired is a record you cannot show. | The records tier and its retention settings. | 2026-11-08 |

## The gates that hold these

The placeholder audit, the portability check (machine paths and machine names in scripts and in every tracked text
file, `tools_env` being the one place for them) and the stale-doc check run in the `audit` CI group, with the citation
check. Each has a baseline of what existed when it was introduced, a waiver file that demands a reason and an owner,
and a vendored-code list (in `.nihil/audit/` or `tools/`); a new finding fails the run. Run them alone with
`nihil gate ci --only audit`, or one of them with `--only audit_placeholders`, `--only portability` or
`--only stale_docs`.
