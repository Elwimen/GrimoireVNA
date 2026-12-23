# GrimoireVNA Constitution

GrimoireVNA is an antenna and network analyzer firmware for the NanoVNA-H4. These principles
decide every specification, plan and change. Where a principle says MUST, a change that breaks
it is not merged.

## Core Principles

### I. GPLv3 With Attribution (NON-NEGOTIABLE)

- All firmware source is licensed GPL-3.0-or-later.
- The project adds terms under section 7 of the GPL, kept in `LICENSE-ADDITIONAL-TERMS.md`, before
  the first release:
  - (b) author attributions, including the credits on the About screen, MUST be kept;
  - (c) modified versions MUST be marked as changed and MUST NOT present themselves as
    GrimoireVNA;
  - (e) no rights are granted to the GrimoireVNA name or logo.
- Every file taken from another project keeps its original copyright and license notice, and
  gains a line saying it was modified for GrimoireVNA.
- `CREDITS.md` records the origin of every imported file: source project, file, commit and
  authors.
- Every third-party component (code, fonts, data tables) MUST be GPLv3-compatible, and its
  license text is kept in the repository. Fonts are SIL OFL and are embedded as bitmaps with their
  license.

Rationale: the firmware builds on NanoVNA-D, DipStick and hugen79's work, which are GPLv3. The
project keeps credit where it is due and protects its name, while allowing what the GPL allows.

### II. The Hardware Is the Budget

- The target is the NanoVNA-H4, hardware revisions 4.x (STM32F303CC). One release image MUST
  support all three clock generator chips: Si5351, MS5351 and SWC5351. The chip is chosen in
  Settings, not by building separate images.
- Fixed RAM (data, bss and stacks) MUST stay within the 32 KB that every H4 is guaranteed
  (0x20000000 to 0x20008000), including the RAM reserved for modules. The RAM
  above that (0x20008000 to 0x2000A000) is for card modules only, and only on a unit where it has
  passed the firmware's test at that start: ST rates it on one of the two versions of the chip, and
  H4s have either. No other part of the firmware may use it or depend on it. The 8 KB CCM is
  CPU-only: nothing that DMA reads or writes may be placed there.
- The firmware MUST never write to the stock firmware's factory calibration slot
  (0x08023800 to 0x08028000). Release images MUST NOT carry bytes over it: use `.dfu` or `.hex`
  files, never a `.bin` that spans it.
- These limits are enforced by linker assertions and reported by CI on every build. A change that
  breaks a budget fails the build. It does not get a warning.

Rationale: the H4 has 256 KB of flash and 40 KB of RAM, with no frame buffer possible. Every
feature lives inside those numbers, and a lost factory calibration cannot be recovered.

### III. Simulator First (NON-NEGOTIABLE)

- Every screen, input path and analysis algorithm builds from the same sources for a PC simulator.
- The simulator runs scripted tests with address and undefined-behaviour sanitizers, and checks
  each screen against golden screenshot hashes.
- A new feature arrives with simulator tests. A change that is meant to alter a screen updates
  its golden hash on purpose; a refactor passes without touching any golden hash.
- The simulator MUST model the hardware behaviours known to cause bugs:
  - buttons interrupt on the press only;
  - reading a touch disarms the touch interrupt;
  - the LCD and SD card share one SPI bus;
  - the CCM cannot be reached by DMA;
  - each clock generator chip has its own band table.
- Paths only a unit can exercise (USB, SD, RF chain, DFU, flash storage) have a written on-unit
  test procedure in `docs/hardware-tests/`. Its results are recorded before a release.
- Anything that has only run in the simulator is called that, everywhere it is reported.

Rationale: the simulator finds most bugs in seconds. The DONE-key bug in the USB drive prototype
showed that the simulator must model the hardware's quirks, not ideal behaviour.

### IV. Measurements You Can Trust

- At every milestone, on the same unit with the same calibration and the same load, results MUST
  agree with NanoVNA-D. The tolerances are stated in the specification and checked on hardware.
- Calibrations, settings and saved results MUST survive firmware updates. Stored data carries a
  format version, and a newer firmware migrates older data or keeps it untouched.
- No reading is shown without its calibration state: calibrated, rough (a wide-range
  calibration), or none. Readings in a range with no calibration get no verdict.
- Every analysis (SWR dip, bandwidth, impedance, cable length and loss, Z0, matching, crystal,
  filter, choke) is documented with its formula and source, and has host unit tests with known
  answers.

Rationale: an analyzer that is easy to read but wrong is worse than none.

### V. Clear to Read

- DipStick's way of working:
  - one task per screen;
  - the answer as one large number or a short verdict;
  - plain English, with no jargon where a plain word works;
  - a help page for every screen.
- Every screen MUST be usable with the jog alone and with touch alone. BACK and long press behave
  the same on every screen.
- The visual identity is ArtCraft-inspired: square corners, hairline rules, and monospaced labels
  and numbers. It uses only these named colour tokens from the albamaga.org palette:

  | Token | Hex |
  |---|---|
  | ink | `#0B0B0D` |
  | ink-2 | `#15151A` |
  | gold | `#F8D060` |
  | gold-deep | `#C9912B` |
  | paper | `#F6F3EA` |
  | paper-2 | `#EFEBDE` |
  | muted | `#8C8884` |
  | line | `#2A2A30` |
  | line-2 | `#3A3A40` |

  line is for hairlines, dividers and chart grids; line-2 for key borders and inactive outlines.
  Neither carries text.

  Colours are never hard-coded outside the theme definition.
- Fonts: Bricolage Grotesque for titles, Inter for text, JetBrains Mono for numbers and labels.
  All are rendered to anti-aliased bitmap fonts by a checked-in generator.
- Text contrast is at least 4.5:1 against its background. Colour never carries meaning alone; it
  is always paired with text, a symbol or a rating.

Rationale: the unit is used outdoors, in one hand, by people who are not RF engineers. Its look
belongs to the project.

### VI. A Small Core, Plus Modules

- The core holds what every user needs:
  - measuring and calibrating;
  - Antenna Check, Tune, the charts and the PORT 2 checks;
  - settings, storage, USB;
  - the module loader.
- Everything else is a module, run through a versioned API and started on demand, with its data
  in a fixed RAM area. Within one major API version, the API only grows by adding to the end.
- A module is either **built in**, in the firmware image's flash and updated with the firmware,
  or **a file on the SD card**, loaded into the fixed RAM area. Both are built from the same
  source against the same API. Whether a module is built in is decided per module, from its size
  and its use, once it exists.
- Every module carries a header with a magic number, an ID, a version, its API version, its sizes
  and a CRC-32. The firmware refuses any module that does not match, and says why on screen.
- A module on the card with the same ID as a built-in one and a newer version runs instead of
  the built-in one, so a fix can reach users without reflashing.
- Nothing loads at power-on. A module that fails can never stop the unit from starting.
- Modules are installed from a PC through USB drive mode. The module SDK and the example modules live
  in this repository, and CI builds and tests them for both the H4 and the simulator.

Rationale: flash is the scarcest resource. Modules let the feature set grow without bound while
the core stays small and well tested. Keeping calibrations and results on the SD card freed flash
for the modules most users want, built in, so they work without a card.

### VII. Compatible

- The USB serial interface MUST answer the NanoVNA-D commands used by NanoVNA-Saver,
  NanoVNA-App, WebVNA and the nanovna-dipstick.com installer. The specification lists the exact
  commands.
- That compatibility is tested on the PC against recorded command and response transcripts.
- GrimoireVNA's own interface exists alongside it. USB changes from serial port to drive only
  when the user asks, and changes back on DONE.
- Recovery MUST always be possible. Holding the jog at power-on starts the ROM DFU bootloader.
  The firmware never disables it and never writes the option bytes. How to restore the stock
  firmware is documented.

Rationale: users already rely on PC software and on the browser installer. Neither may break
because the firmware changed.

### VIII. Milestones You Can Flash

- Work is delivered in milestones, each a complete Spec Kit feature (specify, plan, tasks,
  implement).
- A milestone is finished only when all of these hold:
  1. a `.dfu` image builds reproducibly;
  2. every simulator and host test passes;
  3. its on-unit test procedure has been run on at least one real H4, with the results recorded;
  4. its release notes list everything that is still untested.
- No milestone may leave a unit that cannot be recovered or that loses its calibration.

Rationale: a working, tested firmware at every step beats a large one that never runs.

## Technical Constraints

- **Language and toolchain:** C11 for the firmware. CI pins `arm-none-eabi-gcc` to one version.
  Builds are reproducible with a fixed `SOURCE_DATE_EPOCH`. The H4 build compiles for size, and
  hot paths are marked to compile for speed.
- **Platform:** the RTOS and HAL inherited from the NanoVNA-D lineage (ChibiOS) unless the plan
  justifies a change. Any replacement MUST be GPLv3-compatible.
- **Memory:** the firmware core makes no dynamic allocation. Every buffer is static and its size
  is known at link time.
- **Memory map:** the module RAM area, the storage regions and the image parts are defined once,
  in a header and the linker script, with assertions that keep the two in step.
- **Storage:** the SD card is FAT32. The firmware never formats a card without the user
  confirming it.
- **Hardware reference:** the REV 4.3 and 4.4 schematics and the chip datasheets are kept or
  linked in `docs/hardware/`. Hardware assumptions in code cite them.

## Development Workflow and Quality Gates

- Every milestone follows Spec Kit: `/speckit-specify`, then `/speckit-plan`, then
  `/speckit-tasks`, then `/speckit-implement`. The plan's Constitution Check MUST pass before
  tasks are generated.
- Commits are small, with one logical change each. Commit messages carry no AI co-author trailers.
- CI runs on every push:
  - the H4 build, with its size and RAM report and the budget assertions;
  - every simulator variant, with the golden checks and sanitizers;
  - the host unit tests;
  - the module builds;
  - the serial-compatibility transcripts.
- A release is a git tag with its `.dfu` image, the image's SHA-256, and release notes. The notes
  list what was tested on hardware and what has only run in the simulator.
- Reports state plainly what has been verified and how. A guess is never presented as a
  measured fact.

## Governance

- This constitution overrides every other project practice. When a specification, plan or task
  conflicts with it, the constitution wins until it is amended.
- An amendment is a change to this file, with a version bump and a Sync Impact Report, approved
  by the project owner.
- Versions follow semantic versioning:
  - MAJOR: a principle is removed or redefined in a way that breaks existing practice;
  - MINOR: a principle or section is added, or guidance is materially expanded;
  - PATCH: wording and clarifications.
- Every plan checks compliance in its Constitution Check. Every milestone release re-checks the
  principles. A justified exception is written into the plan's Complexity Tracking with its
  reason and its expiry.

Amendment 1.3.0 (owner, 2026-12-23): the RAM above 32 KB may be used by card modules (principle II).
Affected: contracts/module-api.md (a module's size), `platform/chip.h`, the loader.

**Version**: 1.3.0 | **Ratified**: 2026-12-19 | **Last Amended**: 2026-12-23
