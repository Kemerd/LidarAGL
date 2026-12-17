# LidarAGL Web Emulator

A browser test bench for the LidarAGL altitude logic. Drag a simulated aircraft
up and down an altitude tape and watch/hear the **real firmware** fire its
callouts, drive the presence tone, and walk its state machine — **no ESP32, no
SF30 sensor, no flashing required.**

The trick: the firmware already isolates its safety-critical logic
(`state_machine.c`, `audio_math.c`, `sensor_profile.c`) from the ESP-IDF
hardware, with a host build that compiles those modules with plain `gcc`. This
emulator compiles the **same C files to WebAssembly** via Emscripten and drives
them from a canvas UI. So a green run here is evidence the *firmware logic
itself* is correct — not a JavaScript re-implementation that could drift.

```
emulator/
  index.html      # canvas UI (Apple-HIG minimal)
  sim.js          # WASM glue, render loop, WebAudio
  sim_glue.c      # tiny flat-ABI shim over the firmware's sm_* + audio_math
  build_wasm.ps1  # emcc build (PowerShell)
  build_wasm.sh   # emcc build (bash/WSL)
  run_emulator.bat # one-click build + serve from the repo root
  dist/           # build output: lidar_sim.js + lidar_sim.wasm (gitignored)
```

## Prerequisites

- **Emscripten SDK** (`emcc`). One-time install:

  ```powershell
  git clone https://github.com/emscripten-core/emsdk.git L:\Dev\emsdk
  cd L:\Dev\emsdk
  ./emsdk install latest
  ./emsdk activate latest
  ```

  The build scripts auto-source `L:\Dev\emsdk\emsdk_env.ps1` if `emcc` isn't
  already on your PATH, so you don't have to activate it in every shell.

- **Python 3** (only to serve files over http for local testing).

## Build

From the `emulator/` directory, after any change to the C logic or the shim:

```powershell
cd L:\Dev\LidarAGL\emulator
./build_wasm.ps1            # or, in bash/WSL:  ./build_wasm.sh
```

This produces `emulator/dist/lidar_sim.js` and `emulator/dist/lidar_sim.wasm`.

## Run

WASM and the voice clips must be served over http (not `file://`). Serve from the
**repo root** so both `emulator/` and `firmware/esp32s3_lidaragl/assets/` are reachable:

```powershell
cd L:\Dev\LidarAGL
python -m http.server 8000
```

Open <http://localhost:8000/emulator/index.html>, click **Start audio** (or just
start dragging), and fly.

## Package for the web (product demo)

`package_demo.ps1` bundles the emulator into a self-contained static site:
`emulator/package/` (plus `lidaragl-demo.zip`), with the firmware's own voice
clips (`assets/clips/*.pcm`) copied in and `sim.js`'s audio path retargeted to
the bundle. Upload the folder
contents to any static host — all paths are relative, so it works at any URL
depth. It must be served over http(s) (WASM won't load from `file://`).

```powershell
cd L:\Dev\LidarAGL\emulator
./package_demo.ps1          # add -NoZip to skip the zip
```

The demo opens with the showcase features already on — sink-rate blips, the
200 ft gear-check and the positive-rate callout — so a first visit hears the
full product without touching the config menu. (The hardware ships with those
OFF; the in-sim config menu can switch them off to match.)

## What to try

The fastest demo: hit **Fly approach · 85 kt ILS**. It auto-flies a scripted,
physics-real approach — a constant-speed 85 kt run down a standard **3° ILS
glideslope** (≈7.5 ft/s, ~450 ft/min sink) from just above CRUISE, then an
**exponential flare** that bleeds the sink off to a soft touchdown. The numbers
move themselves; the firmware still makes every callout/tone/flare-fade decision,
so you hear its **natural landing cadence** hands-free. Tap again (or grab the
aircraft) to cancel and take over.

To hand-fly it instead: with **SF30/C** selected, drag the aircraft from the
ground up past the dashed **ARM** line to cruise, then back down:

- **Silent climb-out** — no callouts on the way up.
- **Descent ladder** — on the way down you hear `300, 200, 100, 50, 40, 30, 20,
  10`, each once, in order.
- **Presence tone** — silent above 100 ft; below it the tone fades in and its
  **pitch rises** toward the ground (600 → 1400 Hz), louder by 50 ft. A small 2nd
  harmonic + a mix-bus low-pass warm the tone so it cues rather than grates.
- **Hysteresis** — jitter around 50 ft after it fires and it won't re-fire; you
  must climb ~20 ft above it to re-arm (go-around).
- **Profile switch** — pick **SF30/D** and the tape gains 600/500/400 ticks, the
  cruise line jumps up, and a high descent fires those extra callouts. The
  SF30/C never does — proof the real per-profile C table is in charge.
- **Config menu** — **Calibrate** opens the instant sheet: audio mode, the
  start-altitude cap, and the **Volume adjustment** trim (0 dB → −6 dB) that lowers
  the tone *and* voice together. Drag the volume slider to audition each level by
  ear as *"tone .. number .. tone"*, exactly the firmware's LEVEL 3 preview.
- **Simulate config button** — re-enacts the box's hold-at-boot menu on **one
  button**: *tap* cycles the current option, *double-tap* confirms and advances
  (mode → start-alt → volume), playing the same spoken prompts and preview tones
  the firmware would. The level order and timing match `run_config_menu()`.
- **Voice clarity** — when callouts are enabled the presence tone sits a steady
  **−1 dB** lower so the numbers read clearer, and ducks with a **sidechain
  compressor** that follows the voice's actual loudness (so the tone eases down
  *with* each word instead of clipping its leading edge) — both mirrored from
  `audio.c` (the emulator runs the same one-pole follower over each clip).
- **Taxi-back disarm** — sit on the ground for **30 s** and the box disarms as if
  rebooted; the next takeoff is silent until you climb back through **ARM** (a
  quick touch-and-go inside the window keeps the callouts armed).

Every number you hear and every state you see comes from the compiled
`sm_step()` / `audio_math` — the firmware brain, running in your browser.

## Notes

- `callouts.c` is intentionally **not** compiled into the WASM: its only pure
  piece shares a translation unit with embedded-binary (`_binary_*_pcm`) symbols
  that don't exist outside the firmware build. The emulator doesn't need it:
  sim.js maps each height to the same clip name (`50` -> `fifty.pcm`).
- No existing firmware source is modified; the `emulator/` directory is invisible
  to the ESP-IDF build (`firmware/esp32s3_lidaragl/main/CMakeLists.txt` uses an explicit source list).
- The callout lead and the D-069 plan read a sink rate. The box takes it from its range filter; the emulator takes
  the height's rate over the last 0.1 s (`LEAD_RATE_WINDOW_S` in `sim.js`, 4 of the box's descent polls). A
  frame-to-frame difference spikes when the screen draws faster than the pointer reports (120-240 Hz displays), and
  the plan then skipped every rung but the lowest on a steady hand-flown dive.
- Every word is the firmware's own clip from `firmware/esp32s3_lidaragl/assets/clips/` (16 kHz mono 16-bit,
  trimmed by `tools/wav_to_pcm.py` from the `original_audio/` masters). So each word starts and ends where the
  box's does, and the D-069 voice plan plans with the box's word lengths. The masters carry silence (0.35 s before
  "forty"), which made the plan skip rungs the box speaks.
- The demo cache-busts itself with a `?v=` query on `sim.js`, the
  `dist/lidar_sim.js` import, and the `.wasm` fetch. When shipping a changed
  build, bump the version in all three spots (one in `index.html`, two in
  `sim.js` — they're cross-referenced in comments).
