# Quickstart: build, simulate, flash, validate

**Spec**: [spec.md](spec.md) · **Plan**: [plan.md](plan.md)

This guide proves each milestone works. The commands are the target interface the implementation
must provide (`tasks.md` builds them). The contracts hold the details.

## Prerequisites

- Linux, with `arm-none-eabi-gcc` 13.2. The golden screenshot hashes come from CI's host `gcc` 13,
  which builds the simulator. With another host compiler, `make -C tools/sim check` can report
  differences that are not bugs; compare against CI, or regenerate the goldens in CI (research R2).
- `make`, `gcc` (for the simulator), Python 3 with Pillow (for the font generator).
- `dfu-util` 0.11 or newer.
- A NanoVNA-H4 REV 4.x, the calibration kit that came with it, a USB cable and a FAT32 SD card.
- Reference parts for the on-unit checks:
  - a 50 ohm load and a 100 ohm resistor on SMA;
  - a known length of RG-58;
  - a low-pass filter;
  - a ferrite choke;
  - a crystal in a test fixture (M4).
- For SC-002: the same unit able to run NanoVNA-D, the latest release, to compare against.

## Build

```sh
make -C firmware                    # firmware/build/grimoire.dfu (+ .hex), size and RAM report
make -C modules                     # modules/build/*.GVM
```

Expected:
- the build ends with the budget report;
- part A ≤ 142 KB, part B ≤ 22 KB, fixed RAM ending at or below 0x20006800;
- going over any budget is a build error, not a warning.

## Simulate and test on the PC

```sh
make -C tools/sim check             # every simulator scenario, sanitizers on, golden hashes
make -C tools/host_tests check      # analysis, storage, mass storage, module loader, transcripts
```

Expected: both end with `ALL PASSED`. The simulator's screenshots go to `tools/sim/out/`.

A change that is meant to alter a screen updates its golden hash on purpose:
`make -C tools/sim update-golden`.

## Flash

1. Hold the jog in while switching the H4 on. Check it shows up as DFU (`lsusb` lists `0483:df11`).
2. Run `dfu-util -d 0483:df11 -a 0 -D firmware/build/grimoire.dfu`. This writes part A and part B
   and skips the stock calibration area ([storage-format.md](contracts/storage-format.md)).
3. Run `dfu-util -d 0483:df11 -a 0 -s 0x08000000:4:leave -U /tmp/leave.bin` to start the
   firmware, or switch the H4 off and on.

**Recovery:** DFU mode works whatever the firmware has done. To go back to stock, flash the
NanoVNA-D release file the same way.

## Validate each milestone on the unit

Each milestone has a procedure in `docs/hardware-tests/M<n>.md`. Results are recorded there, with
the date, the unit's hardware label, the clock chip and the firmware commit.

| Milestone | Scenario | Expected |
|---|---|---|
| M0 | Calibrate HF. Measure the load, the 100 ohm resistor, an open and a short. Repeat under NanoVNA-D. | Within SC-002. |
| M0 | Switch the unit off and on 100 times (SC-004). Flash a newer build. | The calibrations and settings are still there (FR-005). |
| M0 | Change the clock chip setting. | Readings are marked rough until the range is calibrated again. |
| M1 | First-time flow: menu, Calibrate, Antenna Check on 20m with an antenna. | Under 3 minutes (SC-001). Rating, hint and bandwidth shown. |
| M1 | Read every screen outdoors and in the dark. Use the jog only, then touch only. | Readable; every function reachable (SC-006). |
| M2 | Antenna Check and the SWR chart marker at the same frequency. | The same SWR and impedance. |
| M2 | The landscape chart view, then BACK. | The full width is used; BACK returns to portrait with the markers kept. |
| M2 | RG-58 on Cable Check and Coax Test; the filter and choke on PORT 2. | Length and Z0 within 5% of the known values; filter type right; choke rated. |
| M3 | USB drive: copy the `.GVM` files on Linux, Windows and macOS; eject; DONE; open each module. | Appears within 10 s; modules open (their CRC proves the copy); under 1 minute from cable to running module (SC-007). |
| M3 | A corrupted `.GVM`, and one built for API 2. | Each refused, with its reason on its row ([module-api.md](contracts/module-api.md)). |
| M4 | Each module against its reference part. | As in Story 7's acceptance scenarios. |
| M4 | NanoVNA-Saver, NanoVNA-App, WebVNA: sweep, Touchstone export, screenshot; browser installer: `reset dfu`. | Works as with NanoVNA-D (SC-008); the screen recovers after PC sweeps (FR-071). |

## Release check (every milestone)

1. The build is reproducible: two clean builds with the same `SOURCE_DATE_EPOCH` give the same
   `.dfu` SHA-256.
2. CI is green: the build with the budgets, the simulator, the host tests, the modules and the
   transcripts.
3. `docs/hardware-tests/M<n>.md` is filled in.
4. The release notes list what was tested on hardware, and what has only run in the simulator
   (constitution VIII).
