# Contract: Screens and Input

**Requirements**: FR-010 to FR-032, FR-040 to FR-042, FR-050, FR-053 · **Constitution**: V

## Rules for every screen

- **Orientation:** portrait 320×480 with the ports on top, or flipped 180°. Landscape (480×320)
  exists only as the chart view (FR-021).
- **Ports:** in portrait the two connectors are on the unit's top edge: PORT 2 (S21) on the left,
  PORT 1 (S11) on the right, seen from the front. Every drawing and help page that shows the ports
  shows them so (the calibration steps' pictures, for example). With the screen flipped 180°
  the picture turns with it: ports at the bottom, PORT 1 on the left.
- **Layout:**
  - a status bar: title (with a help mark), band, calibration state, battery;
  - the content;
  - up to 4 soft keys along the bottom. The rightmost is the main action. A key may span the full
    width when it is alone (DONE, BACK on help).
- **Jog:** turning it moves the selection or the value. Pushing it opens or does the highlighted
  thing. A long press is BACK. Holding the turn repeats and speeds up. The screen follows while it is
  held: each repeat is drawn, and one that changes what is measured (Tune's frequency) with its
  reading, unless that takes over 0.4 s (owner, 2026-12-23).
- **Floating keys** (owner, 2026-12-23): on a chart (Charts, and a module's chart) the key bar floats
  over the chart's bottom and hides after a moment, in portrait as in landscape, so the chart has the
  whole height. A tap with the keys hidden only brings them back; so does a push. A turn moves the
  marker without them, so its reading stays in view. Settings "Chart keys" can keep them (Never) or
  limit it to one way up. Every other screen keeps its keys.
- **Jog to the key bar** (owner, 2026-12-20; SC-006): where the push steps through values (MODE on
  Antenna Check), the place after the last one is KEYS: a white frame on the key bar, where a
  turn walks the usable keys, a push presses the framed one and a long press leaves the bar (not
  the screen); the next push starts the cycle again. Where the turn moves a value inside a
  range (the target in a band), turning past either end steps to the next range (the next band).
- **Help by the jog** (owner, 2026-12-21; SC-006, FR-024): the status bar's help mark ("?" beside
  the title) is the last place of the jog's walk: after the last key on the key bar, or after the
  last row on a list or tile screen. A frame shows it; a push there opens the screen's help, and
  BACK from help returns to the same place.
- **Touch:** a tap on a row selects and opens it. A tap on a key presses it. A tap on the title
  opens help. A tap on a chart places the marker. Taps on a big number or a target open the
  related keypad or menu, as in DipStick.
- **Hold for a menu** (owner, 2026-12-24): a key, tag or row that steps through three or more values opens
  a menu of them all when a finger is held on it for half a second
  (Settings: 0.2 to 2 s), while it is still down, however long that is: CHART, the Chart setup list's band
  widths, bandwidth and traces, MODE, Tune's STEP, COAX, GROUP, and in Settings the clock chip and the keys
  to hide. A tap on an option takes it, a tap elsewhere closes the menu; the jog moves, takes with a
  push and closes with a long push. A tap still takes the next value (as the finger lifts, there
  only; everywhere else a tap acts as it lands). A key with a menu has a small corner mark. The menu
  is a shortcut: every value is also reached by stepping, with the jog as with touch.
- **Coverage:** every function on every screen can be reached with the jog alone and with touch
  alone (SC-006). The simulator tests both for every screen.
- **Looks:** only the constitution's tokens and the three fonts. Text contrast at least 4.5:1.
  Ratings show squares as well as colour.
- **Text:** every string comes from the text table (FR-025). Every screen has a help page, and the
  simulator checks it fits.

## Screen inventory

| Screen | From | Keys (left → right) | Jog turn | Jog push | Story |
|---|---|---|---|---|---|
| Main menu (tiles, see below) | power-on (when no band yet), BACK from the top screens | none: the tiles fill the screen | move through the tiles | open | 2 |
| Antenna Check | menu; power-on with a band | MENU, ◀ band, BAND, band ▶, SAVE or CAL | move the target | next MODE segment | 2 |
| Bands / groups / custom range | BAND | BACK, UP, DOWN, OPEN | move | open | 2 |
| Keypad (frequency, length, value) | tap on the target, FREQ, modules; a tap on a selected number in Settings or Date and time (owner, 2026-12-21: numbers can be typed as well as turned) | digits, BS, units, ENTER (a number: digits, BS, ENTER, its range) | move between keys | press key | 2, 6 |
| Tune Mode | menu | MENU, −, FREQ, + | move frequency | next step size | 2 |
| Multi-band Scan | menu | MENU, GROUP, SCAN | move | Antenna Check on that band | 2 |
| Saved Results | menu | BACK, DELETE, COMPARE | move | compare | 2 |
| Calibrate (range list) | menu, CAL | MENU, CLEAR, START | move | start | 1 |
| Calibration step | START | BACK, SKIP (THRU only), MEASURE | — | measure | 1 |
| Calibration done | the last step | OK | — | OK | 1 |
| Chart (SWR / RL / R+jX / S21 / S21 phase / Traces / Smith) | menu | BACK, CHART, MARKER, LANDSCAPE (labelled VIEW / WIDE) | move the marker | next chart | 4 |
| Chart, landscape | LANDSCAPE | BACK (to portrait), CHART, MARKER | move the marker | next chart | 4 |
| Cable Check (+ loss table) | menu | MENU, COAX, TABLE, MEASURE | coax type | measure | 5 |
| Coax Test | menu | BACK, STEP, MEASURE | length | measure | 5 |
| Loss/Gain, Filter Check, Choke Check | menu | BACK, (THRU or CAL when needed), MEASURE | move | measure or open | 5 |
| Modules (by name, Cable Check among them, USB drive last; a tap never moves the list; owner, 2026-12-26) | menu | BACK, ▲, ▼ (scroll), CHOOSE, OPEN; while choosing: DONE, ▲, ▼ | move | open; while choosing: tick | 6 |
| A module's view (list / big / chart) | Modules | BACK, UP, DOWN, the module's action | move | the module's select | 6, 7 |
| USB drive | menu, Modules | DONE (full width) | nothing | DONE | 6 |
| Settings | menu | MENU, UP, DOWN, CHANGE | move; while setting a row, its value either way | set the row (then a turn sets it, a push finishes and saves; owner, 2026-12-21), or open it | 3 |
| Date and time | Settings | BACK, −, +, SET | change the field | next field | 3 |
| Touch calibration and test | Settings | (full-screen targets) | — | — | 3 |
| About | Settings | BACK | — | BACK | 3 |
| Help | a tap on any title, or the jog's push on the help mark | BACK (full width) | next / previous page | BACK | 3 |

The exact key labels are fixed in the text table during M1. The golden screenshots are then their
reference.

## Main menu (FR-026)

One screen of tiles under three headings; modules not chosen for TOOLS are opened from Modules:

| Heading | Tiles |
|---|---|
| MEASURE | Antenna Check, Tune, Multi-band Scan, Charts, Saved Results |
| TOOLS | the user's choice, up to six (owner, 2026-12-23). At first: Cable Check, Coax Test, Loss/Gain, Filter Check, Choke Check, Dip Finder (RLC Meter until it moved to the card, 2027-01-02) |
| SETUP | Calibrate, Settings, USB drive, Modules, About |

TOOLS is chosen in Modules: CHOOSE turns the list into the choice, a push or a tap on a row ticks it
or takes the tick off, DONE saves (`Settings.tools`). The tiles come in the order ticked. Cable Check,
a screen and not a module, is in the list for this. A chosen card module that is not on the card shows
its id, dimmed; opening it opens the Modules list. With none chosen the heading goes.

- **Layout:** portrait 320×480 below the status bar, 3 tiles across. A tile holds its icon above
  its label (one line, from the text table). With the menu style "labels only" the tiles keep
  their place and show the label alone. Whether all 16 tiles and 3 headings fit without
  scrolling is settled in the simulator mock-up (T130); if not, the menu scrolls by whole rows.
- **Jog:** turning moves the highlight through the tiles in reading order, across the headings;
  a push opens the tile; a long press is BACK to the screen the menu was opened from.
- **Touch:** a tap on a tile opens it. A tap on a heading does nothing.
- **Before calibration** (FR-007): the Calibrate tile is highlighted at power-on.
- **Icons:** line drawings in the hairline style, one colour token on the tile background,
  designed as SVG with Claude's design canvas and kept in `firmware/ui/icons/src/`; the
  generator (`tools/icongen/`) turns them into 1-bit masks in part B. Budget: about 3 KB for 15
  icons (research R3).
