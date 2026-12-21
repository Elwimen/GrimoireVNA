# Can the firmware tell the clock chips apart?

The owner asked (2026-12-21) whether the Si5351, MS5351 and SWC5351 could be detected instead
of chosen in Settings (FR-002 asks Settings' help for a table of board labels instead).

## What the documents say

- **Si5351** (Skyworks Si5351-B datasheet rev 1.3, AN619 rev 0.8): no part or vendor ID.
  Register 0 holds status bits (SYS_INIT, LOL_B, LOL_A, LOS_XTAL) and REVID[1:0] (AN619 p.15).
  The 10-MSOP's address is 0x60 (datasheet p.18). The documented map ends at register 187.
- **MS5351M** (Hangzhou Ruimeng datasheet V1.0, 2021-03-08, in `~/code/NanoVNA/datasheets/`):
  2.5 kHz to 200 MHz, 25 or 27 MHz crystal; gives no I2C address and no register map.
- **SWC5351 / SJWCH5351**: no datasheet found.
- Neither reference firmware detects the chip: hugen79 1.2.52 builds one image per chip
  (`__MS5351__`, `__ZEETK__` in its nanovna.h), NanoVNA-D has a menu setting.

So the answer has to come from reading the registers of units whose chip is known, and
comparing. `clkreg` (firmware/main.c, read-only) prints them.

## Readings

### Unit 1: NanoVNA-H4, board label 4.3_MS, setting MS5351

Read 2026-12-21 with GrimoireVNA 4a8b344, sweeping (Antenna Check's defaults, the menu shown).
[Unverified] the chip is an MS5351: the board label says so; the chip's marking was not seen.

```
0x00: 01 E8 00 F8 00 00 00 00 00 00 00 00 00 00 90 00
0x10: 4E 6F 6C 00 00 00 00 00 00 00 2C 6F 00 07 E3 00
0x20: 28 13 00 0D 00 0B D8 00 00 08 00 01 0C 00 00 00
0x30: 00 00 00 01 0C 00 00 00 00 00 00 01 00 2B 00 00
0x40: 00 00 FF FF FF FF FF FF FF FF FF FF FF FF FF FF
0x50: FF FF FF FF FF FB FF FF FF FF FF FF 00 00 00 00
0x60: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
0x70: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
0x80: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
0x90: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
0xA0: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
0xB0: FF 0C 00 00 00 70 88 40 00 00 B8 00 00 00 00 00
0xC0: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
0xD0: 00 00 00 80 00 00 00 00 00 00 1C 00 00 00 00 40
0xE0: 00 00 38 00 00 00 00 00 00 00 00 00 00 00 00 00
0xF0: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
```

Register 0 = 0x01: no status bit set, REVID 1. Registers 16 to 99 and 165 to 183 follow the
sweep's settings and say nothing about the chip. Past the documented map (188 and up), non-zero:
0xBA = B8, 0xD3 = 80, 0xDA = 1C, 0xDF = 40, 0xE2 = 38. [Inference] if the chips differ, these
undocumented registers and REVID are where to look first.

## Still needed

The same read on a unit with a Si5351 and one with a SWC5351 (board label 4.4_ZK, per community
reports, unverified), ideally with their chip markings seen. Until then the clock chip stays a
setting.
