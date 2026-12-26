# Renode regression check

The firmware **exactly as it is built for the unit** (`firmware/build/grimoire.elf`) runs in
[Renode](https://renode.io) on an emulated STM32F303, with models of the H4's chips. The
simulation is not here: it is `third_party/renode/nanovna-h4`, in the Renode submodule (branch
`nanovna-h4` of [Elwimen/renode](https://github.com/Elwimen/renode)); its README lists the models,
the monitor commands and the Renode fixes. A window on it, with the screen, the jog, the touch panel
and parts on the ports, is [renode-nanovna-bench](https://github.com/Elwimen/renode-nanovna-bench).

This is separate from `tools/sim`, which builds the UI code for the PC. Here the real binary runs,
so start-up, ChibiOS, interrupts, DMA, the drivers and the measurement path all run as on the unit.

Build Renode once (needs the .NET 10 SDK, CMake and a C compiler):

```
git submodule update --init --recursive third_party/renode
cd third_party/renode && ./build.sh
```

## The check

For every change to the firmware (like `tools/sim --check`):

```
make -C firmware
tools/renode/check.sh            # ALL PASSED, or what differs from tools/renode/golden.txt
tools/renode/check.sh --update   # only when a change is meant to alter the results
```

It boots the firmware and drives a fixed script (jog push, long press, lever, taps, the USB shell,
a calibration through the shell and through the wizard, Tune, the modules), recording the screen
hash (FNV-1a over the picture) after each step, the codec frame rate, the codec clock and readings.
Renode runs in virtual time, so the same firmware gives the same results on every run; a picture
of each step is saved in `tools/renode/out/`.

Two more sessions check the font store (T141): a fresh flash with a card holding `BASE.GVF`
(packed by `tools/fontgen`, put on the card image with mtools) installs it; the font area's first
word must read `GVF1`, and the menu, readout and keypad are recorded in the full fonts. The same
flash with a blank card must draw the very same menu. These need `tools/requirements.txt` and
mtools (`mmd`, `mcopy`).

Every session starts like a freshly flashed unit with a new card (`out/check_flash.bin`,
`out/check_sd.img`), so the check never touches the images an interactive run keeps.
