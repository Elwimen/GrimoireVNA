/* GrimoireVNA: Date and time, setting the RTC (T070). GPL v3 or later. */
// FR-023, research R12, contracts/ui-screens.md "Date and time": from Settings; BACK, -, +, SET.
//   - NOW: the clock as it runs (drivers/rtc.c), or "Time unknown" while its year reads 00: the
//     state after the backup domain lost power, as the RTC starts then (its INITS flag clear).
//   - The fields: year, month and day, hour and minute. They start from the clock, or from the
//     firmware's build day while it is unknown. The day is kept within its month.
//   - SET writes the clock (rtc_set_time, BCD, with the weekday), the seconds at 00.
// Jog: a turn changes the selected field, a push selects the next; after the minutes, KEYS: the
// frame on the key bar (the contract's rule), where a turn walks the keys and the help mark and a
// push presses one; a long push leaves the key bar, or the screen. Touch: a tap on a field selects
// it, a tap on the selected field types it on the keypad (keypad_number); BACK, -, +, SET.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "screen.h"
#include "screens.h"

enum { F_YEAR, F_MONTH, F_DAY, F_HOUR, F_MIN, F_N };
enum { K_BACK, K_MINUS, K_PLUS, K_SET, K_N };

#define NOW_Y     (SCR_STATUS_H + 12)
#define FIELDS_Y  (SCR_STATUS_H + 120)
#define CELL_H    64
#define GAP       4

static uint16_t val[F_N];                   // year 2000..2099, month, day, hour, minute
static uint8_t field;
static bool keys_on, done;
static uint8_t key_sel;
static uint32_t shown_tr, shown_dr;         // the clock as last drawn
static bool dirty;

static const uint16_t field_name[F_N] = { T_DATETIME_YEAR, T_DATETIME_MONTH, T_DATETIME_DAY, T_DATETIME_HOUR, T_DATETIME_MINUTE };
static const uint16_t field_title[F_N] = { T_DATETIME_TITLE_YEAR, T_DATETIME_TITLE_MONTH, T_DATETIME_TITLE_DAY, T_DATETIME_TITLE_HOUR, T_DATETIME_TITLE_MINUTE };

static int month_days(int y, int m) {
  static const uint8_t d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  return m == 2 && y % 4 == 0 ? 29 : d[(m - 1) % 12];   // 2000..2099: every fourth year is a leap year
}

static bool known(uint32_t dr) { return (dr >> 16 & 0xFF) != 0; }

static void load(void) {
  uint32_t tr = rtc_get_tr_bin(), dr = rtc_get_dr_bin();
  if (known(dr)) {
    val[F_YEAR] = (uint16_t)(2000 + (dr >> 16 & 0xFF)); val[F_MONTH] = dr >> 8 & 0xFF; val[F_DAY] = dr & 0xFF;
    val[F_HOUR] = tr >> 16 & 0xFF; val[F_MIN] = tr >> 8 & 0xFF;
  } else {                                  // the build day, "YYYY-MM-DD"
    const char *b = DT_BUILD_DAY;
    val[F_YEAR] = (uint16_t)((b[0] - '0') * 1000 + (b[1] - '0') * 100 + (b[2] - '0') * 10 + (b[3] - '0'));
    val[F_MONTH] = (uint16_t)((b[5] - '0') * 10 + (b[6] - '0'));
    val[F_DAY] = (uint16_t)((b[8] - '0') * 10 + (b[9] - '0'));
    val[F_HOUR] = 12; val[F_MIN] = 0;
  }
  if (val[F_YEAR] < 2001 || val[F_YEAR] > 2099) val[F_YEAR] = 2026;
  if (val[F_MONTH] < 1 || val[F_MONTH] > 12) val[F_MONTH] = 1;
  if (val[F_DAY] < 1) val[F_DAY] = 1;
  if (val[F_HOUR] > 23) val[F_HOUR] = 0;
  if (val[F_MIN] > 59) val[F_MIN] = 0;
}

static void clamp_day(void) {
  int n = month_days(val[F_YEAR], val[F_MONTH]);
  if (val[F_DAY] > n) val[F_DAY] = (uint16_t)n;
}

static void step(int d) {
  static const uint16_t lo[F_N] = { 2001, 1, 1, 0, 0 }, hi[F_N] = { 2099, 12, 31, 23, 59 };
  int top = field == F_DAY ? month_days(val[F_YEAR], val[F_MONTH]) : hi[field];
  int v = val[field] + d;
  if (v > top) v = lo[field];               // round, as a clock's fields do
  if (v < lo[field]) v = top;
  val[field] = (uint16_t)v;
  clamp_day();
  done = false;
  UI_DID(d > 0 ? "plus" : "minus");
}

static uint32_t bcd(uint32_t v) { return (v / 10) << 4 | (v % 10); }

// 1 Monday .. 7 Sunday (the RTC's WDU; 0 is not allowed), Sakamoto's method
static uint32_t weekday(int y, int m, int d) {
  static const uint8_t t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  if (m < 3) y--;
  int w = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;   // 0 Sunday
  return w ? (uint32_t)w : 7;
}

static void set(void) {
  UI_DID("set");
  uint32_t dr = bcd(val[F_YEAR] - 2000) << 16 | weekday(val[F_YEAR], val[F_MONTH], val[F_DAY]) << 13 |
                bcd(val[F_MONTH]) << 8 | bcd(val[F_DAY]);
  uint32_t tr = bcd(val[F_HOUR]) << 16 | bcd(val[F_MIN]) << 8;
  rtc_set_time(dr, tr);
  done = true;
}

// The selected field typed on the keypad (owner, 2026-12-21)
static void typed_field(uint32_t v) { val[field] = (uint16_t)v; clamp_day(); done = false; dirty = true; }
static void type_field(void) {
  static const uint16_t lo[F_N] = { 2001, 1, 1, 0, 0 }, hi[F_N] = { 2099, 12, 31, 23, 59 };
  uint32_t top = field == F_DAY ? (uint32_t)month_days(val[F_YEAR], val[F_MONTH]) : hi[field];
  UI_DID("type");
  keypad_number(field_title[field], val[field], lo[field], top, "", typed_field);
}

static const scr_keys_t *keys(void) {
  static scr_keys_t k;
  k = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 10, 0, KEY_NORMAL }, { text(T_KEY_MINUS), NULL, 9, 0, KEY_NORMAL },
                      { text(T_KEY_PLUS), NULL, 9, 0, KEY_NORMAL }, { text(T_KEY_SET), NULL, 12, 0, KEY_MAIN } }, K_N };
  return &k;
}

static void back(void) { UI_DID("back"); screen_back(); }

static void press(int k) {
  switch (k) {
    case K_BACK:  back(); break;
    case K_MINUS: step(-1); break;
    case K_PLUS:  step(+1); break;
    case K_SET:   set(); break;
    case K_N:     screens_help(); break;
  }
}

static void enter(void) {
  if (screen_returning()) return;           // back from help: as it was
  load();
  field = F_YEAR; keys_on = false; key_sel = K_SET; done = false;
}

// A field's box: the date's three in the first row (the year wider), the time's two below
static void cell(int i, int *x, int *y, int *w) {
  int r0 = (SCR_W - 16 - 2 * GAP);
  if (i < F_HOUR) {
    int wy = r0 * 2 / 5, wm = (r0 - wy) / 2;
    *y = FIELDS_Y;
    *x = 8 + (i == F_YEAR ? 0 : i == F_MONTH ? wy + GAP : wy + wm + 2 * GAP);
    *w = i == F_YEAR ? wy : wm;
  } else {
    int wh = (SCR_W - 16 - GAP) / 2;
    *y = FIELDS_Y + CELL_H + GAP;
    *x = 8 + (i == F_HOUR ? 0 : wh + GAP);
    *w = wh;
  }
}

static int field_at(int x, int y) {
  for (int i = 0; i < F_N; i++) {
    int cx, cy, cw;
    cell(i, &cx, &cy, &cw);
    if (x >= cx && x < cx + cw && y >= cy && y < cy + CELL_H) return i;
  }
  return -1;
}

static void draw(bool fresh, uint16_t redraw) {
  uint32_t tr = rtc_get_tr_bin(), dr = rtc_get_dr_bin();
  if (!fresh && !dirty && !(redraw & (REDRAW_CLRSCR | REDRAW_AREA)) && tr == shown_tr && dr == shown_dr) return;
  shown_tr = tr; shown_dr = dr; dirty = false;
  char s[24];
  const font_t *m10 = font(F_MONO_10), *m26 = font(F_MONO_26), *t13 = font(F_TEXT_13), *t13b = font(F_TEXT_13B);
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_SETTINGS_DATETIME), true, NULL, -1, NULL, (int16_t)screens_vbat() };
  scr_status(&st);

  // NOW
  gfx_text(8, NOW_Y, m10, theme->text_dim, GFX_LEFT, text(T_DATETIME_NOW));
  int y = NOW_Y + m10->height + 2;
  if (known(dr)) {
    plot_printf(s, sizeof s, "%04u-%02u-%02u", (unsigned)(2000 + (dr >> 16 & 0xFF)), (unsigned)(dr >> 8 & 0xFF), (unsigned)(dr & 0xFF));
    gfx_text(8, y, m26, theme->text, GFX_LEFT, gfx_strdup(s));
    plot_printf(s, sizeof s, "%02u:%02u:%02u", (unsigned)(tr >> 16 & 0xFF), (unsigned)(tr >> 8 & 0xFF), (unsigned)(tr & 0xFF));
    gfx_text(8, y + m26->height, m26, theme->text, GFX_LEFT, gfx_strdup(s));   // the time under the date
  } else {
    gfx_text(8, y + (m26->height - t13b->height) / 2, t13b, theme->accent_deep, GFX_LEFT, text(T_DATETIME_UNKNOWN));
  }
  gfx_hline(8, FIELDS_Y - 14, SCR_W - 16, 1, theme->line);

  // The fields
  for (int i = 0; i < F_N; i++) {
    int x, cy, w;
    cell(i, &x, &cy, &w);
    bool on = i == field;
    gfx_rect(x, cy, w, CELL_H, theme->surface);
    gfx_frame(x, cy, w, CELL_H, on ? 2 : 1, on ? (keys_on ? theme->line_2 : theme->accent) : theme->line);
    gfx_text(x + 8, cy + 6, m10, on ? theme->accent : theme->text_dim, GFX_LEFT, text((text_id_t)field_name[i]));
    plot_printf(s, sizeof s, i == F_YEAR ? "%04u" : "%02u", (unsigned)val[i]);
    gfx_text(x + w / 2, cy + CELL_H - m26->height - 4, m26, theme->text, GFX_CENTER, gfx_strdup(s));
  }

  int ny = FIELDS_Y + 2 * CELL_H + GAP + 12;
  if (done) screens_wrap(8, ny, SCR_W - 16, t13b, theme->accent, text(T_DATETIME_DONE));
  else screens_wrap(8, ny, SCR_W - 16, t13, theme->text_dim, text(T_DATETIME_NOTE));

  scr_keys(keys());
  if (keys_on) scr_jog_frame(keys(), key_sel);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void event(const input_event_t *ev) {
  dirty = true;
  switch (ev->kind) {
    case INPUT_TURN:
      if (keys_on) key_sel = (uint8_t)((key_sel + K_N + 1 + ev->dir) % (K_N + 1));   // K_N: the help mark
      else step(ev->dir);
      break;
    case INPUT_PUSH:
      if (keys_on) { press(key_sel); break; }
      if (field == F_MIN) { keys_on = true; key_sel = K_SET; break; }   // KEYS, on SET
      field++;
      UI_DID("field");
      break;
    case INPUT_BACK:
      if (keys_on) { keys_on = false; field = F_YEAR; break; }
      back();
      break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      if (k >= 0) { keys_on = false; press(k); break; }
      int f = field_at(ev->x, ev->y);
      if (f >= 0 && f == field && !keys_on) type_field();   // the selected field again: the keypad
      else if (f >= 0) { field = (uint8_t)f; keys_on = false; UI_DID("field"); }
      break;
    }
  }
}

#ifdef UI_COVERAGE
uint32_t datetime_cov_state(void) { return field | (uint32_t)keys_on << 3 | (uint32_t)key_sel << 4 | (uint32_t)done << 8; }
#endif

const screen_t screen_datetime = { "datetime", enter, draw, event, T_HELP_DATETIME };
