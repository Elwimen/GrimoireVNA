# Data Model: GrimoireVNA Firmware v1

**Date**: 2026-12-19 · **Spec**: [spec.md](spec.md) · Storage layouts:
[contracts/storage-format.md](contracts/storage-format.md)

## Settings

Stored once in flash, in the settings record.

| Field | Values | Rule |
|---|---|---|
| clock_chip | Si5351, MS5351, SWC5351 | Default MS5351, which most current units have. Changing it marks every calibration made with another chip as "chip changed" (FR-002, R4). |
| orientation | normal, flipped | Portrait only. Landscape is a chart view, not a setting (FR-021). |
| brightness | 10–100 % | Applied at once. |
| jog_reverse | yes / no | |
| touch_cal | 4 calibration values | Set by the touch calibration screen. When invalid, the screen points to the jog (edge case). |
| itu_region | 1, 2, 3 | Sets the band edges and the MODE segments. |
| z_ref | 50 ohm, 75 ohm | Used by every SWR and impedance reading. |
| units | metres, feet | |
| language | English, or the name of a language file on the card | Default English. A file that is missing or damaged means English (FR-027). |
| last_band | band id, or none | The screen it powers up on. |
| custom_range | low and high frequency, or none | Valid when the unit's lower limit ≤ low < high ≤ its upper limit (the range in FR-001). |
| coax_type | an index, or custom with a velocity factor of 0.30–0.99 | Used by Cable Check. |
| menu_style | icons and labels, labels only | Default icons and labels. How the main menu draws its tiles (FR-026). |
| tools | up to six module ids, or Cable Check, in order | The main menu's TOOLS (FR-026). Default: Cable Check, Coax Test, Loss/Gain, Filter Check, Choke Check, Dip Finder (RLC Meter until it moved to the card, 2027-01-02). |
| range_lo, range_hi | low below high, or none | The measuring tools' range (FR-035). None: 100 kHz to 900 MHz. |
| chart_traces | four quantities, or off | The Traces chart (FR-033). |
| keys_hide, keys_delay | never, landscape, portrait, both; 0.5–10 s | A chart's keys (FR-029). Default both, 1 s. A record from before `tools` with "landscape", the default then, becomes "both" once. |
| hold_time | 0.2–2.0 s | How long a finger held on a key opens its menu (owner, 2026-12-25). Default 0.5 s. |
| clock_ppb | parts in 10^9; 0: not known | The 26 MHz crystal's error against a 10 MHz reference, set by REF 10M in Counter (owner, 2026-12-29). Only Counter uses it. |
| station | a callsign, a locator | For the modes that send them (Packet; owner, 2027-01-02). Typed in the module, the same for all. |
| bulk_bands | a set of bands | Ticked for bulk calibration (FR-016). |

The settings record also keeps the NanoVNA-D values that its kept shell commands change and save
(`threshold`, `tcxo`, `vbat_offset`, `bandwidth`, IF, serial speed, ...), as DipStick kept them in
the same flash page; without them a value set over USB would not survive a power cycle
(`firmware/storage/settings.h`). A later firmware adds fields at the end of the body; fields past a
stored body's length take their defaults.

**First start over DipStick DT-2.0** (owner's decision, 2026-12-20): when the page holds no valid
settings record but a valid DipStick config, five settings are carried over once: the touch
calibration, the clock chip, the brightness, the screen flip and the jog direction. Everything else
starts from its default (the harmonic threshold from the chip). Calibrations are not carried over
(FR-007).

## Calibration

Files on the SD card, never in flash (FR-009, research R15). As many as the card holds.

| Field | Rule |
|---|---|
| file | `GRIMOIRE/CAL/` + a counter, for example `CAL00012.GVC` (or `SLOTn.GVC` from the serial `save n`): one `GVC1` calibration record. |
| range_lo, range_hi | Low below high, within the unit's limit. |
| points | 21–1,001 (FR-008). |
| steps_done | A subset of OPEN, SHORT, LOAD, THRU. OPEN, SHORT and LOAD are required for the record to be valid. THRU is required for PORT 2 screens. |
| kind | HF, VHF/UHF, LoRa/33cm, Wide (rough), or Band-only. |
| unit_id | The MCU's 96-bit unique ID. A calibration from another unit is listed as "made on another unit" and never used (FR-009). |
| clock_chip | The chip setting when it was made (R4). |
| made_at | Date and time, or unknown. |
| error_terms | Per point, float32, as in NanoVNA-D's correction (imported code). |

**Choosing a calibration** (FR-004): among the valid calibrations of this unit on the card that
cover the requested range, use the narrowest. The Wide kind is used only where no other covers the
range.

**Error terms for a sweep** (FR-009): for each sweep frequency, interpolated between the two
calibration points around it, read from the card batch by batch; never across a Si5351 band-table
change (as `cal_interpolate` does for harmonic changes today). A frequency exactly on a calibration
point uses that point.

**States of a calibration**:

```
none ──(wizard completes, file written, read back and verified)──▶ valid
valid ──(new wizard for the same kind and range completes)──▶ valid (replaced)
valid ──(user CLEAR, pressed twice)──▶ deleted
valid ──(clock_chip setting changed)──▶ valid, flagged "chip changed"
       (still usable; readings marked rough until it is redone)
valid ──(card out, file unreadable or CRC wrong)──▶ not used (readings uncalibrated)
from another unit ──▶ listed, never used
(power lost while writing) ──▶ the previous file stays valid; the half-written one is ignored
```

**Calibration state of a reading**: calibrated, rough (from the Wide kind, or a chip mismatch), or
uncalibrated (no card, or no valid calibration of this unit covers the range). An uncalibrated
reading gets no verdict (FR-007).

## Calibration wizard

A screen flow, not stored data.

```
choose range ─▶ OPEN ─▶ SHORT ─▶ LOAD ─▶ [THRU, optional] ─▶ saving ─▶ done
                 │        │        │
                 └── part reads wrong for the step ──▶ "That reads like a SHORT" (stays on step)
BACK at any step ─▶ choose range (the old calibration stays in use)
```

## Band

From constant tables in flash, plus the one custom range.

| Field | Rule |
|---|---|
| name | For example "20m", "LoRa 868", or "Custom". |
| lo, hi per ITU region | The custom range uses the low and high typed in. |
| mode_segments | CW, digital, SSB, AM, FM, with their target frequencies, per region (FR-012). |
| group | HF, VHF/UHF, LoRa/ISM, other services. Used by Multi-band Scan. |

## Sweep

Kept in RAM only.

| Field | Rule |
|---|---|
| lo, hi, points | 21–201 points (NanoVNA-D's limits; fewer than 21 is no use in a sweep). |
| s11[points], s21[points] | Complex values, corrected with the chosen calibration. |
| calibration | The calibration file used, or none. |
| harmonic_from | The first point above the chip's fundamental range (FR-001), for marking those points lower-accuracy. |

After v1 (owner, 2026-12-23): a **streamed sweep** (research R14) has up to 1,001 points and is not kept whole: it is measured in
batches of up to 201 points, and each batch goes to the consumers below before the next is
measured.

## Chart trace

Kept in RAM only, one per chart. What a chart draws, however many points were swept (R14).

| Field | Rule |
|---|---|
| kind | SWR, return loss, R, X (one value per point), or Smith (complex). |
| columns | One per pixel column of the plot: at most 480 (landscape). |
| min[col], max[col] | For one-value kinds: int16, the smallest and largest value of the points in that column (fixed point: SWR ×100, dB ×100, ohms ×10; clamped). |
| xy[n] | For Smith: up to 480 points, Γ as two int16 (×32767), every k-th point when there are more. |
| markers | Each marker's frequency and its point's exact complex S11 and S21, kept as floats. |
| sweep | lo, hi, points of the sweep it came from. |

Changing the chart kind shows the new kind after the next sweep.

## Raw point spool

On the SD card, only while a streamed sweep must be kept whole (an `.s1p`/`.s2p` export, TDR, a
module's `copy_sweep`).

| Field | Rule |
|---|---|
| file | `GRIMOIRE/TMP/SWEEP.RAW`, replaced by each spooled sweep. |
| record | frequency (uint32), S11 and S21 (4 float32): 20 bytes per point. |
| writes | One batch at a time, between batches, never while the screen draws (the shared SPI bus, constitution III). |
| without a card | A streamed sweep still feeds analysis and charts; whatever needs the spool says "No SD card". |

## Analysis result

Derived from one sweep per screen, held in RAM:
- **Antenna**: SWR at the target, best SWR and its frequency, a flag for a dip past the edge, the
  2:1 bandwidth, SWR at both edges, R and X at the target, a hint (lengthen or shorten), a rating
  of 0–5, and flags for open or flat.
- **Cable**: length, far end (open, shorted, loaded), distance to a short, loss for the band in
  use, and the loss table.
- **Coax**: Z0, and the velocity factor when a length is given.
- **Filter**: type (low-pass, high-pass, band-pass, notch, flat, no signal), passband, loss, and
  attenuation at the 2nd and 3rd harmonics.
- **Choke**: per HF band, the blocking in dB and in ohms, with a rating.

Every result carries the calibration state of the sweep it came from.

## Saved result

Files on the SD card, `GRIMOIRE/RESULTS/` + a counter (`RES00001.GVC`), one `GVC1` saved-result
record each, as many as the card holds (FR-015, research R15). Without a card nothing is saved.

| Field | Rule |
|---|---|
| sequence | Increasing. |
| band | The band id. For a custom range, its low and high. |
| saved_at | Date and time, or unknown. |
| curve | Up to 64 SWR values (×100), as DipStick stores them. |
| summary | Best SWR and its frequency. |

## Module

Built in (part C of the image) or on the SD card as `GRIMOIRE/MODULES/*.GVM` (FR-055); contract in
[contracts/module-api.md](contracts/module-api.md).

| Field | Rule |
|---|---|
| id | Four ASCII characters, the same in every version. One list row per id. |
| version | Increases with each release. Between a built-in and a card module with the same id, the newer runs; with the same version, the built-in one. |
| built_in | Yes for a module in the image. |
| name | Up to 19 characters. Shown in the list. |
| description | Up to 39 characters. Shown under the list. |
| api_version | Must equal the firmware's. Otherwise refused with "Made for another GrimoireVNA version". |
| load_size, mem_size | For a card module, load_size is the file size and mem_size covers the file plus zeroed data, within the 6 KB module RAM. For a built-in one, mem_size is its RAM only. |
| crc32 | Over the file or the built-in image, with the CRC field set to 0. Must match. |

**States**:

```
built in, or on card ──(list read; newer version per id chosen)──▶ listed
listed ──(OPEN, all checks pass)──▶ running ──(BACK)──▶ listed
                                 └──(a check fails)──▶ refused (reason shown on its row)
power-on: nothing is loaded (FR-052)
```

## USB drive session

```
serial port ──(user opens USB drive, card answers)──▶ drive: waiting for PC
drive: waiting ──(PC configures the device)──▶ drive: connected
drive: connected ──(PC ejects)──▶ drive: ejected
any drive state ──(DONE: jog push or tap)──▶ serial port, card read again, module list read again
drive: ejected ──(plugged in again)──▶ drive: connected
serial port ──(no card)──▶ stays the serial port, "No SD card" shown
```

While in a drive state, the firmware does not touch the card, the shell is quiet, and sweeps stop.

## Log entry and snapshot

Files on the SD card.

- **Log entry** (Antenna logger): one CSV row per sweep, holding the date and time (or "unknown"),
  the band, the best SWR and its frequency, and the SWR at the target.
- **Snapshot**: a Touchstone `.s1p` or `.s2p` file of one sweep, named with its date and time.

## Language file

On the SD card, `GRIMOIRE/LANG/<CODE>.TXT` (for example `DE.TXT`); written by translators, read
when chosen in Settings (FR-027, research R17).

| Field | Rule |
|---|---|
| header | The first lines: the language's own name (shown in Settings), its code, and the text-table version it was made from. |
| entries | One per text id: the id, then its text, UTF-8. Help pages are multi-line entries. |
| missing ids | Shown in English. |
| glyphs | A text with a character the fonts lack is shown in English, and counted in the file's report. |
| template | `GRIMOIRE/LANG/EN.TXT`, written by the firmware on request: every id with its English text. |

## Font file and installed fonts

A font file is `GRIMOIRE/FONTS/BASE.GVF` or `GRIMOIRE/LANG/<CODE>.GVF`, made by tools/fontgen
(FR-028, research R18). Installed, its content sits in the font area of flash.

| Field | Rule |
|---|---|
| header | magic, format version, the text-table version it was made for, the language code, its size, CRC-32. |
| directory | One entry per font: its role (title 14, text 13, ...), line height, ascent, coding, and the offsets of its glyphs, ranges and bitmaps. |
| fonts | The glyph tables and bitmaps of ui/font.h, with offsets in place of pointers. |

**States of the font area**:

```
empty or invalid ──(file found, install: erase, write, verify, mark valid)──▶ installed
installed ──(a newer file, or a language with its own font file)──▶ installing ──▶ installed
installed, text-table version differs from the firmware's ──▶ not used until reinstalled
(power cut while installing) ──▶ invalid: the fallback fonts are used, the install starts again
```

