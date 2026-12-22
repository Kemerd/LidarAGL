# fwhost: the unmodified LidarAGL flight firmware on a PC

`fwhost` boots the flight application (`firmware/esp32s3_lidaragl/main/*.c`,
all 13 sources, no `UNIT_TEST`, not one line changed) on Windows. Every task
runs: `main_task`/`app_main`, `sensor`, `logic`, `audio`, `flog`. Under them
sit a deterministic FreeRTOS kernel and models of the peripherals the firmware
touches. One world interface (`include/fwhost.h`) drives the peripherals: SF30
bytes on UART1, the button, the USB host, resets. It also receives everything
the chip emits: console lines, I2S audio, UART TX, resets.

The host invents nothing. A sensor byte reaches the firmware only when the
world supplies it.

## Build and run

| Item | Value |
|---|---|
| Compiler | clang 20.1.1, `C:/Program Files/LLVM/bin/clang.exe`, target `x86_64-pc-windows-msvc`, GNU driver. The C, ASM and RC compilers are chosen in `CMakeLists.txt` before `project()`. Any other compiler is a configure error. |
| Generator | Ninja 1.13.2, CMake 3.31.7 |
| Firmware TUs | `-std=gnu23 -O2 -g`, plus the IDF 6.0.3 warning set as errors (`-Wall -Werror -Wextra` with IDF's `-Wno-error=` list), `-UNDEBUG`, `-fmacro-prefix-map` (CONFIG_COMPILER_HIDE_PATHS_MACROS, sdkconfig:997), `-fno-zero-initialized-in-bss`, `-include shim/fwh_force.h` |
| Host TUs | `-std=gnu11 -O2 -g`, same warnings as errors |

```
cd sim/twin/plant/fwhost
cmake -G Ninja -S . -B build -DCMAKE_MAKE_PROGRAM=<path to ninja.exe>
cmake --build build
ctest --test-dir build -V
```

Set `FWT_ECHO=1` to print the chip's console while a case runs, for example
`build/tests/fwt_sleep0.exe T1b`.

### Two firmware variants

`main/CMakeLists.txt` forwards `SLEEP_MODE_ENABLE=0` or `=1` when that CMake
variable is set to 0 or 1, and nothing when it is unset; `config.h` then
defaults to 0 (D-070). The flown v1.65 image was built with 0. Accordingly:

| Library | Define | Test driver |
|---|---|---|
| `lidaragl_fwhost_sleep0` (alias `lidaragl_fwhost`) | `SLEEP_MODE_ENABLE=0` | `fwt_sleep0` |
| `lidaragl_fwhost_sleep1` | `SLEEP_MODE_ENABLE=1` | `fwt_sleep1` |

Each case runs once per variant as `T1x_<name>_sleep0` and `T1x_<name>_sleep1`.

## What is real

- The 13 firmware sources, compiled exactly as listed in `main/CMakeLists.txt`.
- Their headers, including `config.h` region 2 (hardware constants).
- The 28 voice clips from `assets/clips/*.pcm`. `cmake/embed_clips.cmake` turns them into `_binary_<name>_pcm_start/_end` symbols, using the same conversion as IDF's `EMBED_FILES`.
- The flown `CONFIG_*` values in `shim/sdkconfig.h`, each with its line in the git-ignored flown `sdkconfig`. That file overrides `sdkconfig.defaults`, which the real build never applies.
- The flight-recorder codec. The tests decode the partition with the firmware's own `flog_decode_record()` / `flog_sector_hdr_valid()`. Clip lengths come from `callout_chirp()` / `callout_calib_voice()`. Bench frames are built with `lwnx_build()`.

## What is modelled, and from which source (ESP-IDF 6.0.3, `L:/Tools/esp-idf`)

| Piece | Model | Source |
|---|---|---|
| Scheduler (`src/fwh_kernel.c`) | Tasks are Windows fibres. Virtual µs time, 100 Hz tick (CONFIG_FREERTOS_HZ). The highest-priority ready task runs; equal priorities run FIFO; waking a higher-priority task preempts. Timeouts follow `xTaskCheckForTimeOut` on tick boundaries. Supported: queues, overwrite/peek, mutexes (the only semaphores the firmware creates), critical sections, `xTaskCreatePinnedToCore`. | FreeRTOS `tasks.c`, `queue.c` |
| Tickless idle and light sleep | When every task is blocked and the PM mode is LIGHT_SLEEP (light sleep configured, no PM lock held), the chip sleeps if `xNextTaskUnblockTime - xTickCount >= CONFIG_FREERTOS_IDLE_TIME_BEFORE_SLEEP` (3, sdkconfig:2375). It wakes 100 µs early. Time asleep is counted. A veto report (`fwhost_sleep_vetoes`) charges every awake idle µs to its reason: a PM lock by name, light sleep not configured, or the task whose timeout is nearest. | `pm_impl.c`, `tasks.c` prvIdleTask |
| UART (`src/fwh_uart.c`) | Each byte arrives at the end of its stop bit (10 bit times, bit = ceil(1e9/baud) ns). 128-byte FIFO. RXFIFO_FULL at 120, RXFIFO_TOUT after 10 idle symbols, RXFIFO_OVF resets the FIFO and posts `UART_FIFO_OVF`. The ISR stashes data and pushes the ring all-or-nothing; when the ring is full the driver posts `UART_BUFFER_FULL` and masks. A full event queue drops silently. A framing error raises FRM_ERR status; the driver posts `UART_FRAME_ERR` only while the firmware has unmasked it with `uart_enable_intr_mask(.., UART_INTR_FRAM_ERR)` (FRM_ERR is not in `UART_INTR_CONFIG_FLAG`). That handler clears the status and posts the event without touching the FIFO, so the flagged byte still reaches the ring. A world injects a framing error by setting `FWHOST_UART_FRAME_ERR` on a byte; `uart_frame_err_events` counts the events posted. Also modelled: read timeouts, flush, TX at line rate with TX FIFO back-pressure, TX capture. | `esp_driver_uart/src/uart.c` |
| I2S (`src/fwh_i2s.c`) | Standard-mode TX. `dma_desc_num` buffers of `dma_frame_num` frames in a ring, started at enable. The EOF callback clears per `auto_clear`, drops the oldest message when the queue (desc_num−1) is full, and releases the buffer. `i2s_channel_write` blocks on the queue with its timeout. Disable takes the channel and releases the driver PM lock (`i2s_driver`, APB_FREQ_MAX). Counted: buffers, underruns, queue overflows. Every buffer goes to the world as it starts to play. | `esp_driver_i2s/i2s_common.c`, `i2s_std.c` |
| GPIO | `gpio_config` mask check and pulls. A floating input read is fatal: an unsourced value would otherwise be invented. The world can ground a pin. | `esp_driver_gpio/src/gpio.c` |
| USB-Serial-JTAG | Driver install/read/uninstall with IDF's checks and messages. The connection monitor reports connected at tick 0, then whatever the world says. Host bytes come in through `fwhost_usj_host_send`. | `usb_serial_jtag.c`, `usb_serial_jtag_connection_monitor.c` |
| PM | `esp_pm_configure` validity checks and log line. Lock counts per type select the mode. | `pm_impl.c`, `pm_locks.c` |
| TWDT | 10 s (sdkconfig:1998). Idle tasks of both cores are subscribed. List insertion at the head. `esp_task_wdt_add/reset` semantics and errors are IDF's. A timeout prints IDF's early-log lines and aborts with the TASK_WDT hint. | `task_wdt.c`, `app_startup.c` |
| esp_timer | `esp_timer_get_time()` = virtual µs since the chip reset. | `esp_timer` |
| esp_log | v1 format, `esp_log_timestamp()` per `log/src/os/log_timestamp.c`, `esp_log_set_vprintf`, level 3 (sdkconfig:2492). Lines go to the world's log sink with virtual timestamps. | `log` |
| NVS (`src/fwh_storage.c`) | Key/value store that survives every reset. Lookup by key and type (a wrong type is NOT_FOUND). A set replaces by key. Blob length semantics are IDF's. `fwhost_nvs_export/import` uses the format `"FWNVS1\0\0"`, u32 count, then per entry ns[16] key[16] u8 type u32 len data. | `nvs_flash` (API semantics) |
| Flash `flightlog` | The partition table from `partitions.csv`. The flightlog starts erased; program ANDs bits; erase must be 4 KiB aligned and sets 0xFF. It survives every reset. Any other partition is fatal (the firmware uses none). | `partitions.csv`, `esp_partition` |
| Resets | See "Reset model". | `reset_reason.c`, `esp_attr.h`, docs |

## Reset model

**Statics.** `shim/fwh_force.h` is force-included into firmware translation
units only. It puts all their writable data, both file-scope and function-local
statics, into the COFF grouped section `.fwd$m`. The firmware TUs are built with
`-fno-zero-initialized-in-bss`, so zero-initialised statics land there too.
`src/fwh_sections.c` defines one-byte markers in `.fwd$a` and `.fwd$z`. The
linker sorts grouped sections by the suffix, so the firmware's data lies
between the markers. `fwhost_create` snapshots that span before any firmware
code runs. Every reset does the following, as the bootloader reloads .data and
zeroes .bss:

1. abandons all fibres;
2. frees every kernel and driver object;
3. re-initialises the peripheral models;
4. copies the snapshot back;
5. starts IDF's main task, which calls `app_main`.

**Limits:**

- Statics inside the C runtime (UCRT) are not reset. The firmware relies on none: it calls only pure libc and libm functions.
- Only one host can exist per process. Create, destroy and create again works, because power-on restores the image.
- Statics in the host core are reset by each model's `*_boot_reset`, not by the snapshot.

T1.e proves the mechanism on every reset kind:

- the per-boot sensor sample counter (`sf30c.c` `s_seq`, seen as the first `flog_decision_t.seq`) restarts at the same value;
- the console of a parked boot is line-identical to the reference boot (timestamps, recorder session lines and the reset lines themselves aside);
- function-local statics drive visible behaviour that repeats, for example the 1 s "no sensor data yet" throttle in T1.c.

**RTC no-init.** `RTC_NOINIT_ATTR` maps to the section `.fwr$m`, bracketed by
`.fwr$a`/`.fwr$z`. IDF says such data "will keep its value after restart or
during a deep sleep / wake cycle" (`components/esp_common/include/esp_attr.h`,
lines 101-104). The RTC domain persists "across any resets (with the exception
of power-on resets…)" (`docs/en/api-reference/system/system_time.rst`, line 11).
On the host the span is therefore:

- kept on SW, PANIC, TASK_WDT and BROWNOUT resets;
- refilled with a deterministic xorshift pattern on POWERON.

The shim adds `used` to the attribute. Without it, clang's GlobalOpt shrinks
`s_sim_cfg_boot_flag` (values only 0 or the magic) to a 1-byte boolean, and a
power-on garbage byte with bit 0 set then reads as "magic". The flown GCC image
keeps the 4-byte word (`build/LidarAGL.map` line 19087:
`.rtc_noinit.0 0x50000000 0x4 … app_main.c.obj`). T1.e caught this.

**Reset reason** (`esp_system/port/soc/esp32s3/reset_reason.c`):

- power-on gives ESP_RST_POWERON (1);
- otherwise the RTC hint is used if one was set: PANIC (4), TASK_WDT (6) or BROWNOUT (9);
- else ESP_RST_SW (3);
- the hint is consumed at boot.

The brown-out kind models the brown-out ISR path, which prints the IDF
"Brownout detector was triggered" text and performs a software reset. A supply
that collapses fully is a POWERON.

**Power loss** (`fwhost_power_off`, v1.70 twin). A full loss of power, unlike a
reset: RAM and every peripheral stop (the same teardown a reset does), an
updater run is cut off, the reset-hint register reads as no hint afterwards and
RTC memory is refilled at the next power-on. Flash keeps NVS, the recorder and
otadata. Virtual time goes on with nothing running and the idle time is charged
to the sleep-veto bucket `power: off, no program`. `fwhost_power_on` ends it
with a POWERON reset. `fwhost_inject_reset` is refused while off.

## The partition table and the boot chain (v1.70)

The partition table is the firmware's own `partitions.csv`, turned into a C
table at configure time (`cmake/partitions.cmake`); `-DFWH_FW_DIR=<tree>` points
the host at another firmware tree (the plant builds v1.65 as flown this way, on
its own single-app table). Every DATA partition but `nvs` is backed by bytes
with NOR semantics (`flightlog`, `otadata`, `phy_init`).

When the table has an `otadata` partition (v1.70: updater in `factory`, flight
program in `ota_0`), `src/fwh_ota.c` models what stands in front of the flight
program, from the ESP-IDF 6.0.1 sources and the updater's shipped code:

- the three OTA calls the flight program makes (`esp_ota_get_running_partition`,
  `esp_ota_get_state_partition`, `esp_ota_mark_app_valid_cancel_rollback`), on
  the otadata bytes, after `app_update/esp_ota_ops.c` and
  `bootloader_support/src/bootloader_common_loader.c` (entry CRC, active entry);
- the bootloader on every reset (`firmware/esp32s3_lidaragl_updater/DESIGN.md`
  "Who boots"): a chip power-on starts the updater without touching otadata;
  any other reset takes `bootloader_utility_get_selected_boot_partition()`'s
  choice with rollback (PENDING_VERIFY becomes ABORTED, both entries invalid
  goes to `factory`, NEW becomes PENDING_VERIFY); the boot record of
  `shared/boot_handoff.h` is rewritten with its own `boot_handoff_next()`;
- the updater with no drive, by its own decision code (`main/upd_logic.c`
  `upd_boot_mode`, `upd_handoff_action`, built unedited into the host): it runs
  for the time set by `fwhost_set_boot_chain()` (defaults from DESIGN.md: 1.1 s
  after a power-on, 0 for a re-select, 10 s more after a panic or watchdog),
  selects `ota_0` again when it is not VALID (`esp_rewrite_ota_data`), writes the
  handover record and restarts.

ROM reasons per reset kind: power-on 0x01; brown-out 0x03 (`brownout.c` calls
`esp_rom_software_reset_system()`); software restart, panic and task watchdog
0x0C (`esp_restart_noos()` resets the CPUs). The world's `on_reset` reports the
reset that started the chain; the flight program starts at the updater's
hand-over and sees ESP_RST_SW, with the original reason in the boot record.
`fwhost_ota_set_state()` puts ota_0 in any otadata state before power-on (a new
host starts VALID, a unit in the field); `fwhost_flash_fail()` makes the
firmware's next N program/erase calls on a partition fail with
ESP_ERR_FLASH_OP_FAIL. T1.j proves the chain (field unit, fresh install, a
brown-out and a panic before the confirm, failed writes, a restart the program
asks for, a power loss). Not modelled: the updater's own image load and startup
and the second bootloader pass (zero time, like every pre-`app_main` boot), any
drive attached, the updater's USB host.

## Test world (`tests/fwt.c`) and its sources

| Number | Value | Source |
|---|---|---|
| SF30 wire format | 2-byte "Distance over Serial": `0x80 \| cm>>7`, then `cm & 0x7F` | `range_filter.c` decoder; memory note "SF30/C is legacy serial" |
| Baud | 460800 8N1 | `config.h` SF30C_BAUD |
| Cadence | 78 frames/s, frame k starts at k·1e9/78 ns, second byte one symbol later | rate code 8 that the firmware configures (`sf30c.c`, `app_main.c`) |
| Max range | 100 m (10000 cm); beyond it the lost-signal value 16000 | `sensor_profile.c` max_range_ft 328; `config.h` SF30_LOST_SIGNAL_CM |
| Mount | range = AGL + 3.0 ft | `config.h` MOUNT_OFFSET_FALLBACK_FT |
| Descent | 2000 ft/min | card; memory note "Glasair approach physics" |
| Rates (T1.h) | 1000, 2000, 3500, 4000, 6000 ft/min | card FW2; memory note "Glasair approach physics" (2000 normal, 3500-4000 gear-down idle, tested to 6000) |
| Flare (T1.h) | round-out from 50 ft at 12 ft/s, flare from 15 ft at 3 ft/s | `host_tests/test_flight.c` test_sortie_glasair_2000fpm |
| Framing errors (T1.g) | six, 10 s apart from t = 20 s, on a frame's high byte | spacing: the 5 s discard-log throttle in `sf30c.c` |
| Climb | 1500 ft/min to 400 ft AGL, 10 s level | **open item**: only carries the aircraft above range |
| Rollout | GROUND_RESET_MS + 15 s on the ground | `config.h` |

The tone check, the callout check and the dead-sensor checks are derived in
`tests/fwt_cases.c` (`judge_rungs`, `judge_tone`, `case_dead_sensor`).

**Callout tolerance.** A rung *r* is due when AGL + lead reaches *r*, with
L = min(v·CALLOUT_LEAD_S, CALLOUT_LEAD_MAX_FT) = 6.67 ft at 2000 ft/min.

- Earliest start: *r* + L + one sample of descent (v/78) + 1 cm.
- Latest start: *r* − v·T_late, where T_late = 2·POLL_MS_ARMED (sample age plus poll) + the 20 ms logic tick + one I2S buffer (15 ms) = 135 ms, i.e. 4.5 ft.
- Both bounds are widened by the recorder's 1 ms stamp.

The time judged is the recorder's FLOG_EV_CALLOUT_DEQUEUED, which is render
time. Sound leaves the DAC up to one DMA queue later (6·240+128 frames = 98 ms).

On a profile whose rate changes (the T1.h flared cases), v is taken per rung
from the profile: the early edge uses the fastest sink inside the band above
the rung that the edge spans (where the rung fires), the late edge the fastest
sink inside the band below it (where the word starts). On a constant-rate
descent both equal that rate, so T1.b and T1.d are judged exactly as before.

**Low rungs win (D-069).** A rung's number may be skipped when saying it would
make a lower rung late, or when it would itself start late. Each due rung is
therefore accounted for exactly once: spoken (one start, on time, in ladder
order), skipped (one FLOG_EV_CALLOUT_SKIPPED record), or passed blind (the
firmware's "range RE-ENTRY" line lists it in its passed mask and did not
announce it). The 10 ft rung must be spoken. A skip must be recorded while
the rung was due (the AGL then inside its window) and only when the voice could
not take the word: still saying an earlier one, or the word would run into the
next start. At 1000 ft/min with a flare nothing may be skipped.

## Deviations

1. Code costs zero virtual time. Interrupt-watchdog, CPU load and flash-cache stall effects cannot appear.
2. The two cores are affinity labels. Their tasks are serialised at the same instant, never concurrent.
3. Mutexes have no priority inheritance. Stack depths are recorded, not enforced.
4. The pre-`app_main` boot (ROM, bootloader, startup) takes zero time and prints nothing. Two consequences:
   - The USJ console's 50 ms busy-wait is not modelled.
   - IDF's `esp_log_timestamp()` captures its base at the first in-task log with a non-zero early timestamp. With zero boot time that capture happens at the first log after t = 0, so printed `(ms)` stamps after it are too large by that time (0.82 s in a normal boot). The tests use host time only.
5. I2S data written into a buffer after it started playing is not heard in that pass.
6. UART: a byte at a baud other than the configured one is counted as unrouted, not decoded into garbage. No sleep-wake corruption is modelled (`sleep_rx_filter` is NULL), because no source gives one.
7. TWDT time does not advance while the chip is in light sleep.
8. Flash program and erase take zero time.
9. NVS page format, wear levelling and capacity are not modelled (limits: 128 items, 4000-byte blobs, 32 handles).
10. libm and floating point are x86-64 (FMA contraction and libm ulp differences versus Xtensa newlib).

## Open items

- SF30 power-on delay and its echo of the configuration commands.
- Measurement noise. The erroneous values the SF30 emits before the lost-signal value (memory note "Range filter design rationale").
- The real return range over grass (the Sep flight saw ~250 ft, memory note v1.62).
- Mount height of the flown unit.
- Climb rate.
- Floating-pin levels.
- UART corruption on sleep wake.
- Flash timings.
- Tick phase after a light-sleep wake.
