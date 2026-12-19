# Contract: Storage Format (flash and SD card)

**Requirements**: FR-005 to FR-007, FR-015, FR-061 · **Constitution**: II, IV · **Research**: R3,
R5 · **Entities**: [data-model.md](../data-model.md)

## Flash regions (STM32F303CC, 2 KB pages)

| Region | Range | Rule |
|---|---|---|
| Part A (firmware) | 0x08000000 – 0x080237FF | Written only by DFU |
| **Stock factory calibration** | 0x08023800 – 0x08027FFF | **Never written or erased** by GrimoireVNA, its images or its tools |
| Part B (firmware) | 0x08028000 – 0x0802D7FF | Written only by DFU. Starts and ends with a build mark that part A checks before using anything in it. |
| Calibration slots 0–6 | 0x0802D800, 7 × 10 KB | One `GVC1` calibration record each |
| Saved results | 0x0803F000, 2 KB | A ring of `GVC1` saved-result records |
| Settings | 0x0803F800, 2 KB | One `GVC1` settings record, ending at the end of flash (0x08040000) |

These are the same addresses as DipStick DT-2.0 (`hardware.h`: `SAVE_PROP_CONFIG_ADDR`,
`DT_RESULTS_ADDR`, `SAVE_CONFIG_ADDR`), whose storage code is reused. The linker script and one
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
- To save, erase, write the body, verify it, then write the state as valid. If power fails part
  way, the old record (in a slot, the previous calibration) is gone or still there whole. A
  half-written one is never valid.
- **Recommendation:** before erasing, keep the old calibration's body in RAM, and refuse to save
  when the battery is too low to finish (edge case).

## Calibration record body (v1)

The fields of [data-model.md § Calibration](../data-model.md#calibration):
- range_lo and range_hi, points, steps_done, kind, origin, clock_chip, made_at;
- the error terms, in the same layout as NanoVNA-D's imported correction code. At 201 points,
  5 complex terms of 8 bytes each are 8,040 bytes, which fits the 10 KB slot.

## SD card layout (FAT32)

```text
GRIMOIRE/
├── MODULES/       *.GVM                    module files (contracts/module-api.md)
├── BACKUP/        SLOT0.GVC … SLOT6.GVC     calibration backups: the GVC1 record, byte for byte
├── LOGS/          YYYYMMDD.CSV              antenna logger (one file per day)
└── SNAP/          YYYYMMDD-HHMMSS.S1P/.S2P  sweep snapshots (Touchstone)
```

- **Backup and restore** copy whole `GVC1` records. A restored record keeps its fields, and its
  origin becomes "restored". Restoring checks the CRC and refuses a bad file.
- **CSV:** the first line is the column names. Times are ISO 8601, or `unknown`. The decimal point
  is `.`.
- **Touchstone:** version 1 (`# Hz S RI R 50`, or `R 75` with the 75 ohm reference), one line per
  point.
- Without a date and time, file names use a counter (`LOG00001.CSV`, `SNP00001.S1P`).
