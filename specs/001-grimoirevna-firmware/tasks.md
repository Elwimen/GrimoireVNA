---
description: "Task list for GrimoireVNA Firmware v1"
---

# Tasks: GrimoireVNA Firmware v1

**Input**: Design documents from `/specs/001-grimoirevna-firmware/`

**Prerequisites**: plan.md, spec.md, research.md, data-model.md, contracts/, quickstart.md

**Tests**: REQUIRED. Constitution III (Simulator First, non-negotiable) needs simulator and host
tests for every screen, input path and analysis. They come first in each story phase and must
fail before the code that makes them pass.

**Organization**: tasks are grouped by user story, in the spec's delivery order. Milestones:
M0 = US1 · M1 = US2 + US3 · M2 = US4 + US5 · M3 = US6 · M4 = US7 + US8.

**Code sources** (constitution I: every imported file keeps its notice and is listed in
`CREDITS.md`):
- `DS` = `~/code/NanoVNA/repos/NanoVNA-DipStick-overlay`: DipStick DT-2.0 test 7 plus the
  `overlay-poc` prototype;
- `HG` = `~/code/NanoVNA/repos/NanoVNA-H`: hugen79 1.2.52.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: can run in parallel (different files, no dependency on unfinished tasks).
- **[Story]**: the user story the task belongs to (US1 to US8).

---

## Phase 1: Setup (Shared Infrastructure)

**Purpose**: the repository layout, imports with credits, the build and CI skeleton.

- [x] T001 Create the directory layout from plan.md: `firmware/{platform,drivers/usb,measure,analysis,storage,ui/fonts,ui/screens,modules,shell}`, `modules/`, `third_party/{ChibiOS,FatFs,fonts}`, `tools/{sim,host_tests,fontgen,transcripts}`, `docs/{hardware,hardware-tests,user}`
- [x] T002 Commit the `overlay-poc` prototype on its local branch in DS (no push), so `CREDITS.md` can cite a commit for the module loader, USB drive and Dip Finder sources
- [x] T003 [P] Vendor the ChibiOS tree used by DS into `third_party/ChibiOS/`, with its licence files; record the source commit in `CREDITS.md` (research R2)
- [x] T004 [P] Vendor FatFs from DS (`ff.c`, `ff.h`, `ffsystem.c`, `ffunicode.c`, `diskio.h`, `ffconf_303.h`) into `third_party/FatFs/`
- [x] T005 [P] Add the Bricolage Grotesque, Inter and JetBrains Mono TTFs with their OFL texts in `third_party/fonts/`; record the versions and SHA-256 in `third_party/fonts/README.md`
- [x] T006 Write `CREDITS.md`: every source project with its licence and commit (DS `edf0da0` plus the T002 commit, NanoVNA-D `794c04b`, HG `c4f7453`, EU1KY/DH1AKF as feature ideas), a table of imported files, and the per-file notice rule (constitution I)
- [x] T007 Write `LICENSE-ADDITIONAL-TERMS.md`: the GPLv3 section 7 (b) attribution, (c) marking modified versions and (e) name and logo terms (constitution I). The owner reviews the wording before the first release.
- [x] T008 Create `firmware/Makefile`:
  - the H4 target only, with DS's compiler flags (`-Os` with hot paths at `-O2`);
  - `.elf`, `.dfu` and `.hex` outputs, with `SOURCE_DATE_EPOCH` support (research R2).
- [x] T009 [P] Create `.github/workflows/ci.yml` on ubuntu-24.04 with `gcc-arm-none-eabi` 13.2 and the distribution's host `gcc` 13, which builds the simulator and so decides the golden hashes. Jobs: firmware build with budget report, simulator, host tests, modules, transcripts (constitution: workflow).
- [x] T010 [P] Write `docs/hardware/README.md`: the H4 REV 4.3 and 4.4 schematics (links to HG `doc/`), and the hardware facts from research and the H4 analysis (clock chip variants, shared SPI, no audio, VBAT-fed RTC, PA4 and UART header)
- [x] T011 [P] Create `docs/hardware-tests/TEMPLATE.md`: date, unit label, clock chip, firmware commit, steps, results, and a "not tested" list (constitution VIII)

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: the platform, drivers, measurement core, shell, UI framework and test harnesses that
every story needs.

**⚠️ CRITICAL**: no user story work can begin until this phase is complete.

### Platform and build

- [x] T012 Import DS `NANOVNA_STM32_F303/` (board, `mcuconf.h`, `halconf.h`, `chconf.h`) into `firmware/platform/`, keeping their notices
- [x] T013 Write `firmware/platform/memmap.h` and `firmware/platform/h4.ld`:
  - part A and part B, the storage regions, the 6 KB of module RAM at 0x20006800, and the CCM;
  - linker assertions that fail on any overrun, and that keep the header and the linker script in step (contracts/storage-format.md; research R3).
- [x] T014 Add two-part image packing to `firmware/Makefile`, from DS DT-2.0:
  - part B with a build mark at each end;
  - DfuSe `.dfu` and `.hex` outputs that never span 0x08023800 to 0x08027FFF (constitution II).
- [x] T015 Add a `size-check` target to `firmware/Makefile` that reports part A, part B and fixed RAM, and fails on any budget overrun; CI runs it (constitution II)

### Drivers (import from DS)

- [x] T016 [P] Import the Si5351 driver into `firmware/drivers/si5351.c`. Replace its band tables with HG's `H4_SI5351`, `36H_MS5351` and `37H_SJWCH5351`, with per-chip harmonic thresholds of 290.00011, 290.00011 and 300.00011 MHz. Keep the runtime band-mode selection (research R4).
- [x] T017 [P] Import the codec and I2S DMA into `firmware/drivers/tlv320aic3204.c`
- [x] T018 [P] Import the ST7796S driver and the shared SPI bus arbitration into `firmware/drivers/lcd_st7796s.c`, with address-mode (MADCTL) rotation for portrait, flipped and landscape (research R6)
- [x] T019 [P] Import SD sector access into `firmware/drivers/sd_spi.c`, including `sd_card_sectors()` (reads the card size from its CSD) from the DS prototype's `lcd.c`
- [x] T020 [P] Import touch (the ADC watchdog) and the buttons (press-edge interrupts, debounce, the `btn_wait_release` behaviour) into `firmware/drivers/touch.c` and `firmware/drivers/buttons.c`. Document both quirks at the top of each file (constitution III).
- [x] T021 [P] Import the flash program and erase code, the battery (VBAT ADC) and the RTC into `firmware/drivers/flash.c`, `firmware/drivers/battery.c` and `firmware/drivers/rtc.c`
- [x] T022 [P] Import the USB serial (CDC) configuration into `firmware/drivers/usb/usbcfg.c`

### Measurement core and shell

- [x] T023 Import the sweep, IF DSP, calibration error-term correction and `vna_math` from DS into `firmware/measure/sweep.c`, `dsp.c`, `cal_apply.c` and `vna_math.c`, with unchanged behaviour (constitution IV)
- [x] T024 Define `firmware/measure/measure.h`:
  - sweep over a range, point access, and the calibration state;
  - the point count per data-model.md `Sweep.points`;
  - the first harmonic point per data-model.md `Sweep.harmonic_from`.
- [ ] T025 Import the NanoVNA-D shell into `firmware/shell/shell.c` and `firmware/shell/commands.c`. Keep the user-facing command set from contracts/serial-commands.md; debug commands only in debug builds.
- [ ] T026 Write `firmware/main.c`: start-up, the sweep and UI thread, the shell loop

### UI framework

- [x] T027 Import DS's strip renderer into `firmware/ui/gfx.c`. Make width, height and orientation runtime values, with the display list in CCM (research R6).
- [x] T028 [P] Port DS `tools/dtfont.py` to `tools/fontgen/fontgen.py`: TTF input, a table of sizes, and glyph subsetting from the text table plus the accented Latin letters (research R7, R17)
- [x] T029 [P] Write `firmware/ui/theme.c` and `firmware/ui/theme.h`: only the constitution's colour tokens, converted to RGB565 (nine since constitution 1.2.0), with the roles screens use
- [x] T030 [P] Write `firmware/ui/text.c` and `firmware/ui/text.h`: every on-screen string and help page by id, with a stable id per text and a table version, looked up through one function so a language file can replace any of them (FR-025, FR-027) Source `firmware/ui/text/en.txt` (the language-file format), generated into `text_table.c`/`.h` by `tools/textgen/textgen.py`; holds the designed screens' texts, and each later screen adds its own.
- [x] T031 Fonts as research R18 has them: cut the size list in `tools/fontgen/fontgen.py` so the full set with a language's letters fits the 40 KB font area (2-bit glyphs, research R7) (record the sizes in `firmware/ui/fonts/README.md`); generate one or two ASCII fallback fonts into part B (`firmware/ui/fonts/fallback.c`); and add `fontgen --pack` writing a font file (`BASE.GVF`, or `<CODE>.GVF` with a language's letters) in the format of data-model.md "Font file" (depends on T028, T030)
- [x] T141 Write `firmware/ui/fontstore.c`: find a font file on the card, install it into the font area (erase, write, verify, mark valid; the fallback fonts until then), check the text-table version, and build each `font_t` in RAM pointing into flash (FR-028, research R18). Done: `GRIMOIRE/FONTS/BASE.GVF` at start in the sweep thread; the file checked whole on the card before the erase, the magic written last; languages' files come with the language setting (US3)
- [x] T142 [P] Host tests `tools/host_tests/test_fontstore.c`: a packed file installed into a simulated flash area and drawn from; a power cut at each step leaves the fallback fonts; a damaged file and another text-table version are refused
- [x] T032 Write `firmware/ui/input.c`:
  - jog turn, push, long press (BACK), hold-to-repeat;
  - taps on keys, rows, title and chart;
  - re-arm the touch watchdog after every touch read (constitution III).
- [x] T033 Write `firmware/ui/screens/screen.h` and `firmware/ui/screens/layouts.c`: the list, big-number and chart layouts, the status bar and the 4-key bar, shared by core screens and module views (contracts/ui-screens.md)

### Test harnesses

- [x] T034 Port DS's simulator to `tools/sim/`: harness, LCD capture, `golden.h`, scripted jog and touch, `make check` and `make update-golden`. It builds `firmware/ui`, `firmware/analysis`, `firmware/storage` and `firmware/modules` for the PC. Add `tools/sim/scenarios/coverage.c`, which walks **every registered screen** with the jog only and with touch only. Each story registers its screens there (constitution V, SC-006). Done as: screens registered in `firmware/ui/screens/registry.c` (enter, draw, event; a BACK stack) and their functions marked with `UI_DID()`; the walk is breadth-first over jog inputs and over taps on a 10 px grid, states told apart by a display-list hash (`tools/sim/sim_gfx.c`), and fails for a function not reached or not listed (owner's choice, 2026-12-19). `firmware/analysis` and `firmware/modules` join the simulator with the screens that use them (today: the retired analyzer and one header).
- [x] T035 Write `tools/sim/hw_quirks.c`, modelling the quirks constitution III lists:
  - press-only button interrupts and the stale `last_button`;
  - touch-watchdog disarm and arm;
  - the shared SPI bus (no drawing while a file is open);
  - an assertion that no DMA buffer is in CCM;
  - per-chip band tables.

  Done as: the real `drivers/buttons.c`, `drivers/touch.c`, `drivers/si5351.c` and `ui/input_hw.c` run on modelled pins, EXTI, ADC and watchdog; scripted input is physical (a press, a finger, for a time). Strict model: no contact bounce, so a release is never seen by an interrupt; it found that a push after a push was lost (fixed in `ui/input.c`, 6e6d37b). The SPI-bus check waits for the card's file stand-ins (T043), which call `hwq_file_open/close`. Faults outside the quirk tests fail the run.
- [x] T036 [P] Write `tools/host_tests/Makefile` and its runner, with `-Werror`, sanitizers and an `ALL PASSED` summary
- [x] T126 Run the unmodified firmware in Renode (`tools/renode`, Renode as the submodule `third_party/renode`) with models of the H4's MCU peripherals, LCD, touch panel, clock chip and codec, and a regression check `tools/renode/check.sh` with `golden.txt` (screen hashes after scripted jog and touch input, codec frame rate, codec clock). Every refactor in this phase passes it without updating the golden file.

**Checkpoint**: the foundation builds for the H4 and the PC. User story work can begin.

---

## Phase 3: User Story 1 - Calibrate and measure correctly (Priority: P1) 🎯 M0

**Goal**: trustworthy readings with GrimoireVNA's own calibration store, on every clock chip,
recoverable through DFU.

**Independent Test**: calibrate the three ranges on the unit, then measure the 50 ohm load, the
100 ohm resistor, an open, a short and an antenna. Compare with NanoVNA-D within SC-002
(`docs/hardware-tests/M0.md`).

### Tests for User Story 1 ⚠️ (write first, must fail)

- [x] T037 [P] [US1] Host tests in `tools/host_tests/test_storage.c` (contracts/storage-format.md), against the interface `firmware/storage/gvc1.h`; pending (`make -C tools/host_tests pending`) until T041:
  - the `GVC1` header and states, and the CRC (flash records, and calibration files);
  - a half-written record is ignored;
  - DipStick and stock data in the same area count as empty.
- [x] T038 [P] [US1] Host tests in `tools/host_tests/test_calsel.c`, against the interface `firmware/measure/calsel.h`, pending until T044: narrowest covering calibration; Wide used only where nothing else covers; calibrated, rough or none states; the chip-changed flag; a calibration from another unit, a bad CRC or a missing card is never chosen; interpolation between dense points never crosses a band-table change (FR-009; data-model.md `Calibration.kind`, `Calibration.range_lo`, `Calibration.range_hi`, `Calibration.clock_chip`)
- [x] T039 [P] [US1] Simulator scenario `tools/sim/scenarios/calibrate.c`: the wizard refuses a wrong part, BACK keeps the old calibration, THRU is optional, done saves (written with T046, not before it)
- [x] T040 [P] [US1] Simulator scenario `tools/sim/scenarios/first_start.c`: with no calibration, readings are uncalibrated, there's no verdict, and the menu points to Calibrate (FR-007); with no SD card, Calibrate says a card is needed; a card whose calibration was made on another unit leaves readings uncalibrated (FR-009) (written after T046; the simulator now chooses the calibration state with calsel over its card, as the unit does)

### Implementation for User Story 1

- [x] T041 [US1] Write `firmware/storage/gvc1.c` and `firmware/storage/gvc1.h`: records with write, verify, then mark valid, and retiring (contracts/storage-format.md). Done: T037's tests pass and are in `make check`; the battery guard is T049.
- [x] T042 [US1] Write `firmware/storage/settings.c`: the settings record and its defaults for data-model.md `Settings.clock_chip`, `Settings.orientation`, `Settings.brightness`, `Settings.jog_reverse`, `Settings.touch_cal`, `Settings.itu_region`, `Settings.z_ref`, `Settings.units`, `Settings.last_band`, `Settings.custom_range` and `Settings.coax_type`. Done: one GVC1 record in the settings page, with NanoVNA-D's saved shell values too; DipStick's touch calibration, clock chip, brightness, flip and jog carried over once (owner, 2026-12-20); `tools/host_tests/test_settings.c`.
- [x] T043 [US1] Write `firmware/storage/calfiles.c`: calibrations as files on the SD card (research R15): save (`.TMP`, read back, rename), list, load, delete, the unit-ID check, `.TMP` clean-up at start; error terms read point by point for a sweep. Free the 72 KB of DT-2.0 calibration slots and saved results in `platform/memmap.h` and `h4.ld`: it becomes part C and the font area (research R16, R18). With data-model.md `Calibration.range_lo`, `Calibration.range_hi`, `Calibration.points`, `Calibration.steps_done`, `Calibration.kind`, `Calibration.origin`, `Calibration.clock_chip`, `Calibration.made_at` and `Calibration.error_terms`. Done in three commits: `storage/calfiles.c` (with a start-up clean-up that finishes a save cut between its delete and its rename, now in the contract); `measure/calstore.c`, the sweep's calibration chosen and read from the card, NanoVNA-D's `cal`/`save`/`recall` on top (checked end to end in Renode); the flash map. DipStick's analyzer was retired from the build first.
- [x] T044 [US1] Write `firmware/measure/calsel.c`: calibration selection and the calibration state of a reading (FR-004). A chip mismatch makes it rough (data-model.md `Calibration.clock_chip`). Done as the choice and interpolation logic, with T038's tests in `make check`; the sweep uses it once calibrations come from the card (T043).
- [x] T045 [US1] Write `firmware/measure/calwizard.c`: the ranges of FR-003, and the part check from DS's calibration code. Done: the flow over `calw_ops_t` (the unit's in `measure/calstore.c`), DS's `dt_cal_check` without IGNORE (FR-003 refuses the part), `tools/host_tests/test_calwizard.c`.
- [x] T046 [US1] Write `firmware/ui/screens/calibrate.c`: the range list (with CLEAR pressed twice), the steps, and done. Done: the menu gets Calibrate, highlighted while the card has no calibration of this unit (FR-007); the jog reaches CLEAR by turning past the last row (then it walks the rows that have a calibration; SC-006) and SKIP by a turn on the THRU step: a general way for the jog into the key bar is for the framework (M1); "This band only" comes with the bands (US2). Renode runs the whole wizard on the real firmware and uses the saved calibration (tools/renode/check.sh).
- [x] T145 [US1] The full range's calibration, 100 kHz to 900 MHz in 1,001 points (owner, 2026-12-23: at least 401): five sweeps of 201 points for each part put on once, by bulk calibration's flow (`calb_full_ops`), saved in parts as `FULL.GVC` (`calfiles_save_part`); a calibration file is opened once for a sweep's reads
- [x] T143 [US1] Bulk calibration (owner, 2026-12-21): `firmware/measure/calbulk.c` (OPEN, SHORT, LOAD, THRU each put on once and every ticked band measured on it, the readings spooled on the card, the part checked per band), band files `GRIMOIRE/CAL/BANDS/Bnn.GVC` over Antenna Check's range used by the store where they cover the sweep (`calstore.c`, 36 bytes of RAM), the band list `ui/screens/calbands.c` (ticks kept in Settings) and the step screen's bulk mode (`calibrate.c`). Tests: `test_calbulk.c`, band files in `test_calfiles.c`, `tools/sim/scenarios/calbulk.c`
- [x] T047 [US1] Write `firmware/ui/screens/menu.c` and `firmware/ui/screens/m0_readout.c`: a minimal main menu, and a readout of SWR, R and X at a frequency with its calibration state, for M0 only (replaced in US2). Done as: the menu lists Readout and About (the placeholder, now with BACK) and is the power-on screen; the readout sweeps one frequency (CW, 21 points, averaged), jog or keys move it by a step of 1 kHz to 10 MHz, and a reading outside the applied calibration's range counts as uncalibrated (`measure_cal_covers`) until T044. Calibrate joins the menu with T046.
- [x] T048 [US1] Write `firmware/ui/screens/settings.c` (minimal): the clock chip choice, with runtime band mode and harmonic marking of readings (FR-001, FR-002; data-model.md `Settings.clock_chip`). Done as `firmware/ui/screens/settings_screen.c` (storage/settings.c holds the record, and the build names objects by file name): CHANGE cycles Si5351, MS5351, SWC5351 at once (`measure_set_chip`: band table, threshold, the calibration chosen again) and saves; harmonic marking is the readout's.
- [x] T049 [US1] Add a low-battery guard to `firmware/storage/gvc1.c` (using `firmware/drivers/battery.c`): no save starts when the battery can't finish it (edge case). Done: `battery_save_ok()` (drivers/battery.c) at NanoVNA-D's warning level, 3300 mV (no reading allows it); gvc1 flash saves through `gvc1_flash_t.power_ok`, and calibration files on the card (`CALFILES_LOW_BATTERY`); the wizard says why it did not save.
- [x] T050 [US1] Write `firmware/platform/dfu.c`: entering update mode from Settings and from `reset dfu`. Option bytes are never written (constitution VII).. Done: `dfu_enter()` stops the touch interrupt, shows a portrait notice and jumps to the ROM bootloader; Settings asks for a second push. Renode has no ROM bootloader, so the jump itself is checked on the unit (`make flash` uses `reset dfu`).
- [x] T051 [US1] Write `docs/hardware-tests/M0.md`: the SC-002 comparison with NanoVNA-D, 100 power cycles (SC-004), surviving an update, a chip change, DFU recovery. Done, with `tools/m0_compare.py` (capture under either firmware, compare against SC-002), checked on the unit with a self-comparison.
- [ ] T052 [US1] Run M0.md on the 4.3_MS unit and record the results. Mark Si5351 and SWC5351 as simulator-only until such units are tested (research R4). The owner reviews `LICENSE-ADDITIONAL-TERMS.md` (constitution I). (Released with M1 to M3, T147.) Then tag M0 with its `.dfu`, SHA-256 and release notes in `docs/releases/M0.md`.

**Checkpoint**: M0 is a flashable firmware that measures as accurately as NanoVNA-D.

---

## Phase 4: User Story 2 - Check and tune an antenna (Priority: P1) · M1

**Goal**: DipStick's antenna workflow: Antenna Check, bands, MODE, keypad, Tune, Multi-band Scan,
saved results.

**Independent Test**: on the unit, run Antenna Check on 20m, Tune on one frequency and Multi-band
Scan on HF, and compare the dip and SWR with the chart data. In the simulator, the golden checks
pass for every screen.

### Tests for User Story 2 ⚠️

- [x] T053 [P] [US2] Host tests `tools/host_tests/test_antenna.c`: dip, bandwidth, edge flags, hint and rating against known answers (constitution IV). Done: a series RLC antenna's exact SWR as the known answer, its dip and 2:1 points found by bisection in the test.
- [x] T054 [P] [US2] Simulator scenarios `tools/sim/scenarios/antenna.c`, with golden hashes: Antenna Check, band stepping, MODE in each ITU region, a typed frequency outside every band, Tune, Multi-band, saved results and compare Done in one file per screen: `tools/sim/scenarios/check.c` (Antenna Check, band stepping, MODE in Regions 1-3, a typed frequency outside every band, the band list), `tune.c`, `multi.c`, `saved.c` (saved results and compare).
- [x] T055 [P] [US2] Simulator coverage `tools/sim/scenarios/coverage_us2.c`: every US2 function reached with the jog alone and with touch alone (SC-006) Done in `tools/sim/scenarios/coverage.c`'s registered screens (Antenna Check, band list, Tune, Multi-band Scan, Saved Results, keypad), each walked with the jog alone and with touch alone.

### Implementation for User Story 2

- [x] T056 [P] [US2] Write `firmware/analysis/bands.c`: band tables per ITU region (FR-011, FR-012) for data-model.md `Band.name`, `Band.lo`, `Band.hi`, `Band.mode_segments` and `Band.group`. Done: DS's 26 bands (with ADS-B 978/1090), region edges and MODE targets unchanged; names in the text table; `tools/host_tests/test_bands.c`. The custom range is T059's.
- [x] T057 [P] [US2] Write `firmware/analysis/antenna.c`, from DS's antenna analysis: the antenna analysis result in data-model.md. Done: pure over `antenna_sweep_t` (the unit's `measure_freq`/`measure_s11`); DS's logic unchanged; no verdict when uncalibrated, a rough sweep keeps its rating and hint.
- [x] T058 [US2] Write `firmware/ui/screens/check.c`: Antenna Check (FR-010). Done on the board: readings, rating, chart, the four figures, hint; MODE per region; band stepping; KEYS for the jog (contract); keypad target and custom range; CAL. BAND (T059) and SAVE (T063) shown, not usable yet. Opened from the M0 menu's last row until T064.
- [x] T059 [US2] Write `firmware/ui/screens/bands.c`: groups, bands and the custom range (data-model.md `Settings.custom_range`). Done as `band_list.c` (the build names objects by file name; `analysis/bands.c` has the tables): the bands of a group with their edges in the region and the calibration a sweep would use (`measure_cal_for`), the groups and the custom range (low, then high, on the keypad), BACK a level.
- [x] T060 [US2] Write `firmware/ui/screens/keypad.c`: frequency entry. A frequency in no band opens a custom range (Story 2, scenario 3). Started: the keypad screen (`keypad_open`), used by the M0 readout; a typed frequency in no band opens a custom range around it (Antenna Check, T058), and the custom range's edges are typed from the band list (T059).
- [x] T061 [US2] Write `firmware/ui/screens/tune.c`: Tune Mode with at least 4 updates a second (FR-013). Done on the board; DS's 21-point averaged CW sweep. The update rate is measured on the unit with T065 (not yet).
- [x] T062 [US2] Write `firmware/ui/screens/multi.c`: Multi-band Scan (FR-014). Done: DS's scan (51 points over each band, those without a calibration not swept), one band per completed sweep; each band's best SWR, where, and rating; GROUP, SCAN; a push opens Antenna Check on the band; the jog passes the last band onto the key bar.
- [x] T063 [US2] Write `firmware/storage/results.c` and `firmware/ui/screens/saved.c`: saved results as files on the SD card (`GRIMOIRE/RESULTS/`, research R15) and compare; SAVE says a card is needed without one (FR-015) for data-model.md `Saved result.sequence`, `Saved result.band`, `Saved result.saved_at`, `Saved result.curve` and `Saved result.summary` Done: `storage/results.c` (GVC1 kind 3, .TMP then rename, `tools/host_tests/test_results.c`), `ui/screens/saved.c` (newest 16, DELETE asks again, COMPARE), SAVE on Antenna Check, the saved curve under the live one with CLEAR.
- [x] T127 [P] [US2] Design the 15 main-menu icons as SVG line drawings with Claude's design canvas, in the constitution's look (hairline, square, one colour), and check them in under `firmware/ui/icons/src/` (FR-026; contracts/ui-screens.md "Main menu") Done: the 15 paths of the design canvas's Main board, as drawn there, one SVG each in `firmware/ui/icons/src/`.
- [x] T128 [P] [US2] Write `tools/icongen/icongen.py`: SVG → 1-bit masks at the tile icon size, output `firmware/ui/icons/icons.c` into part B; record the size against the research R3 budget (depends on T127) Done: Pillow only (the paths flattened, M L H V C S A Z); 15 icons of 28 x 28, 1,680 bytes in part B (R3's budget: 22 KB, 6 KB used); `--check` in the host tests.
- [ ] T129 [P] [US2] Simulator scenario `tools/sim/scenarios/menu.c`, with golden hashes: the tile menu in both menu styles and both orientations, every tile opened with the jog alone and with touch alone, the Calibrate tile highlighted before calibration (FR-007, FR-026) Started: `tools/sim/scenarios/menu.c` (both menu styles, Calibrate highlighted, tiles opened) and the coverage walk (every tile with the jog alone and touch alone); the flipped orientation is still to do.
- [x] T130 [US2] Simulator mock-up of the tile menu at 320×480 for the owner to approve before T064: tile size, headings, whether it scrolls Built: `ui/screens/menu_tiles.c` in the simulator (`tools/sim/scenarios/tiles.c`, shots tiles_nocal, tiles, tiles_labels): it fits without scrolling (the last tile ends at y 471 of 480); waiting for the owner's approval. Approved by the owner, 2026-12-20.
- [x] T064 [US2] Replace the M0 readout. `firmware/ui/screens/menu.c` becomes the final main menu: the tile menu of FR-026 (depends on T128, T130), and `firmware/ui/screens/m0_readout.c` is removed. Done (owner approved the mock-up, 2026-12-20): `menu.c` is the tiles, the first screen; `m0_readout.c` is gone, Tune Mode doing its work; FR-001's harmonic note and FR-004's ROUGH moved to Tune and Antenna Check.
- [ ] T065 [US2] Measure sweep time against DS DT-2.0 on the same unit and band (SC-005), and record it in `docs/hardware-tests/M1.md`

**Checkpoint**: Stories 1 and 2 work together.

---

## Phase 5: User Story 3 - The GrimoireVNA look, settings and help (Priority: P1) · M1

**Goal**: the identity (tokens, fonts, contrast), full settings, help, About.

**Independent Test**: simulator golden checks for every screen, the contrast and token checks, help
fitting; on the unit, readability in daylight and in the dark.

### Tests for User Story 3 ⚠️

- [x] T066 [P] [US3] Simulator `tools/sim/scenarios/look.c`: the draw hook asserts every colour is a token, and that every text pair has at least 4.5:1 contrast (FR-020). Done as: the hook is in `tools/sim/sim_gfx.c` and checks every frame of every scenario, the coverage walk included (about 84,000 frames); a text's background is the last rectangle drawn under its centre, or the frame's; `look.c` runs last, self-tests the check, and reports. It found one pair: the unused PORT 2 labels on the calibration step (line_2 on ink_2, 1.6:1), now text_dim (5.2:1); the connector stays line_2
- [x] T067 [P] [US3] Simulator `tools/sim/scenarios/settings.c`: every help page fits. Done as: `tools/sim/scenarios/help.c` (with T073): every page in the full and the fallback fonts, at most 3 pages, nothing over the key bar; paging on a long text

### Implementation for User Story 3

- [x] T068 [US3] Write `firmware/ui/screens/statusbar.c` and apply the theme and fonts to every screen: title with a help mark, band, calibration state, battery. Done as: no separate file: the status bar is `scr_status()` in `ui/screens/layouts.c` (T033), used by every screen (title, help mark since T073, band, calibration state, battery); the theme and the three fonts on every screen are checked on every frame by the look check (T066)
- [ ] T069 [US3] Complete `firmware/ui/screens/settings.c` (FR-023) for data-model.md `Settings.brightness`, `Settings.orientation`, `Settings.jog_reverse`, `Settings.itu_region`, `Settings.z_ref`, `Settings.units`, `Settings.menu_style` and `Settings.language` (with T140). In progress: clock chip, brightness, orientation, jog direction, menu style, ITU region, units, reference (SWR against 50 or 75 ohm, `analysis/antenna.c` antenna_swr), date and time (T070), touch calibration (T071), update mode and About are in `ui/screens/settings_screen.c` (2026-12-21), each applied at once and saved; still to come: language (T140)
- [x] T070 [P] [US3] Write `firmware/ui/screens/datetime.c`: date and time, setting the RTC, and the "time unknown" state (research R12). Done as: NOW (date and time, or "Time unknown" while the RTC's year reads 00), the fields year to minute (from the clock, or the build day), SET writes the RTC in BCD with the weekday, seconds 00; opened from Settings
- [x] T071 [P] [US3] Write `firmware/ui/screens/touchcal.c`: touch calibration and test (data-model.md `Settings.touch_cal`). Done as: a test page (three crosses, a dot where each tap lands and how far off) with BACK, CALIBRATE, SAVE; CALIBRATE shows the two crosses NanoVNA-D uses (same raw slots) in portrait either way up, refuses readings too close together; the new calibration is used at once, SAVE keeps it, BACK restores the old. The crosses need the panel by nature: the coverage walk lists them as touch-only (SC-006 holds: the jog reaches every other function and leaves a calibration half done)
- [x] T073 [P] [US3] Write a help page for every screen in `firmware/ui/text.c`, and the help screen `firmware/ui/screens/help.c` (FR-024). Done as: the pages are in `ui/text/en.txt` (help.<screen>); each `screen_t` names its page; a tap on the title or the jog's push on the help mark (the walk's last place, owner 2026-12-21) opens it over the screen, BACK returns to the same place. Every page fits one page today; the screen pages longer texts (languages). Settings' help names the chips without FR-002's label table: the owner asked whether the chip can be detected instead (open)
- [x] T074 [P] [US3] Write `firmware/ui/screens/about.c`: version, hardware, clock chip, credits (Story 3, scenario 4). Done as: opened from the menu's About tile (Settings gains its About row with T069); the clock chip is the one chosen in Settings (detecting it is an open question); the M0 placeholder screen and its texts are gone, `ui/placeholder.c` keeps the portrait panel and display list memory
- [ ] T138 (after v1; owner, 2026-12-23) [US3] Write `firmware/ui/lang.c`: list `GRIMOIRE/LANG/*.TXT` by their own names, load the chosen one (UTF-8, multi-line help entries), fall back to English per id and per missing glyph, and write `EN.TXT` as the template (FR-027, research R17, data-model.md "Language file")
- [ ] T139 (after v1; owner, 2026-12-23) [P] [US3] Host tests `tools/host_tests/test_lang.c`: parsing, multi-line entries, a missing id, a glyph the fonts lack, a damaged file, the template round trip (EN.TXT written then read back gives the built-in table)
- [ ] T140 (after v1; owner, 2026-12-23) [US3] Add the language row to `firmware/ui/screens/settings.c` (data-model.md `Settings.language`) and a simulator scenario with a test language file, golden hashes of a translated screen and help page
- [ ] T075 [US3] Complete `docs/hardware-tests/M1.md`: daylight and dark readability, a first-time flow under 3 minutes (SC-001), jog-only and touch-only use. Run it.
- [ ] T076 [US3] (with T147) Release M1: tag, `.dfu`, SHA-256, and release notes in `docs/releases/M1.md` listing what was tested and what is simulator-only

**Checkpoint**: M1, the first GrimoireVNA release useful to hams.

---

## Phase 6: User Story 4 - Full-screen charts (Priority: P2) · M2

**Goal**: SWR, Smith, R+jX and return-loss charts with markers, compare, and the landscape view.

**Independent Test**: the chart markers read the same values as Antenna Check; the landscape view
and BACK keep the markers; compare draws under the live trace.

### Tests for User Story 4 ⚠️

- [ ] T077 [P] [US4] Simulator `tools/sim/scenarios/charts.c`: every chart type, markers agreeing with Antenna Check, compare, landscape and back, golden hashes in both orientations

### Implementation for User Story 4

- [x] T078 [US4] Write `firmware/ui/screens/chart.c`: chart data, two markers moved by the jog and by touch (FR-030, FR-031). Done as: SWR (against Settings' reference), return loss, R and X on Antenna Check's band with half a band each side; M1, M2 with their rows (frequency, SWR, impedance, return loss); the jog moves the selected marker a point, a tap places it; the push steps the chart, then KEYS; the trace buffer shared with Antenna Check (screens_trace)
- [x] T079 [P] [US4] Write `firmware/ui/screens/chart_smith.c`: the Smith chart with the 2:1 circle, and the part inside it distinguished (Story 4, scenario 4). Done as: the fourth chart in `ui/screens/chart.c` (shares the sweep, markers and rows): the reflection against Settings' reference (`antenna_gamma`), constant-R circles and X arcs, the 2:1 circle dashed, the trace thick and gold inside it, thin and amber outside; a tap puts the marker on the nearest point
- [x] T080 [US4] Add the landscape chart view to `firmware/ui/screens/chart.c` and `firmware/ui/gfx.c`, using the runtime orientation. BACK returns to portrait with the markers kept (FR-021). Done as: WIDE (VIEW) in portrait turns the panel (placeholder_landscape), the drawing (gfx 480 x 320) and the taps (input_set_landscape); the status and key bars read the size at run time (layouts.c), as chart.c does; the chart the full width, marker rows side by side; no help mark there; BACK (or a long push) returns to portrait with the markers kept; the chart always opens in portrait
- [x] T081 [US4] Add compare to `firmware/ui/screens/chart.c`: the saved trace under the live one, with its label (FR-032). Done as: the curve Saved Results' COMPARE puts under Antenna Check's (check_compare_curve), on its band and span, under the live one on SWR and return loss (a saved result holds the SWR only), legend "SAVED mm-dd hh:mm"
- [x] T082 [US4] Add the Charts tile to the main menu (FR-026; there is no Advanced menu). Done with T078: the tile opens the chart
- [x] T146 [US4] The measuring tools' shared range (FR-035): `tool_range()` in `chart.c`, kept in `Settings.range_lo/hi`; a RANGE key for modules (`gv_view_t.range`, `api->range`); Loss/Gain, Filter Check (its curve swept by decades, then its edges) and Dip Finder (by decades) over it (owner, 2026-12-23)
- [x] T144 [US4] S21 and S21 phase charts, the Traces chart (up to four quantities, FR-033) and the chart's bandwidth (FR-034), in `firmware/ui/screens/chart.c`; the setup list behind SPAN; `measure_progress()` in place of NanoVNA-D's sweep line (owner, 2026-12-22)
- [ ] T131 (after v1; owner, 2026-12-23) [US4] Add the streamed sweep to `firmware/measure/measure.h` and `sweep.c`: up to 1,001 points in batches of up to 201, each batch handed to a consumer callback before the next is measured; each batch corrected with the calibration in use (research R14, FR-008)
- [ ] T132 (after v1; owner, 2026-12-23) [P] [US4] Write `firmware/ui/screens/trace.c`: the packed chart trace of data-model.md "Chart trace" (min/max per column, decimated Smith points, exact marker points), filled from the batches; `chart.c` and `chart_smith.c` draw from it (depends on T131)
- [ ] T133 (after v1; owner, 2026-12-23) [P] [US4] Write `firmware/storage/spool.c`: the raw point spool of data-model.md "Raw point spool", written between batches and read back by point; `copy_sweep` and the exports use it (depends on T131)
- [ ] T134 (after v1; owner, 2026-12-23) [P] [US4] Host tests `tools/host_tests/test_trace.c` and `test_spool.c`: min/max per column and Smith decimation against a known curve, fixed-point clamping, marker values exact; spool round trip and "No SD card" (simulated card)
- [ ] T135 [US4] On the unit, record in `docs/hardware-tests/M2.md`: a band read with a range calibration against the same band with a band-only calibration (research R14, the interpolation check)

---

## Phase 7: User Story 5 - Cables, filters and chokes (Priority: P2) · M2

**Goal**: Cable Check, Coax Test, Loss/Gain, Filter Check and Choke Check, with the THRU step.

**Independent Test**: RG-58 of known length, a low-pass filter and a choke, compared with a hand
calculation or NanoVNA-D.

### Tests for User Story 5 ⚠️

- [x] T083 [P] [US5] Host tests `tools/host_tests/test_cable_port2.c`: length, loss, Z0, velocity factor, filter type and choke ohms against known answers. Done as: `test_cable.c` (length, open/short, loss, too long, loaded, Z0, velocity factor) and `test_port2.c` (filter types and edges, harmonics, reference, choke ohms)
- [x] T084 [P] [US5] Simulator `tools/sim/scenarios/port2.c`: every screen, plus the missing-THRU offer (FR-042). Done as `tools/sim/scenarios/tools.c` (the simulator's PORT 2 models: through, attenuator, low-pass, band-pass, choke) and the Cable Check part in `cable.c`

### Implementation for User Story 5

- [x] T085 [P] [US5] Write `firmware/analysis/cable.c`: cable and coax analysis (data-model.md `Settings.coax_type`). Done: pure over a sweep (antenna_sweep_t), with the coax types
- [x] T086 [P] [US5] Write `firmware/analysis/port2.c`: filter and choke analysis. Done: pure over an S21 sweep (port2_sweep_t)
- [x] T087 [US5] Write `firmware/ui/screens/cable.c`: Cable Check and the loss table (FR-040). Done as (in `cable_screen.c`: the build names objects by file name): HF range swept continuously; coax type (Settings.coax_type, Custom coax_vf by jog or keypad); length in m or ft; far end open, shorted (distance), loaded, too long; loss on the band in use and an HF table; the Cable tile. Short cables on a VHF sweep (DipStick) not yet
- [x] T088 [US5] Write `firmware/ui/screens/coaxtest.c`: Coax Test (FR-041). Done as a built-in module, `modules/coaxtest.c` (owner, 2026-12-21: the tools as modules in part C), opened by its menu tile
- [x] T089 [US5] Write `firmware/ui/screens/port2.c`: Loss/Gain, Filter Check, Choke Check, and the THRU step offer (FR-042). Done as built-in modules `modules/lossgain.c`, `filtercheck.c`, `chokecheck.c`; the THRU step is asked for in words (the module API's cal_steps): opening Calibrate from a module is not in API v1
- [ ] T090 [US5] Write and run `docs/hardware-tests/M2.md` (charts against Antenna Check, RG-58, filter, choke). Release: T147.

**Checkpoint**: M2. The whole DipStick feature set, in GrimoireVNA's style, plus big charts.

---

## Phase 8: User Story 6 - Add measurements from the SD card (Priority: P2) · M3

**Goal**: the module loader with API v1, USB drive mode, the module kit, Dip Finder.

**Independent Test**: copy modules over USB drive mode from Linux, Windows and macOS, open them,
and check the refusal cases (contracts/usb-drive.md, contracts/module-api.md).

### Tests for User Story 6 ⚠️

- [x] T091 [P] [US6] Host tests `tools/host_tests/test_loader.c`: the loader's checks in contract order, with each message; built-in and card modules with the same id (newer card runs, same version keeps the built-in, a refused card module leaves the built-in usable) (data-model.md `Module.name`, `Module.description`, `Module.api_version`, `Module.load_size`, `Module.mem_size`, `Module.crc32`). Done: 22 checks (the checks in order, each with its fault; the choice: newer card, same version, refused card on its row, nothing usable)
- [x] T092 [P] [US6] Host tests `tools/host_tests/test_msc.c`: port DS `tools/test_msc.c` (28 checks), and add the Bulk-Only Mass Storage Reset case (research R9). Done: 33 checks; the endpoint's side of the reset is checked in Renode (T098)
- [x] T093 [P] [US6] Simulator `tools/sim/scenarios/modules.c` (the list, refusals, no card, card copies, Dip Finder, the views) and `scenarios/usbdrive.c` (USB drive, 2026-12-22):
  - the module list, opening, refusals, and nothing loaded at power-on;
  - USB drive states, DONE by jog and by touch with the quirk models;
  - no card (built-in modules still listed and run).

### Implementation for User Story 6

- [x] T094 [US6] Write `modules/grimoire_module.h` and `firmware/modules/api.c`: the API v1 table (sweep, points, calibration state, band, Z reference, formatting, redraw, keypad, files, time, tick, copy_sweep) and the three view kinds (contracts/module-api.md). Done: keypad() takes a done() callback (the keypad is a screen)
- [x] T095 [US6] Write `firmware/modules/loader.c`, from DS's prototype `dt_mods.c`: the `GVM1` header (with id, version and flags), built-in modules from part C, `GRIMOIRE/MODULES`, one row per id with the newer version chosen, the checks in contract order, and the module RAM at 0x20006800 (data-model.md `Module.api_version`, `Module.load_size`, `Module.mem_size`, `Module.crc32`)
- [ ] T096 [US6] Write `firmware/ui/screens/module_view.c`: drawing the list, big-number and chart views, including landscape for charts. Done but landscape
- [x] T097 [US6] Write `firmware/ui/screens/modules.c`: the module list, with the USB drive row and per-row messages (data-model.md `Module.name`, `Module.description`). Done; the list scrolls one row ahead, so touch alone reaches every row
- [x] T098 [US6] Write `firmware/drivers/usb/msc.c` (from DS's prototype `dt_msc.c`) and `firmware/drivers/usb/usbdrive.c` (from its `dt_usbdrive.c`): the BOT-reset fix, and the flag that keeps the shell quiet (contracts/usb-drive.md). Done, served by the main loop; two faults of the prototype fixed (a reset during a card read was lost; data toggles after Clear Halt), both checked in Renode. Not run on a unit yet (T103)
- [x] T099 [US6] Write `firmware/ui/screens/usbdrive_screen.c`: DONE only, the session states (contracts/usb-drive.md, session rule 5)
- [x] T100 [P] [US6] Write the module kit: `modules/mod.ld`, `modules/crt.c`, `modules/Makefile`, `modules/gvm_pack.py` (from the DS prototype), with the `GV_MOD_HOST` PC build
- [x] T101 [US6] Port Dip Finder to `modules/dips.c`, from DS's prototype `modules/dips.c`, using the list view
- [ ] T102 [P] [US6] Write `docs/user/modules.md`: installing modules through USB drive mode, and the warning to trust their source
- [x] T136 [US6] Add part C to `firmware/platform/h4.ld`, `memmap.h` and the `.dfu`/`.hex` packing: built-in modules linked with code in flash and data at 0x20006800, a build mark at each end checked by part A, and the header fields for a built-in module's data (contracts/module-api.md "Built-in modules", research R16). Done: `.gv_partc` (code and constants) and an OVERLAY at the module RAM for each module's data, its image in part C, copied by modrun.c before init; the heap stops below the module RAM (`__heap_reserve__`); marks checked by `builtin.c` (no built-in module offered when they fail); the `.dfu` has three elements; Dip Finder built in
- [x] T137 [US6] Build switch in `modules/Makefile` and the firmware Makefile: the same module source built as a card file (`.GVM`) or into part C; the choice per module is recorded in `modules/README.md` with its sizes (FR-055). Done: the same source with `GV_MOD_BUILTIN` (the firmware) or for the card; the steps and sizes in `modules/README.md`
- [ ] T103 [US6] Write and run `docs/hardware-tests/M3.md`: copy, eject and DONE on Linux, Windows and macOS; a built-in module without a card; a newer card module replacing it; DONE by jog and by tap; open a copied module; the corrupted and API-2 refusals; SC-007 timing. Release: T147.

**Checkpoint**: M3. New measurements are installed without reflashing.

---

## Phase 9: User Story 7 - More measurements, as modules (Priority: P3) · M4

**Goal**: the six further v1 modules (FR-060), and Touchstone snapshots (FR-061).

**Independent Test**: each module against a simulated part with a known answer, then a reference
part on the unit.

### Tests for User Story 7 ⚠️

- [ ] T104 [P] [US7] Write `tools/sim/parts.c`: simulated parts with known answers (a crystal, a trap, LC loads, an open line, a cable with a fault, a component with self-resonance)

### Implementation for User Story 7

- [x] T105 [P] [US7] Write `modules/lcmatch.c`: every L-network solution, with standard-value suggestions (Story 7, scenario 2). Done as a card file (4.4 KB), at one frequency (FREQ); E12 parts, the pair with the lowest SWR. Tests: `tools/host_tests/test_lcmatch.c` (60,000 loads), `tools/sim/scenarios/lcmatch.c`. On the unit against a known load: still to do (T112)
- [x] T106 [P] [US7] Write `modules/crystal.c`: crystal parameters (fs, fp, Rm, Lm, Cm, C0, Q) (Story 7, scenario 3). Done as a card file (3.5 KB): the crystal between the ports, found within 1 % of what is printed on it, a line fitted through its reactance; its circuit drawn. Tests: `tools/host_tests/test_crystal.c`, `tools/sim/scenarios/crystal.c`. On the unit against a known crystal: still to do (T112)
- [ ] T107 [P] [US7] Write `modules/linez0.c`: line Z0 from an open line
- [ ] T108 [P] [US7] Write `modules/tdr.c`: fault distance using `copy_sweep` and an FFT. If it can't fit in 6 KB, record that and move it to a core screen (research R13).
- [ ] T109 [P] [US7] Write `modules/logger.c`: the antenna logger, writing CSV to `GRIMOIRE/LOGS/` on the tick, with "time unknown" (data-model.md, Log entry and snapshot)
- [x] T110 [P] [US7] Component check: `modules/rlc.c`, RLC Meter (owner, 2026-12-23): capacitor, coil or resistor, its value, series resistance, Q and self-resonance over the shared range, with the error to expect, and its impedance on log scales (CHART; owner, 2026-12-23); built in only (over 6 KB). Tests: simulated parts with strays and noise in `tools/sim/scenarios/tools.c`. On the unit against known parts: still to do (T112)
- [ ] T111 [US7] Write `firmware/storage/snapshot.c`: Touchstone `.s1p` and `.s2p` files in `GRIMOIRE/SNAP/` with their date and time (FR-061; contracts/storage-format.md)
- [ ] T110a [P] [US7] Counter (owner, 2026-12-29): `modules/counter.c`, a card file, on `firmware/measure/receiver.c`: signals on PORT 2 found by a scan, one measured through the IF, the crystal's error taken from a 10 MHz reference. Tests: `tools/host_tests/test_counter.c`, `tools/sim/scenarios/counter.c`. On the unit against a 10 MHz reference: still to do
- [ ] T110b [P] [US7] Modulation (owner, 2026-12-30): `modules/modmeter.c`, a card file, on `firmware/measure/demod.h`: FM deviation or AM depth, rate, shape and a picture, from some 1 Hz to 10 kHz. Tests: `tools/host_tests/test_modmeter.c`, `tools/sim/scenarios/modmeter.c`. On the unit against the owner's generator: still to do
- [ ] T110c [P] [US7] Generator (owner, 2027-01-01): `modules/siggen.c`, a card file, on `source_set` and `source_play` (`firmware/measure/receiver.c`): a carrier, on and off, FSK or FM out of PORT 1. Tests: `tools/host_tests/test_siggen.c`, `test_si5351.c`, `tools/sim/scenarios/siggen.c`. On the unit, with scope and SDR: still to do
- [ ] T112 [US7] Add an on-unit check for each module, against its reference part, to `docs/hardware-tests/M4.md`

---

## Phase 10: User Story 8 - Use PC software (Priority: P3) · M4

**Goal**: NanoVNA-D compatibility proven by recorded transcripts, and the screen recovering after
PC sweeps.

**Independent Test**: replay the transcripts on the PC; on the unit, run each application's sweep,
export and screenshot (SC-008).

### Tests for User Story 8 ⚠️

- [ ] T113 [P] [US8] Record transcripts from NanoVNA-Saver, NanoVNA-App, WebVNA and the nanovna-dipstick.com installer against a unit running NanoVNA-D, into `tools/transcripts/<app>-<version>.txt` (contracts/serial-commands.md, test method). This needs the unit flashed with NanoVNA-D for the recording.
- [ ] T114 [US8] Write `tools/host_tests/test_transcripts.c`: replay every transcript against the shell built for the PC with a simulated sweep, checking each reply's shape and values

### Implementation for User Story 8

- [ ] T115 [US8] After any sweeping or sweep-changing command, the screen in use re-sweeps its own range with its own calibration (FR-071): changes in `firmware/shell/commands.c` and `firmware/ui/screens/screen.h`
- [ ] T116 [US8] Map `cal`, `save` and `recall` onto calibration files on the SD card in `firmware/shell/commands.c` (contracts/serial-commands.md, rule 4)
- [ ] T117 [US8] Update contracts/serial-commands.md from the transcripts: the required set, and the commands kept in debug builds only
- [ ] T118 [US8] Run the SC-008 and `reset dfu` checks in `docs/hardware-tests/M4.md`. Release M4, which is v1 (`docs/releases/v1.md`).

**Checkpoint**: v1 is complete.

---

## Phase 11: Polish & Cross-Cutting Concerns

- [ ] T147 The first release, a beta over M0 to M3 (owner, 2026-12-23): the test runs of M0 to M3 recorded, a tag, the `.dfu` with its SHA-256, the card's `GRIMOIRE` folder (fonts, help), and release notes in `docs/releases/beta1.md` listing what is untested (constitution VIII). After T052, T075, T090, T103
- [ ] T119 [P] Write `docs/user/manual.md`, with a picture of every screen from the simulator's golden screenshots
- [ ] T120 [P] Update `README.md`: status, installing, recovery, credits
- [ ] T121 Add a reproducibility job to `.github/workflows/ci.yml`: two clean builds with the same `SOURCE_DATE_EPOCH` must give the same `.dfu` SHA-256 (quickstart, release check)
- [ ] T122 Review the flash budget against research R3, recording the actual sizes in `docs/releases/budget.md`. If it's tight, apply its levers in order (font subsetting, compressed help, non-core screens to modules).
- [ ] T123 Run quickstart.md end to end
- [ ] T124 SC-003: find a Si5351 unit and an SWC5351 unit (DipStick testers, hugen79), run `docs/hardware-tests/M0.md` on each, and record the results
- [ ] T125 Re-check constitution compliance for the v1 release, and the owner reviews `LICENSE-ADDITIONAL-TERMS.md`

---

## Dependencies & Execution Order

### Phase Dependencies

- **Setup (Phase 1)**: none. T002 should come before T006.
- **Foundational (Phase 2)**: after Setup. Blocks every story.
- **US1 (Phase 3, M0)**: after Foundational.
- **US2 (Phase 4) and US3 (Phase 5), M1**: after US1, because they need calibration and storage.
  US2 and US3 can proceed in parallel, except that T068 (applying the theme) touches US2's screens,
  so do it after T058 to T062.
- **US4 (Phase 6) and US5 (Phase 7), M2**: after M1. They are independent of each other.
- **US6 (Phase 8, M3)**: after M1. It needs the screen framework and settings, not the charts; its
  chart view (T096) reuses T078 if M2 is done, otherwise it draws a simpler chart until then.
- **US7 (Phase 9, M4)**: after US6, because it needs the loader and API v1.
- **US8 (Phase 10, M4)**: T113 can run any time a NanoVNA-D unit is free; T114 to T118 come after
  US1.
- **Polish (Phase 11)**: after US8. T124 can run whenever such units are available.

### Within each story

The tests are written first and fail. Then storage and analysis, then screens, then the on-unit
procedure, then the release.

## Parallel Examples

```text
# Foundational drivers (different files):
T016 si5351.c  T017 tlv320aic3204.c  T018 lcd_st7796s.c  T019 sd_spi.c  T020 touch.c/buttons.c  T021 flash/battery/rtc  T022 usbcfg.c

# US1 tests together:
T037 test_storage.c  T038 test_calsel.c  T039 calibrate.c (sim)  T040 first_start.c (sim)

# US7 modules (one file each):
T105 lcmatch.c  T106 crystal.c  T107 linez0.c  T108 tdr.c  T109 logger.c  T110 rlc.c
```

## Implementation Strategy

### MVP first

1. Phases 1 and 2, then **US1 (M0)**: an accurate, recoverable instrument, checked against
   NanoVNA-D. Stop and validate on the unit.
2. **US2 and US3 (M1)**: the first release worth handing to hams. This is the real MVP.

### Incremental delivery

- **M2** adds charts and the PORT 2 checks.
- **M3** adds modules and USB drive mode. From then on, features grow without reflashing.
- **M4** adds the remaining modules and proven PC compatibility, which is v1.
- Every milestone ends with a `.dfu`, green CI, a recorded on-unit run and release notes
  (constitution VIII).

### Notes

- **Import tasks** (T003, T004, T012, T016 to T027, T034, T092, T095, T098, T100, T101) copy proven
  code. Each adds its entry to `CREDITS.md` in the same commit.
- **Hardware-only results** are recorded as such. Anything not run on a unit is listed as
  simulator-only in the release notes.
- Commit messages carry no AI co-author trailers (constitution: workflow).
