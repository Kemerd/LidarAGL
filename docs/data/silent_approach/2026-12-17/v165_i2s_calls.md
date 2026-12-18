# v1.65 (flown firmware): every place the I2S audio clocks start, stop or get fed

What this is: a call-by-call inventory of the flown firmware v1.65's I2S clock and data
control — every `i2s_*` call, every `audio_suspend()` / `audio_resume()` site, and every
`SLEEP_MODE_ENABLE` gate — with the condition around each and what it does to the PCM5102A's
BCK / LRCK clocks or to the sample stream. It exists because the DAC mutes and powers down
when its I2S clocks stop (BCK and LRCK low for more than 1 s means power-down; any clock
error means standby, then a power-up sequence when the clocks return), and a callout that
starts while the clocks are down gets swallowed.

Date: 2026-12-17
State: CURRENT
Source: git tag `pre-nihil` (a2e380a) — old layout `main/`, read with `git show pre-nihil:main/<file>`.
Flown build: `SLEEP_MODE_ENABLE = 0` (docs/data/flown_config/2026-12-09/README.md, lines 10, 37, 58, 72, 115-116).

Commands run (all in the SF3 worktree):

```
git rev-parse --short pre-nihil                                          -> a2e380a
git grep -n -E "i2s_channel_(enable|disable|write|preload_data|init|del)|i2s_new_channel|audio_suspend|audio_resume|SLEEP_MODE_ENABLE" pre-nihil -- main/
git grep -n "i2s_" pre-nihil -- main/
git grep -n -E "#if(n?def)? .*SLEEP" pre-nihil -- main/
git grep -n "sleep_allowed_prev" pre-nihil -- main/app_main.c
git grep -n -E "audio_init|audio_task|xTaskCreate" pre-nihil -- main/app_main.c
git grep -n -E "#define (AUDIO_FRAME_LEN|SAMPLE_RATE|GAIN_RAMP_MS|POLL_MS_CRUISE)" pre-nihil -- main/config.h
git show pre-nihil:main/audio.c        (context reads around every hit)
git show pre-nihil:main/app_main.c     (context reads around every hit)
git show pre-nihil:main/config.h       (context reads around every hit)
git show pre-nihil:main/audio.h        (context reads around every hit)
git show pre-nihil:main/CMakeLists.txt (context reads around every hit)
```

Notes on coverage: `git grep -n "i2s_" pre-nihil -- main/` names only `main/audio.c`,
`main/audio.h` (comments) and `main/CMakeLists.txt` (comment) — no other `main/*.c` touches
the I2S peripheral. There is no `i2s_channel_preload_data` and no `i2s_del_channel` /
`i2s_channel_del` anywhere at the tag. `audio_suspend` / `audio_resume` have exactly one
call site each (app_main.c:1271 and app_main.c:1192) plus their declarations in audio.h.

## The table

One row per grep hit. "Flown" below means the v1.65 image built with
`-DSLEEP_MODE_ENABLE=0` (the flown configuration).

| File:line | Call | When it runs (the condition or caller, quoted code) | What it does to the clocks or data |
|---|---|---|---|
| main/CMakeLists.txt:108 | comment | Section header for the light-sleep forwarding block: `SLEEP_MODE_ENABLE — light-sleep master switch (see the matching section of` (lines 107-125) | Nothing at run time; documents the switch the flown build set to 0. |
| main/CMakeLists.txt:111 | comment | `idf.py -DSLEEP_MODE_ENABLE=0 build` — the documented way to disable light-sleep | Nothing at run time; this is the command the flown build used. |
| main/CMakeLists.txt:115 | comment | Explains why the forwarding block exists: `idf.py -D<x>` sets a CMake *cache variable* … `Without this forwarding block config.h's `#ifndef SLEEP_MODE_ENABLE` fallback silently wins` | Nothing at run time; without the block below, the flown build would have shipped sleep ENABLED. |
| main/CMakeLists.txt:127 | `if(DEFINED SLEEP_MODE_ENABLE AND SLEEP_MODE_ENABLE EQUAL 0)` | Configure time, `if(NOT CMAKE_SCRIPT_MODE_FILE)` (line 126); true only when the build passes `-DSLEEP_MODE_ENABLE=0` — the flown build did | Selects the forwarding branch; the flown build took it (README line 65: configure printed `light-sleep DISABLED (SLEEP_MODE_ENABLE=0)`). |
| main/CMakeLists.txt:128 | `target_compile_definitions(${COMPONENT_LIB} PRIVATE SLEEP_MODE_ENABLE=0)` | Same branch, flown build | Defines the macro `SLEEP_MODE_ENABLE=0` for the compiler, overriding config.h's default of 1. This is what makes the flown build sleep-off. |
| main/CMakeLists.txt:129 | `message(STATUS "LidarAGL: light-sleep DISABLED (SLEEP_MODE_ENABLE=0)")` | Same branch, flown build | Configure-time log line only. |
| main/app_main.c:1170 | comment | Above the `#if !SLEEP_MODE_ENABLE` block: `Compile-time master switch (config.h). Build -DSLEEP_MODE_ENABLE=0 to take light-sleep out of the picture entirely.` | Nothing at run time. |
| main/app_main.c:1172 | `#if !SLEEP_MODE_ENABLE` | Inside `logic_task()` (line 834), evaluated every logic tick; compiles its body in when the macro is 0 — the flown build | Its body `sleep_allowed = false;` (line 1173) forces the sleep policy off every tick, which makes both policy edges (lines 1191 and 1270) dead in the flown build. See the block analysis below. |
| main/app_main.c:1192 | `audio_resume();` | Inside `if (!sleep_allowed && sleep_allowed_prev) {` (line 1191) — the RESUME edge of the light-sleep policy, before the callout block | Calls `audio_resume()` (clears `s_suspend_req`, audio.c:868). Flown build: `sleep_allowed` is forced false (line 1173), `sleep_allowed_prev` starts false (line 850) and is only ever assigned `sleep_allowed` (line 1273), so the condition is never true and this NEVER runs. No clock effect either way. |
| main/app_main.c:1271 | `audio_suspend();` | Inside `if (sleep_allowed && !sleep_allowed_prev) {` (line 1270) — the SUSPEND edge, after the callout block | The firmware's ONLY call of `audio_suspend()` (sets `s_suspend_req = true`, audio.c:863). Flown build: `sleep_allowed` is always false, so this NEVER runs. This is the only path by which anything could request the channel down. |
| main/app_main.c:1360 | comment | Inside `enable_power_management()` (line 1358): `SLEEP_MODE_ENABLE (config.h) is the single master switch. With it clear we still configure PM — dynamic frequency scaling is free … but we never let the SoC actually light-sleep.` | Nothing at run time. |
| main/app_main.c:1367 | `.light_sleep_enable = (SLEEP_MODE_ENABLE != 0),` | `esp_pm_config_t pm` in `enable_power_management()`, called once at boot (app_main.c:1892) after the tasks are up | Flown build: evaluates false → `esp_pm_configure()` (line 1369) leaves the SoC's automatic light-sleep OFF, so PM never gates the I2S bit clock behind the firmware's back. |
| main/app_main.c:1376 | `SLEEP_MODE_ENABLE ? "on" : "OFF (SLEEP_MODE_ENABLE=0)"` | Boot log in `enable_power_management()` (line 1374-1376) | Log string only; prints `OFF (SLEEP_MODE_ENABLE=0)` in the flown build. |
| main/audio.c:77 | comment | Declaration block of `s_suspend_req` (lines 74-78): `Suspend REQUEST from the logic task. Only the audio task acts on it (it is the single owner of the I2S channel) … See audio_suspend() / audio_task().` | Nothing at run time; documents the single-owner rule the render loop enforces. |
| main/audio.c:387 | `ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &s_tx, NULL));` | Inside `audio_init()` (line 292), called once from the boot path (app_main.c:1524), before the tasks spawn (app_main.c:1884-1889); TX-only channel, `chan_cfg.auto_clear = true` set at line 386 | Creates the I2S TX channel handle. Clocks not yet running. `auto_clear` makes the driver substitute zeros on underrun instead of re-clocking stale samples (comment lines 380-385). |
| main/audio.c:413 | `ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_tx, &std_cfg));` | Inside `audio_init()`, after the channel is created; std config at lines 389-402 (Philips slot, 16-bit data, stereo; no MCLK, PCM5102A SCK->GND) | Initializes the standard-mode peripheral. `std_cfg.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT` (line 411) forces BCK = 32 x 2 x 16 kHz = 1.024 MHz = 64xfS so the DAC's internal PLL locks (comment lines 404-410). Clocks still off. |
| main/audio.c:447 | `ESP_ERROR_CHECK(i2s_channel_enable(s_tx));` | Inside `audio_init()`, after the NO_LIGHT_SLEEP and CPU_FREQ_MAX PM locks are created and acquired (lines 419-439) | **BCK and LRCK start running here and, in the flown build, keep running until power-off.** `s_running = true` at line 448. This is the only enable that runs in the flown build. |
| main/audio.c:660 | `i2s_channel_write(s_tx, buf, chunk * AUDIO_CH * sizeof(int16_t), &wrote, portMAX_DELAY);` | Inside `audio_play_clip_blocking()` (line 627); called from the boot path before the render tasks run (`config menu prompts + the calibration chirp`, comment lines 629-631); loops over the clip in AUDIO_FRAME_LEN chunks (lines 647-663) | Blocking feed of real voice samples (volume preview's spoken number, menu prompts); blocks until the DMA accepts. Channel already enabled; clocks keep running. |
| main/audio.c:716 | `i2s_channel_write(s_tx, buf, chunk * AUDIO_CH * sizeof(int16_t), &wrote, portMAX_DELAY);` | Inside `audio_play_tone_blocking()` (line 666); menu tone-preview burst, same boot path, same chunked blocking loop (lines 692-719) | Blocking feed of NCO tone samples; clocks keep running. |
| main/audio.c:813 | `i2s_channel_write(s_tx, buf, chunk * AUDIO_CH * sizeof(int16_t), &wrote, portMAX_DELAY);` | Inside `audio_play_volume_preview_blocking()` (line 722); the tone+voice balance preview snippet, same boot path, same chunked blocking loop (lines 812-816) | Blocking feed of mixed tone+voice samples; clocks keep running. |
| main/audio.c:857 | `void audio_suspend(void)` | Definition; body is one line: `s_suspend_req = true;` (line 863) | REQUEST only — no driver call. The audio task does the actual disable (see audio.c:1133). Only caller in the firmware: app_main.c:1271, which never runs in the flown build. |
| main/audio.c:860 | comment | Inside `audio_suspend()`: `actual i2s_channel_disable at the top of its loop, so a render write can never race a disable performed here from another core` | Nothing at run time; documents the single-owner design. |
| main/audio.c:866 | `void audio_resume(void)` | Definition; body is one line: `s_suspend_req = false;` (line 868) | REQUEST only. Only caller: app_main.c:1192, which never runs in the flown build. |
| main/audio.c:1095 | comment | Render-health counter doc inside `audio_task()`: `stall = bounded i2s_channel_write stalls (DMA not draining / timeout)` | Nothing at run time. |
| main/audio.c:1133 | `i2s_channel_disable(s_tx);` | Top of `audio_task()`'s loop (line 1082), inside `if (suspend_req && s_running) {` (line 1132), where `bool suspend_req = s_suspend_req && !s_alert_req && !s_alert_playing;` (line 1130) | **The firmware's ONLY channel disable** — BCK/LRCK would stop here. Also releases both PM locks (lines 1136-1143), sets `s_running = false` (line 1148), resets tone envelopes (lines 1149-1156) and purges all clip/alert state (lines 1164-1170). Flown build: `s_suspend_req` is never set (its only setter, `audio_suspend()`, is only called from app_main.c:1271, dead as shown above), so `suspend_req` is never true and THIS NEVER RUNS. |
| main/audio.c:1181 | `i2s_channel_enable(s_tx);` | Inside `} else if (!suspend_req && !s_running) {` (line 1171); the resume branch, after re-acquiring both PM locks (lines 1174-1179) | The firmware's only re-enable; sets `s_running = true` (line 1182). Flown build: `s_running` never drops after boot (the disable above never runs), so the branch is never taken and THIS NEVER RUNS. |
| main/audio.c:1456 | comment | Above the render-loop write: `i2s_channel_write() takes MILLISECONDS. Passing pdMS_TO_TICKS(100) (= 10 at 100 Hz) made this a 10 ms (1-tick) timeout, shorter than one 15 ms DMA descriptor, so routine waits were logged as stalls.` | Nothing at run time; documents the 100 ms timeout below. |
| main/audio.c:1459 | `esp_err_t werr = i2s_channel_write(s_tx, (const uint8_t *)frame + off, sizeof frame - off, &wrote, 100);` | The render loop's continuous feed: every pass of `audio_task()` after the per-sample render (lines 1332-1441), inside `while (off < sizeof frame)` (line 1454), accumulating partial writes and retrying stalls (lines 1461-1489); bails early only on `ESP_ERR_INVALID_STATE` or a suspend that mirrors line 1130 (lines 1474-1478) | **The feed that keeps the clocks and the DAC alive between sounds**: pushes the whole 128-sample frame (8 ms at 16 kHz) every pass, zero-filled or not, bounded 100 ms timeout. This is the only writer that runs during flight. |
| main/audio.h:216 | `void audio_suspend(void);` | Declaration; doc comment (lines 211-215): `Pause the I2S channel (before MCU light-sleep in GROUND/CRUISE).` | Nothing at run time; API surface of the request-only suspend. |
| main/audio.h:223 | `void audio_resume(void);` | Declaration; doc comment (lines 218-222): `Resume the I2S channel (on the way back into active states).` | Nothing at run time; API surface of the request-only resume. |
| main/config.h:1028 | comment | Light-sleep master-switch section (lines 1024-1050): sleeping `tears the I2S channel down via audio_suspend(), and relaxes the poll to 500 ms` | Nothing at run time; describes what sleep-on would cost. |
| main/config.h:1043 | comment | Same section: `Build with -DSLEEP_MODE_ENABLE=0 and esp_pm_configure() runs with light_sleep_enable = false (DFS still scales the CPU frequency, which is free) while the logic task never requests an audio suspend, so the I2S channel stays up for the whole flight.` | Nothing at run time; states exactly the flown build's behaviour (verified below). |
| main/config.h:1051 | `#ifndef SLEEP_MODE_ENABLE` | Fallback guard around the default; preprocessor, all builds | Flown build: the macro is already defined to 0 by the compile definition from CMakeLists.txt:128, so this guard is FALSE and the fallback is skipped. |
| main/config.h:1052 | `#define SLEEP_MODE_ENABLE 1           /* 1 = allow light-sleep in GROUND/CRUISE */` | Inside the `#ifndef`; the default when nothing forwards the switch | Default sleep-ON; does NOT take effect in the flown build (guard false, see line above). Default builds that pass no `-D` get 1. |

## `#if SLEEP_MODE_ENABLE` blocks — do they run in the flown build?

`git grep -n -E "#if(n?def)? .*SLEEP" pre-nihil -- main/` finds exactly two preprocessor
gates, both analysed here; the remaining hits are the plain uses (lines 1367, 1376) and
comments.

1. **main/app_main.c:1172-1174** — `#if !SLEEP_MODE_ENABLE` / `sleep_allowed = false;` /
   `#endif`, inside `logic_task()`. **RUNS in the flown build** (macro = 0, so
   `!SLEEP_MODE_ENABLE` is true): every logic tick forces `sleep_allowed = false`, which
   makes the resume edge (line 1191) and the suspend edge (line 1270) unreachable, and also
   pins the decision cadence to 20 ms instead of `POLL_MS_CRUISE` (500 ms, config.h:493) at
   line 1349.
2. **main/config.h:1051-1053** — `#ifndef SLEEP_MODE_ENABLE` / `#define SLEEP_MODE_ENABLE 1`
   / `#endif`. **Does NOT take effect in the flown build**: CMakeLists.txt:127-128 defines
   the macro to 0 on the compiler command line, so the `#ifndef` guard fails and the
   fallback `#define ... 1` is skipped. The macro is 0 for every use below it.

Non-gate uses in the flown build: app_main.c:1367
`.light_sleep_enable = (SLEEP_MODE_ENABLE != 0)` evaluates **false** (SoC light-sleep off),
and app_main.c:1376 prints `OFF (SLEEP_MODE_ENABLE=0)`.

## Plain answers

### With sleep off (the flown build), do the I2S clocks ever stop while the box is running? When?

**No — once started at boot they run until power-off.** The channel is enabled exactly once,
by `ESP_ERROR_CHECK(i2s_channel_enable(s_tx));` at main/audio.c:447 inside `audio_init()`,
which the boot path calls once at main/app_main.c:1524 (before the tasks spawn,
app_main.c:1884-1889). After that, the firmware's only `i2s_channel_disable` —
main/audio.c:1133 — runs only under `if (suspend_req && s_running)` (main/audio.c:1132),
and `suspend_req` (main/audio.c:1130) is `s_suspend_req && !s_alert_req &&
!s_alert_playing`. `s_suspend_req` has exactly one setter, `audio_suspend()`
(main/audio.c:863), whose only caller is main/app_main.c:1271, guarded by
`if (sleep_allowed && !sleep_allowed_prev)` (main/app_main.c:1270). In the flown build
`sleep_allowed` is forced false every tick by the `#if !SLEEP_MODE_ENABLE` block
(main/app_main.c:1172-1174), `sleep_allowed_prev` starts false (main/app_main.c:850) and is
only ever assigned `sleep_allowed` (main/app_main.c:1273) — so neither edge can ever fire,
`s_suspend_req` stays false, the channel is never disabled, and the re-enable branch
(main/audio.c:1171-1183) is never needed. Independently, the SoC never light-sleeps either:
`.light_sleep_enable = (SLEEP_MODE_ENABLE != 0)` is false (main/app_main.c:1367), so PM
cannot gate the bit clock behind the firmware's back. The only clocks-off window in the
whole flight is boot, before audio.c:447. The DAC's ">1 s of low clocks = power-down"
condition therefore never arises while the box is running.

### Between sounds, does the firmware write zeros, write nothing, or stop the channel?

**It writes zeros — continuously; it never stops the channel and never goes quiet on the
wire.** Every pass of the render loop builds a full 128-sample frame (main/audio.c:1332-1441)
and pushes it to the DMA (main/audio.c:1453-1489) whether or not anything is sounding. With
the tone inactive and no clip mid-word, `target_gain = 0.0f` (main/audio.c:1313-1316) and
`s_gain_cur = slew_limit(s_gain_cur, target_gain, s_gain_step)` (main/audio.c:1338) walks
the tone to silence over GAIN_RAMP_MS = 40 ms (main/config.h:604), so the frame is
near-zero and then exactly zero; the write still happens every pass. The channel is never
stopped between sounds — the only disable (main/audio.c:1133) is unreachable in the flown
build (see above) — and the suspended-idle early-out `if (!s_running) { vTaskDelay(...);
continue; }` (main/audio.c:1304-1307) is likewise never taken. As a backstop,
`chan_cfg.auto_clear = true` (main/audio.c:386) makes the driver substitute zeros on any
underrun instead of re-clocking stale samples (comment lines 380-385). So BCK/LRCK and the
DAC see an unbroken stream of (mostly zero) samples for the whole flight.

### How long is the gap from the moment a callout is queued to its first non-zero sample reaching i2s_channel_write?

**The path and its bounds are determinable from the code; the exact wall-clock number is
not determinable from the code alone** (it depends on the clip's PCM data and the DMA
state). The path: `audio_request_callout()` (main/audio.c:568-611) posts the id with
`xQueueSend(q_callouts, &id, 0)` (line 577, drop-oldest eviction on overflow, lines 599-610).
The audio task picks it up only when no clip is playing —
`} else if (s_clip_pcm == NULL && q_callouts && xQueueReceive(q_callouts, &id, 0) == pdTRUE)`
(main/audio.c:1214-1215) — checked once per loop pass, non-blocking. Passes are paced by the
blocking frame write: 128 samples at 16 kHz (main/config.h:500-501,
`i2s_channel_write(..., 100)` at main/audio.c:1459-1460), i.e. ~8 ms of audio per pass.
So with the engine idle the gap is **at most one pass (~8 ms) plus task scheduling**: the id
is dequeued, `start_clip(callout_clip(id))` arms it (main/audio.c:1233-1234), the same
pass's sample loop reads the clip from position 0 (`voice = (float)s_clip_pcm[s_clip_pos]
/ 32768.0f;`, main/audio.c:1352-1353) and the same pass's write carries it. Three
wrinkles keep the exact figure out of the code's reach: (a) if another clip is mid-word the
callout waits in the queue until that clip ends — clip lengths are data, though the code
puts them at "roughly half a second to a second each" (main/audio.c:584-585) — then one
pass more; (b) the clip's first sample may itself be zero, so the first *non-zero* sample
can be a few samples in — data-dependent; (c) the newest-altitude-wins skip
(main/audio.c:1226-1232) can replace a stale altitude with a newer one before it plays, and
a callout requested while the channel is suspended is drained and discarded
(main/audio.c:1208-1213) — a path the flown build never reaches, since it never suspends.
Note also that a sample handed to `i2s_channel_write` is not at the DAC pins at that
instant: the DMA holds ~90 ms of audio ahead of the write call (main/audio.h:204).

### Bottom line for the silent-approach question

In the flown v1.65 image the I2S clocks start at boot (main/audio.c:447) and never stop;
the feed never pauses; nothing between sounds can swallow the start of a callout. The only
code paths that stop the clocks — `audio_suspend()` (main/audio.c:857-864) and the
`i2s_channel_disable` at main/audio.c:1133 — are gated behind `SLEEP_MODE_ENABLE`, which
the flown build set to 0, and both policy edges that would set the request are dead with
it. A swallowed callout start, if it happened in flight, is therefore not explained by the
firmware stopping the I2S clocks.