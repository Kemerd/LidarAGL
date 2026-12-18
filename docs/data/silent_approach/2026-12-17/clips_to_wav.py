# -*- coding: utf-8 -*-
# Card WHY1: the voice clips the flown box can play in the air, as WAV files to listen to, and their lengths.
#   python -I docs/data/silent_approach/2026-12-17/clips_to_wav.py
# The clips are the firmware's own (firmware/esp32s3_lidaragl/assets/clips/*.pcm: 16 kHz mono s16le; the same blobs
# as tag pre-nihil, v1.65 as flown). Writes clips/<name>.wav and clips.csv beside this script.
import csv
import sys
import wave
from pathlib import Path

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
HERE = Path(__file__).resolve().parent
CLIPS = HERE.parents[3] / "firmware" / "esp32s3_lidaragl" / "assets" / "clips"
# Where each clip can sound in v1.65 (pre-nihil main/app_main.c, audio.c, callouts.c)
WHERE = {
    "calibration_error": "the sensor-failure alert (audio.c start_clip(callout_chirp())): in flight when data is stale > 1 s "
                         "and the tone is not active, i.e. on every climb through the sensor's reach; at boot on a "
                         "silent sensor or a calibration error",
    "please_reset_unit_on_the_ground": "boot only, after the calibration-error alert (app_main.c step 6)",
    "positive_rate": "in flight when positive rate is saved ON and a confirmed climb follows a ground boot or 3 s at "
                     "<= 10 ft; also the config menu's level-6 title",
    "check_gear": "with the gear-check rung saved (OFF by default); the config menu's level-5 title",
    "climb_rate": "config menu only (level 7 option)",
    "sink_rate": "config menu only (level 7 option)",
    "one_hundred": "a callout (for comparison)",
}
(HERE / "clips").mkdir(exist_ok=True)
rows = []
for name, where in WHERE.items():
    pcm = (CLIPS / f"{name}.pcm").read_bytes()
    with wave.open(str(HERE / "clips" / f"{name}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(16000)
        w.writeframes(pcm)
    rows.append({"clip": f"{name}.pcm", "seconds": f"{len(pcm) / 32000:.2f}", "where it sounds in v1.65": where})
with open(HERE / "clips.csv", "w", encoding="utf-8", newline="") as f:
    wr = csv.DictWriter(f, fieldnames=list(rows[0]))
    wr.writeheader()
    wr.writerows(rows)
print(f"{len(rows)} clips -> {HERE / 'clips'}")
