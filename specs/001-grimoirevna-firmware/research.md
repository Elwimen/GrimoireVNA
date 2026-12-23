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

### ChibiOS version

Measured and checked on 2026-12-19: should GrimoireVNA keep its vendored ChibiOS, or move to
ChibiOS 21.11.6 (`stable_21.11.x`, RT 7.0.6) or `master` (RT 8.0.0)? Both upstream branches were
cloned at their 2026-05-31 heads: `stable_21.11.x` `e209b17`, `master` `fd2e59c`.

- **Decision**: (b), **keep the vendored copy**. Back-port upstream fixes one at a time, and only
  where they touch code GrimoireVNA runs. One is measured below (the EP0 restart, +20 B). Do not
  move to 21.11.6 or `master` for v1.
- **Rationale**, from builds of the real firmware (below):
  - A straight port to 21.11.6 builds and costs +1,348 B of part A and +440 B of fixed RAM, out of
    3,208 B and 984 B free.
  - Keeping DiSlord's USB, serial, buffer and queue drivers on the 21.11.6 kernel costs only
    +80 B of flash and +240 B of RAM. So size alone does not rule out a kernel upgrade.
  - What does: no fix in 21.11.6 was found that GrimoireVNA needs (the three timer bugs below do
    not reach its configuration), while the port changes interrupt priorities, USB suspend
    behaviour and every timing path, and all of that has to be re-tested on a unit.
  - Revisit if a timer or USB symptom ever points at the kernel, or if GrimoireVNA needs an RT 7
    feature.

**What the vendored copy is.** It is older than 17.6. NanoVNA-D took ChibiOS through edy555's fork
(`github.com/edy555/ChibiOS`, branch `I2SFULLDUPLEX`, pinned at `669d4bb`). That fork is ChibiOS
trunk svn r9326 of **2016-04-20** (RT 4.0.0, HAL 5.0.0) with edy555's own commits:

- I2S full duplex for the F3, and split I2S DMA callbacks;
- DAC channel 2;
- USB assertions removed;
- shell backspace;
- a static `chvprintf` buffer, added in 2017-01 and reverted in 2019.

GrimoireVNA uses none of these: it has its own I2S, DAC and `chprintf`. Its RT kernel files are
the same as that fork's, apart from line endings. Only the HAL was patched, by DiSlord.

**DiSlord's patches**, with the 2021 import `ad2da71`, which already carried two small hacks:

| Commit | What it changes | Kind | In 21.11.6 or `master`? | Still needed? | Applies as-is to 21.11.6? |
|---|---|---|---|---|---|
| `ad2da71` | Weak ADC1 interrupt handler; `STM32_NO_BACKUP_DOMAIN_INIT` for the F0 | Moved out (ADC); F0 only | No | No: GrimoireVNA has its own ADC code and targets the F3 | n/a |
| `8f74a96` | ADC VREF enable bit (VBATEN to VREFEN) | Behaviour fix | Yes, upstream fixed it | No (ChibiOS ADC unused) | Hunks 2 and 3 apply, hunk 1 fails |
| `8f74a96` | `STM32_NO_BACKUP_DOMAIN_INIT` for the F3 `hal_lld.c` | Behaviour: keeps the RTC across a reset | **No** (21.11.6 and `master` have the same `hal_lld.c`, with no switch) | **Yes**: with `VNA_AUTO_SELECT_RTC_SOURCE`, the stock init resets the backup domain when its clock source is not "none", which would lose the RTC at every start (read from the code, not run). The empty-macro trick in `mcuconf.h` would also break the 21.11.6 function definition | 2 of 3 hunks apply; redo the third by hand |
| `fdf5248` | `.text` aligned to 4 B, not 16 B, in `rules_code.ld` | Size | Equivalent: 21.11.6 uses `ALIGN_WITH_INPUT` | No | No (file rewritten) |
| `6f100cc`, `cee6846`, `07c2712` | CMSIS headers; ADC and I2C moved into NanoVNA-D's own code | Moved out | n/a (21.11.6 has its own CMSIS) | No. GrimoireVNA's `platform/adc_v3.c` and `i2c_v2.c` are the moved code | n/a |
| `3918482` | Separate RX and TX buffer sizes for serial and serial-over-USB; one USB RX buffer; line coding 3,686,400 | Size (RAM) | No: 21.11.6 has one size and one count for both directions | Optional: it saves 64 B of RAM (one 64 B RX buffer) | 1 of 8 hunks applies |
| `44d7c50` | Rewrite of USB, serial and buffer code, detailed below | Size and behaviour | Behaviour parts: yes. Size parts: no | Size parts: yes, if 1 KB matters | 31 of 100 hunks apply (30 on `master`) |
| `efcb640`, `d89ca49` | `USB_WRITE_TIMEOUT` and `USB_READ_TIMEOUT` macros for serial-over-USB, defaulting to `TIME_INFINITE` | Behaviour, dormant | No: 21.11.6 still uses `TIME_INFINITE` | No: NanoVNA-D turned the 100 ms timeout on in `efcb640` (2022-12-24) and off in `4371ef0` (2022-12-31). GrimoireVNA's `halconf.h` has it commented out too, so nothing uses it today. On 21.11.6 a caller can pass a timeout with `chnWriteTimeout()` | `efcb640`: 1 of 2 hunks; `d89ca49`: none |

What `44d7c50` does:

- **Behaviour fixes**:
  - the `usb_lld_clear_out()` RX/TX typo;
  - EPxR init clears the data toggle bits (upstream bug #939);
  - every ISTR flag is cleared at once, and IN and OUT are routed by `ISTR_DIR`;
  - `sdu_start_receive()` and zero-length OUT packets.

  21.11.6 has every one of these. They are upstream code that DiSlord back-ported, so the
  owner's hypothesis holds for them.
- **Size cuts**:
  - no event sources in channels;
  - no timeout methods in the serial stream tables;
  - one queue type for input and output;
  - a smaller handler for standard USB requests;
  - the SETUP packet as a struct (`setup_pack_t`);
  - `_usb_reset_all_threads()`;
  - word copies to the USB packet memory;
  - OUT transfers counted in bytes, not packets.

  None of these is upstream. Built with the same test as below, the tree just before `44d7c50` is
  9,560 B and the tree after it is 8,496 B, so **`44d7c50` saves 1,064 B of flash** (and 40 B of
  RAM).
- **New API**: `sdSetBaudrate()`.

**Upstream fixes the vendored copy lacks**, from the 17.6.1 to 21.11.6 and `master` change logs,
for the RT kernel, the ARMv7-M port, STM32F3xx, the USBv1 LLD, `hal_usb`, `hal_serial_usb`,
queues and buffers:

- **Control-transfer restart.** In 21.11.6 `_usb_ep0setup()` resets the EP0 state, its busy bits
  and its count (`setup_reset()`) when a new SETUP packet arrives mid-transfer. This change is in
  the code but not in the change log. The vendored copy leaves EP0's busy bit set in that case.
  - Inference, not tested on a unit: the effect is small, because nothing checks EP0's busy bit.
  - Back-ported onto the vendored `hal_usb.c` in a scratch build: `_usb_ep0setup` grows from 472
    to 492 B, part A by **+20 B**, RAM unchanged. It is the one candidate back-port.
- **Virtual timers, tickless mode.** The vendored `chvt.c` is the 2016 RT 4 code. Upstream changed
  this code many times: extra overflow guards before 19.1, bug #1104, a new implementation from
  RT 7 (20.3.4), and bugs #1215 and #1235. The bug reports on SourceForge (read 2026-12-19; #1215
  and #1235 still show as open there, while the change logs list them as fixed) describe:
  - **#1104**: a timer with a delay so long that it passes the last tick reference wraps the
    numeric range; it needs a very high tick rate, and the reporter's forum thread says "In
    practice it never happens". GrimoireVNA's delays are milliseconds against a 32-bit counter
    that wraps after 11.9 hours at 100 kHz: not reached.
  - **#1215**: only when `CH_CFG_ST_RESOLUTION < CH_CFG_INTERVALS_SIZE`. RT 4 has no separate
    interval size: not applicable.
  - **#1235**: an endless loop when the first timer is started with a very high tick rate, a too
    small delta setting and an unexpected memory latency. In RT 4 the same situation would leave
    the alarm behind the counter until it wraps, not loop. GrimoireVNA's delta is 2 ticks (20 µs).
    The code from reading the time to setting the alarm (`chVTDoSetI` 47 instructions plus
    `stStartAlarm` 7, no loops) runs with the kernel locked, and no firmware interrupt sits above
    the kernel (none at priority 0 or 1, checked by `grep`). Inference from the instruction count,
    not timed: a few µs, well inside 20 µs.
- **Not applicable**:
  - round-robin in tickless mode (#1030): the time quantum is 0;
  - USBv1 with `USB_USE_WAIT` (#863): it is FALSE;
  - events (#977) and semaphores (#865): not enabled;
  - `hal_buffers` timeouts (#963): DiSlord's rewrite no longer has that code;
  - USART TC handling (#958): already present;
  - vector table alignment (#1107): the vector table sits at the start of flash;
  - ST driver checks (#994, #1129);
  - everything for drivers GrimoireVNA does not use.

**Measured size.** The same platform job was built against each tree with one test program,
`-Os -ffunction-sections -fdata-sections`, `--gc-sections`, `nano.specs` and arm-none-eabi-gcc
16.2. Configuration:

- kernel options copied from `firmware/chconf.h`: tickless at 100 kHz on TIM2, no semaphores,
  mutexes, events or registry, stack check and fill on; all new RT 7 options off;
- serial-over-USB and USART1 with 64 B buffers, `USB_USE_WAIT` off;
- the firmware's own `usbcfg.c` descriptors and callbacks;
- two static threads plus idle, sleeps, a thread reference resumed from an interrupt with a
  timeout, a thread queue, and the tick count.

That is the kernel API the firmware calls. A second variant added a semaphore given from an
interrupt and a mutex, as in the FreeRTOS and ThreadX test above.

As a check, the same symbol-based method as above, run on the vendored build, gives:

| | Test (vendored) | Firmware |
|---|---|---|
| Kernel | 1,490 B | 1,512 B |
| USB driver | 2,172 B | 2,284 B |
| Serial-over-USB | 695 B | 695 B |

The test tracks the firmware to within 5 %. The table below counts by object file from the
linker map, which also includes assembly and constants.

| Flash, by object file | Vendored | 21.11.6 | `master` |
|---|---|---|---|
| RT kernel, port and OSAL | 1,811 | 2,223 | 2,311 |
| USB driver (LLD and `hal_usb`) | 2,276 | 2,782 | 2,782 |
| Serial-over-USB | 747 | 887 | 891 |
| Start-up, I/O queues and buffers, USART serial, clocks and system timer | 3,703 | 4,418 | 4,472 |
| **Platform total** | **8,537** | **10,310 (+1,773)** | **10,456 (+1,919)** |
| Static RAM (data and bss, platform plus the test's threads and drivers) | 1,663 | 2,095 (+432) | 2,155 (+492) |
| With semaphore and mutex: platform flash | 9,041 | 10,828 (+1,787) | 10,968 (+1,927) |

Board files are left out (the test used ST's F3 Discovery board for all three).

Where the extra flash goes in 21.11.6:

- kernel +412 B: virtual timers +316, OS instances +178, `chsys` −190;
- USB +506 B;
- USART serial +288 B;
- queues and buffers +322 B;
- serial-over-USB +140 B.

Where the extra RAM goes:

- idle thread +160 B: its default stack grew from 16 to 64 B, which `chconf.h` can set back;
- every static thread's working area +112 B: the port reserves 312 B for context, not 204 B;
- serial-over-USB +88 B, of which the second RX buffer is 64 B;
- USART +24 B, kernel object +20 B, USB states +28 B.

**Measured on the firmware itself.** The firmware was ported in a scratch copy and built with the
same compiler and build time (`SOURCE_DATE_EPOCH`). Nothing in `firmware/` or `third_party/` was
changed. The build used the firmware's own `rules.mk` and hand-written source lists, and the
21.11.6 linker rule files under the firmware's `h4.ld`.

| Firmware build | Part A (of 145,408) | Fixed RAM ends (limit 0x20006800) |
|---|---|---|
| Vendored ChibiOS (today) | 142,200 | 0x20006428 |
| Vendored, plus the EP0 restart back-port | 142,220 (+20) | 0x20006428 (0) |
| 21.11.6, straight port | 143,548 (**+1,348**) | 0x200065E0 (**+440**) |
| 21.11.6, idle stack set back to 16 B | 143,548 (+1,348) | 0x200065B0 (+392) |
| 21.11.6 kernel, OSAL, port and start-up, with the vendored (DiSlord) USB, serial, buffer and queue drivers | 142,280 (**+80**) | 0x20006548 (+288) |
| The same, idle stack 16 B | 142,280 (+80) | 0x20006518 (**+240**) |

Part B does not change (22,196 B). The hybrid is the measured best case for "21.11.6 with
DiSlord's size cuts redone", since redoing them by hand would end at his versions of those files.
Making his drivers fit the 21.11.6 HAL core took four mechanical edits:

- `size_t` 0 as the new first entry of two stream method tables;
- `hal_buffered_serial.h` left out of `hal.h`;
- `rccDisable*()` without an argument;
- the firmware's buffer sizes added to `halconf.h`. Without them his serial-over-USB header falls
  back to 256 B buffers and fixed RAM ran 48 B over the module RAM.

In the straight port, the flash grows in the USB driver (+496 B), the queues and buffers (+336 B),
the USART serial driver (+264 B), serial-over-USB (+144 B) and the kernel and port (+222 B net: OS
instances, new timer code, port and `chthreads` +697 B; old `chsys`, `chschd` and port −475 B). The
64-bit time conversions of RT 7 added no division helper (two before, two after). The RAM grows
mostly in the thread working areas: in its standard priority mode RT 7 reserves room for a second
exception frame in every thread (312 B of context, not 204 B), and that reserve is not a setting.

**Porting work** for 21.11.6, from `grep` of `firmware/` (`master` would need the same, plus its
reworked EP0 handling):

- 30 time conversions: `MS2ST` (18), `US2ST` (11), `S2ST` (1) become `TIME_MS2I`, `TIME_US2I`
  and `TIME_S2I`. Three compatibility defines in `chconf.h` were enough for the measured build.
- `systime_t` is used for intervals in 19 places. These compile unchanged, because both types
  are 32 bits, but they should be `sysinterval_t`.
- **Stream method tables**: from RT 7 every table starts with `instance_offset`. The positional
  `{NULL, NULL, lcd_put, NULL}` in `drivers/lcd_st7796s.c` (twice), `ui/plot.c` and `lib/chprintf_vna.c`
  (four tables) would put the function in the `read` slot. The compiler rejects them; they need
  designated initialisers.
- **Interrupt priorities**: 21.11.6 keeps two levels above the kernel by default
  (`CORTEX_FAST_PRIORITIES` 2), RT 4 kept one. The firmware's priority 2 (system timer, USART1)
  is then rejected at compile time. `CORTEX_FAST_PRIORITIES 1` in `chconf.h` keeps the RT 4
  mapping, so no priority changes.
- `sduDisconnectI()` (3 calls: `usbcfg.c`, `main.c`, `dt_usbdrive.c`) becomes `sduSuspendHookI()`.
  The behaviour differs: the old call resets both queues, the new one suspends them until the
  next configure or wake-up. Shell reset and USB drive mode both use it, so a unit has to check
  them.
- `sdSetBaudrate()` (1 call, a DiSlord addition) becomes `sdStop()` plus `sdStart()` with a
  `SerialConfig`, or a direct baud-rate register write.
- `usbp->setup.bRequest` (2, in `drivers/usb/dt_usbdrive.c`) becomes `usbp->setup[1]`.
- The `STM32_NO_BACKUP_DOMAIN_INIT` patch carried into `hal_lld.c`, as above.
- New `chconf.h`, `halconf.h` and `mcuconf.h`: 21.11.6 adds interval and time-type sizes, SMP,
  hardening, OSLIB and the IRQ settings.
- New build lists:
  - `os/common/ports/ARMv7-M` and `ARM-common`;
  - `os/oslib`;
  - the `rt-nil` OSAL;
  - `vectors.S`;
  - `stm32_isr.c`.

  `h4.ld` must also be checked against the new `rules_*.ld` files.
- GrimoireVNA's own platform drivers (DMA, EXTI, GPIO, I2C, I2S, ADC, RTC, DAC) use 73 STM32
  names from ChibiOS headers, and all 73 exist in 21.11.6. They compiled and linked with
  21.11.6's `irqInit()` and `stm32_isr.c` without duplicate symbols. Whether every interrupt still
  reaches them at run time needs a unit.
- The firmware's RTC block, I2S, ADC and I2C settings in `mcuconf.h` carry over unchanged after
  21.11.6's own settings.
- `cmd_threads` is compiled out today, because it needs the registry. If enabled it would need
  `tp->hdr.pqueue.prio`.
- Threads, sleeps, the OSAL thread calls, system locks, the USB callbacks, `usbSetupTransfer()`
  and the stream calls stay unchanged.
- A unit has to re-test USB serial, USB drive mode, the RTC across a reset, and sweep timing
  against NanoVNA-D (constitution IV and VIII). The simulators do not run this code.

**Options compared** against 3,208 B of free flash and 984 B of free fixed RAM, all measured on
firmware builds unless marked:

| Option | Part A | Fixed RAM | Work | Gain |
|---|---|---|---|---|
| (a) keep as is | 0 | 0 | none | none |
| **(b) keep, back-port selected fixes** | +20 B for the EP0 restart | 0 | small; each fix re-tested on a unit | the EP0 restart; timer fixes only if a symptom ever points there |
| (c1) 21.11.6, straight port, carrying the `8f74a96` F3 switch | +1,348 B | +440 B (+392 B with idle stack 16) | the porting list above, then a full unit re-test | new timer code, EP0 restart, upstream support |
| (c2) 21.11.6 kernel with the vendored USB, serial, buffer and queue drivers | +80 B | +240 B | the porting list, four edits to fit the old drivers, a full unit re-test; keeps DiSlord's drivers as a fork | new timer code (no EP0 restart unless back-ported) |
| (d) `master` (RT 8.0.0) | +1,919 B in the test, without the cuts (not built as firmware) | +492 B in the test | larger: an unreleased "Next" branch with reworked EP0 handling | none needed by v1 |

None of these builds has run on a unit.

The benchmark program, the configuration generators, the firmware port copies and the grouping
scripts lived in the session's scratch folder. They were not added to the repository.

## R3. Memory map and budgets

- **Decision**: keep DT-2.0's flash layout and add the RAM layout proven by the prototype.

  | Region | Address | Size | Contents |
  |---|---|---|---|
  | Part A | 0x08000000 | ≤ 142 KB | start-up, code, most constants |
  | Stock factory calibration | 0x08023800 | 18 KB | **never written** (FR-006) |
  | Part B | 0x08028000 | with part C ≤ 54 KB | the fallback fonts, the icons and the English texts (moved there 2026-12-21 when part A filled; the owner chose to keep the stock calibration), with a build mark at each end |
  | Part C | after part B's end | with part B ≤ 54 KB | built-in modules (the help pages too, until they went to the SD card on 2026-12-23), with a build mark at each end (R16). Since 2026-12-22 (owner) parts B and C share one region, 0x08028000–0x080357FF, with no fixed border: each may use what the other leaves. Each keeps its own marks, so a unit whose part C was cut short still runs |
  | Font area | 0x08035800 | 40 KB | the installed fonts (R18), written by the firmware, never by DFU |
  | Storage | 0x0803F800 | 2 KB | settings (as DT-2.0) |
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
| Main menu icons | ~3 KB | 15 one-colour masks of about 40×40 px, ~200 B each (FR-026) |
  | Modules and USB drive | ~7 KB | the prototype: 2.6 KB + 3.7 KB |
  | Fallback fonts (image) | ~4 KB | one or two small ASCII fonts (R18) |
  | Installed fonts (font area, not the image) | ≤ 40 KB | 10 sizes, 2-bit: 27.9 KB measured for ASCII and symbols, plus a language's letters (R7, R18) |
  | **Total** | **~151 KB of 164 KB** | |

  Levers, in order:
  1. Subset the fonts to the glyphs actually used.
  2. Compress the help pages, if M1 shows they're too big.
  3. Move non-core screens to modules.

  The build fails on any budget overrun (constitution II).
- **Changed 2026-12-23** (owner): the help pages are on the SD card only (storage-format.md "Help file").
- **Alternatives considered**: moving the help pages to the SD card only (rejected at first, because help
  must work without a card; translations of them do live on the card, R17); dropping SD and FatFs (rejected, because modules, backup and the USB drive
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
  - A calibration records its range, points, steps done, the unit it was made on, the clock chip
    setting, and the date and time. Calibrations are files on the SD card (R15, which replaces
    the flash slots this decision first had).
  - DipStick or stock records in the same flash area are not read. They count as empty, as the
    Q1 decision requires.
  - A save writes the new record, verifies it, and then marks it valid. A half-written record is
    never used.
- **Rationale**: FR-005, FR-007, the power-loss edge case, and constitution IV.
- **Alternatives considered**: reusing DipStick's `properties_t` (rejected, because it would be
  read as valid DipStick data and would invite an import). Writing calibrations to the SD card
  only was first rejected because a card was optional; the owner chose it on 2026-12-19 (R15).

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
    (which uses PIL). Each pixel has 2 bits of coverage (4 shades), packed four to a byte or
    run-length coded, whichever is smaller per font (owner, 2026-12-19). Bricolage Grotesque is used for titles, Inter for text, and JetBrains Mono
    for numbers and labels.
  - Glyphs are subset to the text table plus digits and symbols. A language's letters are added
    to the font file made for that language (R18), not to every build.
  - The big number uses JetBrains Mono at the large sizes.
  - The OFL licences are kept in `third_party/fonts/`.
  - There is one theme, built from the constitution's tokens. Its structure is kept so a theme
    could be added later.
- **Rationale**: constitution V; the font area of R3 and R18.
- **Measured** (T028, 2026-12-19): the designs' 18 sizes are 127 KB with all accented letters and
  79 KB without; 10 sizes are 80 KB and 48 KB, all at 4 bits a pixel. The ten sizes of the approved
  designs (titles 14 and 20; text 11, 13 and 13 semibold; mono 10, 11 bold, 13, 26 and 72) are
  45.2 KB at 4 bits, 27.9 KB at 2 bits and 19.5 KB at 1 bit.
- **Why 2 bits**: at real size it could not be told from 4 bits in a side-by-side render; 1 bit
  (with or without an edge-smoothing filter such as Scale2x) broke spacing ("Short en") and filled
  JetBrains Mono's dotted zero, so 14.200 read like 14.288. A filter cannot recover where an
  outline ran once a glyph is 1 bit; storing 1 bit at twice the size and averaging costs as much as
  4 bits. zlib-style compression of 2-bit glyphs would save another 7 KB for a decompressor on the
  unit; not taken.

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
  - Built-in modules (R16) use the same header and API.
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
    Done 2026-12-22 (T098), with two more faults found on the way: contracts/usb-drive.md, rule 6.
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
  - `tools/set_time.py` sets the clock from a PC through that command (the PC's local time, or
    UTC with `--utc`), for development and for units without the date and time screen yet.
- **Rationale**: FR-023, FR-061, Story 7.

## R13. What a module can and cannot do in 6 KB (feasibility)

- **Decision**: v1 modules fit in 6 KB of code and data, judging by the Dip Finder prototype
  (1,648 bytes of file and 1,964 bytes of RAM). The heaviest is TDR: [Inference] a 256-point
  complex FFT needs about 2 KB of buffers plus the code, which should fit. This will be checked
  when TDR is built, and if it doesn't fit, TDR becomes a core screen.
- **Rationale**: Story 7, constitution VI.

## R14. Sweeps longer than 201 points: streaming, packed traces, SD spool

- **Context**: 201 points gives a fine step on a band view (20m with half a band each side:
  0.7 MHz / 200 = 3.5 kHz) and a coarse one on a whole range (HF 1.5–31 MHz: 147.5 kHz; VHF/UHF
  45–475 MHz: 2.15 MHz). Holding more points costs RAM and flash at today's 40 bytes of error
  terms and 16 bytes of S11/S21 per point: 401 points would need about 11.4 KB more RAM (the
  working calibration is 8,252 B and the measured data 3,216 B at 201 points), where 984 B are
  free before the module RAM, and calibration slots would grow from 10 to about 16 KB.
  [Inference: arithmetic from the T023 build's symbol sizes.]
- **Decision** (owner, 2026-12-19):
  - **Streamed sweep.** `measure.h` gains a sweep that hands points to a consumer in batches of
    up to 201, as they are measured (the 201-point buffer becomes the batch). Up to 1,001 points
    in v1 (FR-008).
  - **Analysis keeps running results** (best SWR, 2:1 crossings, band edges), not the points.
  - **Charts keep a packed trace** (data-model.md "Chart trace"): int16 min and max per pixel
    column for one-value charts, decimated int16 Γ pairs for Smith; about 1.9 KB at 480 columns,
    whatever the point count. Markers keep their points' exact values.
  - **Raw points go to the SD card in batches** (data-model.md "Raw point spool") when a sweep
    must be kept whole, and are read back from there: exports, TDR, a module's `copy_sweep`.
    Writes happen between batches, never while the LCD is drawing (shared SPI bus).
  - **Calibration error terms stay float32** (on the SD card, up to 1,001 points: R15). They are
    not packed: the correction divides by them, and at high return loss small errors show directly.
    16-bit fixed point would give steps of about 1.5e-5 and a half-float about 5e-4 relative
    [Unverified: their effect on corrected readings has not been measured]. Precision on a
    range comes from the narrowest covering calibration (FR-004) and interpolation between its
    dense points (R15).
- **Rationale**: frequency resolution without RAM growth; the module RAM area and the seven
  calibration slots stay as they are. A streamed sweep of 1,001 points takes several seconds at
  the usual bandwidth, so screens use it for detailed views, not for live tuning.
- **Alternatives considered**:
  - 401 or more points held in RAM: doesn't fit beside the module area (above).
  - Packing measured S11/S21 to dB only: loses the phase that R, X, Smith, cable length, LC
    match and TDR need.
  - Calibration error terms on the SD card: calibration would then depend on a card being in.
- **To check on the unit** (tasks T131–T135): that interpolated error terms between a range
  calibration's points agree with a band-only calibration (where they vary smoothly they
  should [Inference]); the time of a 1,001-point sweep; that spooling does not disturb the
  screen or the sweep.

## R15. Calibrations on the SD card only, dense, tied to the unit

- **Decision** (owner, 2026-12-19):
  - Calibrations are files on the SD card (`GRIMOIRE/CAL/`), never in the unit's flash. A
    calibration belongs to the setup it was made with: this unit, its cable or extension, its
    connectors. The user recalibrates whenever that changes, so a copy in flash would only be a
    stale one.
  - The H4 has no other memory for them, so calibrating needs a card. Without one, the unit
    measures uncalibrated.
  - A calibration has up to 1,001 points (40 bytes a point: about 40 KB), stored point by point.
  - A sweep's frequencies stay free. Its error terms are interpolated between the two calibration
    points around each frequency, read from the card batch by batch between sweep batches (the
    shared SPI bus), never across a Si5351 band-table change.
  - Each calibration records the MCU's 96-bit unique ID. One made on another unit is listed and
    never used: a card moved to another H4 must not correct it with this unit's errors.
  - A missing card, an unreadable file or a wrong CRC makes the readings uncalibrated at once.
  - Saved results are files on the card too (`GRIMOIRE/RESULTS/`), as many as it holds.
  - Settings stay in flash: about 120 bytes (DipStick's `config` is 116 in the T023 build) in one
    2 KB page, and the touch calibration, clock chip and orientation are needed before the card
    is read, or without one.
- **Rationale**:
  - Dense calibrations shrink the step between calibration points (HF 1.5–31 MHz at 1,001 points:
    29.5 kHz instead of 147.5 kHz), and the zones around Si5351 band-table changes, where the
    error terms can jump, to one such step. [Inference: how much this improves readings is to be
    measured, T135.]
  - Calibrations are no longer limited to 7, so a user can keep one per setup (bare port, each
    extension cable) side by side.
  - It frees DT-2.0's 72 KB of calibration slots and saved results (0x0802D800–0x0803F7FF), where the flash budget
    (R3) had about 13 KB of slack. How that space is used (a larger part B, or part A moved past
    the stock calibration) is decided when the memory map changes (T043).
  - Copying `GRIMOIRE/CAL/` to a PC is the backup, so no backup feature is needed (T072 goes).
- **Alternatives considered**: a 201-point copy in flash as a fallback without a card (rejected
  by the owner: a calibration is per setup and is redone anyway); snapping sweep frequencies to
  the calibration grid for exact terms (rejected: it ties the sweep step to the grid, for
  example about 24 points across 20m from an HF calibration).
- **To check**: reading error terms from the card between batches keeps the sweep's timing
  (T135); the card's endurance is not a concern at a few writes per calibration [Inference].

## R16. Built-in modules in flash, card modules that can replace them

- **Decision** (owner, 2026-12-19; constitution 1.1.0):
  - Part of the 72 KB freed by R15 becomes **part C** of the image (32 KB at 0x0802D800 since R18,
    which gives the rest to the installed fonts): built-in modules, with a build mark at each end
    that part A checks before listing them, as for part B. Room left in part B after the fallback
    fonts and tables also holds built-in modules.
  - A built-in module is built from the same source, against the same API and with the same header
    as a card module. Its code runs from flash; only its data goes into the 6 KB module RAM.
  - Which modules are built in is not decided yet: none of them is built, so their sizes are
    unknown. Each is decided when it exists, from its size and how many users want it.
  - The header gains an id (four characters) and a version. A card module with a built-in one's id
    and a newer version runs instead of it, so fixes reach users without reflashing.
- **Rationale**: built-in modules work without a card and load instantly; card modules keep the
  feature set open to everyone. One API keeps a single code path and one set of tests.
- **Effect on R13**: the 6 KB limit applies to a built-in module's RAM, not its code, so TDR's
  code size stops being a concern if it is built in. [Inference: its FFT buffers (about 2 KB) are
  RAM and still count.]
- **Alternatives considered**: keeping all modules on the card (the constitution before 1.1.0;
  every module would need a card); making the freed space part of the core (it would grow the
  core rather than keep it small, against principle VI).

## R17. Language files on the SD card

- **Decision** (owner, 2026-12-19):
  - English stays built in: every label, note and help page, in the text table (FR-025). The
    unit is fully usable, help included, without a card.
  - A translation is a UTF-8 file `GRIMOIRE/LANG/<CODE>.TXT` with the same text ids (data-model.md
    "Language file"). Settings lists the files on the card by the name each gives itself.
  - Any id a file lacks, and any text needing a glyph the fonts lack, shows in English. A missing
    or damaged file means English throughout. Nothing a file does can stop the unit working.
  - The firmware writes its English table to `GRIMOIRE/LANG/EN.TXT` on request, as the
    translators' template, so the template always matches the firmware it came from.
  - v1 builds the mechanism and ships English only.
  - A language's letters come with it: `GRIMOIRE/LANG/<CODE>.GVF`, a font file made for that
    language (R18), installed when the language is chosen. Without it, its accented texts show in
    English (the glyph rule above). Other scripts work the same way, as far as the font area holds
    them.
- **Rationale**: translations without a firmware build or a translator's toolchain, and without
  the help text growing the image per language; the card is present in practice since
  calibrations need it (R15).
- **Cost** [Inference: not measured]: a loader of a few KB in part A or C; the text is read into RAM
  a page at a time, never all at once.
- **Alternatives considered**: help on the card only, English included (rejected: help must work
  without a card); translations built into the image (rejected: every language grows the image and
  needs a release).

## R18. Fonts installed from the SD card into a font area of flash

- **Decision** (owner, 2026-12-19):
  - The image carries one or two small ASCII fallback fonts (in part B), enough for the screens
    that must work without a card: start-up, settings, touch calibration, update mode, "insert a
    card", and the font install itself.
  - The full set (about 10 sizes of Bricolage Grotesque, Inter and JetBrains Mono) is a font file
    made on the PC by tools/fontgen: `GRIMOIRE/FONTS/BASE.GVF` for English, and
    `GRIMOIRE/LANG/<CODE>.GVF` for a language, the same set plus that language's letters.
  - The unit installs a font file into its font area (R3: 40 KB at 0x08035800) and draws from
    there at full speed, card or not. It installs at the first start with a card, when the file's
    version changes, and when a language with its own font file is chosen.
  - The install is power-cut safe, as the calibration store: erase, write, verify, then mark
    valid; until then the fallback fonts are used. The font area is outside the image, so DFU
    never writes it; fonts made for another text-table version are not used until reinstalled.
  - The installed fonts are found through a directory at the start of the area; the firmware
    builds each `font_t` in RAM pointing into flash (a few bytes per font).
- **Rationale**: the measured sizes (R7) do not fit the image next to the built-in modules; flash
  draws as fast as the image's fonts do; a language's letters cost no image space.
- **Alternatives considered**:
  - All fonts in the image: about 48 KB without accented letters, 80 KB with them, leaving part C
    little or no room for built-in modules.
  - Glyphs read from the card while drawing, with a RAM cache: slow, and the card shares the SPI
    bus with the LCD [Inference: not measured].
  - Rendering TTF fonts on the unit: the TTFs are 183-856 KB variable fonts (gvar); a small
    rasteriser such as stb_truetype [Unverified] does not apply gvar, FreeType does not fit part A,
    and rasterising each glyph on a 72 MHz Cortex-M4 for every band would be slow [Inference: not
    measured]. A one-time conversion of a TTF on the unit could be a module later.
- **Open**: the exact split of parts B, C and the font area is fixed when the memory map changes
  (T043, T136); 40 KB, with 2-bit fonts (R7), is the proposal.

