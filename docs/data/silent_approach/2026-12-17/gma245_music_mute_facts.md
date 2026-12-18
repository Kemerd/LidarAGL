# GMA 245 manual facts: every statement about when the music input is muted or not heard

What it is: every statement in Garmin's GMA 245/245R Installation Manual (190-01879-11 Rev 14) about
when the music inputs are muted, ducked, attenuated or isolated, or not heard — the Alerts Mute Music
option, the Music In Isolation option, the intercom isolation modes, MUTE ON COM TX, the volume
settings, the music input pins and wiring, mono/stereo channel loss, Bluetooth music loss, failsafe
routing, and the GMA 240 retrofit remapping of the old external mute/iso inputs. One row per
statement; quotes are copied exactly from the extracted PDF text (only broken line wraps, column
splits and spacing artifacts like "V olume" joined or fixed, no rewording; an ellipsis marks words
cut from a longer sentence). Page = the page number printed on the manual page (e.g. "2-10");
for the body, printed page 1-1 is PDF page 13, 2-x is PDF 18+x, 3-x is PDF 36+x, 4-x is PDF 57+x,
A-x is PDF 69+x, C-x is PDF 77+x.

Command run (extract the PDF's text page by page with pypdf, UTF-8 safe, keeping page numbers):

    python -I -c "import sys; sys.stdout.reconfigure(encoding='utf-8', errors='replace'); from pypdf import PdfReader; r = PdfReader('.tmp/gma245_install.pdf'); [print(f'===== PDFPAGE {i+1} ====='); print(p.extract_text() or '') for i, p in enumerate(r.pages)]"

    (pypdf 7.0.1; 86 pages; Figure A-1 callouts read with extract_text(extraction_mode='layout').)

Date: 2026-12-17
State: CURRENT

REF-010: Garmin GMA 245/245R Installation Manual 190-01879-11 Rev 14

## Table 1 — manual statements

| Topic | What the manual says (exact quote, at most 40 words) | Page |
|---|---|---|
| Music inputs | "The GMA 245 has 2 music inputs in addition to the Bluetooth, NAV, COM, and ICS selections." | 1-1 |
| Music via Bluetooth | "the GMA 245 uses Bluetooth for listening to music and making phone calls, or sending headset audio to a VIRB® XE, and a 10 Watt USB charge port for phones and tablets" | 1-1 |
| Failsafe routing | "A fail-safe circuit connects the pilot's headset and microphone directly to COM 1 and a fail-safe warning audio input in the event that power is interrupted or the unit is turned off." | 1-1 |
| Configurable without PC | "The GMA 245 is easily configurable without an external PC connection." | 1-1 |
| GMA 245R control integration | "The GMA 245R provides audio system capabilities to a Garmin avionics system such as the G3X Touch™ (which provides control integration for the GMA 245R)." | 1-1 |
| Features: music and alert inputs | "2 Music Inputs • 4 Alert Inputs (unswitched)" | 1-2 |
| Features: Bluetooth not shared with music | "Bluetooth (not shared with Music 1 or Music 2)" | 1-2 |
| Alert inputs volume | "Alert (unswitched) inputs: 4 (each with configurable volume)" | 1-3 |
| Input isolation (electrical) | "Input isolation: 60 dB minimum" | 1-3 |
| Intercom isolation modes | "Intercom isolation modes: 3 - Pilot, Crew, and All" | 1-4 |
| Music volume controls | "Volume controls: 4 (Pilot ICS, Pilot Music, Copilot/Passenger ICS, Copilot/Passenger Music)" | 1-4 |
| Music bandwidth | "3dB Frequency Response Bandwidth: 20 Hz to 20 kHz for Music" | 1-4 |
| Headphone outputs stereo | "Output amplifiers: 3 Stereo - Pilot, Copilot, Passengers" | 1-4 |
| Keyed intercom optional | "Note that keyed intercom is optional. Auto-squelch not available when using keyed ICS." | 1-4 |
| Music functions | "Music inputs (stereo): 2 • Music input impedance: 600 Ω (differential) • Music gain: +24dB @ max. volume" | 1-4 |
| Music input level | "Music input level:<200 mVrms for full power* output @ max music volume knob position (typ.) • 3.0 Vrms max music input level" | 1-4 |
| 3D audio mono note | "3D audio is not available when using a mono headset or in aircraft wired with mono headset jacks." | 2-5 |
| Bluetooth signal attenuated by enclosure | "Do not install the GMA 245R in a metal box or beneath a floor panel, as this will attenuate (decrease) the Bluetooth signal." | 2-8 |
| Configuration/adjustment options: volumes | "Auxiliary 1 Volume • Auxiliary 2 Volume • Auxiliary 3 Volume • Alert 1 Volume • Alert 2 Volume • Alert 3 Volume • Alert 4 Volume • Speaker Volume" | 2-10 |
| Configuration/adjustment options: music options | "Music In Isolation Option (Section 2.9.3) • Alerts Mute Music Option (Section 2.9.4)" | 2-10 |
| MASQ = squelching/muting audio | "MASQ functions to prevent low level noise from being passed to the headset ear speakers, this is known as "squelching" or muting the audio." | 2-10 |
| MASQ level adjustment | "Increasing this setting increases the signal level required to break/open squelch. If needed, adjust the MASQ SQ level so the audio background noise is muted." | 2-10 |
| High Cockpit Noise Option | "Enable to help reduce intercom background noise in very high noise cockpit environments. Disabled by default." | 2-10 |
| Music In Isolation Option | "Enable to allow pilot and copilot to hear selected music when PILOT or CREW isolation mode is active. Disabled by default." | 2-10 |
| Alerts Mute Music Option | "Disable this option to prevent music from being muted when alert audio is heard. Enabled by default." | 2-10 |
| DIP 1 keyed ICS gates mic audio | "When set to ON, the intercom system (ICS) will only allow intercom MIC audio to be heard when the corresponding ICS KEY for the MIC position is pressed. When set to ON, auto squelch will NOT be active." | 2-11 |
| DIP 3 MUTE ON COM TX | "When set to ON, the monitored COM radio is muted during mic-selected COM transmission (mic-selected COM is still heard, but not the monitored COM radio)." | 2-11 (245) / 2-12 (245R) |
| DIP 8 CONFIGURATION LOCKOUT | "When set to ON, this prevents use of the GMA 245's config mode UI." | 2-11 |
| DIP 8 lockout with G3X Touch | "When installed in a G3X Touch system, this setting prevents the use of the GMA 245's config mode UI, but it does not prevent an integrated G3X Touch system from configuring the unit." | 2-11 |
| DIP 8 (245R) position instruction | "8 CONFIGURATION LOCKOUT LEAVE SWITCH IN OFF POSITION" | 2-12 |
| Config mode entry | "Enter configuration mode by holding down the COM1 MIC and SPKR keys while turning the unit on." | 2-13 |
| Config mode volume selection | "When in configuration mode, pressing the COM1 MIC key selects volume mode. Press the COM1 MIC key until the desired volume is annunciated, e.g "auxiliary one volume"." | 2-13 |
| Config mode volume cycle (Figure 2-4) | "VOLUMES: PRESSING CYCLES THROUGH VOLUMES (AUX 1, 2, 3; ALERT 1, 2, 3, 4; WIRED TELEPHONE; SPEAKER)." | 2-13 |
| Config mode option annunciation | "When in configuration mode, pressing the SPKR key annunciates the current option, e.g. "Alerts Mute Music Enabled" or "Cockpit High Noise Disabled"." | 2-13 |
| Config mode options cycle (Figure 2-4) | "OPTIONS: PRESSING CYCLES THROUGH OPTIONS (ALERTS MUTE MUSIC, COCKPIT HIGH NOISE, MUSIC DURING ISOLATION)." | 2-13 |
| Config mode option state and toggle | "If the option is enabled, the PILOT key is illuminated and the CREW key flashes (indicating the CREW key can be pushed to disable the option)." | 2-13 |
| Factory reset from config mode | "When in configuration mode, pressing COM1 and AUX keys simultaneously resets the configuration and operating state back to factory defaults." | 2-13 |
| COM ACTIVE OUT inhibits external sources | "This output can be used to connect to other devices to inhibit other devices from playing audio into the GMA while there is COM activity." | 2-14 |
| ICS check: isolation modes via keys | "Set the intercom to the ALL mode [Pilot and Crew LED off.]" | 3-19 |
| ICS check: isolation and volumes | "Check Pilot and Copilot ICS positions for isolation and proper operation of volume controls." | 3-19 |
| Mono headset in stereo jack | "If a monaural headset is used in a stereo jack, the audio panel's right channel output is shorted to ground by the mono headset's plug (the audio panel automatically detects the short and turns off the right channel)." | 3-19 |
| Music system check: mode | "Set GMA to ALL mode with Pilot and Crew keys off." | 3-20 |
| Music system check: selection and volume | "Verify that stereo audio is heard over all headset positions when MUSIC 1 is selected as the music source and MUSIC LED is on. Verify that music volume adjustment is working properly for Pilot and Copilot/Passengers" | 3-20 |
| Bluetooth disable | "Press and hold the TEL key for 5 seconds." … "An audio clip will be heard in the headset that says "Bluetooth Disabled"." | 3-21 |
| Bluetooth re-enables on power cycle | "Once disabled, the GMA 245 Bluetooth function does not remain disabled after powercycling. The GMA 245 Bluetooth function is always enabled following a power cycle." | 3-21 |
| Failsafe warning audio | "Failsafe audio is audio from another device that is heard when the GMA is in failsafe mode (power off or unit failure) and is desired to be heard in addition to the COM audio." | 4-9 |
| Alert audio input pins | "31 J2401 ALERT 1 AUDIO IN HI Alert 1 Audio Input … 15 J2402 ALERT 2 AUDIO IN HI Alert 2 Audio Input … 29 J2401 ALERT 3 AUDIO IN HI Alert 3 Audio Input … 44 J2401 ALERT 4 AUDIO IN HI Alert 4 Audio Input" (Table 4-8) | 4-8 |
| Music input pins | "23 J2402 MUSIC 1 IN LEFT • 24 J2402 MUSIC 1 IN RIGHT • 25 J2402 MUSIC 1 IN LO • 26 J2402 MUSIC 2 IN LEFT • 27 J2402 MUSIC 2 IN RIGHT • 28 J2402 MUSIC 2 IN LO" | 4-4 (Table 4-2) / 4-10 (Table 4-11) |
| Music LO is a differential reference | "The MUSIC LO signals are not the same reference as other ground connections." | 4-10 |
| MUSIC LO tied to ground degrades music | "If the MUSIC LO signal is tied to a ground connection, the music will contain noise, and the audio quality will be degraded." | 4-10 |
| Music 1/2 differential reference | "MUSIC 1 IN LO Differential Reference for Music 1 … MUSIC 2 IN LO Differential Reference for Music 2" (Table 4-11) | 4-10 |
| Mono headset: left channel only | "A true mono headset will work correctly with the GMA 245, but only mono (left channel) audio will be heard, and 3D audio will not be available (even if enabled)." | 4-11 |
| Mono jack: music left channel only | "In aircraft systems that use mono headset jacks, and are wired correctly … only left channel audio for music inputs or headset outputs will be heard." | 4-11 |
| GMA 240 retrofit: external mute/iso inputs | "PILOT ISO MUSIC* IN • MUTE ON COM TX *IN • MASQ INHIBIT *IN • CREW ISO *IN" (GMA 240 signals in Figure A-1, the GMA 240 to GMA 245 retrofit connections) | A-2 |
| GMA 240 retrofit: line pairings | "MUTE ON COM TX *IN" (GMA 240 pin 30) pairs with "COPILOT ICS KEY* IN" (GMA 245 pin 30); "MASQ INHIBIT *IN" (pin 16) with "PILOT ICS KEY* IN" (pin 16); "CREW ISO *IN" (pin 29) with "ALERT 3 AUDIO IN HI" (pin 29) | A-2 |
| GMA 240 retrofit: dead pins | "PILOT ICS KEY* IN" (GMA 240 pin 17) pairs with "NO CONNECT" (GMA 245 pin 17); "BUTTON PRESS TONE ENABLE*" (pin 19) with "NO CONNECT" (pin 19) | A-2 |
| Spare ground not for music | "GROUND 21 SPARE GROUND CAN BE USED FOR ANY GROUND RETURN EXCEPT POWER OR MUSIC. DO NOT USE FOR POWER OR MUSIC GROUND." | C-3 |
| COM ACTIVE OUT as inhibit input | "Inhibit Input of Applicable Audio Source" (note at COM ACTIVE OUT, J2401 pin 24, Figure C-2) | C-2 |
| Music wiring in interconnect drawing | "MUSIC 1 IN LO • MUSIC 1 IN RIGHT • MUSIC1 IN LEFT … MUSIC 2 IN LO • MUSIC 2 IN RIGHT • MUSIC 2 IN LEFT" (Figure C-3) | C-3 |
| Mono audio drawing keeps music pins | "MUSIC 1 IN LO • MUSIC 1 IN RIGHT • MUSIC 1 IN LEFT … MUSIC 2 IN LO • MUSIC 2 IN RIGHT • MUSIC 2 IN LEFT" (Figure C-5) | C-5 |

Notes on Table 1:

- Terms searched in the whole manual with no hits: ducking, soft mute, TAWS, entertainment. The manual
  never uses these words; the only mute statements are the ones quoted above.
- The GMA 245 has no external "mute music" or "iso music" input pin: the GMA 240's PILOT ISO MUSIC,
  MUTE ON COM TX, MASQ INHIBIT and CREW ISO inputs are remapped or left NO CONNECT in Figure A-1,
  and on the GMA 245 the same functions are internal settings (Sections 2.9.3, 2.9.4 and DIP 3).
- Figure A-1 is a drawing; its callouts were read from a layout-mode text extraction. The PILOT ISO
  MUSIC row's landing pins are ambiguous in the extraction (the numbers 3, 13, 1 and 31 merge in the
  text); only the callout label itself is quoted exactly.
- The music volume is a front-panel knob (Pilot Music, Copilot/Passenger Music, page 1-4); the
  config-mode volume cycle covers AUX, ALERT, WIRED TELEPHONE and SPEAKER only, not music.

## Table 2 — settings and conditions that can silence music

| Setting or condition that can silence music | Where it is set (manual section, page) | Default |
|---|---|---|
| Alerts Mute Music option: music is muted whenever alert audio is heard | Config-mode option "Alerts Mute Music" — Section 2.9.4 (page 2-10); checked and toggled in config mode — Section 2.9.6 (page 2-13) | Enabled — "Enabled by default." (Section 2.9.4) |
| PILOT or CREW intercom isolation mode active: music not heard unless Music In Isolation is enabled | Intercom isolation modes "Pilot, Crew, and All" — Section 1.4 (page 1-4); set with PILOT/CREW keys — Section 3.7.3 (page 3-19); "Music In Isolation Option" — Section 2.9.3 (page 2-10) | Music In Isolation: "Disabled by default." (Section 2.9.3) |
| MUTE ON COM TX (DIP switch 3): monitored COM radio muted during mic-selected COM transmission | DIP switch 3 — Table 2-12 (page 2-11) / Table 2-13 (page 2-12), Section 2.9.5 | not stated |
| Music source (MUSIC 1 or MUSIC 2) not selected | MUSIC key selection — Section 3.7.5 (page 3-20) | not stated |
| Music volume knobs (Pilot Music, Copilot/Passenger Music) turned down | Front-panel knobs — Section 1.4 "Volume controls: 4 (Pilot ICS, Pilot Music, Copilot/Passenger ICS, Copilot/Passenger Music)" (page 1-4) | not stated |
| MASQ squelch level mutes low-level and background audio | Config-mode MASQ — Sections 2.9.1, 2.9.6 (pages 2-10, 2-13) | not stated |
| High Cockpit Noise Option (reduces intercom background noise) | Config-mode option — Sections 2.9.2, 2.9.6 (pages 2-10, 2-13) | Disabled — "Disabled by default." (Section 2.9.2) |
| Alert volumes (Alert 1-4) set low | Config-mode volume cycle — Section 2.9 (page 2-10), Section 2.9.6 (page 2-13) | not stated |
| Bluetooth music source disabled (TEL key held 5 s) | Front panel — Section 3.10 (page 3-21) | "always enabled following a power cycle" (Section 3.10 NOTE) |
| Configuration Lockout (DIP switch 8): blocks the config-mode UI where the mute options live | DIP switch 8 — Section 2.9.5 (pages 2-11, 2-12) | GMA 245: not stated; GMA 245R Table 2-13: "LEAVE SWITCH IN OFF POSITION" (Section 2.9.5.2, page 2-12) |
| Factory reset (COM1 + AUX in config mode) returns the options to factory state | Config mode — Section 2.9.6 (page 2-13) | factory defaults (Alerts Mute Music enabled, Music In Isolation disabled, per Sections 2.9.4 and 2.9.3) |
| Mono headset or mono headset jack: only left channel of music heard | Sections 2.4 (page 2-5), 4.6.8 (page 4-11) | not stated ("It is recommended that stereo jacks and stereo headsets be used.", page 2-5) |
| COM ACTIVE OUT (J2401 pin 24) wired to inhibit an external audio source during COM activity | Section 2.9.7 Table 2-14 (page 2-14); Figure C-2 note (page C-2) | not stated |
| Failsafe mode (power off or unit failure): pilot headset routed directly to COM 1 and failsafe warning audio | Section 1.2 (page 1-1); Section 4.6.5 (page 4-9) | not stated |
| MUSIC LO tied to aircraft ground: music noisy, quality degraded (not silenced) | Music input wiring — Section 4.6.6 (page 4-10); Figure C-3 note (page C-3) | not stated |