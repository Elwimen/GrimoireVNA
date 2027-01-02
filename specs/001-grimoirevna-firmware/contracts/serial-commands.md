# Contract: USB Serial Commands (NanoVNA-D compatibility)

**Requirements**: FR-070, FR-071 · **Constitution**: VII · **Research**: R10

## Transport

USB serial, the device `0483:5740` (as NanoVNA-D):
- commands are text lines ending in CR;
- the prompt is `ch> `;
- replies are as NanoVNA-D gives them.

When USB drive mode is open, the serial port does not exist. The shell stays quiet until DONE.

## Command set

GrimoireVNA keeps the user-facing commands of the NanoVNA-D shell inherited from DipStick DT-2.0
test 7, with the same syntax and output.

**Unverified:** which commands each PC application actually sends has not been checked yet. Until
M4 records transcripts and narrows the list, the whole user-facing set below stays enabled.

| Group | Commands | Must be tested by transcript |
|---|---|---|
| Identity | `version`, `info`, `help` | yes |
| Sweep data | `frequencies`, `sweep`, `scan`, `scan_bin`, `data`, `pause`, `resume` | yes |
| Screen | `capture`, `refresh`, `touch`, `release` | yes (screenshot and remote screen) |
| Device | `reset` (including `reset dfu`), `vbat`, `vbat_offset`, `time`, `touchcal`, `touchtest` | `reset dfu` (browser installer), `vbat` |
| Calibration | `cal`, `save`, `recall` | yes, mapped onto calibration files on the SD card |
| Measurement settings | `power`, `bandwidth`, `edelay`, `s21offset`, `port`, `offset`, `smooth`, `threshold`, `tcxo` | as recorded |
| SD card | `sd_list`, `sd_read`, `sd_delete` | as recorded (WebVNA file browser) |
| Display state kept for PC apps | `trace`, `marker`, `transform`, `color` | as recorded. GrimoireVNA has no classic trace screen, so these answer as DT-2.0 does. |
| Configuration | `config`, `saveconfig`, `clearconfig`, `usart_cfg`, `usart`, `dac`, `msg` | as recorded |
| Developer only (debug builds) | `dump`, `stat`, `gain`, `sample`, `test`, `threads`, `i2c`, `si`, `lcd`, `t`, `i`, `b`, `dtlog`, `dtcal`, `dtstack` | no; may be left out of release builds |

GrimoireVNA's own commands get the `gv_` prefix, so they can never clash with a future NanoVNA-D
command. v1 defines none that are required.

| `gv_iq HZ RATE [GAIN]` | What PORT 2 hears around HZ (20 kHz to 869.9 MHz), complex, RATE (96000, halved up to four times) pairs of 16 bits a second, low byte first: answers `iq RATE`, then the pairs until a `q` comes, then `lost MS`. Digits and a line feed in between tune it. RATE 192000: the mixer's own samples instead, real, the LO at HZ. GAIN: the codec's, in half dB, 24 if not said. Not while a module listens. `tools/sdr/bridge.py` hands it on to SDRangel. Added 2027-01-02. |
|---|---|

## Behaviour rules

1. **Same output.** Given the same unit, load and calibration, `frequencies`, `data 0`, `data 1`
   and `scan` print values within SC-002 of NanoVNA-D's.
2. **The screen recovers** (FR-071). After any command that sweeps or changes the sweep, the
   screen the user is reading makes its next sweep with its own range and calibration, without
   any user action. This fixes the problem behind DipStick issue 174.
3. **`reset dfu`** restarts into the ROM DFU bootloader. It is used by the nanovna-dipstick.com
   installer and by WebVNA.
4. **`cal`, `save` and `recall`** work on GrimoireVNA's calibrations on the SD card (FR-009).
   `save n` (n = 0–6, as in NanoVNA-D) writes the current calibration as `GRIMOIRE/CAL/SLOTn.GVC`,
   a `GVC1` record (see [storage-format.md](storage-format.md)); `recall n` loads that file. Without
   a card both answer `no SD card`.
5. **Readings on any screen** (owner, 2027-01-02). A screen that measures nothing (the menu, Settings, the
   module list, help, a module that is not measuring) does not sweep, and PORT 1 is silent. A command that reads
   or sets what is measured (`data`, `sweep`, `scan`, `scan_bin`, `freq`, `power`, `offset`, `cal`, `recall`, `resume`,
   `measure`, `dump`) starts the sweep again for 30 seconds; the first `data` waits for a new sweep.

## Test method (host)

1. In M4, record on a real unit running NanoVNA-D every line sent and received by each of:
   NanoVNA-Saver, NanoVNA-App, WebVNA and the nanovna-dipstick.com installer. Store them in
   `tools/transcripts/<app>-<version>.txt`.
2. A host test replays the commands against the firmware's shell, built for the PC with a
   simulated sweep. It checks the shape of every reply (lines, field counts, number formats) and
   the values against the simulated device.
3. An on-unit check (`docs/hardware-tests/M4.md`) connects each application and completes a sweep,
   a Touchstone export and a screenshot (SC-008).
