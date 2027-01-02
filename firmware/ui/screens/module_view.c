/* GrimoireVNA: a module's screen, the three views (T096), on DipStick's overlay-poc module screen (dt_mods.c). GPL v3 or later. See CREDITS.md. */
// contracts/module-api.md "Views": a module never draws; it fills a gv_view_t in build(), called
// before every draw, and this screen draws it in the firmware's look: a list of up to 8 rows, a
// big value with up to 4 detail rows, or a chart of one or two series with a marker. The screen
// redraws only when what build() gave changed (a hash of it), or when the module asks (redraw).
// tick() runs here too, before a draw (the sweep thread, never inside one: FatFs shares the LCD
// buffer); nothing is drawn while the module has a file open.
// Jog: a turn moves through the rows (the chart: the marker) and on to the key bar and the help
// mark; a push on a row calls the module's select() (the chart: select() too with `pick`, else goes to the keys), on a key
// presses it; a long push goes back (from the key bar: back to the rows).
// Touch: a tap on a row selects it, on the selected one select(); on the chart it moves the
// marker; BACK, the module's action key.
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "screen.h"
#include "screens.h"
#include "modrun.h"
#include "circuit.h"
#include "settings.h"

#define LIST_Y0  (SCR_STATUS_H + 5)
#define ROW_H    34
#define CHT_X    7
#define CHT_Y    (SCR_STATUS_H + 22)
#define CHT_W    (SCR_W - 14)
// The chart's keys float over its bottom and hide, as Charts' do in portrait (Settings, Chart keys;
// owner, 2026-12-23): the chart is taller then
#define HIDING   (view.kind == GV_VIEW_CHART && settings.keys_hide >= SETTINGS_KEYS_PORTRAIT)
#define CHT_H    (HIDING ? 330 : 220)

static gv_view_t view;
static uint8_t sel;                          // the selected row
static int16_t mk;                           // the chart's marker point
static int8_t key;                           // the jog's frame on the key bar (K_N: the help mark), or -1
static systime_t keys_at;                    // when the floating keys were last wanted
static bool force;                           // redraw() asked for a draw
static uint32_t hash_shown;
static systime_t tick_at;
static uint16_t pic_was;                     // the rows of the picture on the screen
static bool heard;                           // a key or a finger since the last draw: what it did is drawn before tick() runs,
                                            // which may be long (the generator's goes on until the next key)

static void want_keys(void) { keys_at = chVTGetSystemTimeX(); }

void modview_redraw(void) { force = true; screen_draw(0); }

static const gv_mod_t *mod(void) { return modrun_current(); }

static void build(void) {
  memset(&view, 0, sizeof view);
  view.sel = sel;
  view.marker = mk;
  if (mod()) mod()->build(&view);
  if (view.n_rows > GV_ROWS) view.n_rows = GV_ROWS;
  if (view.n_series > 2) view.n_series = 2;
  if (view.points > GV_CHART_MAX) view.points = GV_CHART_MAX;
  if (view.kind == GV_VIEW_CHART && view.marker >= 0 && view.marker < view.points && view.marker != mk) mk = view.marker;   // the module placed it
  if (!view.circuit) view.n_circuit = 0;
  if (!view.lines || view.n_rows) view.n_lines = 0;
  if (view.n_lines > GV_LINES) view.n_lines = GV_LINES;
  if (view.kind != GV_VIEW_LIST || view.n_rows || view.pic_h > SCR_KEYS_Y - 60 - LIST_Y0) view.pic_h = 0;
  if (view.n_circuit > GV_PARTS) view.n_circuit = GV_PARTS;
  if (view.kind == GV_VIEW_CHART && view.points && mk >= view.points) {   // not placed yet: the middle
    mk = (int16_t)(view.points / 2);
    build();
  }
  if (view.kind == GV_VIEW_LIST && sel >= view.n_rows && view.n_rows) sel = (uint8_t)(view.n_rows - 1);
}

static void enter(void) {
  if (screen_returning()) { heard = true; return; }            // back from the keypad or help: as it was
  heard = true;
  sel = 0; mk = INT16_MAX; key = -1; force = true;   // the marker: placed in the middle by build()
  tick_at = chVTGetSystemTimeX();
  want_keys();
}

//------------------------------------------------------------------------------
// Drawing
//------------------------------------------------------------------------------
enum { K_BACK, K_ACTION, K_RANGE, K_KEY2 };   // on the bar: BACK, RANGE and key2 where the module has them, the action
static const scr_keys_t *keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 10, 0, KEY_NORMAL } }, 1 };
  if (view.range) screens_keys.key[screens_keys.n++] = (scr_key_t){ text(T_KEY_RANGE), NULL, 10, 0, KEY_NORMAL };
  if (view.key2) screens_keys.key[screens_keys.n++] = (scr_key_t){ view.key2, NULL, 10, 0, KEY_NORMAL };
  if (view.action) screens_keys.key[screens_keys.n++] = (scr_key_t){ view.action, NULL, 14, 0, KEY_MAIN };
  return &screens_keys;
}

static bool keys_shown(void) { return !HIDING || key >= 0 || chVTGetSystemTimeX() - keys_at < MS2ST(settings.keys_delay * 100u); }   // (ST2MS() runs over after 43 s)

static uint32_t fnv(uint32_t h, const void *p, int n) {
  const uint8_t *b = p;
  while (n--) h = (h ^ *b++) * 16777619u;
  return h;
}
static uint32_t fnv_s(uint32_t h, const char *s) { return s ? fnv(h, s, (int)strlen(s) + 1) : fnv(h, "", 1); }

// What the view shows, so a draw that would change nothing is skipped
static uint32_t view_hash(void) {
  uint32_t h = 2166136261u;
  h = fnv(h, &view.kind, 1);
  h = fnv(h, &view.range, 1); h = fnv(h, &view.log, 1); h = fnv_s(h, view.key2);
  h = fnv_s(h, view.title); h = fnv_s(h, view.note); h = fnv_s(h, view.action);
  for (int i = 0; i < view.n_rows; i++) {
    const gv_row_t *r = &view.rows[i];
    h = fnv_s(h, r->label); h = fnv_s(h, r->value);
    uint8_t f[3] = { r->good, r->warn, r->rating };
    h = fnv(h, f, 3);
  }
  h = fnv(h, &view.n_rows, 1); h = fnv(h, &view.pic_h, 2);
  h = fnv_s(h, view.big_label); h = fnv_s(h, view.big_value); h = fnv_s(h, view.big_unit);
  h = fnv(h, &view.big_rating, 1);
  for (int s = 0; s < view.n_series; s++) if (view.series[s]) h = fnv(h, view.series[s], view.points * (int)sizeof(float));
  h = fnv(h, &view.n_series, 1); h = fnv(h, &view.points, 2);
  h = fnv(h, &view.ymin, 4); h = fnv(h, &view.ymax, 4); h = fnv_s(h, view.ylabel);
  h = fnv(h, &view.x_lo, 4); h = fnv(h, &view.x_hi, 4); h = fnv(h, &view.marker, 2); h = fnv_s(h, view.marker_text);
  for (int i = 0; i < view.n_circuit; i++) {
    const gv_part_t *c = &view.circuit[i];
    h = fnv(h, &c->kind, 1); h = fnv(h, &c->ground, 1); h = fnv_s(h, c->name); h = fnv_s(h, c->value);
  }
  for (int i = 0; i < view.n_lines; i++) h = fnv_s(h, view.lines[i]);
  h = fnv_s(h, view.from); h = fnv_s(h, view.to);
  uint8_t ui[3] = { sel, (uint8_t)key, keys_shown() };
  int16_t vb = (int16_t)screens_vbat();
  h = fnv(h, ui, 3); h = fnv(h, &vb, 2);
  return h;
}

static gfx_color_t value_color(const gv_row_t *r) {
  return r->good ? theme->accent : r->warn ? theme->accent_deep : theme->text;
}

static void rating(int x_right, int y, int n) {
  for (int i = 0; i < 5; i++) {
    int sx = x_right - (5 - i) * 11;
    if (i < n) gfx_rect(sx, y, 8, 8, theme->accent);
    else gfx_frame(sx, y, 8, 8, 1, theme->accent);
  }
}

// Rows from y0 down to y1, of the list view (selectable) or the big view's details
static int rows_fit(int y0, int y1) { int n = (y1 - y0) / ROW_H; return n < view.n_rows ? n : view.n_rows; }
static void draw_rows(int y0, int y1, bool selectable) {
  const font_t *lf = font(F_TEXT_13), *vf = font(F_MONO_11B);
  int n = rows_fit(y0, y1);
  for (int i = 0; i < n; i++) {
    const gv_row_t *r = &view.rows[i];
    int y = y0 + i * ROW_H;
    bool on = selectable && key < 0 && i == sel;
    if (on) { gfx_rect(0, y, SCR_W, ROW_H - 1, theme->surface); gfx_rect(0, y, 3, ROW_H - 1, theme->accent); }
    gfx_hline(0, y + ROW_H - 1, SCR_W, 1, theme->line);
    if (r->label) gfx_text(11, gfx_text_mid(lf, y, ROW_H), lf, on ? theme->accent : theme->text, GFX_LEFT, r->label);
    int xr = SCR_W - 8;
    if (r->rating) { rating(xr + 3, y + (ROW_H - 8) / 2, r->rating > 5 ? 5 : r->rating); xr -= 62; }
    if (r->value) gfx_text(xr, gfx_text_mid(vf, y, ROW_H), vf, value_color(r), GFX_RIGHT, r->value);
  }
}

static void draw_note(int y) {
  if (view.note && y < (keys_shown() ? SCR_KEYS_Y : SCR_H) - 14) screens_wrap(11, y, SCR_W - 22, font(F_TEXT_11), theme->text_dim, view.note);
}

static const char *num(float v) {
  char s[16];
  gv_api()->fmt_fixed(s, v, (v - (float)(int)v) != 0 && v < 100 && v > -100 ? 1 : 0);
  return gfx_strdup(s);
}
static const char *mhz(uint32_t f) {
  char s[16];
  gv_api()->fmt_fixed(s, (float)f / 1e6f, f >= 100000000u ? 1 : 3);
  return gfx_strdup(s);
}

static int chart_px(const scr_chart_t *c, int i) { return view.points > 1 ? c->w * i / (view.points - 1) : 0; }

static void draw_chart(void) {
  const font_t *m10 = font(F_MONO_10), *m13 = font(F_MONO_13);
  if (view.ylabel) gfx_text(CHT_X + CHT_W, SCR_STATUS_H + 6, m10, theme->text_dim, GFX_RIGHT, view.ylabel);
  float lo = view.ymin, hi = view.ymax > view.ymin ? view.ymax : view.ymin + 1;
  static const char *const decade[] = { "0.1", "1", "10", "100", "1k", "10k", "100k" };
  const char *labs[6];
  int grid = view.log ? (int)(hi - lo) : 4;
  if (grid > 5) grid = 5;
  for (int i = 0; i <= grid; i++) {
    int d = (int)lo + 1 + i;
    labs[i] = !view.log ? num(lo + (hi - lo) * (float)i / 4) : d >= 0 && d < 7 ? decade[d] : "";
  }
  scr_chart_t c = { CHT_X, CHT_Y, CHT_W, CHT_H, lo, hi, (uint8_t)grid, labs, 0, 0 };
  scr_chart_frame(&c);
  int fy = CHT_Y + CHT_H + 4;
  bool decades = false;                      // a log scale's 1, 10, 100 MHz: lines, and labels where the ends leave room
  if (view.log && view.x_lo && view.x_hi > view.x_lo) {
    float l0 = vna_log10f_x_10((float)view.x_lo), l1 = vna_log10f_x_10((float)view.x_hi);
    for (int d = 0; d < 3; d++) {
      int px = (int)((60 + 10 * d - l0) / (l1 - l0) * (CHT_W - 1));
      if (px <= 0 || px >= CHT_W - 1) continue;
      gfx_vline(CHT_X + px, CHT_Y, CHT_H, 1, theme->line);
      if (px < 60 || px > CHT_W - 60) continue;
      gfx_text(CHT_X + px, fy, m10, theme->text_dim, GFX_CENTER, decade[d + 1]);
      decades = true;
    }
  }
  for (int s = view.n_series - 1; s >= 0; s--)
    if (view.series[s] && view.points > 1) scr_chart_trace(&c, view.series[s], view.points, s ? theme->accent_deep : theme->accent, 2);
  if (view.marker >= 0 && view.marker < view.points) scr_chart_marker(&c, chart_px(&c, view.marker), "M", true);
  if (view.x_hi > view.x_lo) {
    gfx_text(CHT_X, fy, m10, theme->text_dim, GFX_LEFT, mhz(view.x_lo));
    gfx_text(CHT_X + CHT_W, fy, m10, theme->text_dim, GFX_RIGHT, mhz(view.x_hi));
    if (!decades) gfx_text(CHT_X + CHT_W / 2, fy, m10, theme->text_dim, GFX_CENTER, "MHz");
  }
  int ry = fy + m10->height + 8;
  if (view.marker_text && ry + m13->height <= (keys_shown() ? SCR_KEYS_Y : SCR_H)) gfx_text(11, ry, m13, theme->text, GFX_LEFT, view.marker_text);
  draw_note(ry + m13->height + 8);
}

static void draw_big(void) {
  scr_big_t b = { view.big_label ? view.big_label : "", view.big_value ? view.big_value : "--", 0, NULL, false };
  // FR-007: no rating without a calibration
  if (view.big_rating && gv_api()->cal_state() == MEASURE_CAL_NONE) { b.uncal = true; b.word = text(T_CHECK_UNCALIBRATED); }
  else b.rating = (int8_t)(view.big_rating > 5 ? 5 : view.big_rating);
  int y = SCR_STATUS_H + 8, h;
  // A long number (Counter's), or one with more than digits and a point in it (a time): in the next size, alone
  if (gfx_text_width(font(F_MONO_72), b.value) > SCR_W - 8 || strchr(b.value, ':')) {
    const font_t *lf = font(F_MONO_10), *vf = font(F_MONO_26);
    gfx_hline(8, y, SCR_W - 16, 1, theme->line);
    gfx_text(8, y + 4, lf, theme->text_dim, GFX_LEFT, b.label);
    gfx_text(SCR_W / 2, y + 24 + lf->height, vf, theme->accent, GFX_CENTER, b.value);
    h = 24 + lf->height + vf->height + 20;
  } else h = scr_big(y, &b);
  if (view.big_unit) {
    const font_t *big = font(F_MONO_72), *uf = font(F_MONO_26);
    int x = 4 + gfx_text_width(big, b.value) + 6, by = y + 4 + font(F_MONO_10)->height + big->height;
    int uy = by - uf->height - 6;
    if (big->height <= uf->height)           // no font file, small digits: on their line
      uy = gfx_text_baseline(big, y + 4 + font(F_MONO_10)->height, uf);
    if (!gfx_has(uf, view.big_unit)) {       // the number font has few letters: "pF" in the title font
      uy = gfx_text_baseline(uf, uy, font(F_TITLE_20));
      uf = font(F_TITLE_20);
    }
    gfx_text(x, uy, uf, theme->text_dim, GFX_LEFT, view.big_unit);
  }
  int y0 = y + h + 8, n = view.n_rows < 4 ? view.n_rows : 4;
  view.n_rows = (uint8_t)n;
  draw_rows(y0, y0 + n * ROW_H, false);
  draw_note(y0 + n * ROW_H + 8);
  if (!view.series[0] || view.points < 2 || view.ymax <= view.ymin) return;
  const font_t *lf = font(F_MONO_10);        // a small chart under the note's two lines
  int cy = y0 + n * ROW_H + 8 + 2 * (font(F_TEXT_11)->height + 2) + lf->height + 6;
  const char *labs[3];
  for (int i = 0; i < 3; i++) {
    char s[16];
    float v = view.ymin + (view.ymax - view.ymin) * (float)i / 2;
    gv_api()->fmt_fixed(s, v, view.ymax - view.ymin < 0.3f ? 2 : view.ymax - view.ymin < 3 ? 1 : 0);
    labs[i] = gfx_strdup(s);
  }
  scr_chart_t c = { CHT_X, (int16_t)cy, CHT_W, (int16_t)(SCR_KEYS_Y - 8 - cy), view.ymin, view.ymax, 2, labs, 0, 0 };
  if (view.ylabel) gfx_text(CHT_X + CHT_W, cy - lf->height - 3, lf, theme->text_dim, GFX_RIGHT, view.ylabel);
  scr_chart_frame(&c);
  scr_chart_trace(&c, view.series[0], view.points, theme->accent, 2);
}

bool modview_holds(int x, int y) {
  (void)x;
  return screen_current() == &screen_module && mod() && view.hold && y >= SCR_STATUS_H && y < SCR_KEYS_Y;
}

static void draw(bool fresh, uint16_t redraw) {
  if (gv_api_file_busy()) return;
  const bool first = heard;
  heard = false;
  if (!first && (redraw & REDRAW_PLOT) && gv_api_live_done() && mod() && mod()->tick) {   // api->live: a sweep has just ended
    mod()->tick();
    if (gv_api_file_busy()) return;
  }
  uint32_t ms = gv_api_tick_ms();
  if (!first && ms && mod() && mod()->tick && (chVTGetSystemTimeX() - tick_at) / MS2ST(1) >= ms) {
    tick_at = chVTGetSystemTimeX();
    mod()->tick();
    if (gv_api_file_busy()) return;
  }
  build();
  uint32_t h = view_hash();
  if (!fresh && !force && h == hash_shown) return;
  hash_shown = h; force = false;
  gfx_begin(theme->bg);
  scr_status_t st = { view.title ? view.title : mod() ? modrun_current_name() : text(T_MOD_TITLE), true, NULL, -1, NULL, (int16_t)screens_vbat() };
  scr_status(&st);
  if (view.kind == GV_VIEW_CHART) draw_chart();
  else if (view.kind == GV_VIEW_BIG) draw_big();
  else {
    int y1 = LIST_Y0 + rows_fit(LIST_Y0, SCR_KEYS_Y - 60) * ROW_H;
    draw_rows(LIST_Y0, y1, true);
    if (view.pic_h) y1 += view.pic_h + 2;
    for (int i = 0; i < view.n_lines; i++, y1 += 18) gfx_text(8, y1, font(F_MONO_13), theme->text, GFX_LEFT, view.lines[i]);
    draw_note(y1 + 8);
    if (view.n_circuit && view.n_rows <= 6 && partc_ok()) scr_circuit(&view);
  }
  if (keys_shown()) {
    if (HIDING) gfx_rect(0, SCR_KEYS_Y, SCR_W, SCR_H - SCR_KEYS_Y, theme->bg);
    scr_keys(keys());
    if (key >= 0) scr_jog_frame(keys(), key);
  }
  // The module's picture stays where it is, unless another screen was there
  const int ph = fresh || pic_was != view.pic_h ? 0 : view.pic_h;
  pic_was = view.pic_h;
  gfx_render(0, ph ? LIST_Y0 : gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
  if (ph) gfx_render(LIST_Y0 + ph, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}
void modview_picture(int y, const uint16_t *row) {
  if (!pic_was || y < 0 || y >= pic_was || gv_api_file_busy() || screen_current() != &screen_module) return;
  lcd_bulk_start(0, LIST_Y0 + y, SCR_W, 1, (const pixel_t *)row);
  lcd_bulk_finish();
}

//------------------------------------------------------------------------------
// Input
//------------------------------------------------------------------------------
static void leave(void) { UI_DID("back"); modrun_stop(); screen_back(); }

// What the key at place k of the bar is
static int key_at(int k) {
  if (k <= 0) return K_BACK;
  if (view.range && --k == 0) return K_RANGE;
  if (view.key2 && --k == 0) return K_KEY2;
  return K_ACTION;
}
static void press(int k) {
  if (k == keys()->n) { screens_help(); return; }
  k = key_at(k);
  if (k == K_BACK) leave();
  else if (k == K_RANGE) { UI_DID("range"); key = -1; tool_range_open(); }
  else if (k == K_KEY2) { UI_DID("key2"); key = -1; want_keys(); if (mod()->key2) mod()->key2(); }
  else if (k == K_ACTION && view.action && mod()->action) { UI_DID("action"); key = -1; mod()->action(); }
}

static void pick(int r) {
  if (r < 0 || r >= view.n_rows) return;
  sel = (uint8_t)r;
  if (mod()->select) { UI_DID("select"); mod()->select(r); }
}

static void move(int d) {
  int kn = keys()->n;
  if (key >= 0) {                            // the key bar, then the help mark; up from the first key, back
    int k = key + d;
    if (k < 0) { key = view.kind == GV_VIEW_BIG ? 0 : -1; return; }
    if (k <= kn) key = (int8_t)k;
    return;
  }
  if (view.kind == GV_VIEW_CHART && view.n_stops) {   // from one stop to the next; past the last: the key bar
    int k = d > 0 ? 0 : view.n_stops - 1;
    while (k >= 0 && k < view.n_stops && (view.stops[k] - mk) * d <= 0) k += d;
    if (k >= view.n_stops) key = 0;
    else if (k >= 0) { mk = view.stops[k]; UI_DID("marker"); }
    return;
  }
  if (view.kind == GV_VIEW_CHART) {
    int m = mk + d;
    if (m < 0 || m >= view.points) return;
    mk = (int16_t)m; UI_DID("marker");
    return;
  }
  if (view.kind == GV_VIEW_BIG) { key = 0; return; }
  int s = sel + d;
  if (s >= view.n_rows) { key = 0; return; }  // past the last row: the key bar
  if (s < 0 || s == sel) return;
  sel = (uint8_t)s;
  UI_DID("move");
}

// The chart's point under a tap, or -1; near a stop, the stop
static int point_at(const input_event_t *ev) {
  if (view.kind != GV_VIEW_CHART || view.points < 2 || ev->y < CHT_Y || ev->y >= CHT_Y + CHT_H) return -1;
  int m = ((ev->x - CHT_X) * (view.points - 1) + CHT_W / 2) / CHT_W, near = 6, to;
  to = m = m < 0 ? 0 : m >= view.points ? view.points - 1 : m;
  for (int i = 0; i < view.n_stops; i++) {
    int d = view.stops[i] > m ? view.stops[i] - m : m - view.stops[i];
    if (d < near) { near = d; to = view.stops[i]; }
  }
  return to;
}

static void event(const input_event_t *ev) {
  heard = true;
  if (!mod()) { screen_back(); return; }
  build();                                   // the keys and rows as the module has them now
  if (HIDING) {                              // a tap with the keys hidden only shows them
    bool hidden = !keys_shown();
    if (ev->kind != INPUT_TURN || key >= 0) want_keys();
    if (hidden && ev->kind == INPUT_TAP && !(view.pick && point_at(ev) >= 0)) return;   // but a chart to pick from takes it
  }
  switch (ev->kind) {
    case INPUT_TURN: move(ev->dir); break;
    case INPUT_PUSH:
      if (key >= 0) press(key);
      else if (view.kind == GV_VIEW_LIST && view.n_rows) pick(sel);
      else if (view.kind == GV_VIEW_CHART && view.pick && mod()->select) { UI_DID("pick"); mod()->select(mk); }
      else key = (int8_t)(keys()->n - 1);          // the action, the last key
      break;
    case INPUT_HOLD: if (view.hold && mod()->select) { UI_DID("hold"); mod()->select(GV_HOLD); } break;
    case INPUT_BACK: if (key >= 0 && view.kind != GV_VIEW_BIG) key = -1; else leave(); break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      key = -1;
      if (k >= 0) { press(k); break; }
      if (view.kind == GV_VIEW_LIST && ev->y >= LIST_Y0) {
        int r = (ev->y - LIST_Y0) / ROW_H;
        if (r < rows_fit(LIST_Y0, SCR_KEYS_Y - 60)) { if (r == sel) pick(r); else { sel = (uint8_t)r; UI_DID("move"); } }
      } else if ((k = point_at(ev)) >= 0) {
        int d = k > mk ? k - mk : mk - k;
        if (view.pick && d <= 3 && mod()->select) { UI_DID("pick"); mod()->select(mk); }
        else { mk = (int16_t)k; UI_DID("marker"); }
      }
      break;
    }
  }
}

static bool measures(void) { return gv_api_live(); }   // api->live; api->sweep sweeps by itself
const screen_t screen_module = { "module", enter, draw, event, "module", NULL, NULL, measures };

#ifdef UI_COVERAGE
uint32_t module_cov_state(void) { build(); return view_hash() ^ (uint32_t)mk << 16; }   // what the module shows, too
#endif
