# FW2: firmware v1.66 (F6, F1, F5/D-069, D-070)

Branch `swarm/fw2` (worktree `.claude/worktrees/fw2`). Nothing merged or pushed. The worktree is clean; `.tmp/` is ignored scratch.

## Commits
- afc6dc5 Recorder: open an already-blank sector at any time, so an in-flight restart keeps recording
- 3d30816 SF30 UART: unmask the framing-error interrupt so corrupt drains are discarded
- 6de5c96 Callouts: low rungs win - skip a number that would make a lower rung late (D-069)
- 6a042a2 Light sleep off by default; forward an explicit 0 or 1 (D-070)
- 8624faa SF30 UART: name the interrupts UART_INTR_CONFIG_FLAG really holds on the S3
- 8434f28 v1.66: version bump; the commit message holds the version notes

## F6: no recorder data after an in-flight restart
- **Cause:** `flightlog.c` sets `s_runway=0` at init. `sector_open_next()` opened a sector only from the runway or when erasing was allowed (`audio_is_quiet()`).
- **Fix:** a sector that already reads blank is opened at any time, with no erase. Erases still happen only while the audio is quiet.
- **Before:** "restarted boot reaches the recorder within FLOG_FLUSH_MS … boot 2 has 0 sector(s)". The first sector was at boot+34.5 s.
- **After:** 1 sector inside the window. The first sector is at boot+1.9 s.
- **Cost:** no erase and no work at boot. Each sector opened while the runway is 0 costs one read of up to 4 KiB.
- **Erase time:** no source. The ESP32-S3FH4R2 datasheet does not name its in-package flash die.

## F1: framing errors never reached the firmware
- **Cause:** `UART_INTR_CONFIG_FLAG` has no FRAM_ERR (uart.c 6.0.1 lines 84-95; 6.0.3 lines 82-88 for the S3 wakeup branch).
- **Fix:** `uart_enable_intr_mask(SF30C_UART_NUM, UART_INTR_FRAM_ERR)` in `sf30c_init`.
- **Host:** the model posts `UART_FRAME_ERR` only while that interrupt is unmasked. The `hal/uart_ll.h` shim was added, and the counter `uart_frame_err_events` was appended to the host counters.
- **New case T1g:** before the fix, 0 events and 0 discarded drains; after it, 6 and 6.

## F5 / D-069: low rungs win
- The planner sits in `sm_step` and works only when a rung is due. It uses the real clip lengths plus one render block.
- It makes no decision while the tracker is coasting or inside the dead-band.
- The new event `FLOG_EV_CALLOUT_SKIPPED` (11) records each skip.
- **Unit tests:** +48 checks in the host suites (738 checks in total).
- **Host results:** T1b at 2000 fpm now says 300 200 100 50 30 10, with "ten" at 15.5 ft. The new T1h cases at 1000, 2000, 3500, 4000 and 6000 fpm, with and without a flare, all pass. At 1000 fpm with a flare every rung is spoken.

## D-070: light sleep off by default
- Light sleep now defaults to 0, and the CMake build forwards an explicit 0 or 1.
- The fwhost sleep1 variant now passes `=1`.
- T1a_parked_sleep1 stays red on F2, which is not fixed.

## Final runs
| Run | Job | Result |
|---|---|---|
| fwhost | 20261216-224247-62770aa2 | 33 of 34 pass, 0 warnings |
| Host suites | 20261216-224439-926460a1 | 8 of 8, 738 checks |
| Firmware build | 20261216-224933-ac1b5f58 | Failed: the Xtensa toolchain is missing from the IDF install Nihil activates. Filed as BR-0967d4b1291c. No .bin size. |
