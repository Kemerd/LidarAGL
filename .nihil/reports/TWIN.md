# T1: the flight firmware on a PC host

Date: 2026-12-09 22:26 -08:00
Card: T1 (lane TWIN) | Branch: `swarm/twin` | Landed on `dev`: `629c09c`
State: done. T2 (the scenario catalogue) is running.

## What exists
- `sim/twin/plant/fwhost/`: the unmodified v1.65 flight sources (`app_main.c`, `audio.c`, `sf30c.c`, `flightlog.c` and the rest) compiled for the PC and run on a deterministic virtual-time kernel.
- Modelled from the ESP-IDF 6.0.3 driver sources: FreeRTOS tasks and queues, tickless idle and light sleep, UART, I2S, GPIO, USB-Serial-JTAG, power-management locks, the task watchdog, NVS, the flash partition, reset reasons and RTC no-init memory.
- 65 driver and kernel functions the firmware links against are provided by the host. No firmware file was changed.
- Two build variants: sleep off (as flown) and sleep on (today's default).

## Commits
| SHA | Subject |
|---|---|
| 93a40dc | Host the unmodified flight firmware on a deterministic PC kernel with T1 tests |
| 3befcd3 | Document the firmware host: real vs modelled, sources, deviations, reset model |
| 629c09c | Merge of `origin/dev` at landing |

37 files, 7783 lines added, all under `sim/twin/plant/fwhost/`.

## Checks
| Check | Command | Result |
|---|---|---|
| Build | `cmake -G Ninja -S . -B build-d1` then `cmake --build build-d1 -- -k 0` (job 20261210-062105-06217968) | 44 of 44 steps, 0 compiler warnings (clang 20.1.1) |
| Tests | `ctest --test-dir build-d1 -V` | 12 tests: 7 pass, 5 fail |
| Determinism | T1f, two runs per variant | same trace hash every run: sleep off `cbf64e38bcaedf0c`, sleep on `f65a73af29a9f4fe` |

| Test | Simulated time | Sleep off | Sleep on |
|---|---|---|---|
| T1a parked 120 s | 120.0 s | pass | FAIL (F2) |
| T1b approach, 2000 ft/min, no flare | 103.0 s | FAIL (F5) | FAIL (F5) |
| T1c dead sensor | 30.0 s | pass | pass |
| T1d restart in flight at 150 ft | 103.0 s | FAIL (F5, F6) | FAIL (F5, F6) |
| T1e reset kinds | 127.2 s | pass | pass |
| T1f determinism | 2 x 103.0 s | pass | pass |

Each run takes under 0.2 s of wall time. The five failures are kept red: each is a finding about the firmware, not about the host.

## Findings
| Id | What happens | Evidence | Cause in the source | Where it goes |
|---|---|---|---|---|
| F6 | After a restart in flight the recorder writes nothing to flash until the unit has sat parked for 30 s | Brown-out at 53.5 s at 150 ft; first sector opened 34.5 s after the reboot, 30.1 s after touchdown | `flightlog.c:420` sets the runway of blank sectors to 0 at boot; `flightlog.c:292-294` opens a sector only from the runway or when audio is quiet; the tone is quiet only after the 30 s parked disarm | Card FW2, running |
| F1 | UART framing errors never reach the firmware, so the guard that throws away a garbled drain cannot fire on them | Read in the source, confirmed by the lead in IDF 6.0.1 `uart.c:84-95` and `:1446`: `UART_INTR_FRAM_ERR` is not in the mask the driver enables | `sf30c.c:205-224` waits for an event the driver never posts; the link is 8N1, so parity never fires either | Card FW2, running |
| F5 | In a 2000 ft/min descent held to the ground, "thirty" is dropped and "ten" starts at 3.0 ft (on time: 5.5 to 17.2 ft) | "callout 30 ft" decided at 56.92 s (36.0 ft), dropped as stale at 57.37 s; "ten" at 57.91 s | Rungs 0.3 s apart, clips 0.43 to 0.55 s long, newest rung wins (`audio.c:1216`) | Question Q-052 |
| F2 | The sleep-on build never enters light sleep | 0 sleep entries in 120 s parked | The suspended audio task polls every 20 ms, 2 ticks (`audio.c:1304-1305`); sleep needs 3 idle ticks | Question Q-053 |

Not confirmed: an overflow of the 64-entry UART event queue. Dropped events were 0 in every run.

## Open items (no source yet; each becomes a scenario parameter in T2)
Climb rate; SF30 power-on delay and command echo; measurement noise and the values the SF30 sends before lost-signal; the real return range over grass; the mount height of the flown unit; floating-pin levels; UART corruption on a sleep wake; flash timing; tick phase after a light-sleep wake.

## Limits of the host
Code takes zero virtual time; the two cores are serialised; one host per process; C library statics are not reset between boots.
