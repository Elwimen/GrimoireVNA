# NanoVNA-H4 hardware notes

What the firmware relies on, from hugen79's schematics:
- [REV 4.3](https://github.com/hugen79/NanoVNA-H/blob/master/doc/Schematic_NanoVNA-H4_REV4_3.pdf)
  (2021-10-13);
- [REV 4.4](https://github.com/hugen79/NanoVNA-H/blob/master/doc/Schematic_NanoVNA-H4_REV4_4.pdf)
  (2025-02-19).

Code that depends on one of these facts cites this file.

## Core

| Part | Facts the firmware depends on |
|---|---|
| MCU STM32F303CCT6 | 72 MHz Cortex-M4F; 256 KB flash, 40 KB SRAM (only 32 KB guaranteed on units reporting 128 KB), and 8 KB CCM, which DMA cannot reach. Clocks: an 8 MHz crystal and a 32.768 kHz RTC crystal. |
| Clock generator | Si5351A-B-GT, MS5351 or SWC5351 (the hardware label says which: "_MS" is MS5351, "_ZK" is SWC5351, no suffix is Si5351). Clocked by a 26 MHz TCXO whose AFC pin is grounded, so the firmware cannot trim it. CLK0 is the LO for the three mixers (through 300 Ω each), CLK1 drives the bridge (TX) and the reference mixer, CLK2 is MCLK for the codec. The firmware sets CLK0 to the frequency plus the IF and CLK1 to the frequency. |
| Mixers | SA612AD on REV 4.3, ZEETK NE602A on REV 4.4, powered from +5 V made by an ME2135A50 boost converter. |
| IF filter after each mixer | 15 kΩ / 1 nF RC on REV 4.3; 2.2 kΩ / 2.7 nF on REV 4.4. |
| Receiver against the IF | Measured on a 4.3_MS unit, 2026-12-29, both channels, at 10 and 100 MHz alike (the LO moved with `offset`, the samples from `dump`), against 12 kHz: 4 kHz +0.7 dB, 20 kHz −1.2, 40 kHz −4.2, 64 kHz −7.4, 76 kHz −8.6, 88 kHz −11.8, 92 kHz −14 (192 kHz sampling). |
| Codec TLV320AIC3204 | Two ADC channels: reference and reflect, or reference and thru, so S11 and S21 are measured in two passes. I2S to the MCU, I2C control. The headphone and line outputs are not connected: **no audio output**. |
| PORT 1 (TX) | Resistive bridge with 49.9 Ω arms, fed by CLK1 through 100 nF, with 56 Ω (R14) and the reference divider (470 Ω, 27 Ω) beside it: the chip sees 24.4 Ω with 50 Ω on the port. Level into 50 Ω at 10 MHz, the fundamental, for 2, 4, 6, 8 mA of drive: −10.1, −4.3, −1.1, +0.9 dBm (197, 386, 560, 705 mVpp as a sine); 1 to 50 MHz within 0.8 dB, 144 MHz some 2.2 dB less. Not on a scope: from the reference receiver's reading (`dump 1`), scaled by PORT 2's known level and the schematic's resistors (REV 4.3, the owner's 4.3_MS unit, 2027-01-02). The same sums give 0.648 for the reflect channel against the reference with the port open; 0.651 was read. |
| PORT 2 (RX) | Receive only, through a 240 Ω pad. At PGA gain 0 and an IF of 12 kHz, 11.8 dBm would fill the codec: 500 mVpp into 50 Ω at 10 MHz read 13.8 dB under full scale (Counter on the owner's unit, 2026-12-30). Noise at 10 MHz −124.7 dBm/Hz at gain 0, −129.5 from 12 dB on, where the mixer's own counts; −36.0 dBm reads −35.9 (2027-01-02). The unit has a weak tone of its own exactly 12 kHz from the LO, whatever the LO: some 16 dB over the noise in 12 Hz, so near −100 dBm; none within 1 kHz of 9.7, 13.5, 15.25 and 17 kHz (the stream, 7.03 MHz, 2027-01-02). |

## Display and input

| Part | Facts |
|---|---|
| LCD | 4", 480×320, ST7796S over SPI (40-pin FPC). The SPI bus is **shared with the SD card**: nothing is drawn while a file is open. |
| Backlight | Analog: the DAC on PA5 drives an LMV321 and an SS8050. |
| Touch | Resistive, single point, on ADC pins PA6, PA7, PB0 and PB1. The firmware uses an ADC watchdog interrupt: **reading a touch disarms it**, and the firmware must re-arm it. |
| Jog (LY-K3-01B) | PA1, PA2, PA3. The buttons interrupt on the **press edge only**. The push also drives BOOT0, so holding it at power-on starts the ROM DFU bootloader. |
| LEDs | Blue LED2 on PC13. LED1 shows charging and is not readable by the MCU. |
| SD card (TF) | On the shared SPI bus, CS on PB11. Both schematics say "Not currently supported", but it works on 4.3_MS units (tested 2026-12-19). |

## Power

| Part | Facts |
|---|---|
| USB-C | 5.1 kΩ CC resistors (device). |
| Charger TP4056 | PROG 1.5 kΩ, about 800 mA. Its charging and standby pins drive only the LED, so the MCU cannot tell when it is charging. |
| Power path | AO3401 P-MOSFET and a slide switch; two XC6204 3.3 V LDOs, one for digital (VDD) and one for analog (AVDD). |
| Battery voltage | Read through the MCU's VBAT ADC channel. VBAT is fed from the battery through a 1N4148 and 200 Ω, so **the RTC keeps time while a battery is fitted**. |

## Expansion

| Header | Facts |
|---|---|
| P3 | UART1 TX and RX, plus **PA4**: a free GPIO that can also be an ADC input or DAC1. Room for an external buzzer, an RF switch or a sensor. |
| P2 | SWD (TMS, TCK, NRST), for debugging with an ST-Link. |

## Firmware data on the clock chips

Band tables and harmonic thresholds are from hugen79's NanoVNA-H 1.2.52 (`si5351.c`). Fundamental
output is used below about 290 MHz (Si5351, MS5351) or 300 MHz (SWC5351). Above that the
firmware measures on odd harmonics (3rd and 5th, then 5th and 7th and higher), with less
dynamic range.
