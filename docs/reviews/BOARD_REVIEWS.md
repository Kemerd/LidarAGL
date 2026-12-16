# Board reviews

A board is laid out by one person and reviewed by another before it routes. The reviewer renders both faces and asks of every
part: is it in a stage, could it move into one, can a stray group become a stage or go inside one? PASS lets the next stage
start. MOVES lists what the author changes first; the author applies it and the reviewer looks again. A table that changed
after a PASS needs a new row. Add rows with `nihil review add`; never edit the Table or Renders cells by hand.

| Id | Board | Before | Author | Reviewer | Date | Table | Renders | Verdict | Moves |
|---|---|---|---|---|---|---|---|---|---|
| RV-001 | esp32s3_supermini | route | a-7v69ik | pcb-reviewer-h2a | 2026-12-09 | 01e89cb1c46c41a1 | docs/cad_decisions/2026-12-09/esp32s3_supermini/front_place.png@0bf01a4b; docs/cad_decisions/2026-12-09/esp32s3_supermini/back_place.png@dd11e289 | MOVES | 1) Rotate J3/J4/J5/J6 to rot=180 on bottom (fix KiCad B.Cu Y-mirror); shift J6 to (9.00,1.95). 2) Rotate PU2 to rot=270 (fix pin-1 silk_over_copper on H1.4 and match photo). 3) Move UC17 to (11.80,17.20) and UC16 to (10.20,18.20) clear of ESP32-S3 silk. 4) Move PR3/PR4/PR5 to east side under TP1. 5) Move PD1 to (9.00,5.15), swap UR1/UR4 and align UR1..UR4 at y=7.35 rot=270, PR1/PR2 at y=8.75. 6) Rotate CY1 to rot=180 (uncross XTAL_P/N) and nudge UR26 to x=8.10. 7) Rotate UC6 to rot=270 for planar RF pi-match. 8) Rotate LED1/PD4 to rot=270 at y=2.15, R1/PR6 at y=4.70 (restore LOOK-03 polarity signs), move PC7 behind PU2, PC3 to (6.00,13.50), C2 behind U1.4. 9) Rotate PC2 and WSR1 to rot=270. Update stages.json exceptions and NOTES.md USB footprint name. |
| RV-002 | esp32s3_supermini | route | a-7v69ik | pcb-reviewer-h2a | 2026-12-09 | 063626d5ee6d32e7 | docs/cad_decisions/2026-12-09/esp32s3_supermini/front_place.png@83299b45; docs/cad_decisions/2026-12-09/esp32s3_supermini/back_place.png@c2857a6d | PASS |  |
