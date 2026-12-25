/* GrimoireVNA: Settings (T048, T050, T069). GPL v3 or later. */
// FR-023, contracts/ui-screens.md "Settings", the design canvas's Settings board, data-model.md
// "Settings". (Named settings_screen.c: storage/settings.c holds the record, and the build names
// objects by file name.) A value is changed at once and the settings record saved (config_save;
// refused when the battery is too low, T049, and then said). The jog (owner, 2026-12-21): a push
// on a value row starts changing it, a turn then sets it either way, a push (or a long push)
// finishes and saves. Touch: a tap on the selected row, or CHANGE, takes the next value and saves;
// on a number (brightness, ITU region) it opens the keypad to type it (keypad_number).
//   - Clock chip: Si5351, MS5351 or SWC5351 (FR-001, FR-002): its band table and harmonic
//     threshold (measure_set_chip); calibrations made with another chip read rough until redone.
//   - Brightness: 10 to 100 % in steps of 10 (by touch: round again); the backlight changes at once.
//   - Orientation: ports on top, or flipped; the panel and the touch turn at once (FR-021).
//   - Jog direction, Menu style (FR-026), ITU region 1 to 3 (band edges and MODE segments), Units.
//   - Reference: SWR against 50 or 75 ohm (analysis/antenna.c antenna_swr, screens_z0); the
//     calibration is against the 50 ohm LOAD either way. Impedance readings do not change.
//   - Update mode (DFU): CHANGE asks again, then the unit enters the ROM bootloader (platform/dfu.c).
//   - Date and time (datetime.c, T070) and Touch calibration (touchcal.c, T071) open their
//     screens; About opens About.
// The language (T140) joins the list with its code.
// Jog: turn to move (past the last row: the help mark), push to change the row (above), a long push back to the menu. Touch: a tap selects a row, a tap
// on the selected row changes it; MENU, ▲, ▼, CHANGE.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "dfu.h"
#include "settings.h"
#include "calstore.h"
#include "placeholder.h"
#include "uiflags.h"
#include "screen.h"
#include "screens.h"
#include "flyout.h"

enum { ROW_CHIP, ROW_BRIGHT, ROW_ORIENT, ROW_JOG, ROW_MENU, ROW_REGION, ROW_UNITS, ROW_REF, ROW_KEYS, ROW_DELAY, ROW_HOLD, ROW_DATETIME, ROW_TOUCH, ROW_DFU, ROW_ABOUT, ROWS };
#define LIST_Y0  (SCR_STATUS_H + 5)
#define ROW_H    23                         // 15 rows, and room under them for one message

static const uint16_t chip_name[3] = { T_SETTINGS_CHIP_SI5351, T_SETTINGS_CHIP_MS5351, T_SETTINGS_CHIP_SWC5351 };
static const uint16_t keys_name[4] = { T_SETTINGS_KEYS_OFF, T_SETTINGS_KEYS_LANDSCAPE, T_SETTINGS_KEYS_PORTRAIT, T_SETTINGS_KEYS_BOTH };
// The two times, kept in tenths of a second: a jog's step, and the range
static const struct { uint16_t name; uint8_t step, lo, hi; } delays[2] = { { T_SETTINGS_KEYS_DELAY, 5, 5, 100 }, { T_SETTINGS_HOLD, 1, 2, 20 } };
static uint8_t *tenths(int r) { return r == ROW_HOLD ? &settings.hold_time : &settings.keys_delay; }
static uint8_t sel;
static bool armed, not_saved;
static bool editing;                        // the jog sets the selected row's value

static const scr_keys_t *keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_MENU), NULL, 10, 0, KEY_NORMAL }, { text(T_KEY_UP), NULL, 10, 0, KEY_NORMAL },
                      { text(T_KEY_DOWN), NULL, 10, 0, KEY_NORMAL },
                      { text(armed ? T_KEY_AGAIN : T_KEY_CHANGE), NULL, 13, 0, KEY_MAIN } }, 4 };
  return &screens_keys;
}

static const scr_list_t *list(void) {
  scr_row_t *rows = screens_rows;
  _Static_assert(ROWS <= SCREENS_ROWS, "the rows fit");
  static scr_list_t l;
  char s[8];
  uint8_t c = config._band_mode < 3 ? config._band_mode : 1;
  plot_printf(s, sizeof s, "%u %%", (unsigned)config._brightness);
  const char *bright = gfx_strdup(s);
  plot_printf(s, sizeof s, "%u", (unsigned)settings.itu_region);
  const char *region = gfx_strdup(s);
  const char *more = "\xE2\x80\xBA";
  rows[ROW_CHIP]   = (scr_row_t){ text(T_SETTINGS_CLOCK_CHIP), text((text_id_t)chip_name[c]), NULL, NULL, NULL, 0 };
  rows[ROW_BRIGHT] = (scr_row_t){ text(T_SETTINGS_BRIGHTNESS), bright, NULL, NULL, NULL, 0 };
  rows[ROW_ORIENT] = (scr_row_t){ text(T_SETTINGS_ORIENTATION), text((UI_FLAGS & UI_FLAG_ROT_ALT) ? T_SETTINGS_ORIENTATION_FLIPPED : T_SETTINGS_ORIENTATION_NORMAL), NULL, NULL, NULL, 0 };
  rows[ROW_JOG]    = (scr_row_t){ text(T_SETTINGS_JOG), text((UI_FLAGS & UI_FLAG_JOG_REV) ? T_SETTINGS_JOG_REVERSED : T_SETTINGS_JOG_NORMAL), NULL, NULL, NULL, 0 };
  rows[ROW_MENU]   = (scr_row_t){ text(T_SETTINGS_MENU_STYLE), text(settings.menu_style ? T_SETTINGS_MENU_STYLE_LABELS : T_SETTINGS_MENU_STYLE_ICONS), NULL, NULL, NULL, 0 };
  rows[ROW_REGION] = (scr_row_t){ text(T_SETTINGS_REGION), region, NULL, NULL, NULL, 0 };
  rows[ROW_UNITS]  = (scr_row_t){ text(T_SETTINGS_UNITS), text(settings.units ? T_SETTINGS_UNITS_FEET : T_SETTINGS_UNITS_METRES), NULL, NULL, NULL, 0 };
  rows[ROW_REF]    = (scr_row_t){ text(T_SETTINGS_REFERENCE), text((UI_FLAGS & UI_FLAG_Z75) ? T_SETTINGS_REFERENCE_75 : T_SETTINGS_REFERENCE_50), NULL, NULL, NULL, 0 };
  rows[ROW_KEYS]   = (scr_row_t){ text(T_SETTINGS_KEYS), text((text_id_t)keys_name[settings.keys_hide & 3]), NULL, NULL, NULL, 0 };
  for (int r = ROW_DELAY; r <= ROW_HOLD; r++) {
    unsigned t = *tenths(r);
    plot_printf(s, sizeof s, "%u.%u s", t / 10, t % 10);
    rows[r] = (scr_row_t){ text((text_id_t)delays[r - ROW_DELAY].name), gfx_strdup(s), NULL, NULL, NULL, 0 };
  }
  rows[ROW_DATETIME] = (scr_row_t){ text(T_SETTINGS_DATETIME), more, NULL, NULL, NULL, 0 };
  rows[ROW_TOUCH]  = (scr_row_t){ text(T_SETTINGS_TOUCHCAL), more, NULL, NULL, NULL, 0 };
  rows[ROW_DFU]    = (scr_row_t){ text(T_SETTINGS_DFU), more, NULL, NULL, NULL, 0 };
  rows[ROW_ABOUT]  = (scr_row_t){ text(T_SETTINGS_ABOUT), more, NULL, NULL, NULL, 0 };
  if (editing && sel < ROWS) {                // the value being set: between arrows
    char e[40];
    plot_printf(e, sizeof e, text(T_SETTINGS_EDIT_VALUE), rows[sel].value);
    rows[sel].value = gfx_strdup(e);
  }
  l = (scr_list_t){ rows, ROWS, sel < ROWS ? sel : 255, 0, ROW_H, false };
  return &l;
}

static void enter(void) {
  armed = false; editing = false;
  if (screen_returning()) return;           // back from About: the same row
  sel = 0; not_saved = false;
}

static void draw(bool fresh, uint16_t redraw) {
  (void)fresh; (void)redraw;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_SETTINGS_TITLE), true, NULL, -1, NULL, (int16_t)screens_vbat() };
  scr_status(&st);
  scr_list(LIST_Y0, SCR_KEYS_Y, list());
  int y = LIST_Y0 + ROWS * ROW_H + 10;
  // One message under the list, the most pressing: not saved, update mode's again, setting, the row's
  const char *hint = not_saved ? text(T_SETTINGS_NOT_SAVED) : armed ? text(T_SETTINGS_DFU_AGAIN) : editing ? text(T_SETTINGS_EDITING)
                   : sel == ROW_CHIP ? text(T_SETTINGS_CHIP_HINT) : sel == ROW_REF ? text(T_SETTINGS_REFERENCE_HINT) : NULL;
  if (hint) screens_wrap(11, y, SCR_W - 22, font(not_saved ? F_TEXT_13B : F_TEXT_13), not_saved || armed || editing ? theme->accent : theme->text_dim, hint);
  scr_keys(keys());
  if (sel == ROWS) scr_jog_frame(keys(), keys()->n);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void move(int d) {
  int s = sel + d;                          // past the last row: the help mark (sel == ROWS)
  sel = (uint8_t)(s < 0 ? 0 : s > ROWS ? ROWS : s);
  armed = false;
  UI_DID("move");
}

static bool region_changed;
static void save(void) {
  not_saved = config_save() != 0;           // refused when the battery is too low (T049)
  if (region_changed) { region_changed = false; calstore_scan(false); }   // band calibrations are per region
}

static bool value_row(int r) { return r <= ROW_HOLD; }

// The selected value row one step on (d +1) or back (-1), applied at once; not saved here.
// round: past either end, round to the other (touch's next value); else it stops there.
static void step(int d, bool round) {
  switch (sel) {
    case ROW_CHIP:
      UI_DID("chip");
      measure_set_chip((uint8_t)((config._band_mode + 3 + d) % 3));
      break;
    case ROW_BRIGHT: {
      UI_DID("brightness");
      int b = d > 0 ? (config._brightness + 10) / 10 * 10 : (config._brightness + 9) / 10 * 10 - 10;   // the next step of 10 (75: 80 up, 70 down)
      if (b > 100) b = round ? 10 : 100;
      if (b < 10) b = round ? 100 : 10;
      config._brightness = (uint8_t)b;
      lcd_setBrightness(config._brightness);
      break;
    }
    case ROW_ORIENT:
      UI_DID("orientation");
      UI_FLAGS ^= UI_FLAG_ROT_ALT;
      placeholder_landscape(false);         // the panel turned the new way; the touch follows UI_FLAGS
      break;
    case ROW_JOG:    UI_DID("jog"); UI_FLAGS ^= UI_FLAG_JOG_REV; break;
    case ROW_MENU:   UI_DID("menu_style"); settings.menu_style = !settings.menu_style; break;
    case ROW_REGION: UI_DID("region"); settings.itu_region = (uint8_t)((settings.itu_region - 1 + 3 + d) % 3 + 1); region_changed = true; break;
    case ROW_UNITS:  UI_DID("units"); settings.units = !settings.units; break;
    case ROW_REF:    UI_DID("reference"); UI_FLAGS ^= UI_FLAG_Z75; break;   // every SWR from the next sweep on (screens_z0)
    case ROW_KEYS:   UI_DID("keys_hide"); settings.keys_hide = (uint8_t)((settings.keys_hide + 4 + d) % 4); break;
    case ROW_DELAY: case ROW_HOLD: {
      UI_DID(sel == ROW_HOLD ? "hold" : "keys_delay");
      int k = sel - ROW_DELAY, st = delays[k].step, lo = delays[k].lo, hi = delays[k].hi;
      int v = (*tenths(sel) + st - 1) / st * st + st * d;
      if (v > hi) v = round ? lo : hi;
      if (v < lo) v = round ? hi : lo;
      *tenths(sel) = (uint8_t)v;
      break;
    }
  }
}

// The rows that open or do something
static void action(void) {
  switch (sel) {
    case ROW_ABOUT:  UI_DID("open.about"); screen_open(&screen_about); return;
    case ROW_DATETIME: UI_DID("open.datetime"); screen_open(&screen_datetime); return;
    case ROW_TOUCH:  UI_DID("open.touchcal"); screen_open(&screen_touchcal); return;
    case ROW_DFU:
      if (!armed) { armed = true; return; } // update mode only on the second push
      UI_DID("dfu");
      armed = false;
      dfu_enter();
      return;
  }
}

// A number typed on the keypad (owner, 2026-12-21), applied and saved as a turn and a push would
static void typed_brightness(uint32_t v) { config._brightness = (uint8_t)v; lcd_setBrightness(config._brightness); save(); }
static void typed_region(uint32_t v) { settings.itu_region = (uint8_t)v; save(); calstore_scan(false); }   // band calibrations are per region
static void typed_delay(uint32_t v) { *tenths(sel) = (uint8_t)((v + 50) / 100); save(); }   // ms, kept in tenths of a second

// Touch's CHANGE (or a tap on the selected row): the next value, saved; on a number, the keypad;
// or the row's action
static void change(void) {
  if (sel == ROWS) { screens_help(); return; }
  if (sel == ROW_BRIGHT) { UI_DID("brightness"); keypad_number(T_SETTINGS_BRIGHTNESS, config._brightness, 10, 100, "%", typed_brightness); return; }
  if (sel == ROW_REGION) { UI_DID("region"); keypad_number(T_SETTINGS_REGION, settings.itu_region, 1, 3, "", typed_region); return; }
  if (sel == ROW_DELAY || sel == ROW_HOLD) {
    int k = sel - ROW_DELAY;
    UI_DID(k ? "hold" : "keys_delay");
    keypad_number((text_id_t)delays[k].name, *tenths(sel) * 100u, delays[k].lo * 100u, delays[k].hi * 100u, "ms", typed_delay);
    return;
  }
  if (!value_row(sel)) { action(); return; }
  step(+1, true);
  save();
}

// The jog's push: start or finish setting a value row; or the row's action
static void push(void) {
  if (sel == ROWS) { screens_help(); return; }
  if (!value_row(sel)) { action(); return; }
  if (editing) { editing = false; save(); return; }
  editing = true;
  not_saved = false;
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: if (editing) step(ev->dir, false); else move(ev->dir); break;
    case INPUT_PUSH: push(); break;
    case INPUT_BACK:
      if (editing) { editing = false; save(); break; }   // finished, as a push
      UI_DID("menu"); screen_back(); break;
    case INPUT_TAP: {
      if (editing) { editing = false; save(); }          // a tap ends the jog's setting first
      int k = scr_key_at(keys(), ev->x, ev->y);
      int r = scr_row_at(list(), LIST_Y0, SCR_KEYS_Y, ev->x, ev->y);
      if (k == 0) { UI_DID("menu"); screen_back(); }
      else if (k == 1) move(-1);
      else if (k == 2) move(+1);
      else if (k == 3) change();
      else if (r >= 0 && r == sel) change();
      else if (r >= 0) { sel = (uint8_t)r; armed = false; UI_DID("move"); }
      break;
    }
  }
}

// The clock chip and the keys to hide, held (the row, or CHANGE on it): their values. The other rows
// have two values, where a tap is the shorter way, or a number to type. The menu's id is the row + 1
FLYOUT_CODE static void options(flyout_t *m, int x, int y) {
  if (x >= 0) {
    int r = scr_key_at(keys(), x, y) == 3 ? sel : scr_row_at(list(), LIST_Y0, SCR_KEYS_Y, x, y);
    m->id = (uint8_t)(r == ROW_CHIP || r == ROW_KEYS ? r + 1 : 0);
  }
  if (!m->id) return;
  bool chip = m->id == ROW_CHIP + 1;
  m->n = chip ? 3 : 4;
  m->sel = chip ? config._band_mode : settings.keys_hide;
  for (int i = 0; i < m->n; i++) m->opt[i] = text((text_id_t)(chip ? chip_name : keys_name)[i]);
}
FLYOUT_CODE static void pick(int id, int i) {
  sel = (uint8_t)(id - 1); armed = editing = false;
  if (sel == ROW_CHIP) { UI_DID("chip"); measure_set_chip((uint8_t)i); }
  else { UI_DID("keys_hide"); settings.keys_hide = (uint8_t)i; }
  save();
}

const screen_t screen_settings = { "settings", enter, draw, event, "settings", options, pick };

#ifdef UI_COVERAGE
uint32_t settings_cov_state(void) { return sel | (uint32_t)armed << 5 | (uint32_t)editing << 6; }   // the place, not the values
#endif
