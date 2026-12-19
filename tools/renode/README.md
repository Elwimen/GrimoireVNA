# Renode simulation of the NanoVNA-H4

Runs the firmware **exactly as it is built for the unit** (`firmware/build/grimoire.elf`) in
[Renode](https://renode.io). The firmware never knows it is in a simulator: there are no
simulator builds and no `#ifdef`s. Everything the hardware does is modelled on the Renode side.

This is separate from `tools/sim`, which builds the UI code for the PC. Here the real binary runs
on an emulated STM32F303, so start-up, ChibiOS, interrupts, DMA, the drivers and the measurement
path all run as they do on the unit.

## Renode

Renode is the submodule `third_party/renode`: the `nanovna-h4` branch of
[Elwimen/renode](https://github.com/Elwimen/renode). Its `src/Infrastructure` points at
[Elwimen/renode-infrastructure](https://github.com/Elwimen/renode-infrastructure) `nanovna-h4`,
which carries three fixes to Renode itself, found with this firmware:

| Fix | What was wrong |
|---|---|
| NVIC: ICSR.RETTOBASE | Always read 0. ChibiOS reads it on interrupt exit to switch threads, so a thread woken by an interrupt never ran again. |
| STM32F7_I2C: TXE | Read 0 while TXIS asked for the next byte. Drivers that poll TXE (as NanoVNA-D's does) hung on the first transfer. |
| STM32_GPIOPort: input levels | A write to ODR set every pin, inputs too. The firmware writes ODR = FFFFh at start-up, so every button read as pressed. |

Build it once (needs the .NET 8 SDK, CMake and a C compiler):

```
git submodule update --init --recursive third_party/renode
cd third_party/renode && ./build.sh
```

## Run

```
make -C firmware                    # the firmware, as for the unit
tools/renode/run1.sh 4              # 4 s of virtual time, headless, then a log summary
EXTRA='spi1.lcd SaveScreenshot @/tmp/h4.png;' tools/renode/run1.sh 4
third_party/renode/renode tools/renode/scripts/h4.resc   # interactive, with the display window
```

Regression check, for every change to the firmware (like `tools/sim --check`):

```
tools/renode/check.sh            # ALL PASSED, or what differs from tools/renode/golden.txt
tools/renode/check.sh --update   # only when a change is meant to alter the results
```

It boots the firmware and drives a fixed script (jog push, long press, lever, a tap), recording the
screen hash (FNV-1a over the picture) after each step, the codec frame rate and the codec clock.
Renode runs in virtual time, so the same firmware gives the same results on every run; a picture
of each step is saved in `tools/renode/out/`.

In the Renode monitor:

| Command | Does |
|---|---|
| `spi1.lcd SaveScreenshot @file.png` | the screen as a PNG |
| `spi1.lcd ViewRotation 90` | how the unit is held (90 = portrait, as GrimoireVNA draws) |
| `gpioPortA OnGPIO 2 true` / `false` | jog push pressed / released (1 = lever down, 3 = lever up) |
| `adc2 TouchPress 0.5 0.5` / `adc2 TouchRelease` | press the touch panel at a fraction of each axis |
| `i2c1.codec Port0 "open"` | what is on CH0: `open`, `short`, `load`, `z R X`, `rlc R L C`, `gamma mag deg` |
| `i2c1.codec Port1 "thru"` | what is on CH1: `thru`, `none`, `atten dB` |
| `i2c1.codec Status` | codec frame rate and the mixing products it delivers |
| `i2c1.si5351 Frequencies` | the PLLs and outputs as set in the clock chip's registers |
| `spi1.lcd Tracing true`, `spi1.lcd TakeTrace` | record every LCD memory write (window, pixels); `TraceDirectory @dir` also saves each write's bytes |
| `spi1.lcd DumpWindow @f.bin c0 c1 r0 r1`, `spi1.lcd DumpPicture @f.raw` | the LCD memory as the controller would read it back; the picture as raw RGB565 |

## Models

| Part | Model | Notes |
|---|---|---|
| Core, NVIC, flash, RAM, CCM | Renode | Flash also mapped at 0, as when booting from flash. System memory holds the unique ID and VREFINT_CAL. |
| RCC | `STM32F3_RCC.cs` | Ready flags follow enables; the backup domain survives reset. |
| Flash interface | `STM32F3_Flash.cs` | Unlock keys, page and mass erase. |
| DMA1 | `STM32F3_DMA.cs` | Channel type, request lines from the peripherals, CNDTR counts down, circular mode, HT / TC. |
| SPI1, SPI2 / I2S2 | `STM32F3_SPI.cs` | FIFO, packing, DMA requests, OVR; I2S slave receive. |
| ST7796S LCD | `ST7796S.cs` | From the controller's datasheet: GRAM, MADCTL, CASET / RASET / RAMWR / RAMRD, CS and D/C pins. |
| ADC1 / ADC2, touch panel | `STM32F3_ADC12.cs` | Calibration, sequences, analog watchdog; the panel's voltages follow the GPIO pins the firmware drives. |
| Si5351, TLV320AIC3204, what is on the ports | `H4_I2CDevices.cs` | Frequencies from the clock chip's registers, the codec's frame rate from its registers (192 kHz), every in-band mixing product of the odd harmonics. |
| GPIO, EXTI, SYSCFG, TIM2 / 3, USART1, I2C1, RTC, PWR | Renode | |

Not modelled yet: USB, the SD card, the DAC, keeping flash writes between runs.
