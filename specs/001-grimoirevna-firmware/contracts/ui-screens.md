# Contract: Screens and Input

**Requirements**: FR-010 to FR-032, FR-040 to FR-042, FR-050, FR-053 · **Constitution**: V

## Rules for every screen

- **Orientation:** portrait 320×480 with the ports on top, or flipped 180°. Landscape (480×320)
  exists only as the chart view (FR-021).
- **Layout:**
  - a status bar: title (with a help mark), band, calibration state, battery;
  - the content;
  - up to 4 soft keys along the bottom. The rightmost is the main action. A key may span the full
    width when it is alone (DONE, BACK on help).
- **Jog:** turning it moves the selection or the value. Pushing it opens or does the highlighted
  thing. A long press is BACK. Holding the turn repeats and speeds up.
- **Touch:** a tap on a row selects and opens it. A tap on a key presses it. A tap on the title
  opens help. A tap on a chart places the marker. Taps on a big number or a target open the
  related keypad or menu, as in DipStick.
- **Coverage:** every function on every screen can be reached with the jog alone and with touch
  alone (SC-006). The simulator tests both for every screen.
- **Looks:** only the constitution's tokens and the three fonts. Text contrast at least 4.5:1.
  Ratings show squares as well as colour.
- **Text:** every string comes from the text table (FR-025). Every screen has a help page, and the
  simulator checks it fits.

## Screen inventory

| Screen | From | Keys (left → right) | Jog turn | Jog push | Story |
|---|---|---|---|---|---|
| Main menu | power-on (when no band yet), BACK from the top screens | MENU actions per row | move | open | 2 |
| Antenna Check | menu; power-on with a band | MENU, ◀ band, BAND, band ▶, SAVE or CAL | move the target | next MODE segment | 2 |
| Bands / groups / custom range | BAND | BACK, UP, DOWN, OPEN | move | open | 2 |
| Keypad (frequency, length, value) | tap on the target, FREQ, modules | digits, BS, units, ENTER | move between keys | press key | 2, 6 |
| Tune Mode | menu | MENU, −, FREQ, + | move frequency | next step size | 2 |
| Multi-band Scan | menu | MENU, GROUP, SCAN | move | Antenna Check on that band | 2 |
| Saved Results | menu | BACK, DELETE, COMPARE | move | compare | 2 |
| Calibrate (range list) | menu, CAL | MENU, CLEAR, START | move | start | 1 |
| Calibration step | START | BACK, SKIP (THRU only), MEASURE | — | measure | 1 |
| Calibration done | the last step | OK | — | OK | 1 |
| Advanced | menu | MENU, UP, DOWN, OPEN | move | open | 4, 5, 6 |
| Chart (SWR / Smith / R+jX / RL) | menu, Advanced | BACK, CHART, MARKER, LANDSCAPE | move the marker | next chart | 4 |
| Chart, landscape | LANDSCAPE | BACK (to portrait), CHART, MARKER | move the marker | next chart | 4 |
| Cable Check (+ loss table) | menu | MENU, COAX, TABLE, MEASURE | coax type | measure | 5 |
| Coax Test | Advanced | BACK, STEP, MEASURE | length | measure | 5 |
| Loss/Gain, Filter Check, Choke Check | Advanced | BACK, (THRU or CAL when needed), MEASURE | move | measure or open | 5 |
| Modules (list + USB drive row) | Advanced | BACK, UP, DOWN, OPEN | move | open | 6 |
| A module's view (list / big / chart) | Modules | BACK, UP, DOWN, the module's action | move | the module's select | 6, 7 |
| USB drive | Modules | DONE (full width) | nothing | DONE | 6 |
| Settings | menu | MENU, UP, DOWN, CHANGE | move | change | 3 |
| Date and time | Settings | BACK, −, +, SET | change the field | next field | 3 |
| Touch calibration and test | Settings | (full-screen targets) | — | — | 3 |
| About | Settings | BACK | — | BACK | 3 |
| Help | a tap on any title | BACK (full width) | scroll | BACK | 3 |

The exact key labels are fixed in the text table during M1. The golden screenshots are then their
reference.
