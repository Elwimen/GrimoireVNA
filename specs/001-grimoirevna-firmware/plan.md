# Implementation Plan: GrimoireVNA Firmware v1

**Branch**: `001-grimoirevna-firmware` (work on `main`) | **Date**: 2026-12-19 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/001-grimoirevna-firmware/spec.md`

## Summary

GrimoireVNA is a NanoVNA-H4 firmware. It is built by **importing and restructuring** proven GPLv3
code, not by forking it:
- DipStick DT-2.0 test 7, which carries NanoVNA-D's measurement core, the two-part flash layout,
  the portrait UI and the PC simulator;
- the `overlay-poc` module and USB drive prototype, proven on a 4.3_MS unit on 2026-12-19;
- the clock-chip band tables from hugen79 1.2.52.

On that base it adds:
- the GrimoireVNA identity: the albamaga palette, and Bricolage Grotesque, Inter and JetBrains
  Mono rendered to bitmap fonts;
- runtime landscape charts;
- a new versioned calibration store, with no import;
- a module API v1 rich enough for the Story 7 modules;
- date and time;
- recorded-transcript tests for NanoVNA-D serial compatibility.

Every imported file keeps its notice and is listed in `CREDITS.md`. Delivery follows the spec's
milestones M0 to M4. Each ends in a reproducible `.dfu` file, passing tests and a recorded on-unit
run. Technical decisions are in [research.md](research.md).

## Technical Context

**Language/Version**: C11 for the firmware. CI uses `arm-none-eabi-gcc` 13.2 (the Ubuntu 24.04
package). Python 3 for tools (font generator, module packer, transcript replay).

**Primary Dependencies**:
- ChibiOS: the RT kernel (GPLv3) and the HAL (Apache-2.0), vendored as in DT-2.0;
- FatFs (BSD-style);
- the fonts Bricolage Grotesque, Inter and JetBrains Mono (SIL OFL), as generated bitmaps;
- PIL (Pillow), for the font generator only.

**Storage**:
- On-chip flash: settings only, in a versioned format with `GVC1` records. See
  [contracts/storage-format.md](contracts/storage-format.md).
- The SD card (FAT32): the `GRIMOIRE/` folder for calibrations and saved results (`GVC1` files,
  research R15), modules, logs and snapshots.

**Testing**:
- The PC simulator (`tools/sim`): scripted scenarios, golden screenshot hashes, ASan and UBSan.
- Host unit tests (`tools/host_tests`): analysis maths, storage, the mass-storage protocol, the
  module loader, serial transcripts.
- On-unit procedures (`docs/hardware-tests/`), one per milestone.

**Target Platform**: NanoVNA-H4 REV 4.x. STM32F303CC at 72 MHz with 256 KB flash, 40 KB RAM
(32 KB guaranteed) and 8 KB CCM. A 480×320 ST7796S LCD on the SPI bus it shares with the SD card.
An Si5351, MS5351 or SWC5351 clock generator. A TLV320AIC3204 codec.

**Project Type**: embedded firmware, plus a host simulator, a module kit and Python tools.

**Performance Goals**:
- An Antenna Check sweep is no slower than DipStick DT-2.0 (SC-005).
- Tune Mode updates at least 4 times a second.
- A USB drive shows up on the PC within 10 seconds.
- Copying a module from a PC to a usable module on the unit takes under 1 minute (SC-007).

**Constraints**:
- Part A ≤ 142 KB, part B ≤ 22 KB.
- Fixed RAM ≤ 0x20006800 (26 KB), with 6 KB of module RAM above it.
- The 8 KB CCM is CPU-only.
- The stock factory calibration area (0x08023800 to 0x08028000) is never written.
- No dynamic allocation.
- One image for all three clock chips.
- Everything is reachable with the jog alone and with touch alone.

**Scale/Scope**:
- 8 user stories and about 25 screens (contracts/ui-screens.md).
- 7 v1 modules.
- About 15 required serial commands.
- [Inference] An estimated 20,000 to 30,000 lines including tests, most of them imported.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | How the plan complies | Gate |
|---|---|---|
| I. GPLv3 With Attribution | All code is GPLv3-compatible (ChibiOS RT GPLv3, HAL Apache-2.0, FatFs BSD-style, fonts OFL). `CREDITS.md` and kept notices for every imported file. `LICENSE-ADDITIONAL-TERMS.md` is written in M0 (task) and is in place before the first release. | PASS |
| II. The Hardware Is the Budget | The memory map in R3, enforced by linker assertions. Flash budget table with estimates, checked in M1. One image with runtime chip selection (R4). Factory calibration area untouched. Image as `.dfu`/`.hex`. | PASS |
| III. Simulator First | `tools/sim` from DipStick, with the hardware quirks modelled (two already in the prototype). Golden hashes and sanitizers in CI. On-unit procedures per milestone. | PASS |
| IV. Measurements You Can Trust | Measurement core imported unchanged. SC-002 comparison against NanoVNA-D in each milestone's on-unit procedure. New versioned storage with verified writes (R5). Calibration state on every reading. Analysis host tests with known answers. | PASS |
| V. Clear to Read | DipStick's interaction model and screens. Tokens and fonts (R7). Jog-only and touch-only coverage tested in the simulator (SC-006). Contrast checked: the lowest-contrast token is 5.6:1. | PASS |
| VI. A Small Core, Plus Modules | Core and module split as in the spec. API v1 contract. Header with id, version and CRC. Built-in modules in part C and card modules from one source (1.1.0, research R16). Nothing loads at power-on. Kit and examples in `modules/`. | PASS |
| VII. Compatible | NanoVNA-D shell kept. Required subset and transcript replay ([contracts/serial-commands.md](contracts/serial-commands.md)). DFU never disabled. Option bytes never written. | PASS |
| VIII. Milestones You Can Flash | M0 to M4 as in the spec, each with a `.dfu`, tests, an on-unit record and release notes. | PASS |

**Recorded risks** (risks, not violations):
- Only an MS5351 unit is available for the per-chip check in SC-003. Si5351 and SWC5351 results
  stay "simulator only" until units are found.
- The flash budget has about 13 KB of slack, based on estimates (16 KB before the menu icons of FR-026).
- Sweeps longer than 201 points are streamed, not held (research R14): RAM stays as in R3.
- The golden screenshot checks depend on the compiler version (R2), so CI pins it.

**Post-design re-check (after Phase 1)**: PASS. The contracts and the data model add no dependency
or structure that breaks any principle. The module API v1 additions stay within the 6 KB module
RAM, and TDR has a fallback (R13).

## Project Structure

### Documentation (this feature)

```text
specs/001-grimoirevna-firmware/
├── plan.md              # This file
├── research.md          # Phase 0: decisions R1-R13
├── data-model.md        # Phase 1: entities, fields, states
├── quickstart.md        # Phase 1: build, simulate, flash, validate
├── contracts/
│   ├── serial-commands.md   # NanoVNA-D compatibility subset and transcript tests
│   ├── module-api.md        # .GVM file format and module API v1
│   ├── usb-drive.md         # USB drive mode behaviour and SCSI subset
│   ├── storage-format.md    # flash records, SD layout, calibration and log files
│   └── ui-screens.md        # screen inventory: keys, jog, touch, help
├── checklists/requirements.md
└── tasks.md             # Phase 2 (/speckit-tasks)
```

### Source Code (repository root)

```text
firmware/
├── Makefile                 # TARGET H4 only; size and RAM report; .dfu/.hex output
├── main.c                   # start-up, threads, main loop
├── platform/                # board pins, clocks, linker scripts (two-part image), ChibiOS config
├── drivers/
│   ├── si5351.c             # + band tables from hugen79 1.2.52 (R4)
│   ├── tlv320aic3204.c      # codec, I2S DMA
│   ├── lcd_st7796s.c        # LCD and shared SPI bus arbitration
│   ├── sd_spi.c             # SD card sector access (+ card size from CSD)
│   ├── touch.c, buttons.c   # resistive touch watchdog, jog (press-edge interrupts)
│   ├── rtc.c, battery.c, flash.c
│   └── usb/                 # serial-over-USB config, mass storage (msc.c, usbdrive.c)
├── measure/                 # sweep, IF DSP, calibration and error correction, vna_math
├── analysis/                # dip, bandwidth, cable, coax, filter, choke, matching
├── storage/                 # GVC1 records: settings (flash); calibrations, saved results (SD, R15)
├── ui/
│   ├── gfx.c                # strip renderer with runtime orientation (R6)
│   ├── theme.c              # the one theme from the constitution's tokens
│   ├── fonts/               # generated bitmap fonts (part B)
│   ├── icons/               # main-menu icons: SVG sources (src/), generated 1-bit masks (part B)
│   ├── text.c               # every on-screen string and help page (FR-025)
│   ├── input.c              # jog and touch dispatch, long press, BACK
│   └── screens/             # one file per screen family (check, tune, charts, cable, port2,
│                            #  calibrate, settings, modules, usb drive, help, about, the tile menu)
├── modules/                 # module loader (built-in and card) and API v1 implementation (firmware side)
└── shell/                   # NanoVNA-D compatible commands (+ GrimoireVNA's own)
modules/                     # module kit: grimoire_module.h, mod.ld, crt.c, Makefile, gvm_pack.py
├── dips.c  lcmatch.c  crystal.c  linez0.c  tdr.c  logger.c  component.c
third_party/
├── ChibiOS/                 # vendored as in DT-2.0
├── FatFs/
└── fonts/                   # TTF sources + OFL licences
tools/
├── sim/                     # PC simulator, golden hash files, hardware-quirk models
├── host_tests/              # unit tests: analysis, storage, msc, loader, serial transcripts
├── fontgen/                 # TTF → anti-aliased bitmap fonts (from DipStick dtfont.py)
├── icongen/                 # SVG → 1-bit icon masks for the main menu
└── transcripts/             # recorded PC-app sessions (serial compatibility)
docs/
├── hardware/                # H4 REV 4.3/4.4 schematics and notes
├── hardware-tests/          # on-unit procedures and results, one per milestone
├── releases/               # release notes per milestone (tested vs simulator-only), budget record
└── user/                    # user manual
.github/workflows/ci.yml
CREDITS.md  LICENSE  LICENSE-ADDITIONAL-TERMS.md  README.md
```

**Structure Decision**: one firmware tree split by layer: drivers, then measurement, analysis,
storage, UI and modules. DipStick includes its modules into its base files with `#include`;
GrimoireVNA compiles each layer as its own files, so dependencies are visible and each layer can
be unit-tested on the PC. The module kit and the tools sit beside the firmware, and are built and
tested by CI.

## Milestones

| Milestone | Stories | Content | Done when |
|---|---|---|---|
| **M0** | 1 (+ serial core) | Repository structure, import with credits, `GVC1` storage, the hugen79 band tables with runtime chip selection, calibration wizard, sweep, minimal screens, NanoVNA-D shell | SC-002 checked against NanoVNA-D on the 4.3_MS unit. Storage survives power cycles and an update. DFU recovery tested. |
| **M1** | 2, 3 | New theme and fonts, Antenna Check, Tune, Multi-band, bands, keypad, settings, help, About | Golden screenshots for every screen. Jog-only and touch-only tests. On-unit daylight readability. |
| **M2** | 4, 5 | Charts with runtime landscape, markers and compare. Cable Check, Coax Test, Loss/Gain, Filter Check, Choke Check. | Charts and markers checked against Antenna Check values. PORT 2 checks against reference parts. |
| **M3** | 6 | Module loader and API v1, USB drive (from the prototype, with the reset fix), module kit, Dip Finder | Linux, Windows and macOS copy; refused-module cases; SC-007. |
| **M4** | 7, 8 | The other six modules. Serial transcripts replayed. Date and time. | Each module against known answers. SC-008 with each PC application. |

## Complexity Tracking

No constitution violations to justify.
