# Feature Specification: GrimoireVNA Firmware v1

**Feature Branch**: `001-grimoirevna-firmware` (spec directory; work happens on `main`)

**Created**: 2026-12-19

**Status**: Draft, amended 2026-12-23 (see "Amendments")

**Input**: User description: "A new firmware for the NanoVNA-H4 that reimplements everything:
DipStick's interface and way of working, restyled ArtCraft-like in the albamaga.org palette
(black, gold, white and greys); the measurement quality of NanoVNA-D; measurement modules loaded
from the SD card and copied there over USB; NanoVNA-D serial compatibility for PC software;
the best ideas of the EU1KY antenna analyzer. All three clock generator chips. GPLv3, every
borrowed file keeping its attribution."

## Clarifications

### Session 2026-12-19

- Q: At first install, should existing calibrations be imported, starters provided, or nothing?
  → A: Nothing. The user calibrates before measuring. No import, no built-in starters.
- Q: Should full-screen charts be landscape or portrait? → A: Portrait by default, with a
  landscape option in the chart.
- Q: Sweep points: keep 201, or more for precision on wide ranges? → A: At least 21. More than
  201 through streaming: charts keep a packed trace (16-bit values per pixel column), and raw
  points are written to and read from the SD card in batches, so the point count is not
  limited by RAM (owner, 2026-12-19; research R14).
- Q: Where are calibrations kept? → A: Only on the SD card, never in the unit's flash. A
  calibration belongs to the setup it was made with (this unit, its cable or extension, its
  connectors), and the user recalibrates whenever that changes. The H4 has no other memory for
  them, so calibrating needs a card. Calibrations are dense (up to 1,001 points); a sweep's
  frequencies stay free, and its error terms are interpolated between the calibration's points
  (owner, 2026-12-19; research R15).
- Q: And settings and saved results? → A: Saved results go to the SD card too. Settings stay in
  flash: they are small (about 120 bytes, one 2 KB page) and are needed before the card is read
  or without one (touch calibration, clock chip, orientation) (owner, 2026-12-19; R15).
- Q: Where do modules live, now that flash is free? → A: Built in (in the image's flash, part C)
  or on the SD card, from the same source and API. Which ones are built in is decided per module
  once it exists and its size is known. A card module with the same ID and a newer version runs
  instead of the built-in one (owner, 2026-12-19; constitution 1.1.0, research R16).
- Q: Languages in v1? → A: English only, with every on-screen text kept in one table so
  translations can be added later.
- Q: Where do translations and help live? → A: English (labels, notes, help) stays built in, so
  the unit works fully without a card. Translations are language files on the SD card with the
  same text ids, chosen in Settings, falling back to English for any id a file lacks. v1 builds
  this mechanism and ships English only (owner, 2026-12-19; research R17).
- Q: Where do the fonts live? → A: The image keeps one or two small fallback fonts for the
  screens that must work without a card. The full set is a font file on the SD card, made on the
  PC by tools/fontgen, which the unit installs once into a font area of its own flash and then
  draws from at full speed, card or not. A language brings a font file with its own letters the
  same way. Rendering TTF fonts on the unit was considered and rejected (owner, 2026-12-19;
  research R7, R18).
- Q: Main menu as a list with an Advanced sub-list, or as one screen of tiles (as in the EU1KY
  AA firmware)? → A: Tiles, grouped under headings, with every top-level screen on the one menu;
  the Advanced list goes. Each tile has an icon and a label, and a setting switches the menu to
  labels only. The icons are designed as drawings with Claude's design canvas and converted by a
  checked-in generator. (Owner, 2026-12-19. "Selectable in menu" is read as a choice in
  Settings.)

### Amendments, 2026-12-20 to 2026-12-23

What the owner decided while trying the firmware on the unit. The requirements below are changed to
match; where an answer above differs, this list is the later one.

- Help pages moved out of the firmware to a file on the SD card (FR-024). Labels, notes and the texts
  of the modules stay built in.
- Bulk calibration: many bands calibrated with each part put on once (FR-016).
- The full range, 100 kHz to 900 MHz in 1,001 points, replaces the rough wide calibration (FR-003).
- The measuring tools share one range (FR-035); Filter Check gives the harmonics of the filter's own
  frequency, not of the band in use (Story 5), and Dip Finder covers the range, not a band (Story 7).
- Charts can do what NanoVNA-D's do: S21 and its phase, up to four traces, the bandwidth, and the range
  as start, stop, center and span (FR-030, FR-033 to FR-035). The Smith chart is portrait only.
- A chart's keys float over it and hide, in portrait as in landscape (FR-029).
- Numbers can be typed on the keypad as well as turned with the jog (FR-022).
- The screen follows a jog that is held (FR-022).
- The main menu's TOOLS are the user's choice; a tool not chosen is in Modules, under SETUP (FR-026).
- Component check became RLC Meter: resistors too, an impedance chart, measuring all the time with a
  pause (FR-062).
- One first release, a beta, covers M0 to M3 together, after each one's test run on the unit; no release
  per milestone before it. M4 is v1.
- Sweeps over 201 points leave v1 (FR-008): the tools sweep a wide range in parts instead. A calibration
  keeps up to 1,001 points.
- Languages come after v1 (FR-027): v1 has no language setting (FR-023).
- The brand of the firmware it grew from goes, and that firmware's own code is rewritten file by file;
  the credits stay while derived code does (constitution I).

## User Scenarios & Testing *(mandatory)*

The stories are in delivery order. Each one, built on those before it, is a firmware that can
be flashed, tested and released on its own (constitution principle VIII).

| Milestone | User stories |
|---|---|
| M0 | Story 1 |
| M1 | Stories 2 and 3 |
| M2 | Stories 4 and 5 |
| M3 | Story 6 |
| M4 | Stories 7 and 8 |

### User Story 1 - Calibrate and measure correctly (Priority: P1)

The owner of an H4 installs GrimoireVNA, calibrates a range by attaching OPEN, SHORT and LOAD
(and THRU for PORT 2) when told to, and then gets readings they can trust. The readings must agree
with the stock firmware's on the same unit. The firmware works whichever clock generator chip the
unit has, keeps its calibrations through power-off and firmware updates, and can always be
replaced or removed through update (DFU) mode.

**Why this priority**: everything else shows numbers from this. Wrong readings in a beautiful
interface are worse than none.

**Independent Test**: flash M0 onto an H4. Calibrate HF, VHF/UHF and LoRa/33cm. Measure a 50 ohm
load, a 100 ohm resistor, an open, a short and a known antenna. Compare each reading with
NanoVNA-D on the same unit, with the same calibration kit and the same load. Repeat on a unit
with each of the three clock chips.

**Acceptance Scenarios**:

1. **Given** a freshly flashed unit with no calibration, **When** the user opens Calibrate, picks
   a range and follows the steps, **Then** each step names the part to attach, refuses a part
   that reads wrong (for example "That reads like an OPEN") and ends with the calibration saved.
2. **Given** a calibrated range, **When** a 100 ohm resistor is measured, **Then** SWR, R and X
   agree with NanoVNA-D within the tolerances in SC-002.
3. **Given** calibrations saved, **When** the unit is switched off and on, or updated to a newer
   GrimoireVNA, **Then** every calibration and setting is still there.
4. **Given** the unit's clock chip is set wrongly in Settings, **When** the user picks the chip
   named in the label table (for example 4.4_ZK is SWC5351), **Then** readings across the whole
   range become correct after calibrating again.
5. **Given** any state of the firmware, **When** the user holds the jog in while switching on,
   **Then** the unit is in update mode and can be flashed with GrimoireVNA, another firmware or a
   backup.
6. **Given** no calibration covers the frequency being measured, **When** a reading is shown,
   **Then** it is marked as uncalibrated and no verdict (rating, hint) is given on it.
7. **Given** no SD card, **When** the user opens Calibrate, **Then** it says a card is needed to
   calibrate, and every reading is marked uncalibrated.
8. **Given** a card whose calibrations were made on another unit, **When** a range is measured,
   **Then** those calibrations are not used, and the calibration list marks them "made on another
   unit".

---

### User Story 2 - Check and tune an antenna (Priority: P1)

A ham holds the unit with the ports on top, picks a band and reads one big number: the SWR at
the target frequency, rated, with "lengthen" or "shorten" and the best frequency. In Tune Mode
they adjust a tuner or a whip on one frequency with live readings. Multi-band Scan rates a
multiband antenna on every band of a group at once.

**Why this priority**: it is DipStick's purpose and the reason this firmware exists. With
Story 1 it is a useful release (M1).

**Independent Test**: on M1, with an antenna or a known resonant load, run Antenna Check on 20m,
Tune Mode on one frequency and Multi-band Scan on HF. Compare the dip frequency and SWR with
Story 1's chart data. In the simulator, every screen passes the golden screenshot checks.

**Acceptance Scenarios**:

1. **Given** a calibrated HF range and an antenna, **When** the user opens Antenna Check on a
   band, **Then** they see within one sweep:
   - the SWR at the target in large digits, with a five-step rating;
   - the best SWR and where it is;
   - the 2:1 bandwidth and the SWR at both band edges;
   - a lengthen or shorten hint.
2. **Given** Antenna Check is open, **When** the user turns the jog, presses the arrows beside
   BAND or taps MODE, **Then** the target moves, the band steps to the next one, or the target
   jumps to the CW, digital, SSB or FM segment of the band plan of the chosen ITU region.
3. **Given** a frequency typed on the keypad that no preset band contains, **When** it is
   entered, **Then** Antenna Check goes to a custom range around it, using a calibration that
   covers it or saying NO CAL.
4. **Given** Tune Mode on one frequency, **When** the antenna or tuner is adjusted, **Then** the
   reading updates at least 4 times a second, with a best-seen mark.
5. **Given** Multi-band Scan on a group, **When** it finishes, **Then** every band shows its best
   SWR, its frequency and a rating.
6. **Given** any screen, **When** the user only uses the jog (or only uses touch), **Then** every
   function on it can be reached.

---

### User Story 3 - The GrimoireVNA look, settings and help (Priority: P1)

Every screen uses the GrimoireVNA identity:
- the black, gold and paper palette, with square corners and hairline rules;
- titles in Bricolage Grotesque, text in Inter, numbers and labels in JetBrains Mono;
- readable outdoors.

The user can set brightness, screen orientation, jog direction, touch calibration, the clock chip,
the ITU region and the 50 or 75 ohm reference, and read a help page for every screen. The About screen credits everyone whose work
the firmware uses.

**Why this priority**: it is what makes the firmware GrimoireVNA and not a copy. It ships with
Story 2 in M1.

**Independent Test**: in the simulator, render every screen in every theme variant and check the
golden screenshots, text contrast and that no text is clipped. On the unit, read it in daylight
and in the dark.

**Acceptance Scenarios**:

1. **Given** any screen, **When** it is drawn, **Then** it uses only the palette's colours and
   the three fonts, and all text has at least 4.5:1 contrast against its background.
2. **Given** a title with a help mark, **When** it is tapped, **Then** that screen's help page
   opens, all of it fits, and BACK returns to the same place.
4. **Given** the About screen, **When** it is opened, **Then** it shows the version, the
   hardware, the clock chip and the credits (edy555, hugen79, DiSlord, DipStick and contributors,
   EU1KY and DH1AKF).

---

### User Story 4 - See the whole band: full-screen charts (Priority: P2)

The user opens a chart of the band in use and sees it large: SWR, Smith chart (with the 2:1
circle), R and X, return loss, or what gets through to PORT 2. They move up to two markers with the
jog or by touch, set the range, and lay a saved result under the live trace to compare before and after.

**Why this priority**: the stock firmware's big charts and Smith chart are the one thing users
miss from it. They make the unit useful beyond quick checks.

**Independent Test**: on M2, in the simulator and on the unit, open each chart type on a band
with a known resonance. Check that the markers read the same values as Antenna Check at those
frequencies, and that a saved result draws under the live one.

**Acceptance Scenarios**:

1. **Given** a band with a dip, **When** the SWR chart is opened, **Then** it fills the screen,
   the dip is visible, and marker 1 starts on it.
2. **Given** a chart, **When** the user moves a marker, **Then** frequency, SWR, impedance and
   return loss at the marker update with it.
3. **Given** a saved result on the same band, **When** COMPARE is chosen, **Then** the saved trace
   is drawn under the live one in a second colour, with its label.
4. **Given** the Smith chart, **When** the trace crosses the 2:1 circle, **Then** the part inside
   the circle is clearly distinguished.
5. **Given** a chart in portrait, **When** the user chooses the landscape view, **Then** the
   same chart fills the 480 px width with its markers kept. BACK returns to the portrait chart.

---

### User Story 5 - Cables, filters and chokes (Priority: P2)

The user checks a coax cable (length, loss on each band, open or shorted far end, distance to a
short) and measures an unknown cable's impedance and velocity factor. Through PORT 2 they check
the loss or gain of anything between the ports, what a filter passes and blocks, and how well a
common-mode choke blocks on each HF band.

**Why this priority**: these are the checks hams make most after antennas, and DipStick has
them. They ship in M2.

**Independent Test**: with a known length of RG-58, a 7 MHz low-pass filter and a ferrite choke,
compare each result with a hand calculation or with NanoVNA-D measurements.

**Acceptance Scenarios**:

1. **Given** a cable on PORT 1 with its far end open, **When** Cable Check measures, **Then** it
   shows the length (in feet or metres, from the chosen coax type's velocity factor), the loss on
   the band in use, and a loss table for every band.
2. **Given** Coax Test, **When** the cable is measured open and then shorted, **Then** it shows
   Z0, and the velocity factor once the real length is entered.
3. **Given** a filter between the ports, **When** Filter Check runs, **Then** it names the filter
   type, its passband and its loss, and the attenuation at half, twice and three times the filter's
   own frequency, where the range reaches.
4. **Given** a choke between the ports, **When** Choke Check runs, **Then** every HF band shows
   the blocking in dB and in ohms, with a rating.
5. **Given** a range without the THRU calibration step, **When** a PORT 2 screen opens, **Then**
   it says so and offers to run that step.

---

### User Story 6 - Add measurements from the SD card (Priority: P2)

The user connects the H4 to a PC, chooses USB drive, copies module files onto the card, ejects
it, presses DONE, and finds the new measurements under Modules. Opening one runs it. A damaged
module, or one built for another version, is refused with the reason. A developer builds new
modules with the module kit in the repository, without changing the firmware.

**Why this priority**: modules let the feature set grow without reflashing, and Story 7 depends on
them (M3). Some modules are built in (FR-055); the ones on the card add to them or update them.

**Independent Test**: on M3, copy the example modules from a Linux, a Windows and a macOS PC.
Open each one. Try a corrupted file and a file built for another module version. Check in the
simulator that the module screens pass their golden checks.

**Acceptance Scenarios**:

1. **Given** USB drive is chosen, **When** the H4 is connected to a PC, **Then** the card appears
   as a drive within 10 seconds, files can be copied, and the PC can eject it.
2. **Given** USB drive is open, **When** DONE is pressed (by the jog or by touch), **Then** USB
   returns to the serial port and the module list is read again.
3. **Given** a module on the card, **When** it is opened, **Then** it runs. BACK leaves it, and
   the band in use is as before.
4. **Given** a damaged module, or one for another version, **When** it is opened, **Then** it is
   refused and the reason is shown under the list.
5. **Given** any module, **When** the unit is switched on, **Then** nothing is loaded until the
   user opens it.
6. **Given** a built-in module, **When** a module with the same ID and a newer version is on the
   card, **Then** the list shows it once, marked as from the card, and opening it runs the card's
   version. Without the card, the built-in one runs.

---

### User Story 7 - More measurements, as modules (Priority: P3)

The user installs modules for measurements that neither DipStick nor the stock firmware makes
easy:
- **Dip Finder**: every resonance in the tools' range, with a small loop on PORT 1 as a dip meter for
  traps and coils.
- **All LC matches**: every L-network that matches the load, with part values.
- **Crystal parameters**: the motional parameters of a quartz crystal.
- **Line Z0 from an open line**.
- **Fault distance (TDR)**: a fault along a cable, from time-domain reflectometry.
- **Antenna logger**: sweeps on a schedule, written to the card with the time.
- **RLC Meter**: whether a part is a capacitor, a coil or a resistor, its value, series resistance, Q
  and self-resonance, and its impedance across frequency.

**Why this priority**: valuable, but each is optional for a given user. As modules they cost the
core nothing (M4).

**Independent Test**: each module is tested in the simulator against known answers (for example
a simulated crystal, a trap, an LC load), and on the unit against a reference part.

**Acceptance Scenarios**:

1. **Given** Dip Finder on a range with two resonances, **When** it scans, **Then** both are
   listed, deepest first, with SWR and the impedance of the highlighted one.
2. **Given** a load that can be matched, **When** All LC matches runs, **Then** it lists every
   L-network solution with standard-value suggestions.
3. **Given** a crystal in a test fixture, **When** Crystal parameters runs, **Then** it reports
   the series and parallel resonance, Rm, Lm, Cm, C0 and Q.
4. **Given** the antenna logger with a card fitted, **When** it runs over hours, **Then** each
   sweep is written with its date and time, and the log can be read on a PC.
5. **Given** RLC Meter with a capacitor on PORT 1, **When** the part is swapped for a coil, **Then** the
   reading follows without a key; after PAUSE it stays as it was until RUN.

---

### User Story 8 - Use PC software (Priority: P3)

The user connects the H4 to NanoVNA-Saver, NanoVNA-App, WebVNA or the browser installer, and
everything that works with NanoVNA-D works with GrimoireVNA: reading sweeps, Touchstone export,
screenshots, and putting the unit into update mode from the browser.

**Why this priority**: important to people who already use PC software. The core commands are
built in from M0, to test Story 1. This story completes and verifies them (M4).

**Independent Test**: replay recorded command transcripts from each PC application in a host
test. Then run each application against the unit.

**Acceptance Scenarios**:

1. **Given** the unit on USB, **When** NanoVNA-Saver connects and sweeps, **Then** it gets the
   same data as from NanoVNA-D for the same load.
2. **Given** the browser installer, **When** it asks the unit to enter update mode, **Then** the
   unit restarts in DFU mode.
3. **Given** a screenshot request from a PC, **When** it is sent, **Then** the PC receives the
   current screen.
4. **Given** the user is reading Tune or Antenna Check, **When** a PC command sweeps, **Then** the
   on-screen reading recovers by itself afterwards. It does not stay frozen.

### Edge Cases

- **No SD card, a full card or a write-protected card:** calibrating, saving a reading, logging,
  modules and USB drive each say so plainly. Without a card every reading is uncalibrated (FR-009). Nothing else
  is affected.
- **The card is taken out, or a calibration file is damaged:** the readings that used it become
  uncalibrated at once; they are never corrected with missing or bad data.
- **USB cable pulled during USB drive mode:** the unit returns to the serial port when DONE is
  pressed. The card is read again before the module list is shown.
- **Power lost while a calibration is saved:** the previous calibration of that range is still
  usable after restart. A half-written file is never used.
- **Nothing connected, a dummy load, or very lossy coax:** Antenna Check says what it sees (open,
  flat) instead of rating it.
- **Above the clock chip's fundamental range (about 300 MHz):** readings are shown as
  lower-accuracy (harmonic) measurements.
- **The clock chip setting does not match the hardware:** the user is pointed to the label table
  in help.
- **H4 units whose chip reports 128 KB:** the firmware runs as DipStick does on them, and checks
  every save. A failed save is reported.
- **Touch never calibrated, or the panel misreads:** every function stays reachable with the jog
  alone.
- **Battery low:** the battery level is shown. A save never starts when the battery is too low
  to finish it.
- **PC commands while the user reads a screen:** the screen's reading recovers by itself
  (Story 8, scenario 4).
- **A module that crashes:** a restart brings the unit back without loading it.

## Requirements *(mandatory)*

### Functional Requirements

**Measurement and calibration (Story 1)**

- **FR-001**: The firmware MUST measure reflection on PORT 1 and transmission from PORT 1 to
  PORT 2 over at least the frequency range NanoVNA-D offers on the same unit. Above the clock
  chip's fundamental range it measures on harmonics and marks those readings as lower accuracy.
- **FR-002**: The firmware MUST support the Si5351, MS5351 and SWC5351 clock chips in one image.
  The chip is selected in Settings, and the help shows which hardware label has which chip.
- **FR-003**: Calibration MUST offer the ranges HF (1.5–31 MHz), VHF/UHF (45–475 MHz),
  LoRa/33cm (800–1000 MHz), the full range (100 kHz–900 MHz in 1,001 points; owner, 2026-12-23, in
  place of a rough 1.5–1000 MHz one) and "this band only". Each range
  uses OPEN, SHORT, LOAD and an optional THRU step. A part that reads wrong for its step is
  refused.
- **FR-004**: The firmware MUST use the narrowest calibration that covers the range being
  measured. It MUST show, with every reading, whether that reading is calibrated, rough (made
  with another clock chip setting, or an older firmware's wide 1.5–1000 MHz range) or uncalibrated.
- **FR-005**: Calibrations, settings and saved results MUST survive power-off and firmware
  updates. Settings are kept in flash; calibrations (FR-009) and saved results on the SD card.
  Stored data carries a version, and newer firmware migrates it.
- **FR-006**: The firmware MUST NOT write to the area of flash where the stock firmware keeps the
  factory calibration.
- **FR-007**: On first start the firmware MUST start with no calibration. It neither imports
  calibrations from other firmware nor provides built-in starters. Until a range is calibrated,
  readings in it are marked uncalibrated and get no verdict, and the main menu points to
  Calibrate.
- **FR-008**: A sweep held in RAM MUST have 21 to 201 points. A tool that needs a finer look
  at a wide range sweeps it in parts. Streamed sweeps of up to 1,001 points (research R14) are for after
  v1 (owner, 2026-12-23). A calibration MAY have up to 1,001 points (R15).
- **FR-009**: Calibrations MUST be kept only on the SD card, never in the unit's flash. Without a
  card the unit cannot calibrate and every reading is uncalibrated. Each calibration records the
  unit it was made on (the MCU's unique ID); one made on another unit MUST NOT be used. The
  number of calibrations is limited only by the card. A sweep's error terms MUST be interpolated
  from the covering calibration's points at the sweep's own frequencies, never across a clock
  chip band change.

- **FR-016**: Bulk calibration MUST calibrate all the bands the user ticks with OPEN, SHORT, LOAD and THRU
  each put on once. A band's own calibration is used where it covers the sweep. (Owner, 2026-12-21.)

**Antenna work (Story 2)**

- **FR-010**: Antenna Check MUST show:
  - the SWR at the target in large digits, with a five-step rating;
  - the best SWR and its frequency, flagging a dip past the sweep edge;
  - the impedance at the target;
  - the 2:1 bandwidth and the SWR at both band edges;
  - a lengthen or shorten hint.
- **FR-011**: The band list MUST include 160m to 23cm, LoRa 433/868/915, Airband, Marine, MURS,
  GMRS/FRS, CB and one custom range. Each band shows which calibration covers it.
- **FR-012**: The target MUST follow the band plan of the chosen ITU region through a MODE
  control (CW, digital, SSB, AM, FM, as the band has them).
- **FR-013**: Tune Mode MUST measure one frequency continuously and show SWR, impedance, series L
  or C, return loss, |Z|, phase, Q and a best-seen mark. The step size is selectable and the
  frequency can be typed in.
- **FR-014**: Multi-band Scan MUST rate every band of a group with its best SWR and frequency.
- **FR-015**: The user MUST be able to save a reading to the SD card (as many as the card holds)
  and compare it with a live sweep of the same band. Without a card, SAVE says a card is needed.

**Look, settings, help (Story 3)**

- **FR-020**: Every screen MUST use only the constitution's colour tokens and the three fonts.
  Text MUST have at least 4.5:1 contrast. Colour MUST NOT be the only carrier of meaning.
- **FR-021**: The layout MUST be portrait with the ports on top, as in DipStick, with a 180°
  flipped option. Charts (Story 4) open in portrait, and offer a landscape view that uses the full
  480 px width. In landscape, the jog and touch keep working the same way (the jog moves the
  marker, and touch places it), and BACK returns to portrait. The Smith chart is portrait only.
- **FR-022**: Every screen MUST be fully usable with the jog alone and with touch alone. Long
  press and BACK go back one level on every screen. While the jog is held a value or a selection keeps
  moving, faster with time, and the screen MUST follow it. A number the jog sets can also be typed.
  (Owner, 2026-12-21 and 2026-12-23.)
- **FR-029**: On a chart the keys MUST float over it and hide after a moment, in portrait and in landscape,
  so the chart has the whole screen. A tap or a push brings them back; a turn does not, so the marker's
  reading stays in view. Settings chooses where they hide and after how long. (Owner, 2026-12-22 and
  2026-12-23.)
- **FR-023**: Settings MUST include:
  - brightness;
  - orientation (normal or flipped);
  - jog direction;
  - touch calibration;
  - clock chip;
  - ITU region;
  - 50 or 75 ohm reference;
  - units (feet or metres);
  - date and time;
  - entering update mode;
  - menu style (icons and labels, or labels only; FR-026);
  - where a chart's keys hide, and after how long (FR-029);
  - after v1: language (English, or a language file on the card; FR-027);
  - About, with the credits.
- **FR-024**: Every screen MUST have a help page reached by tapping its title or, with the jog, its help
  mark. All of its text fits.
  The help pages are a text file on the SD card (`GRIMOIRE/HELP/EN.TXT`), shipped beside the firmware;
  without it help says where to get it. (Owner, 2026-12-23.)
- **FR-025**: All on-screen text MUST be in English in v1, kept in one table (labels, notes) built into
  the firmware, and the help file (FR-024), so that a translation can be added later without changing the
  screens.
- **FR-027** (after v1; owner, 2026-12-23): A language file on the SD card MUST be able to replace any text of the table by its
  id, labels and help pages alike, once chosen in Settings. Any id the file lacks, or a text that
  needs a glyph the fonts lack, MUST show in English; a missing or damaged file leaves the whole
  unit in English. The firmware MUST be able to write its English table to the card as a template
  for translators. A language file MAY come with a font file holding the letters it needs
  (FR-028).
- **FR-028**: The firmware MUST carry fallback fonts in its image, enough for the screens that
  must work without a card (start-up, settings, touch calibration, update mode, "insert a card").
  The full set of fonts MUST come from a font file on the SD card, installed into a font area of
  the unit's flash and used from there, card or not. Installing MUST survive a power cut (the
  fallback fonts are used until an install is complete and verified). A firmware update MUST NOT
  erase installed fonts; fonts made for another text-table version are not used until reinstalled.
- **FR-026**: The main menu MUST fit one screen without scrolling, as tiles grouped under the headings
  MEASURE, TOOLS and SETUP. MEASURE and SETUP hold every screen of theirs. TOOLS holds up to six modules
  (or Cable Check) that the user chooses in the Modules list; those not chosen are opened from there
  (owner, 2026-12-23). Each tile shows an
  icon and a label; the menu style setting shows labels only instead. The jog moves through the
  tiles in reading order and a push opens one; a tap opens one. Icons follow FR-020: line
  drawings in one colour token, never the only carrier of meaning (the label is always there).

**Charts (Story 4)**

- **FR-030**: Charts MUST offer SWR, Smith (with a 2:1 circle), R and X, return loss, S21 and its
  phase, across the band in use or a range the user sets. Each has up to two markers.
- **FR-031**: Markers MUST be movable with the jog and by touch, and show frequency, SWR,
  impedance and return loss; on S21 charts, S21 in dB and degrees.
- **FR-033**: A chart MUST be able to show up to four chosen quantities at once (SWR, return loss,
  R, X, S21, S21 phase), each on its own scale, told apart by more than colour. The choice is kept.
  (Owner, 2026-12-22, as NanoVNA-D's traces.)
- **FR-034**: The chart MUST offer the measuring bandwidth, from 4 kHz to 30 Hz. It applies to the
  chart only. A slow sweep shows its progress. (Owner, 2026-12-22.)
- **FR-035**: Charts, Loss/Gain, Filter Check, Dip Finder and RLC Meter MUST share one range, set in any of them
  and kept, 100 kHz to 900 MHz until it is set. Filter Check and Dip Finder MUST find a filter or a dip
  narrower than the spacing of one sweep's points over that range. Antenna Check keeps its bands.
  (Owner, 2026-12-23.)
- **FR-032**: A saved result MUST be drawable under the live trace on the same band.

**Cables and PORT 2 (Story 5)**

- **FR-040**: Cable Check MUST give:
  - length from the selected coax type's velocity factor, or a custom one;
  - loss on the band in use, and a per-band loss table;
  - the far end's state (open or shorted) and the distance to a short.
- **FR-041**: Coax Test MUST measure Z0 from open and short readings, and the velocity factor
  when the real length is given.
- **FR-042**: Loss/Gain, Filter Check and Choke Check MUST measure through PORT 2 using the THRU
  calibration step, and ask for that step when it is missing.

**Modules and USB drive (Story 6)**

- **FR-050**: The firmware MUST list its built-in modules and the modules in one folder of the SD
  card, and open one on request. A module runs until BACK.
- **FR-051**: The firmware MUST refuse a module, built in or on the card, whose integrity check
  fails, or that was made for another module interface version, and show the reason.
- **FR-052**: The firmware MUST NOT load any module at power-on.
- **FR-053**: USB drive mode MUST present the SD card to a PC as a standard USB drive until
  DONE. During that time the firmware itself does not use the card. On DONE, USB returns to the
  serial port.
- **FR-054**: A module kit (documentation, a header, build files, the integrity tool, example
  modules) MUST let a developer build a module without changing the firmware.
- **FR-055**: A module MAY be built in: in the firmware image's flash, from the same source and
  against the same API as a card module, and updated with the firmware. A built-in module works
  without a card. Every module has an ID and a version; when the card holds a module with a
  built-in module's ID and a newer version, the card's MUST run instead. Which modules are built
  in is decided per module, from its size and use, once it is built.

**Extra measurements (Story 7)**

- **FR-060**: The following MUST be available as modules, built in or on the card (FR-055): Dip
  Finder, All LC matches, Crystal parameters, Line Z0, Fault distance (TDR), Antenna logger,
  RLC Meter.
- **FR-062**: RLC Meter MUST tell a capacitor, a coil and a resistor apart, and show the value, series
  resistance, Q, self-resonance, the frequency it was read at and the error to expect. What a reflection
  measurement cannot tell MUST be given as a limit ("under", "over"), not as a figure. It measures all the
  time, with PAUSE and RUN, and has a chart of the impedance on log scales. (Owner, 2026-12-23.)
- **FR-061**: Results that can be saved MUST be written to the card with date and time, in a
  format a PC can read (Touchstone for sweeps, CSV for logs).

**PC software (Story 8)**

- **FR-070**: The USB serial interface MUST answer the NanoVNA-D commands used by NanoVNA-Saver,
  NanoVNA-App, WebVNA and the nanovna-dipstick.com installer. These include at least: version,
  info, frequencies, sweep, scan, data, capture, pause, resume and reset into update mode.
  Results MUST be in the same formats.
- **FR-071**: After any PC command, the on-screen reading MUST recover without user action.
- **FR-072**: Emulating the RigExpert AA-170 serial protocol, for AntScope, MAY be offered as an
  optional mode in a later release. It is not required for v1.

### Key Entities *(include if feature involves data)*

- **Calibration**: the error terms for one frequency range. Its attributes:
  - the range and the number of points;
  - which steps were done (OPEN, SHORT, LOAD, THRU);
  - the unit it was made on (the MCU's unique ID);
  - when it was made, and the clock chip it was made with.
- **Band**: a named frequency range, either a preset or the custom range, with the ITU-region
  band plan segments used by MODE.
- **Sweep**: one measurement over a range: frequencies, reflection and transmission per point,
  and the calibration used.
- **Analysis result**: what a screen derives from a sweep (dip, bandwidth, rating, cable length,
  filter type and so on), with its calibration state.
- **Saved result**: a band, a time and a compact SWR curve, kept on the SD card for comparison.
- **Settings**: brightness, orientation, jog direction, touch calibration, clock chip, ITU
  region, reference impedance, units, the last band used, the tools' range, the chart's traces and keys,
  the bands ticked for bulk calibration, and the menu's TOOLS.
- **Module**: built in or a file on the card, with its ID, version, name, a one-line description,
  its interface version, its size and its integrity check.
- **Log entry / snapshot**: a time-stamped measurement written to the card.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: A first-time user who has never used a VNA calibrates the HF range and reads the
  SWR of an antenna on a chosen band in under 3 minutes, using only the screen's instructions.
- **SC-002**: On the same unit, calibration kit and load, GrimoireVNA and NanoVNA-D agree within:
  - ±0.05 in SWR below 3:1;
  - ±2% (or ±1 ohm, whichever is larger) in R and X below 300 MHz;
  - one sweep step in dip frequency.
- **SC-003**: All three clock chips give results within SC-002 after calibrating. This is
  verified on at least one unit with each chip before v1 is released.
- **SC-004**: Calibrations and settings survive 100 power cycles and every GrimoireVNA update from
  M0 on, with no loss.
- **SC-005**: An Antenna Check sweep takes no longer than DipStick DT-2.0 on the same unit and
  band.
- **SC-006**: Every function of every screen can be reached with the jog alone and with touch
  alone (verified by simulator tests).
- **SC-007**: A module copied from a PC over USB drive mode is usable on the unit in under 1 minute
  from connecting the cable, on Linux, Windows and macOS.
- **SC-008**: NanoVNA-Saver, NanoVNA-App and WebVNA each complete a sweep, a Touchstone export
  and a screenshot with GrimoireVNA, as they do with NanoVNA-D.
- **SC-009**: No release ever leaves a unit unrecoverable, or loses its factory calibration area.
  Verified on every milestone.

## Assumptions

- **Hardware:** the target is the NanoVNA-H4, revisions 4.x (4.2, 4.3 and 4.4 are known). The
  2.8" NanoVNA-H (DipStick Lite), the NanoVNA-F family, the V2 family and the H4 PLUS are out of
  scope for v1.
- **SD card:** fitted and FAT32 for the features that need it (calibrations, modules, logging,
  USB drive). Without a card the unit still measures, uncalibrated.
- **Sweep points:** 21 to 201 held in RAM, as in DipStick; streaming up to 1,001 (R14) is for after v1; up
  to 1,001 in a calibration on the card (R15).
- **No calibration import:** users switching from the stock firmware or from DipStick calibrate
  again. The stock firmware's factory calibration area is left untouched (FR-006), so going back
  to the stock firmware finds it intact.
- **Translations:** a later story. Fonts for non-Latin scripts would need flash or the SD card,
  so this is out of scope for v1.
- **Calibration kits:** the parts that come with the H4. A custom kit model (open capacitance,
  short inductance) is out of scope for v1.
- **No audio output:** the H4 has none, so tuning feedback is visual only. EU1KY's audio tone is
  out of scope.
- **Find Frequency:** EU1KY's search for an unknown signal is out of scope for v1. It may be
  investigated as a module later, since the H4 receiver has no preselection.
- **Date and time:** the unit keeps time only while a battery is fitted. Logs record "time
  unknown" when the clock was not set.
- **Reuse:** the firmware reuses code from NanoVNA-D, DipStick and hugen79's firmware under
  GPLv3, keeping each file's attribution (constitution I). The measurement core is expected to
  come from that lineage, to meet SC-002. The interface code taken from DipStick is being rewritten
  against the existing tests (owner, 2026-12-22); its credit stays while any of it is left.
- **Prototype:** the module loader and USB drive prototype built on DipStick DT-2.0 test 7
  (branch `overlay-poc` of the DipStick worktree) is the starting point for Story 6. It has
  already been proven on a 4.3_MS unit: Linux enumerated, read, wrote and ejected the card, and
  a module copied over USB loaded and ran.
- **Tolerances:** the SC-002 tolerances are proposals based on what NanoVNA-D and DipStick reach
  in practice. M0 confirms them by measurement, and they may be tightened or relaxed then, with the
  reason recorded.
- **Comparisons:** the reference firmware for SC-002 and SC-005 is NanoVNA-D (the latest
  release) and DipStick DT-2.0 on the same unit.
