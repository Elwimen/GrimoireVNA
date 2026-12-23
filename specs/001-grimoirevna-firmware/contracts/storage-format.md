# Contract: Storage Format (flash and SD card)

**Requirements**: FR-005 to FR-009, FR-015, FR-061 · **Constitution**: II, IV · **Research**: R3,
R5, R15 · **Entities**: [data-model.md](../data-model.md)

## Flash regions (STM32F303CC, 2 KB pages)

| Region | Range | Rule |
|---|---|---|
| Part A (firmware) | 0x08000000 – 0x080237FF | Written only by DFU |
| **Stock factory calibration** | 0x08023800 – 0x08027FFF | **Never written or erased** by GrimoireVNA, its images or its tools |
| Part B (firmware) | from 0x08028000, no fixed end (54 KB with part C) | Written only by DFU. Starts and ends with a build mark that part A checks before using anything in it. |
| Part C (firmware) | straight after part B, up to 0x080357FF at most (54 KB with part B) | Built-in modules (research R16). Written only by DFU, with a build mark at each end. |
| Font area | 0x08035800 – 0x0803F7FF, 40 KB | The installed fonts (FR-028, research R18): written by the firmware from a font file, never by DFU, so an update keeps them. Valid only once written, verified and marked. |
| Settings | 0x0803F800, 2 KB | One `GVC1` settings record, ending at the end of flash (0x08040000) |

Settings keep DipStick DT-2.0's address (`hardware.h`: `SAVE_CONFIG_ADDR`), whose storage code is
reused. They are the only record in flash. The linker script and one
header define them, with assertions that keep the two in step.

## Record format: `GVC1`

Every stored record starts with this 16-byte header:

| Offset | Size | Field | Rule |
|---|---|---|---|
| 0 | 4 | magic | `GVC1` (0x31435647) |
| 4 | 2 | format_version | 1 in v1. A newer firmware migrates older versions (FR-005). |
| 6 | 1 | kind | 1 settings, 2 calibration, 3 saved result |
| 7 | 1 | state | 0xFF written, 0x7F valid, 0x00 retired. Flash bits only go from 1 to 0, so a record becomes valid only after its whole body is written and verified. |
| 8 | 4 | length | The body length in bytes |
| 12 | 4 | crc32 | Over the body |

**Rules:**
- A record whose magic, kind, state, length or CRC is wrong is **empty**. Data from DipStick or the
  stock firmware in the same area is therefore empty (FR-007).
- **In flash:** to save, erase, write the body, verify it, then write the state as valid. If
  power fails part way, the old record is gone or still there whole. A half-written one is never
  valid. Refuse to save when the battery is too low to finish (edge case).
- **In a file on the card** (calibrations, saved results): write a new file `CALnnnnn.TMP` (or
  `SLOTn.TMP`), read it back and check the CRC, then delete the one it replaces and rename the
  `.TMP` to `.GVC`. The state byte is written 0x7F before the CRC is computed. At the next start a
  `.TMP` left by a power cut is deleted, so the old calibration stays in use; except a `.TMP` that
  checks and has no `.GVC` of its name: the cut came between the delete and the rename, so the
  rename is finished (deleting it would lose both; T043's test found it).

## Calibration record body (v1)

The fields of [data-model.md § Calibration](../data-model.md#calibration):
- range_lo and range_hi, points, steps_done, kind, unit_id (12 bytes), clock_chip, made_at;
- the error terms, in the same layout as NanoVNA-D's imported correction code, point by point
  (5 complex float32 terms, 40 bytes a point): 8,040 bytes at 201 points, 40,040 at 1,001. Point
  by point, so a sweep reads only the points around its frequencies (data-model.md).

## Font file (`GVF1`)

Made by `tools/fontgen/fontgen.py --pack`, read by `firmware/ui/fontfile.c` (FR-028, research R18).
Little-endian. The ranges and glyphs are laid out as `ui/font.h`'s `font_range_t` and
`font_glyph_t`, so the firmware draws straight from the installed copy.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `GVF1` |
| 4 | 2 | format, 1 |
| 6 | 2 | the text-table version the file was made for |
| 8 | 4 | language code, ASCII, zero-padded (`EN`, `DE`, ...) |
| 12 | 4 | file size |
| 16 | 4 | CRC-32 (as zlib) of the whole file with this field 0 |
| 20 | 2 | font count |
| 22 | 10 | zero |
| 32 | 24 × count | directory, one entry per font in role order: role, line height, ascent, run-length flag (1 byte each); range count, glyph count (2 bytes each); offsets of its ranges, glyphs and bitmaps from the start of the file (4 bytes each); 4 bytes zero |
| ... | | each font's ranges (6 bytes each), glyphs (8 bytes each) and bitmaps; ranges and glyphs start on 4-byte boundaries |

A file is refused if it is shorter than its header or its stated size, has another magic, format
or text-table version, fails its CRC, or has a directory entry whose ranges, glyphs or bitmaps lie
outside the file, are misaligned, or refer to glyphs the font does not have.

## SD card layout (FAT32)

```text
GRIMOIRE/
├── MODULES/       *.GVM                    module files (contracts/module-api.md)
├── CAL/          CAL00001.GVC …            calibrations: one GVC1 record each (FR-009)
│   └── BANDS/    B05.GVC …                 band calibrations from bulk calibration: one per band id, same record
├── RESULTS/      RES00001.GVC …            saved results: one GVC1 record each (FR-015)
├── LANG/         EN.TXT, DE.TXT …          language files: text ids and their texts, UTF-8 (FR-027)
│                 DE.GVF …                  a language's font file: the full set plus its letters (FR-028)
├── FONTS/        BASE.GVF                  the full font set for English (FR-028)
├── LOGS/          YYYYMMDD.CSV              antenna logger (one file per day)
└── SNAP/          YYYYMMDD-HHMMSS.S1P/.S2P  sweep snapshots (Touchstone)
```

- **Band calibrations** (bulk calibration, 2026-12-21): `CAL/BANDS/Bnn.GVC`, nn the band id, the same
  record as any calibration, kind 5 (band), over what Antenna Check sweeps for the band in the region
  set when it was made. A new run replaces only the bands it measured. `SPOOL.TMP` there holds a
  run's raw readings between its steps and is deleted at its end (and at start, after a cut).
- **Calibrations** are only here. Copying `CAL/` to a PC is the backup; a file copied back is
  used if its CRC is right and it was made on this unit.
- **CSV:** the first line is the column names. Times are ISO 8601, or `unknown`. The decimal point
  is `.`.
- **Touchstone:** version 1 (`# Hz S RI R 50`, or `R 75` with the 75 ohm reference), one line per
  point.
- Without a date and time, file names use a counter (`LOG00001.CSV`, `SNP00001.S1P`).

## Help file

`GRIMOIRE/HELP/EN.TXT` (source: `card/GRIMOIRE/HELP/EN.TXT`): UTF-8 text. A page starts at a line that is
its screen's name in square brackets, `[menu]`, and ends at the next such line; the lines before the first
page are not shown. In a page a line is a paragraph, `## ` starts a heading, an empty line leaves a gap. At
most 2,500 bytes a page; no line of a page starts with `[`. Read when a page is drawn; never written.
