# Credits

GrimoireVNA is built from the work of the projects below. Every file taken from them keeps its
original copyright and license notice, and gains one line saying it was modified for GrimoireVNA
(constitution I). This file records where each imported file came from.

## Source projects

| Project | Authors | License | Version used | What GrimoireVNA takes |
|---|---|---|---|---|
| [NanoVNA](https://github.com/ttrftech/NanoVNA) | edy555 (TT@ttrftech) | GPLv3 | — | The original design and firmware that everything below descends from |
| [NanoVNA-D](https://github.com/DiSlord/NanoVNA-D) | DiSlord, with zeenko.tech | GPLv3+ | `794c04b` | Measurement core, DSP, calibration, drivers, serial shell (through DipStick) |
| [NanoVNA-H / H4](https://github.com/hugen79/NanoVNA-H) | hugen79 (zeenko.tech) | GPLv3+ | 1.2.52, `c4f7453` | Clock generator band tables and thresholds; H4 schematics REV 4.3 and 4.4 |
| [NanoVNA-DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick) | HamRadioDude and contributors | GPLv3+ | DT-2.0 test 7, `edf0da0` | The interface, screens, analyzer, storage, simulator and tests |
| DipStick `overlay-poc` (local branch, not published) | made for this project, on DipStick DT-2.0 test 7 | GPLv3+ | `ae8c9b8` | Module loader, USB drive mode, Dip Finder, their tests |
| [EU1KY Antenna Analyzer v3](https://github.com/EU1KY/eu1ky_aa_v3) (DH1AKF branch) | Yury Kuchura (EU1KY), DH1AKF | WTFPL (EU1KY's own files) | — | Feature ideas only (LC matches, crystal data, line Z0, logging); no code |
| [Renode](https://github.com/renode/renode) | Antmicro | MIT | 1.16.1, fork [Elwimen/renode](https://github.com/Elwimen/renode) `nanovna-h4` | Emulator, with the NanoVNA-H4 simulation (`nanovna-h4/`), for `tools/renode/check.sh`, as the submodule `third_party/renode`; not part of the firmware |
| [ChibiOS](https://www.chibios.org) | Giovanni Di Sirio | RT: GPLv3; HAL: Apache-2.0 | as vendored in DipStick DT-2.0 (`a222717`) | RTOS and hardware drivers, in `third_party/ChibiOS` |
| [FatFs](http://elm-chan.org/fsw/ff/) | ChaN | FatFs license (BSD-style) | as vendored in DipStick DT-2.0 | SD card file system, in `third_party/FatFs` |
| [ft8_lib](https://github.com/kgoba/ft8_lib) | Kārlis Goba | MIT | 9fec6ca | The error-correcting code, checksum and message packing of FT8 and FT4, in `third_party/ft8_lib` (the sending half, rewritten without the C library), for `modules/digital.c` |
| [JTEncode](https://github.com/etherkit/JTEncode) | Jason Milldrum (NT7S) | GPLv3+ | master, 2027-01-02 | The sync vectors, polynomials and packing of WSPR and JT65 as constants in `modules/slow_tx.h`; the code is written anew |
| [fldigi](https://github.com/w1hkj/fldigi) | W1HKJ and contributors; its Navtex: Paul Lutus, Remi Chateauneu F4ECW, Rik van Riel AB1KW | GPLv3+ | master, 2027-01-02 | The character table of SITOR-B, in `modules/textrx.c`; the code is written anew |
| [gr-lora_sdr](https://github.com/tapparelj/gr-lora_sdr) | Joachim Tapparel, TCL, EPFL | GPLv3 | master, 2027-01-02 | How LoRa codes a packet (header check, interleaver, code words, whitening, CRC), in `firmware/measure/tools.c`; the code is written anew |
| [MeshCore](https://github.com/meshcore-dev/MeshCore) | its contributors | MIT | its docs, 2027-01-02 | The packets' format, for `modules/mesh.c`; no code |
| [Meshtastic](https://github.com/meshtastic/protobufs) | its contributors | GPLv3 | its docs and protobufs, 2027-01-02 | The packets' format and the public channel's key, for `modules/meshtas.c` and `tools/sdr/meshtastic_rx.py`; no code |
| [Bricolage Grotesque](https://github.com/ateliertriay/bricolage) | Mathieu Triay | SIL OFL 1.1 | google/fonts `f2b2c93db528` | Title font |
| [Inter](https://github.com/rsms/inter) | Rasmus Andersson | SIL OFL 1.1 | google/fonts `dbfdcd6cf817` | Text font |
| [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | JetBrains | SIL OFL 1.1 | google/fonts `5b2a790a0441` | Numbers and labels |

The colour palette is that of [albamaga.org](https://albamaga.org); only the colour values are used.

## Imported files

Each import adds its rows here in the same commit (tasks T003, T004, T012 to T027, T034, T092, T095,
T098, T100, T101). "DS" is DipStick DT-2.0 test 7 with the `overlay-poc` prototype (`ae8c9b8`).

| GrimoireVNA file | Taken from | Changes |
|---|---|---|
| `third_party/ChibiOS/` | DS `ChibiOS/` | Only `os/{common,hal,rt,various}` kept; HAL ports limited to STM32 LLD and STM32F3xx; CMSIS headers limited to the STM32F303xC; `os/hal/src/hal_buffers.c` bqCopyTimeout: a read over more than one buffer copies each to its place (was over the start); `os/common/startup/ARMCMx/compilers/GCC/ld/rules_data.ld`: the heap leaves `__heap_reserve__` bytes at the top of its RAM (the module RAM, T136); `.../GCC/rules.mk`: the dependency files beside the objects, not shared between build folders |
| `third_party/FatFs/` | DS `FatFs/` | Source files and the H4 configuration only |
| `third_party/fonts/*.ttf` | google/fonts | None |
| `firmware/nanovna.h` | DS `nanovna.h` | Include paths flattened; `ENABLED_DUMP_COMMAND` moved here from `main.c` (T023); one-line GrimoireVNA note at the top |
| `firmware/main.c` | DS `main.c` | Include paths flattened; the sweep and calibration code moved to `measure/sweep.c` and `measure/cal_apply.c`, the disabled `sample` command removed (T023); one-line GrimoireVNA note at the top |
| `firmware/platform/board.c` | DS `NANOVNA_STM32_F303/board.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/platform/board.h` | DS `NANOVNA_STM32_F303/board.h` | Moved; one-line GrimoireVNA note at the top |
| `firmware/platform/board.mk` | DS `NANOVNA_STM32_F303/board.mk` | Moved |
| `firmware/platform/mcuconf.h` | DS `NANOVNA_STM32_F303/mcuconf.h` | Moved; one-line GrimoireVNA note at the top |
| `firmware/platform/adc_v3.c` | DS `NANOVNA_STM32_F303/adc_v3.c` | Moved; `adc_vbat_read` moved to `drivers/battery.c` and `adcStartMeasure` made public for it (T021); one-line GrimoireVNA note at the top |
| `firmware/platform/dac_v1.c` | DS `NANOVNA_STM32_F303/dac_v1.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/platform/dma_v1.c` | DS `NANOVNA_STM32_F303/dma_v1.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/platform/exti_v1.c` | DS `NANOVNA_STM32_F303/exti_v1.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/platform/gpio_v2.c` | DS `NANOVNA_STM32_F303/gpio_v2.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/drivers/i2c.h`, `i2c.c` | GrimoireVNA (2026-12-23) | New, in place of NanoVNA-D's `i2c_v2.c`: every wait has an end, orders are tried again, errors counted. The bus timings are NanoVNA-D's. That its waits could stop an H4 was found by B18rexracer and HamRadioDude (DipStick issue 325) |
| `firmware/chconf.h` | DS `chconf.h` | Moved; one-line GrimoireVNA note at the top |
| `firmware/halconf.h` | DS `halconf.h` | Moved; one-line GrimoireVNA note at the top |
| `firmware/platform/hardware.c` | DS `hardware.c` | Include paths flattened; no longer includes the flash and RTC code (T021); one-line GrimoireVNA note at the top |
| `firmware/platform/hardware.h` | DS `hardware.h` | Moved; `VBAT_MEASURE_INTERVAL` moved to `drivers/battery.c`, `adcStartMeasure` declared (T021); one-line GrimoireVNA note at the top |
| `firmware/drivers/si5351.c` | DS `si5351.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/drivers/si5351.h` | DS `si5351.h` | Moved; one-line GrimoireVNA note at the top |
| `firmware/drivers/tlv320aic3204.c` | DS `tlv320aic3204.c` and `NANOVNA_STM32_F303/i2s.c` | Moved and joined (the I2S receive code appended, with its notice); one-line GrimoireVNA note at the top |
| `firmware/drivers/lcd_st7796s.c` | DS `lcd.c` | Moved and renamed; the SD card part split off to `sd_spi.c` (T019), the ILI9341 / ST7789 branches removed (T018); one-line GrimoireVNA note at the top |
| `firmware/drivers/sd_spi.c` | DS `lcd.c` (its SD card part) | Moved, split from `lcd.c` (T019); the shared SPI1 bus definitions moved to `drivers/spi.h`; one-line GrimoireVNA note at the top |
| `firmware/drivers/spi.h` | DS `spi.h` | Moved; one-line GrimoireVNA note at the top |
| `firmware/drivers/buttons.c`, `buttons.h` | DS `ui.c` (its button part) | Moved, split from `ui.c` (T020): button events, debounce, `btn_check`, `btn_wait_release`, the press-edge interrupt set-up; the unused ChibiOS EXT branch removed; quirk notes and one-line GrimoireVNA note at the top |
| `firmware/drivers/touch.c`, `touch.h` | DS `ui.c` (its touch part) | Moved, split from `ui.c` (T020): panel reading, the ADC watchdog arm/disarm, `touch_check`, remote touch; the unused ChibiOS GPT branch removed; quirk notes and one-line GrimoireVNA note at the top |
| `firmware/drivers/flash.c` | DS `NANOVNA_STM32_F303/flash.c` | Moved from `platform/`, compiled on its own instead of `#include`d into `hardware.c` (T021); `flash_program_half_words` added, programming without an erase (T042); one-line GrimoireVNA note at the top |
| `firmware/drivers/rtc.c` | DS `NANOVNA_STM32_F303/rtc_v2.c` | Moved from `platform/rtc_v2.c`, compiled on its own instead of `#include`d into `hardware.c` (T021); `flash_program_half_words` added, programming without an erase (T042); one-line GrimoireVNA note at the top |
| `firmware/drivers/battery.c` | DS `NANOVNA_STM32_F303/adc_v3.c` (its battery part) | Moved, split from `adc_v3.c` (T021): `adc_vbat_read`, with the three ADC sequence macros it uses copied; one-line GrimoireVNA note at the top |
| `firmware/drivers/usb/usbcfg.c` | DS `usbcfg.c` | Include paths flattened; the non-H4 product string removed (T022); one-line GrimoireVNA note at the top |
| `firmware/drivers/usb/usbdrive.c`, `usbdrive.h` | DS overlay-poc `vna_modules/dt_usbdrive.c`, `.h` (T098) | Rewritten around its descriptors and transfers: served by the main loop instead of a loop of its own, every cut remembered until the next command, data toggles after Clear Halt, buffers in the module RAM, the chip's ID as the serial number |
| `firmware/drivers/usb/msc.c`, `msc.h` | DS overlay-poc `vna_modules/dt_msc.c` (T098) | The types in a header, the wait for a CBW left to the caller, the Grimoire vendor name, transfers of no sectors |
| `firmware/drivers/usb/usbcfg.h` | DS `usbcfg.h` | Moved; `serusbcfg` declared `const`, as defined (T022); one-line GrimoireVNA note at the top |
| `firmware/measure/dsp.c` | DS `dsp.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/measure/sweep.c`, `sweep.h` | DS `main.c` (its sweep part) | Moved, split from `main.c` (T023): the I2S receive interrupt, the frequency list, `sweep()`, the range and points setters; the disabled Si5351 timing, Z renormalization and frequency table branches removed; the `measure.h` functions added at the end (T024); one-line GrimoireVNA note at the top |
| `firmware/measure/measure.h` | GrimoireVNA (T024) | New: the measurement interface, implemented at the end of `measure/sweep.c` |
| `firmware/analysis/antenna.h`, `antenna.c` | GrimoireVNA (T057); from DS `vna_modules/dt_analyzer.c` `prepare_dt_analyzer`, `vna_modules/dt_screens.c` `dt_stars` and its Antenna Check hint, and DS `plot.c` `swr`/`resistance`/`reactance` | The dip, 2:1 bandwidth, flat and open logic and the rating thresholds ported unchanged; made pure over `antenna_sweep_t`; the hint and the SWR at the target and band edges gathered from DS's screen code into the result; no verdict on uncalibrated sweeps only (FR-007; DS also withheld stars from rough ones); one-line GrimoireVNA note at the top |
| `firmware/analysis/bands.h`, `bands.c` | GrimoireVNA (T056); the band edges, ITU region edges and MODE targets from DS `vna_modules/dt_analyzer.c` (`dt_bands`, `dt_edge_ov`, `dt_mode_hz`, `dt_mode_cycle`), the groups from DS `vna_modules/dt_ui.c` `dt_groups` | Values unchanged (compared number for number with DS); names as text-table ids; the region an argument instead of DS's global; `band_at` new |
| `firmware/measure/cal_apply.c`, `cal_apply.h` | DS `main.c` (its calibration part) | Moved, split from `main.c` (T023): error-term calculation, `cal_collect`, `cal_done`, `cal_interpolate`, the per-point correction; the unused `apply_error_term` (`#if 0`) removed; one-line GrimoireVNA note at the top |
| `firmware/measure/dsp.h` | DS `dsp.h` | Moved; one-line GrimoireVNA note at the top |
| `firmware/measure/vna_math.c` | DS `vna_math.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/measure/vna_math.h` | DS `vna_math.h` | Moved; one-line GrimoireVNA note at the top |
| `firmware/ui/ui.c` | DS `ui.c` | Include paths flattened; the button and touch code moved to `drivers/buttons.c` and `drivers/touch.c` (T020); cut to the message box, touch calibration and test, update mode, the part B check, the VNA mode flags and input when the DipStick screens were retired; the input glue moved to `ui/input_hw.c` (T035); one-line GrimoireVNA note at the top |
| `firmware/ui/input_hw.c`, `input_hw.h` | DS `ui.c` (via `firmware/ui/ui.c`) | Split from `ui.c` (T035): `touch_position`, the input glue of `ui/input.c`, `ui_process` and the button and touch interrupt handlers, so the simulator builds them; one-line GrimoireVNA note at the top |
| `firmware/ui/plot.c` | DS `plot.c` and `vna_modules/dt_plot.c` | What the H4 build kept of the graph engine (DS `dt_plot.c`: redraw requests, S11 helpers, trace names), drawing to the current screen (the placeholder until the new screens) since the DipStick screens were retired; one-line GrimoireVNA note at the top |
| `firmware/ui/gfx.c`, `gfx.h` | DS `vna_modules/dt_gfx.c`, `dt_gfx.h` | Copied and changed (T027): renamed `dt_` to `gfx_`; width, height and orientation at run time (portrait 320×480, landscape 480×320); the panel scaling (`DT_SCALE2`) removed; text decoded as UTF-8 and found through font ranges; one-line GrimoireVNA note at the top |
| `firmware/ui/font.h` | DS `vna_modules/dt_fonts.h` (its two types) | Copied and changed (T027): `font_t` finds glyphs by Unicode ranges instead of one 8-bit range; one-line GrimoireVNA note at the top |
| `firmware/ui/theme.c`, `theme.h` | GrimoireVNA (T029) | New: the constitution's nine colour tokens and the dark theme's roles |
| `firmware/ui/placeholder.c`, `placeholder.h` | GrimoireVNA | New: the one screen shown while the new screens are built; About in the M0 menu, with a BACK key (T047). Since T074 only the portrait panel and the display list memory the screens share; About is `screens/about.c` |
| `firmware/ui/screens/screens.h`, `screens.c` | GrimoireVNA (T047) | New: the screens' list and shared helpers (the M0 readout, `m0_readout.c`, removed with T064: Tune Mode does its work) |
| `firmware/ui/screens/keypad.c` | GrimoireVNA (T060); the keypad rules (digits, one decimal point, then a unit) from DS `vna_modules/dt_ui.c` `dt_kp_press`/`dt_kp_enter` | New: the design canvas's Frequency keypad board, with the jog walking the keys and the key bar; opened from the M0 readout (owner, 2026-12-20) |
| `firmware/ui/screens/check.c` | GrimoireVNA (T058); the band stepping from DS `vna_modules/dt_ui.c` `dt_band_step_target`, the view of half a band each side from DS `vna_modules/dt_analyzer.c` `dt_select_band` | New: Antenna Check on the design canvas's board, over `analysis/antenna.c` and `analysis/bands.c` |
| `firmware/ui/screens/band_list.c` | GrimoireVNA (T059); the groups and band list from DS `vna_modules/dt_ui.c` (`dt_groups`, `V_GROUPS`, `V_BANDS`) | New: groups, bands with the calibration covering each (FR-011), the custom range typed on the keypad |
| `firmware/ui/screens/tune.c` | GrimoireVNA (T061); the short averaged CW sweep, the steps, the start point and the best seen from DS `vna_modules/dt_ui.c` (`dt_tune_open`, `dt_tune_move`) and `vna_modules/dt_analyzer.c` (`dt_tune_set`, `dt_tune_read`) | New: Tune Mode on the design canvas's board |
| `firmware/ui/screens/multi.c` | GrimoireVNA (T062); the scan from DS `vna_modules/dt_ui.c` (`dt_multi_reset`, `dt_multi_scan`: 51 points over each band, bands without a calibration skipped) | New: Multi-band Scan, one band per completed sweep |
| `firmware/ui/screens/saved.c` | GrimoireVNA (T063); the list and compare from DS `vna_modules/dt_ui.c` (`V_SAVED`, `dt_saved_compare`, `dt_saved_add`) | New: Saved Results, SAVE's outcome, DELETE asking again, COMPARE |
| `firmware/ui/screens/menu.c` | GrimoireVNA (T047, T130, T064) | New: the main menu, the tiles of the design canvas's Main board (the M0 list it replaced was T047's) |
| `firmware/ui/fonts/fallback.c`, `fallback.h` | generated by `tools/fontgen` from Bricolage Grotesque and Inter (OFL) | The image's fallback fonts in part B (research R18) |
| `firmware/ui/screens/screen.h`, `layouts.c` | GrimoireVNA (T033) | New: the shared layouts (status bar, key bar, list, big number, chart) as the approved designs draw them |
| `firmware/ui/screens/registry.h`, `registry.c` | GrimoireVNA (T034) | New: the screen registry (the current screen, the BACK stack, drawing and events) and the `UI_DID` marks for the simulator's coverage walk |
| `firmware/ui/fontset.c`, `fontset.h` | GrimoireVNA (T033) | New: fonts by role, the installed set or the fallback fonts |
| `tools/dev/c_items.py`, `split_shell.py`, `shell_transcript.sh` | GrimoireVNA | New: development tools for splitting `main.c` (T025) and comparing shell replies between builds |
| `tools/sim/fonts.c`, `fonts.h` | generated by `tools/fontgen --out tools/sim` | A fixed copy of the full font set, so the simulator's goldens do not depend on the host's FreeType |
| `firmware/ui/input.c`, `input.h` | DS `vna_modules/dt_ui.c` (its input handling: `dt_ui_input`, `dt_jog_hold`, `dt_touch_to_portrait`, the touch-lift wait) | Copied and changed (T032): screen-independent events (turn, push, BACK, tap), the hardware through `input_hw_t`; one-line GrimoireVNA note at the top |
| `firmware/ui/uiflags.h` | DS `vna_modules/dt_ui.c` (`DT_FLAG_ROT_ALT`, `DT_FLAG_JOG_REV`) | The two screen flags in DipStick's config bits, until the settings record |
| `firmware/drivers/buttons_events.h` | DS `ui.c` (via `drivers/buttons.h`) | The jog's event codes split from `buttons.h`, without hardware headers (T032) |
| `firmware/ui/fontfile.c`, `fontfile.h` | GrimoireVNA (T031) | New: checking a font file and mapping its fonts |
| `firmware/ui/fontstore.h`, `fontstore.c` | GrimoireVNA (T141) | New: font files installed from the card into the font area, power-cut safe, used at every start |
| `firmware/storage/results.h`, `results.c` | GrimoireVNA (T063); written as `storage/calfiles.c` writes calibrations; the record's fields after DS `dt_saved_t` | New: saved results as GVC1 files on the card |
| `firmware/lib/crc32.c`, `crc32.h` | GrimoireVNA (T031) | New: CRC-32 as zlib computes it |
| `firmware/ui/fonts/README.md` | GrimoireVNA (T031) | New: the fonts, their roles and measured sizes |
| `firmware/storage/helpfile.c`, `helpfile.h`, `card/GRIMOIRE/HELP/EN.TXT`, `tools/host_tests/test_helpfile.c` | GrimoireVNA (owner, 2026-12-23) | New: the help pages as a file on the SD card, and reading them |
| `firmware/ui/text.c`, `text.h`, `text/en.txt`, `text_table.c`, `text_table.h`, `text_keys.c` | GrimoireVNA (T030) | New: the text table; `text_table.*`, `text_keys.c` (the keys apart since 2026-12-21) are generated from `en.txt` |
| `tools/textgen/textgen.py` | GrimoireVNA (T030) | New: the text table generator |
| `tools/icongen/icongen.py` | GrimoireVNA (T128) | New: the menu icons' SVG paths flattened and drawn with Pillow, reduced to 1-bit 28 px masks |
| `firmware/ui/icons/src/*.svg` | GrimoireVNA (T127); the paths of the design canvas's Main board | New: the 15 main-menu icons, 24 x 24 line drawings |
| `firmware/ui/icons/icons.c`, `icons.h` | GrimoireVNA (T128) | Generated by `tools/icongen/icongen.py` from the SVG sources: do not edit |
| `tools/fontgen/fontgen.py` | DS `tools/dtfont.py` | Moved and changed (T028): variable TTFs with weight and optical size per font, Unicode ranges (`font_t`), subsetting from the text table plus the accented Latin letters, characters a typeface lacks taken from Inter, 2-bit coverage, the smaller of packed and run-length coding per font; one-line GrimoireVNA note at the top |
| `firmware/ui/FONTS-LICENSE.md` | DS `vna_modules/FONTS-LICENSE.md` | Moved |
| `firmware/ui/fonts/Font5x7.c` | DS `fonts/Font5x7.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/ui/fonts/Font6x10.c` | DS `fonts/Font6x10.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/ui/fonts/Font7x11b.c` | DS `fonts/Font7x11b.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/ui/fonts/Font11x14.c` | DS `fonts/Font11x14.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/ui/fonts/numfont16x22.c` | DS `fonts/numfont16x22.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/lib/common.c` | DS `common.c` | Moved; one-line GrimoireVNA note at the top |
| `firmware/lib/chprintf_vna.c` | DS `chprintf.c` | Renamed (ChibiOS has a file of the same name); one-line GrimoireVNA note at the top |
| `firmware/platform/h4.ld` | DS `NANOVNA_STM32_F303/STM32F303xC.ld` | Renamed |
| `tools/m0_compare.py` | GrimoireVNA (T051) | New: S11 captures over USB under either firmware, compared against SC-002 |
| `tools/unit.py` | GrimoireVNA (T052) | New: the unit's screen captured upright and tapped at portrait pixels over USB, for on-unit tests |
| `docs/hardware-tests/M0.md` | GrimoireVNA (T051) | New: the M0 on-unit procedure, from `TEMPLATE.md` |
| `tools/dfuse_pack.py` | DS `tools/dfuse_pack.py` | Moved |
| `tools/sim/sim.c`, `sim.h` | DS `tools/sim/dt_sim.c` (harness parts) | Ported (T034): the stand-ins, LCD capture and scripted jog and touch, now through the firmware's `ui/input.c` and screen registry; the DipStick screen code and its world model not carried; one-line GrimoireVNA note at the top |
| `tools/sim/golden.h` | DS `tools/sim/golden.h` | Back from retirement (T034): the 32-bit FNV-1a of `golden.txt` kept instead of DS's 64-bit, so the hashes stay valid; one-line GrimoireVNA note at the top |
| `tools/sim/sim_gfx.c` | GrimoireVNA (T034, T066) | New: `ui/gfx.c` built with a display-list hash for the coverage walk, and the look check (tokens, 4.5:1 contrast) on every frame |
| `tools/sim/scenarios/look.c` | GrimoireVNA (T066) | New: reports the look check of every frame the scenarios drew, after a self-test on a frame made to fail it |
| `tools/sim/scenarios/help.c` | GrimoireVNA (T067, T073) | New: every help page fits in both font sets, paging, the title tap and the jog's help mark |
| `tools/sim/scenarios/datetime.c` | GrimoireVNA (T070) | New: the date and time screen on the simulator's RTC: unknown, set by the jog and by touch, the day within its month |
| `tools/sim/scenarios/touchcal.c` | GrimoireVNA (T071) | New: touch calibration on the simulator's panel: a wrong calibration put right, the test, SAVE and BACK, too close, flipped |
| `tools/sim/scenarios/chart.c` | GrimoireVNA (T077, for T078) | New: the charts on the simulated antenna: the tile, each chart, the markers against Antenna Check, the reference |
| `tools/sim/scenarios/cable.c` | GrimoireVNA (T084, part) | New: Cable Check on the simulator's cable (open, shorted, loaded, feet, coax types, Custom) |
| `tools/host_tests/test_cable.c` | GrimoireVNA (T083, part) | New: the cable and coax analysis on made-up lines: length, open or shorted, loss, too long for the sweep, a load, Z0, velocity factor |
| `tools/host_tests/test_port2.c` | GrimoireVNA (T083, part) | New: the PORT 2 analysis on made-up filters (low, high, band-pass, notch, attenuator, nothing) and chokes |
| `tools/host_tests/test_loader.c` | GrimoireVNA (T091) | New: the loader's checks in order, each fault, and the choice between built-in and card modules |
| `tools/sim/scenarios/about.c`, `layouts.c` | GrimoireVNA | Split from the former `tools/sim/screens.c` (T034); `about.c` was `placeholder.c` and tests About since T074 |
| `tools/sim/scenarios/input.c`, `coverage.c` | GrimoireVNA (T034) | New: scripted input through the registry; the jog-only and touch-only coverage walk of every registered screen |
| `tools/sim/hw_quirks.c`, `hw_quirks.h` | GrimoireVNA (T035) | New: models of the H4 behaviours that cause bugs (press-only button interrupts, the touch watchdog, the shared SPI bus, CCM without DMA, the clock chips' band tables) under the real drivers |
| `tools/sim/sim_si5351.c` | GrimoireVNA (T035) | New: `drivers/si5351.c` built with nothing on the I2C bus, and a copy of `measure/sweep.c`'s `getFrequency()` and `measure_harmonic_from()` |
| `tools/sim/scenarios/hw_quirks.c` | GrimoireVNA (T035) | New: each quirk reproduced through the real drivers, then handled by the firmware's input path |
| `tools/sim/sim_measure.c` | GrimoireVNA (T047) | New: `measure/measure.h` on a simulated antenna, for the screens |
| `tools/sim/scenarios/keypad.c` | GrimoireVNA (T060) | New: the keypad from the readout, by touch and by the jog; its frequencies, refusals, ⌫, CLEAR and BACK |
| `tools/sim/scenarios/check.c` | GrimoireVNA (T054, for T058) | New: Antenna Check on the simulated antenna: readings, hint, MODE, KEYS, bands, keypad, custom range, uncalibrated, the band kept |
| `tools/sim/scenarios/tune.c` | GrimoireVNA (T054, for T061) | New: Tune Mode on the simulated antenna: readings, steps, KEYS and FREQ, the keypad, the start point, uncalibrated |
| `tools/sim/scenarios/multi.c` | GrimoireVNA (T054, for T062) | New: Multi-band Scan on the simulated antenna: HF scanned and rated, VHF / UHF without a calibration, GROUP, the jog onto the keys, Antenna Check from a band |
| `tools/sim/scenarios/saved.c` | GrimoireVNA (T054, for T063) | New: SAVE, the list, COMPARE and CLEAR, no card, DELETE, the newest 16 |
| `tools/sim/scenarios/menu.c` | GrimoireVNA (T047, T129, T130, T064) | New: the main menu: the fit, the highlight before and after a calibration, the jog and taps, About, the fallback fonts, labels only (T047's M0 scenario, `m0.c`, removed with it) |
| `tools/sim/stub/ch.h` | DS `tools/sim/stub/ch.h` | Moved; `ADC_TypeDef` declared for `hardware.h`; one-line GrimoireVNA note at the top |
| `tools/sim/stub/hal.h` | DS `tools/sim/stub/hal.h` | Moved; with `SIM_HW`, the ports, touch timer and clock the drivers reach, answered by `hw_quirks.c` (T035); one-line GrimoireVNA note at the top |
| `modules/dips.c` | DS `modules/dips.c` | Ported to Module API v1 (T101): gv_ names, the list view, id DIPS version 1 |
| `modules/coaxtest.c` | DS `vna_modules/dt_ui.c` Coax Test (`dt_cx_open`, `dt_cx_short`), `dt_analyzer.c` `dt_coaxtest_z0` | New as a built-in module (T088): OPEN, SHORT, the length on the keypad, on `analysis/cable.c` |
| `modules/lossgain.c` | DS overlay-poc `vna_modules/dt_ui.c` Loss / Gain (`dt_s21_setup`) | New as a built-in module (T089): the chart of S21 over Antenna Check's range, the band's mean |
| `modules/filtercheck.c` | DS overlay-poc `vna_modules/dt_ui.c` `dt_filter_measure` | New as a built-in module (T089): as wide as a calibration reaches, the closer second sweep, the harmonics |
| `modules/chokecheck.c` | DS overlay-poc `vna_modules/dt_ui.c` `dt_choke_measure` | New as a built-in module (T089): every HF band in dB and ohms, rated |
| `tools/sim/scenarios/tools.c` | GrimoireVNA (T084) | New: Coax Test, Loss/Gain, Filter Check, Choke Check on the simulator's cable and PORT 2 models, and without THRU |
| `modules/gv_mod.h` | DS `modules/dt_mod.h` | The module's header macro (`GV_MODULE_HEADER`, section `.gvm_hdr`) for the GVM1 header; gv_ names; the `GV_MOD_HOST` PC variant |
| `modules/mod.ld` | DS `modules/mod.ld` | Sections and symbols renamed for GVM1 (`.gvm_hdr`, `__gvm_load_end`, `__gvm_mem_end`) |
| `modules/crt.c` | DS `modules/crt.c` | Moved; one-line GrimoireVNA note at the top |
| `modules/Makefile` | DS `modules/Makefile` | Builds `.GVM` files through `gvm_pack.py` |
| `modules/gvm_pack.py` | DS `modules/dsm_pack.py` | Checks the 96-byte GVM1 header and writes the CRC-32 |
| `modules/.gitignore` | DS `modules/.gitignore` | Moved |
| `firmware/storage/gvc1.h`, `gvc1.c` | GrimoireVNA (T037, T041) | New: GVC1 records (interface written with its tests first, T037; code T041) |
| `tools/host_tests/test_storage.c` | GrimoireVNA (T037) | New: GVC1 records, on a strict model of the F303 flash |
| `firmware/storage/settings.h`, `settings.c` | GrimoireVNA (T042) | New: the settings record (GVC1), DipStick's five settings carried over once; `config_save`, `config_recall` and `clear_all_config_prop_data` moved here from DS `data_storage.c` (retired, T043) |
| `tools/host_tests/test_settings.c`, `flash_model.h` | GrimoireVNA (T042) | New: the settings record's tests; the strict flash model, shared with `test_storage.c` |
| `firmware/measure/calstore.h`, `calstore.c` | GrimoireVNA (T043) | New: the sweep's calibration chosen and read from the card; NanoVNA-D's `save`/`recall`/`cal off` on top |
| `tools/host_tests/test_calstore.c` | GrimoireVNA (T043) | New: filling a sweep's terms from a calibration through the read window |
| `firmware/ui/screens/settings_screen.c` | GrimoireVNA (T048, T050, T069) | New: Settings: the clock chip, brightness, orientation, jog direction, menu style, ITU region, units, update mode, About |
| `firmware/ui/screens/about.c` | GrimoireVNA (T074) | New: About, the version, hardware, clock chip and credits (Story 3, scenario 4) |
| `firmware/ui/screens/help.c` | GrimoireVNA (T073) | New: the help screen: a screen's help page in pages, opened from its title or the jog's help mark |
| `firmware/ui/screens/datetime.c` | GrimoireVNA (T070) | New: Date and time: the clock, "time unknown", setting the RTC |
| `firmware/ui/screens/touchcal.c` | GrimoireVNA (T071); the two calibration points from DS `ui.c` `ui_touch_cal_exec` | New: touch calibration and test in portrait |
| `firmware/ui/screens/chart.c` | GrimoireVNA (T078) | New: the charts (SWR, return loss, R and X) with two markers |
| `firmware/ui/screens/cable_screen.c` | GrimoireVNA (T087); the screen's content from DS `vna_modules/dt_ui.c` Cable Check | New: Cable Check |
| `firmware/analysis/cable.h`, `cable.c` | DS `vna_modules/dt_analyzer.c` (`dt_cable_analyze`, `dt_loss_at`, `dt_coaxtest_z0`, `dt_g2z`) and `dt_ui.c` (the coax types) | The cable and coax analysis made pure over a sweep (antenna_sweep_t), for host tests; the coax table and Z0 from kept open readings |
| `firmware/analysis/port2.h`, `port2.c` | DS overlay-poc `vna_modules/dt_analyzer.c` (`dt_s21_db`, `dt_s21_db_at`, `dt_s21_cross`, `dt_filter_analyze`) and `dt_ui.c` (`dt_choke_measure`'s impedance) | Made pure over an S21 sweep (port2_sweep_t), for host tests; the choke's 1/S21 imaginary part with its sign corrected (|Z| unchanged) |
| `modules/grimoire_module.h` | DS overlay-poc `vna_modules/dt_mod_api.h` | Module API v1 as contracts/module-api.md: GVM1 96-byte header with id, version and flags, gv_ names, three views (list, big, chart), the v1 API table |
| `firmware/modules/loader.h`, `loader.c` | DS overlay-poc `vna_modules/dt_mods.c` (its checks) | The loader's checks in the contract's order and the one-row-per-id choice, pure for the host tests; the checks also on a file read in pieces (`gv_check_streamed`, `gv_crc_piece`) |
| `firmware/modules/modrun.h`, `modrun.c` | DS overlay-poc `vna_modules/dt_mods.c` (the card scan and the start) | The module list kept in the module RAM, card files checked in pieces, the refusal at start kept, init on the module RAM |
| `firmware/modules/api.c` | DS overlay-poc `vna_modules/dt_mod_api.h` (its table) | The v1 table on measure.h, the band in use, the Z reference, the keypad (with a callback), the clock, one file in GRIMOIRE/ |
| `firmware/modules/builtin.c` | GrimoireVNA (T136) | New: the built-in modules in part C, their data images, part C's marks and their check |
| `modules/README.md` | GrimoireVNA (T137) | New: the three builds of a module and how to build one in |
| `firmware/storage/modfiles.c` | GrimoireVNA (T095, T094) | New: GRIMOIRE/MODULES read one file at a time, and a module's own file, on FatFs |
| `firmware/ui/screens/modules.c` | GrimoireVNA (T097); the list from DS overlay-poc's module list (`dt_mods.c`) | New: one row per module id, refusals on their rows, the notes |
| `firmware/ui/screens/module_view.c` | GrimoireVNA (T096); the list view from DS overlay-poc's module screen (`dt_mods.c`) | New: the list, big-number and chart views, tick, redraw on change |
| `tools/sim/sim_modules.c`, `sim_testmod.c` | GrimoireVNA (T093) | New: the card's GRIMOIRE/MODULES in memory, the PC-built modules as built-in ones, a module using every view |
| `firmware/ui/screens/usbdrive_screen.c` | GrimoireVNA (T099); what it shows from DS overlay-poc's drive screen (`dt_mods.c`) | New: the USB drive screen |
| `tools/sim/sim_usbdrive.c`, `scenarios/usbdrive.c` | GrimoireVNA (T093) | New: the PC's side for the simulator, and the USB drive scenario |
| `tools/sim/scenarios/modules.c` | GrimoireVNA (T093) | New: the list, refusals, no card, card copies newer than the built-in one, Dip Finder, the three views |
| `firmware/platform/dfu.c`, `dfu.h` | GrimoireVNA (T050) | New: update mode from Settings and `reset dfu`, into the ROM bootloader (replaces DS `ui.c` `ui_enter_dfu`) |
| `tools/sim/scenarios/settings.c` | GrimoireVNA (T048, T050) | New: the clock chip and update mode in the simulator |
| `firmware/ui/screens/calibrate.c` | GrimoireVNA (T046) | New: Calibrate (the ranges, CLEAR, START) and the wizard's steps, as the design canvas draws them |
| `tools/sim/scenarios/calibrate.c` | GrimoireVNA (T039) | New: the wizard and the Calibrate list in the simulator |
| `tools/sim/scenarios/first_start.c` | GrimoireVNA (T040) | New: the first start without a calibration, a card, or with another unit's or chip's |
| `firmware/measure/calwizard.h`, `calwizard.c` | GrimoireVNA (T045); `calw_check` from DS `vna_modules/dt_ui.c` `dt_cal_check` | The wizard's ranges and steps (new); the part check ported unchanged in its logic, without IGNORE (FR-003); one-line GrimoireVNA note at the top |
| `tools/host_tests/test_calwizard.c` | GrimoireVNA (T045); the H4 readings from DS `tools/sim/dt_sim.c` | The part check on readings recorded from a real H4 and on a weak unit; the flow with a fake unit |
| `firmware/measure/calbulk.h`, `calbulk.c` | GrimoireVNA (T143, owner 2026-12-21); the part check is the wizard's (`calw_check`) | New: bulk calibration, every ticked band on each part, the readings spooled on the card |
| `firmware/ui/screens/calbands.c` | GrimoireVNA (T143) | New: bulk calibration's band list, ticks by band and by group |
| `tools/host_tests/test_calbulk.c` | GrimoireVNA (T143) | New: the run with a fake unit: ranges, spool, wrong parts by band, the card, saves, BACK |
| `tools/sim/scenarios/calbulk.c` | GrimoireVNA (T143) | New: the Bands row, the band list, a run with a wrong part and a card fault, the band calibration used by Antenna Check's sweep |
| `tools/host_tests/test_antenna.c` | GrimoireVNA (T053) | New: the antenna analysis against a series RLC antenna's exact SWR (dip, 2:1 bandwidth, edges, hint, rating, flat, open, no verdict uncalibrated) |
| `tools/host_tests/test_bands.c` | GrimoireVNA (T056) | New: FR-011's bands present, edges and groups, every MODE target inside its band in its region, the MODE cycle, the band of a frequency |
| `tools/host_tests/test_fontstore.c` | GrimoireVNA (T142) | New: installing font files into the 40 KB font area on the strict flash model: power cuts, refusals, a failing card, the text-table version |
| `tools/host_tests/test_results.c` | GrimoireVNA (T063); the RAM-disk harness of `test_calfiles.c` | New: saved results on the real FatFs: saving, the newest-first list, refusals, power cuts |
| `firmware/storage/calfiles.h`, `calfiles.c` | GrimoireVNA (T043) | New: calibrations as GVC1 files on the SD card (save through .TMP, list, read points, delete, start-up clean-up) |
| `tools/host_tests/test_calfiles.c` | GrimoireVNA (T043) | New: calibration files with the real FatFs on a RAM disk, power cuts at every sector write |
| `firmware/measure/calsel.h`, `calsel.c` | GrimoireVNA (T038, T044) | New: choosing a calibration and interpolating its error terms (interface written with its tests first, T038; code T044) |
| `tools/host_tests/test_calsel.c` | GrimoireVNA (T038) | New: choosing a calibration, and interpolation that never crosses a band-table change |
| `tools/host_tests/test_chprintf.c` | DS `tools/test_chprintf.c` | Include paths flattened; one-line GrimoireVNA note at the top |
| `tools/host_tests/test_si5351.c` | DS `tools/test_si5351.c` | Include paths flattened; one-line GrimoireVNA note at the top |
| `tools/host_tests/test_msc.c` | DS `tools/test_msc.c` | Include paths flattened; commands cut by a reset, a read of no sectors (T092) |

## Retired on 2026-12-19

The DipStick screens were retired (owner's decision): `ui/dt_ui.c`, `dt_screens.*`, `dt_gfx.*`,
`dt_fonts.*`, `dt_plot.c`, `dt_qr.*`, `dt_starter.c`, the classic `vna_browser.c`, `icons_menu.c`,
`icons_marker.c` and `measure/measure.c`, the module loader prototype `modules/dt_mods.c`, and the
simulator built on them (`tools/sim/dt_sim.c`, `golden.h` (back in T034), `dt_golden_reference.txt`). Their
sources remain in DipStick (DT-2.0 test 7 and `overlay-poc` ae8c9b8), which the tasks that port
them cite.

## Retired on 2026-12-20

DipStick's analyzer, `firmware/analysis/dt_analyzer.c` (DS `vna_modules/dt_analyzer.c`): no screen
or command called it once the DipStick screens were retired, and it kept calibrations in the flash
slots that T043 frees. Its source remains in DipStick (DT-2.0 test 7), which the US2 analysis tasks
cite. The S11 helpers `plot.c` kept for it went with it.

DipStick's flash storage, `firmware/storage/data_storage.c` (DS `data_storage.c`): the 7 calibration
slots and the saved-results page (T043; calibrations are files on the SD card, the flash is part C
and the font area), and its PC test `tools/sim/storage_test.c` (DS `tools/sim/storage_test.c`). The
settings functions it still had moved to `firmware/storage/settings.c`; the `dtcal` command, which
listed the slots, went with them.
