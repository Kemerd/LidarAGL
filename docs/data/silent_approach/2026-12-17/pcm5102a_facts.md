# PCM5102A datasheet facts: clock loss, muting and power faults

What it is: every statement in the TI PCM5102A datasheet (SLAS859C, REF-005) about what the
DAC does when its clocks stop, glitch or come back; how it mutes and unmutes (XSMT soft mute,
auto-mute on zero data, clock-halt detection); its power-up and under-voltage behaviour; and
how long each of these takes. One row per statement; quotes are copied exactly from the
extracted PDF text (only broken line wraps and column splits joined, no rewording, numbers
and timings verbatim). Page = the page number printed on the datasheet page; for the
datasheet body (pages 1-35) that equals the PDF page number (PDF index + 1).

Command run (extract the PDF's text page by page with pypdf, UTF-8 safe, keeping page numbers):

    python -I -c "import sys; sys.stdout.reconfigure(encoding='utf-8', errors='replace'); from pypdf import PdfReader; r = PdfReader('docs/datasheets/pcm5102a.pdf'); [print(f'===== PDF PAGE {i+1} ====='); print(p.extract_text() or '') for i, p in enumerate(r.pages)]"

Date: 2026-12-17
State: CURRENT

REF-005: TI PCM5102A datasheet, docs/datasheets/pcm5102a.pdf

## Facts

| Topic | What the datasheet says (exact quote, at most 40 words) | Page |
|---|---|---|
| Overview: two-level mute on clock error or power failure | "Powersense undervoltage protection utilizes a two-level mute system. Upon clock error or system power failure, the device digitally attenuates the data (or last known good data) and then mutes the analog circuit." | 14 |
| Features: intelligent muting system | "Intelligent Muting System; Soft Up or Down Ramp and Analog Mute For 120-dB Mute SNR" | 1 |
| Features: clock error and undervoltage protection | "Intelligent clock error and PowerSense undervoltage protection utilizes a two-level mute system for pop-free performance." | 1 |
| Features: automatic power-save mode | "Automatic Power-Save Mode When LRCK And BCK Are Deactivated" | 1 |
| Overview: clock jitter tolerance | "The PCM510xA devices use the latest generation of TI's advanced segment-DAC architecture to achieve excellent dynamic performance and improved tolerance to clock jitter." | 1 |
| Overview: data formats and sample rates | "The PCM510xA devices accept industry-standard audio data formats with 16- to 32-bit data. Sample rates up to 384 kHz are supported." | 14 |
| Clock error: switch to internal oscillator, attenuate last known data | "When clock error is detected on the incoming data clock, the PCM510xA devices switch to an internal oscillator, and continue to the drive the output, while attenuating the data from the last known value." | 28 |
| Clock error: outputs hard muted to ground | "Once this process is complete, the PCM510xA outputs are hard muted to ground." | 28 |
| Clock error: LRCK vs system clock drift > ±5 SCK | "If the relationship between LRCK and system clock changes more than ±5 SCK, internal operation (using an onchip oscillator) is initialized within one sample period" | 15 |
| Clock error: LRCK vs system clock, output state until resync | "…and analog outputs are forced to the bipolar zero level until resynchronization between LRCK and system clock is completed." | 15 |
| Clock error: LRCK vs BCK invalid > 4 LRCK periods | "If the relationship between LRCK and BCK are invalid more than 4 LRCK periods, internal operation (using an onchip oscillator) is initialized within one sample period" | 15 |
| Clock error: LRCK vs BCK, output state until resync | "…and analog outputs are forced to the bipolar zero level until resynchronization between LRCK and BCK is completed." | 15 |
| Clock halt or clock error: automatic standby | "When a clock error (SCK, BCK, and LRCK) or clock halt is detected, the PCM510xA device automatically enters standby mode. The DAC and line driver are also powered down." | 33 |
| Clock halt: BCK and LRCK low > 1 second: powerdown | "When BCK and LRCK remain at a low level for more than 1 second, the PCM510xA device automatically enters powerdown mode. Power-down mode disables the negative charge pump and bias/reference circuit, in addition to those disabled in standby mode." | 33 |
| Clocks return: automatic powerup sequence | "When expected audio clocks (SCK, BCK, LRCK) are applied to the PCM510xA device, or if BCK and LRCK start correctly while SCK remains at ground level for 16 successive LRCK periods, the device starts its powerup sequence automatically." | 33 |
| clock loss | not in the datasheet: searched "clock loss" (0 hits); the datasheet's words are "clock halt" (pages 14, 33) and "clock error" (pages 1, 14, 28, 33) | 14, 28, 33 |
| XSMT pin function | "XSMT 17 I Soft mute control (1): Soft mute (Low) / soft un-mute (High)" | 5 |
| XSMT soft mute: ramp start | "When the XSMT pin is shifted from high to low (3.3 V to 0 V), a soft digital attenuation ramp begins. –1-dB attenuation is then applied every sample time from 0 dBFS to –∞." | 16 |
| XSMT soft mute: ramp duration | "The soft attenuation ramp takes 104 samples." | 16 |
| XSMT soft un-mute | "When the XSMT pin is shifted from low to high (0 V to 3.3 V), a soft digital "un-mute" is started. 1-dB gain steps are applied every sample time from –∞ to 0 dBFS. The un-mute takes 104 samples." | 16 |
| XSMT edge rates | "The PCM510xA requires tr and tf times of less than 20ns." | 16 |
| XSMT rise/fall time spec (section 8.7) | "tr Rise time 20 ns tf Fall time 20 ns" | 11 |
| Zero data detect: full analog mute | "The PCM510xA has a zero-data detect function. When the device detects continuous zero data, it enters a full analog mute condition." | 16 |
| Zero data detect: count and timing | "The PCM510xA counts zero data over 1024 LRCKs (21ms @ 48kHz) before setting analog mute." | 16 |
| Zero data detect: default needs both channels | "In Hardware mode, the device uses default values. By default, Both L-ch and R-ch have to be zero data for zero data detection to begin the muting process etc." | 16 |
| Auto-mute (auto mute) on power loss | "The PCM510xA devices have two auto-mute functions to mute the device upon power loss (intentional or unintentional)." | 28 |
| XSMT pulled low: attenuate to 0, then hard analog mute | "When the XSMT pin is pulled low, the incoming PCM data is attenuated to 0, closely followed by a hard analog mute. This process takes 150 sample times (ts) + 0.2 ms." | 28 |
| Mute time vs sampling frequency | "Because this mute time is mainly dominated by the sampling frequency, systems sampling at 192 kHz will mute much faster than a 48-kHz system." | 28 |
| Pop on power down | "Under certain conditions, the PCM510xA devices can exhibit some pop on power down. Pops are caused by a device not having enough time to detect power loss and start the muting process." | 28 |
| Planned shutdown step 1 | "Assert XSMT low 150 tS + 0.2 ms before power is removed." | 28 |
| Planned shutdown step 2 | "Stop I2S clocks (SCK, BCK, LRCK) 3 ms before powerdown as shown in Figure 37." | 29 |
| Unplanned shutdown: XSMT watches the system rail | "The XSMT Pin can take advantage of such a feature to measure the pre-regulated output from the system SMPS to mute the output before the entire SMPS discharges." | 29 |
| XSMT tied to AVDD when unused | "In systems where XSMT is not required, it can be directly connected to AVDD." | 16 |
| SNR with analog mute | "EIAJ, A-weighted, fS = 48 kHz 113 123 Signal to noise ratio with analog mute (3) (4)" | 8 |
| Analog mute condition (footnote 4) | "(4) Assert XSMT or both L-ch and R-ch PCM data are Bipolar Zero." | 8 |
| depop | not in the datasheet: searched "depop" (0 hits); "pop" appears in "pop-free performance" (page 1) and "pop on power down" (page 28) | 1, 28 |
| error detection | not in the datasheet: searched "error detection" (0 hits); the datasheet says "Clock Halt Detection" (pages 14, 33) and "zero-data detect" (page 16) | 14, 16, 33 |
| Power-on reset, DVDD = 3.3 V | "The PCM510xA includes a power-on reset function shown in Figure 41. With VDD > 2.8 V, the power-on reset function is enabled. After the initialization period, the PCM510xA is set to its default reset state." | 32 |
| Power-on reset: analog output ramp | "Analog output will begin ramping after valid data has been passing through the device for the given group delay given by the digital interpolation filter selected." | 32 |
| Power-on reset, DVDD = 1.8 V | "With AVDD greater than approximately 2.8 V, CPVDD greater than approximately 2.8 V, and DVDD greater than approximately 1.5 V, the power-on reset function is enabled." | 32 |
| Power-on reset timing (Figure 41) | "Internal Reset 4 ms" | 32 |
| UVP mode entry: XSMT 1 to 0 over 6 ms or more (under voltage) | "If the XSMT pin makes a transition from "1" to "0" over 6 ms or more, the device switches into external under-voltage protection mode. This mode uses two trigger levels:" | 30 |
| UVP soft-mute trigger level | "When the XSMT pin level reaches 2 V, soft mute process begins." | 30 |
| UVP analog-mute trigger level | "When the XSMT pin level reaches 1.2 V, analog mute engages, regardless of digital audio level, and analog shutdown begins. (DAC and related circuitry powers down)." | 30 |
| XSMT fast 1 to 0 = digital mute request | "If XSMT is moved from "1" to "0" in 20 ns or less, then the device will interpret it as a digital controlled request to mute. It will perform a soft mute, then move to standby." | 30 |
| UVP needs DVDD = 3.3 V | "External Power Sense Undervoltage Protection Mode is supported only when DVDD = 3.3 V." | 30 |
| UVP monitors a system voltage via divider | "The XSMT pin can also be used to monitor a system voltage, such as the 24-VDC LCD TV backlight, or 12-VDC system supply using a voltage divider created with two resistors." | 30 |
| XSMT input voltage range | "The XSMT input pin voltage range is from –0.3 V to DVDD+0.3 V. The ratio of external resistors must produce a voltage within this input range." | 30 |
| UVP thresholds vary device to device | "The trigger voltage values for the soft mute and hard mute are shown in Table 13. The range of values will vary from device to device, but typical thresholds are shown." | 31 |
| UVP trigger thresholds (Table 13, MIN TYP MAX) | "Soft Mute Threshold 2.0 V 2.2 V 0.9×DVDD Hard Mute Threshold 0.1×DVDD 0.9 V 1.2 V" | 31 |
| XSMT nominal 3.3 V from a higher rail | "XSMT should be set up to nominally be 3.3 V along with DVDD, but derived from a higher system power supply rail." | 31 |
| Example: 12-V rail monitoring to mute early | "Power rail monitoring from the system 12-V rail to mute early on system power loss" | 26 |
| AVDD | "AVDD Analog voltage supply; must be 3.3 V. This powers all analog circuitry that the DAC runs on." | 28 |
| DVDD | "DVDD Digital voltage supply. This is used as the I/O voltage control and the input to the onchip LDO." | 28 |
| CPVDD | "CPVDD Charge Pump Voltage Supply - must be 3.3 V" | 28 |
| LDOO | "Output from the onchip LDO. Should be used with a 0.1-µF decoupling cap. Can be driven (used as power input) with a 1.8-V supply to bypass the onchip LDO for lower power consumption." | 28 |
| Power Supply Requirements (section 8.5) | "AVDD Analog supply voltage 3 3.3 3.6 VDC CPVDD Charge-pump supply voltage 3 3.3 3.6 DVDD Digital supply voltage Target DVDD = 3.3 V 3 3.3 3.6 VDC" | 9 |
| Absolute maximum supply voltage (section 8.1, MIN MAX) | "AVDD, CPVDD, DVDD –0.3 3.9" | 6 |
| Standby / power-down supply current (section 8.5) | "IDD DVDD supply current at 3.3 V (7) Standby 0.5 0.8 mA (7) Power Down Mode" | 9 |
| Power-save modes | "The PCM510xA devices offer two power-save modes: standby and power-down." | 33 |
| Digital core supply | "The internal digital core of the PCM510xA devices run from a 1.8-V supply. This can be generated by the internal LDO, or by an external 1.8-V supply." | 33 |
| Serial interface pins | "The audio interface port is a 3-wire serial port with the signals LRCK, BCK, and DIN." | 14 |
| BCK (bit clock) | "BCK is the serial audio bit clock, used to clock the serial data present on DIN into the serial shift register of the audio interface. Serial data is clocked into the PCM510xA on the rising edge of BCK." | 14 |
| LRCK (word clock) | "LRCK is the serial audio left/right word clock. LRCK polarity for left/right is given by the format selected." | 14 |
| LRCK and system clock synchronization | "The PCM510xA requires the synchronization of LRCK and system clock, but does not need a specific phase relation between LRCK and system clock." | 15 |
| Internal PLL | "The device has an internal PLL that is used to take either SCK or BCK and create the higher rate clocks required by the interpolating processor and the DAC clock." | 24 |
| PLL: with or without external SCK | "This allows the device to operate with or without an external SCK." | 24 |
| System clock required, up to 50 MHz | "The PCM510xA requires a system clock to operate the digital interpolation filters and advanced segment DAC modulators. The system clock is applied at the SCK input and supports up to 50 MHz." | 24 |
| System-clock detection | "The PCM510xA system-clock detection circuit automatically senses the system-clock frequency." | 24 |
| Sampling-frequency bands with ±4% tolerance | "Common audio sampling frequencies in the bands of 8 kHz, 16 kHz, (32 kHz - 44.1 kHz - 48 kHz), (88.2kHz - 96kHz), (176.4 kHz - 192 kHz), and 384 kHz with ±4% tolerance are supported." | 24 |
| Rate grouping (double rate / single rate) | "Values in the parentheses are grouped when detected, e.g. 88.2kHZ and 96kHz are detected as "double rate," 32kHz, 44.1kHz and 48kHz will be detected as "single rate"." | 24 |
| Sampling frequency detector sets the clocks | "The sampling frequency detector sets the clock for the digital filter, Delta Sigma Modulator (DSM) and the Negative Charge Pump (NCP) automatically." | 24 |
| PLL disabled by external SCK | "The internal PLL is disabled as soon as an external SCK is supplied." | 25 |
| PLL starts from BCK when SCK at ground (power up) | "…if BCK and LRCK start correctly while SCK remains at ground level for 16 successive LRCK periods, then the internal PLL starts, automatically generating an internal SCK from the BCK reference." | 25 |
| PLL supplies SCK at powerup if no external SCK | "the internal PLL of a PCM510xA device supplies a SCK if an external SCK is not present at powerup." | 25 |
| SCK source quality | "Figure 1 shows the timing requirements for the system clock input. For optimal performance, use a clock source with low phase jitter and noise." | 11 |
| SCK pulse cycle time tSCY (section 8.6, ns) | "tSCY System clock pulse cycle time 20 1000 ns" | 11 |
| SCK pulse width tSCKH (section 8.6, ns MAX) | "tSCKH System clock pulse width, High DVDD = 1.8 V 8 DVDD = 3.3 V 9" | 11 |
| Pin functions BCK / LRCK / SCK | "BCK 13 I Audio data bit clock input (1) LRCK 15 I Audio data word clock input (1) SCK 12 I System clock input (1)" | 5 |
| Failsafe digital inputs | "(1) Failsafe LVCMOS Schmitt trigger input" | 5 |
| System clock multiples (fSCK) | "System clock multiples (fSCK): 64, 128, 192, 256, 384, 512, 768, 1024, 1152, 1536, 2048, 3072 Up to 50 MHz" | 4 |
| PLL BCK rates (Table 11) | "Table 11. BCK Rates (MHz) by LRCK Sample Rate for PCM510xA PLL Operation" | 25 |
| lock (PLL lock) | not in the datasheet: searched "lock" as a word (0 hits; every hit is part of "blocking", page 1); no statement about PLL lock or loss of lock | 1 |
| FMT pin | "FMT 16 I Audio format selection : I2S (Low) / Left-justified (High)" | 5 |
| FMT format selection | "Data formats are selected using the FMT (pin 16), Low for I2S, and High for Left-justified. All formats require binary twos-complement, MSB-first audio data; up to 32-bit audio data is accepted." | 15 |
| Audio format (section 9.4.1.3) | "Audio format is selected by the FMT pin. See Pin Configuration and Functions." | 25 |
| FLT pin | "FLT 11 I Filter select : Normal latency (Low) / Low latency (High)" | 5 |
| FLT filter select | "Users can select which filter to use by using the FLT pin (pin 11)." | 17 |
| FLT interpolation modes (section 9.4.1.1) | "Interpolation-filter options are controlled by the FLT pin. See Table 3." | 25 |
| DEMP pin | "DEMP 10 I De-emphasis control for 44.1-kHz sampling rate (1): Off (Low) / On (High)" | 5 |
| DEMP de-emphasis (section 9.4.1.2) | "De-emphasis control for 44.1-kHz fS is controlled by the DEMP pin." | 25 |
| Sampling frequency (section 8.5) | "fS (1) Sampling frequency 8 384 kHz" | 7 |
| Sampling frequency range (page 4) | "Sampling frequency 8 kHz to 384 kHz" | 4 |