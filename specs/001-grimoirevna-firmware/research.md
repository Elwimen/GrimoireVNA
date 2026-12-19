# Research: GrimoireVNA Firmware v1

**Date**: 2026-12-19 · **Spec**: [spec.md](spec.md) · **Plan**: [plan.md](plan.md)

## Sources studied

All analysed on 2026-12-19. Local clones are in `~/code/NanoVNA/repos/`.

| Source | What it gives | License |
|---|---|---|
| **NanoVNA-DipStick**, DT-2.0 test 7 (`edf0da0`) | H4 firmware with DipStick's UI on NanoVNA-D's measurement core. Includes the PC simulator with golden screenshots, storage tests, host tests, and the two-part flash layout. | GPLv3+ |
| **DipStick `overlay-poc`** (uncommitted, worktree `NanoVNA-DipStick-overlay`) | Prototype module loader, USB drive mode (SCSI over bulk transfers), Dip Finder module, protocol test and simulator tests. Proven on a 4.3_MS unit (see below). | GPLv3+ |
| **NanoVNA-D** (DiSlord, `794c04b`) | The stock H4 firmware: measurement core, TDR, LC matching, crystal measurement, serial shell. | GPLv3+ |
| **hugen79/NanoVNA-H** 1.2.52 (2026-12-18) | Current stock firmware from the hardware designer, with per-chip band tables. Also the **H4 schematics REV 4.3 and REV 4.4**. | GPLv3+ |
| **EU1KY AA v3**, `DH1AKF` branch | Feature ideas: every LC match, line Z0, crystal (Quartz) data, Find Frequency, Tune SWR with a tone, a real-time clock, snapshots, AA-170 emulation. | WTFPL (EU1KY's own files); `si5351.c` is GPL |
| **EU1KY AA v3 H745** and **ted051 H745** | Ports to another board. ted051's repository holds only a binary for the second core. | — |

### What the prototype proved on the H4 (4.3_MS, 2026-12-19)

Proven:
- A module copied into main RAM at `0x20006800` passed its CRC check and ran.
- USB drive mode, on Linux:
  - the drive enumerated as `0483:5720`;
  - READ CAPACITY worked (3.7 GB);
  - the FAT32 file system mounted;
  - reads ran at 350 KB/s;
  - a file was written and the drive ejected;
  - DONE switched USB back to the serial port.
- The file written over USB passed the module CRC check.

Two bugs were found on hardware and fixed:
1. The drive loop ran inside the input handler, so the touch interrupt was never re-armed.
2. Buttons interrupt on the press only, so a stale `last_button` hid the DONE push.

Not yet run: Windows, macOS, and Dip Finder's SCAN on a real antenna.

---

## R1. Where the code comes from

- **Decision**: a new repository that imports code from DipStick DT-2.0 test 7 and the
  `overlay-poc` prototype, both of which already contain NanoVNA-D's measurement core. The code is
  reorganised into the directories in [plan.md](plan.md). Every imported file keeps its notice and
  is listed in `CREDITS.md`, with its source commit. The band tables come from hugen79 1.2.52
  (R4).
- **Rationale**:
  - DT-2.0 is the closest existing firmware to the spec. It has portrait screens, the analyzer,
    the PORT 2 checks, the custom range, the two-part flash layout and a working simulator with
    around 500 checks.
  - Starting from NanoVNA-D would mean redoing all of that.
  - Starting from scratch would break SC-002 (agreeing with NanoVNA-D) for months.
- **Alternatives considered**:
  - A fork of DipStick: it keeps 1,000+ commits of unrelated history, and the files are named and
    split for DipStick's needs.
  - A clean-room rewrite: ruled out by the licence decision (constitution I, option A).
  - hugen79 1.2.52 as the base: it has newer band tables and a bilingual UI, but none of DipStick's
    screens.

## R2. Platform: RTOS, HAL, toolchain

- **Decision**:
  - Keep **ChibiOS** as vendored in DT-2.0: the RT kernel (GPLv3) and the HAL (Apache-2.0),
    including the STM32F3xx port and DipStick's board files.
  - Keep **FatFs** (BSD-style, with LFN and exFAT as in DT-2.0's `ffconf_303.h`).
  - **C11**.
  - CI pins `arm-none-eabi-gcc` to the Ubuntu 24.04 package (13.2), which is the version DipStick
    is tested with.
  - CI also pins the **host** `gcc` (Ubuntu 24.04's gcc 13), which builds the simulator. The golden
    screenshot hashes depend on it, not on the ARM compiler. The goldens of record are made in CI.
  - Builds are reproducible with `SOURCE_DATE_EPOCH`.
- **Rationale**:
  - The measurement and USB code depend on ChibiOS APIs: the serial-over-USB driver, I2S, threads.
  - Its licences are GPLv3-compatible.
  - Replacing it buys nothing for v1.
- **Evidence**: on 2026-12-19, the DT-2.0 test 7 simulator built with the local host gcc 16.2 failed
  one golden screenshot (`105_loss_gain`) that passes in DipStick's CI, which uses gcc 13. So the
  host compiler decides the golden hashes, which is why CI pins it.
- **Alternatives considered**: FreeRTOS with ST LL and TinyUSB. These are only needed for a
  non-GPL path, which was rejected.
- **Measured against Zephyr** (2026-12-19). Zephyr v4.5.1, its USB mass-storage sample on the
  `stm32f3_disco` board (STM32F303VC, the same die as the H4's F303CC). It was built with the same
  job as GrimoireVNA's platform: USB serial (CDC ACM) plus USB mass storage of an SD card on SPI,
  with FatFs. Logging, console, boot banner and asserts off, one drive, `-Os`, built with the same
  arm-none-eabi-gcc 16.2.

  | Same job | Flash | Static RAM |
  |---|---|---|
  | GrimoireVNA on ChibiOS: kernel and HAL 7,306 + FatFs (with LFN and exFAT) 11,031 + USB drive and mass storage 2,166 + USB descriptors 547 + SD on SPI 1,326 | **22,376 B** | about 1.8 KB, plus the 4 KB SPI buffer it shares with the LCD |
  | Zephyr, lean settings | 66,964 B | 19,688 B |
  | Zephyr, tuned (smaller USB pool and stacks, no time-slicing, nano printf, FAT 8.3 only) | **66,176 B** | 17,024 B |

  Zephyr's flash, by subsystem: USB device stack 14.5 KB, STM32 USB controller driver 10.8 KB,
  other drivers 8.7 KB, kernel 8.2 KB, FatFs 8.3 KB, SD stack 5.7 KB, start-up 3.2 KB, file system
  layer 2.0 KB.

  For the same job, Zephyr needs about **43 KB more flash and about 15 KB more RAM**. GrimoireVNA
  has about 3 KB of flash and 1 KB of fixed RAM to spare, so it would not fit without removing more
  than all of its fonts, and its calibration and sweep buffers would no longer fit in the 32 KB of
  guaranteed RAM. The Zephyr build was measured only, never run on a unit. Deeper Zephyr cuts,
  such as replacing its USB stack, would give up what it offers. **ChibiOS stays for v1.** Zephyr
  is worth considering again if GrimoireVNA ever targets several boards (R1).
- **Measured against FreeRTOS and ThreadX with TinyUSB** (2026-12-19). Neither has a USB stack,
  so each was paired with TinyUSB (MIT) doing the same USB job. Kernels:
  - FreeRTOS-Kernel `c47de1b`, statically allocated, no software timers;
  - Eclipse ThreadX 6.5.2, with error checking, notify callbacks and preemption thresholds off,
    timers in the tick ISR.

  Each ran the same test program: two static threads plus idle, sleep, a semaphore with timeout
  given from an ISR, a mutex, the tick count. TinyUSB `1c8e25c` ran CDC plus MSC (one LUN of
  512-byte sectors) on the STM32F3 USB controller (`stm32_fsdev`). All built with `-Os`, unused
  code removed, arm-none-eabi-gcc 16.2.

  | Kernel + USB serial + mass storage | Flash | Static RAM (excluding thread stacks) |
  |---|---|---|
  | **ChibiOS** (in the firmware): RT kernel 1,512 + USB driver 2,284 + serial-over-USB 688 + GrimoireVNA mass storage 2,166 + descriptors 547 | **7,197 B** | 1,439 B |
  | ThreadX 3,320 + TinyUSB 9,714 | 13,034 B (+5.8 KB) | 1,780 B |
  | FreeRTOS 3,688 + TinyUSB 9,714 | 13,402 B (+6.2 KB) | 1,656 B |
  | Zephyr (above, with FatFs and SD, so not the same subset) | ~43 KB more than ChibiOS for its job | |

  ChibiOS's other HAL parts (pins, system timer, I/O queues, start-up; 2,822 B) would need ST LL
  or own code with FreeRTOS or ThreadX. That size was not measured. Either alternative also means
  porting every ChibiOS call in the NanoVNA-D code: threads, virtual timers, the serial-over-USB
  stream used by the shell and `chprintf`, the OSAL in the USB-drive code.

  **Result:** ChibiOS is the smallest of the four by about 6 KB of flash, which is more than the
  H4 has free. TinyUSB's one advantage worth remembering is a composite device (serial and drive
  at the same time, without switching), and that could also be built on ChibiOS if it is ever
  wanted.

## R3. Memory map and budgets

- **Decision**: keep DT-2.0's flash layout and add the RAM layout proven by the prototype.

  | Region | Address | Size | Contents |
  |---|---|---|---|
  | Part A | 0x08000000 | ≤ 142 KB | start-up, code, most constants |
  | Stock factory calibration | 0x08023800 | 18 KB | **never written** (FR-006) |
  | Part B | 0x08028000 | ≤ 22 KB | fonts and large tables, with a build mark at each end |
  | Storage | 0x0802D800 | 74 KB | 7 calibration slots of 10 KB, saved results 2 KB, settings 2 KB (as DT-2.0) |
  | Fixed RAM | 0x20000000 | ≤ 26 KB (to 0x20006800) | data, bss, stacks |
  | Module RAM | 0x20006800 | 6 KB | the module running; the module list while none runs |
  | CCM | 0x10000000 | 8 KB | display list (CPU only, no DMA) |

- **Rationale**:
  - Every number is proven on hardware.
  - Fixed RAM in the prototype ended at 0x20006428, with 984 bytes to spare.
  - Leaving the stock calibration alone is required (FR-006).
- **Flash budget** (estimates, from the 2026-12-19 analysis of DT-2.0 and the prototype; M1 checks
  them against real builds):

  | Area | Estimate | Basis |
  |---|---|---|
  | ChibiOS, FatFs, libgcc/libc, start-up | ~25 KB | DipStick: 7.1 + 11.0 + 6.8 KB |
  | Measurement, drivers, shell (including the compatibility commands) | ~30 KB | DipStick `main.c` 11.5 KB plus LCD, Si5351, codec, printf, maths |
  | Analysis | ~8 KB | `dt_analyzer.c` 6.9 KB, plus extras |
  | UI framework, screens, input | ~38 KB | `dt_screens` 17 KB, `dt_ui` 14 KB, `dt_gfx` 3 KB, plus landscape charts |
  | Text table and help pages | ~8 KB | DipStick help strings ~5.6 KB |
  | Modules and USB drive | ~7 KB | the prototype: 2.6 KB + 3.7 KB |
  | Fonts | ~32 KB | DipStick's 8 fonts are 32 KB; the new fonts are subset to the glyphs used |
  | **Total** | **~148 KB of 164 KB** | |

  Levers, in order:
  1. Subset the fonts to the glyphs actually used.
  2. Compress the help pages, if M1 shows they're too big.
  3. Move non-core screens to modules.

  The build fails on any budget overrun (constitution II).
- **Alternatives considered**: moving the help pages to the SD card (rejected, because help must
  work without a card); dropping SD and FatFs (rejected, because modules, backup and the USB drive
  need them).

## R4. One image for all three clock chips

- **Decision**:
  - Runtime selection, as DipStick does: the `band_mode` setting picks the band table and the
    harmonic threshold.
  - Tables and thresholds are taken from **hugen79 1.2.52**:
    - `H4_SI5351` with a threshold of 290.00011 MHz;
    - `36H_MS5351`, 290.00011 MHz;
    - `37H_SJWCH5351` for the SWC5351 ("ZK"), 300.00011 MHz.
  - The selection is stored with each calibration. A calibration made with a different chip
    setting is flagged.
- **Rationale**:
  - hugen79 designs the hardware, and released these tables on 2026-12-18.
  - They differ from DT-2.0's: for the ZK chip the drive is 6 mA rather than 8 mA and the offsets
    are 5 rather than 0, and the MS5351 table differs too.
  - SC-003 requires checking each chip on a real unit before v1.
- **Open item**: only a 4.3_MS unit is available now. Si5351 and SWC5351 units must be found
  (DipStick testers, or hugen79) before v1. Until then, those chips are marked as simulator only.
- **Alternatives considered**: three separate images (rejected by constitution II); auto-detecting
  the chip over I2C (not reliable, since the clones answer the same way as far as is known;
  recorded as possible future work).

## R5. Calibration storage (no import)

- **Decision**:
  - The storage format is new, with its own magic number (`GVC1`), a format version, and a
    CRC-32 per record.
  - A slot records its range, points, steps done, origin (made here or restored from a backup),
    the clock chip setting, and the date and time.
  - DipStick or stock records in the same flash area are not read. They count as empty, as the
    Q1 decision requires.
  - A save writes the new record, verifies it, and then marks it valid. A half-written record is
    never used.
- **Rationale**: FR-005, FR-007, the power-loss edge case, and constitution IV.
- **Alternatives considered**: reusing DipStick's `properties_t` (rejected, because it would be
  read as valid DipStick data and would invite an import); writing to the SD card only (rejected,
  because a card is optional).

## R6. Display: strip renderer, orientation, landscape charts

- **Decision**:
  - Keep DipStick's display-list strip renderer (`dt_gfx`), with the list in CCM.
  - Make its width and height runtime values instead of compile-time ones, so the same renderer
    draws portrait (320×480) and landscape (480×320).
  - Landscape is used only by the chart view (FR-021).
  - The LCD's address mode (MADCTL) handles the rotation, as DipStick's flipped option already
    does.
- **Rationale**:
  - There's no RAM for a frame buffer: a full frame is 300 KB, against 40 KB of RAM.
  - The renderer has proven itself on 320×480 and, through DT_SCALE2, on 480×800.
- **Alternatives considered**: a second renderer for landscape (rejected, because it doubles the
  code); landscape everywhere (rejected by Q2 and by DipStick's one-handed portrait use).

## R7. Fonts and the theme

- **Decision**:
  - Generate anti-aliased bitmap fonts from the TTFs with a tool based on DipStick's `dtfont.py`
    (which uses PIL). Bricolage Grotesque is used for titles, Inter for text, and JetBrains Mono
    for numbers and labels.
  - Glyphs are subset to the text table plus digits and symbols.
  - The big number uses JetBrains Mono at the large sizes.
  - The OFL licences are kept in `third_party/fonts/`.
  - There is one theme, built from the constitution's tokens. Its structure is kept so a theme
    could be added later.
- **Rationale**: constitution V; the 32 KB font budget (R3).
- **Open item**: subsetted sizes will be measured in M1. If they're over budget, the order of cuts
  is fewer sizes, then fewer weights.

## R8. Module system (from the prototype, v1 contract)

- **Decision**:
  - Modules are files `GRIMOIRE/MODULES/*.GVM` with a header: magic `GVM1`, API version, sizes,
    base address, CRC-32, name and description.
  - The API is a table of function pointers handed to the module's init function. It's versioned
    and only grows by adding to the end.
  - Modules don't draw. They fill a view model (a list, a chart or a big number) that the firmware
    draws.
  - Full contract: [contracts/module-api.md](contracts/module-api.md).
  - The simulator runs each module's source, built for the PC, through the same loader code.
- **Rationale**:
  - Proven on hardware.
  - Modules need only ~1.6 KB each, against 6 KB of module RAM.
  - Constitution VI.
- **v1 additions to the prototype's API** (needed by Story 7):
  - a chart view model;
  - a keypad for entering numbers;
  - file writing under `GRIMOIRE/` (for logs and Touchstone files);
  - date and time;
  - a periodic tick (for the logger);
  - copying out the last sweep (for TDR).

## R9. USB drive mode

- **Decision**:
  - Take the prototype's mass-storage core (`dt_msc.c`, tested on the PC with 28 checks) and its
    USB glue, with the two fixes from 2026-12-19 included.
  - The INQUIRY strings are "Grimoire" and "NanoVNA SD card", and the device ID is `0483:5720`.
  - Fix the known gap: after a Bulk-Only Mass Storage Reset, cancel any transmit still pending.
- **Rationale**: FR-053, proven on hardware.
- **Open item**: test on Windows and macOS in M3.

## R10. Serial compatibility

- **Decision**:
  - Keep NanoVNA-D's command handler as in DT-2.0. The required subset is in
    [contracts/serial-commands.md](contracts/serial-commands.md).
  - Record transcripts from NanoVNA-Saver, NanoVNA-App, WebVNA and the nanovna-dipstick.com
    installer on a NanoVNA-D unit, and replay them in host tests.
  - Make the screen recover after PC sweeps (DipStick issue 174) part of the contract.
- **Rationale**: FR-070 and FR-071, constitution VII.
- **Alternatives considered**: AA-170 emulation now (deferred by FR-072).

## R11. Simulator and tests

- **Decision**:
  - Grow DipStick's `tools/sim` into `tools/sim` in this repository: one simulator for every
    screen, plus the module host build.
  - Keep golden screenshot hashes and the sanitizers.
  - The simulator models the hardware quirks listed in constitution III. The button and touch
    quirks are already modelled in the prototype.
  - Host tests cover the analysis maths, the storage format, the mass-storage protocol, the module
    loader checks, and the replay of serial transcripts.
- **Rationale**: constitution III. Today's DONE bug is the case for modelling the quirks.

## R12. Date and time

- **Decision**:
  - Use the STM32 RTC with the 32.768 kHz crystal; the H4 schematic shows VBAT fed from the
    battery.
  - Settings get a date and time screen.
  - Logs and snapshots use the RTC when it has been set since its backup domain last lost power,
    and say "time unknown" otherwise.
  - NanoVNA-D's `time` command stays.
- **Rationale**: FR-023, FR-061, Story 7.

## R13. What a module can and cannot do in 6 KB (feasibility)

- **Decision**: v1 modules fit in 6 KB of code and data, judging by the Dip Finder prototype
  (1,648 bytes of file and 1,964 bytes of RAM). The heaviest is TDR: [Inference] a 256-point
  complex FFT needs about 2 KB of buffers plus the code, which should fit. This will be checked
  when TDR is built, and if it doesn't fit, TDR becomes a core screen.
- **Rationale**: Story 7, constitution VI.
