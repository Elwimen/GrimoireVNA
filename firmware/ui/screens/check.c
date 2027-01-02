/* GrimoireVNA: Antenna Check (T058), on DipStick's band stepping (dt_ui.c dt_band_step_target, dt_select_band). GPL v3 or later. See CREDITS.md. */
// FR-010, contracts/ui-screens.md, the design canvas's Antenna Check board. One band is swept with
// half a band beside it on each side (DipStick's view), and analysis/antenna.c reads the sweep:
//   - the target and its MODE (FR-012, the band plan of the region in Settings);
//   - the SWR at the target in the 72 px digits, rated, or marked uncalibrated (no verdict, FR-007);
//   - the impedance at the target; the SWR across the view, the band shaded, the target and the
//     best point marked;
//   - BEST and where, the 2:1 width, the SWR at both band edges;
//   - the hint: resonant, or shorten / lengthen with how far the best point is, in kHz.
// Jog: a turn moves the target by 1/50 of the band, and past either end of the band steps to the
// next band (owner, 2026-12-20); a push steps the MODE, and after the last one, KEYS: a frame on
// the key bar, where a turn walks the keys and the help mark, a push presses one and a long push leaves; else a
// long push goes back to the menu. Touch: the keys; a tap on the target types one (keypad; a
// frequency in no band opens a custom range around it, Story 2 scenario 3); a tap on MODE steps it.
// BAND opens the band list (band_list.c), or with a saved curve shown reads CLEAR and takes it
// away. SAVE keeps the result on the card (storage/results.c) and opens Saved Results on it.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "settings.h"
#include "antenna.h"
#include "bands.h"
#include "results.h"
#include "screen.h"
#include "screens.h"
#include "flyout.h"

#define DEFAULT_BAND  5                     // 20m
#define TARGET_Y      (SCR_STATUS_H + 8)
#define CHART_H       96
#define TRACE_N       101                   // points drawn: every other one of the 201 swept

static int band;                            // index, or -1: the custom range
static int mode;                            // BAND_MODE_*
static freq_t target, lo, hi, s_lo, s_hi;   // the target, the band's edges, the sweep's
static bool keys_on, keys_place;            // the frame on the key bar; the push cycle at KEYS
static uint8_t key_sel;
static antenna_result_t res;
static bool have;
// A saved result's curve under the live one (Saved Results' COMPARE), while on its band
static struct { bool on; uint8_t band, n; freq_t lo, hi; uint32_t saved_at; uint16_t curve[RESULT_CURVE]; } cmp;
static uint8_t band_at_enter;               // settings.last_band when the screen opened: saved on leaving if it changed

static int region(void) { return settings.itu_region; }

//------------------------------------------------------------------------------
// The band and the sweep
//------------------------------------------------------------------------------
static void sweep_band(void) {
  band_sweep_edges(lo, hi, FREQUENCY_MIN, FREQUENCY_MAX, &s_lo, &s_hi);   // half a band each side
  measure_set_range(s_lo, s_hi, MEASURE_POINTS_MAX);
  have = false;
}

static void select_band(int b) {
  band = b;
  if (b >= 0) { lo = band_lo(b, region()); hi = band_hi(b, region()); }
  else { lo = settings.custom_lo; hi = settings.custom_hi; }
  if (b < 0 || !band_target(b, region(), mode)) mode = BAND_MODE_BAND;
  target = b >= 0 ? band_target(b, region(), mode) : lo + (hi - lo) / 2;
  settings.last_band = (uint8_t)(b >= 0 ? b : BAND_CUSTOM);
  if (cmp.on && cmp.band != settings.last_band) cmp.on = false;   // another band: the saved curve goes
  sweep_band();
}

// The next band up or down by frequency (DipStick's chains: the amateur bands, LoRa, the other
// services), or -1 at the end of the chain or from the custom range
static int band_step_target(int dir) {
  if (band < 0) return -1;
  int g = band_group(band);
  int first = g <= BAND_GROUP_VHF_UHF ? band_group_first(BAND_GROUP_HF) : band_group_first(g);
  int end = g <= BAND_GROUP_VHF_UHF ? band_group_first(BAND_GROUP_VHF_UHF) + band_group_count(BAND_GROUP_VHF_UHF)
                                    : band_group_first(g) + band_group_count(g);
  freq_t cur = band_lo(band, region());
  int best = -1;
  for (int b = first; b < end; b++) {
    freq_t f = band_lo(b, region());
    if (dir > 0 ? f <= cur : f >= cur) continue;
    if (best >= 0 && (dir > 0 ? f >= band_lo(best, region()) : f <= band_lo(best, region()))) continue;
    best = b;
  }
  return best;
}

static bool step_band(int dir) {
  int b = band_step_target(dir);
  if (b < 0) return false;
  select_band(b);
  UI_DID(dir > 0 ? "band.next" : "band.prev");
  return true;
}

static void enter(void) {
  int b = settings.last_band;
  mode = BAND_MODE_BAND;
  keys_on = keys_place = false;
  band_at_enter = (uint8_t)b;
  if (b == BAND_CUSTOM && settings.custom_hi > settings.custom_lo) select_band(-1);
  else select_band(b < BAND_COUNT ? b : DEFAULT_BAND);
}

//------------------------------------------------------------------------------
// The keys
//------------------------------------------------------------------------------
enum { K_MENU, K_PREV, K_BAND, K_NEXT, K_ACTION, K_N };

static measure_cal_t cal_now(void) {
  return measure_cal_covers(s_lo, s_hi) ? measure_cal_state() : MEASURE_CAL_NONE;
}

static bool can_save(void);
static int save(uint32_t *seq);

static const scr_keys_t *keys(void) {
  bool uncal = cal_now() == MEASURE_CAL_NONE;
  screens_keys = (scr_keys_t){ { { text(T_KEY_MENU), NULL, 0, 62, KEY_NORMAL },
                      { text(T_KEY_LEFT), NULL, 0, 36, band_step_target(-1) >= 0 ? KEY_NORMAL : KEY_OFF },
                      { cmp.on ? text(T_KEY_CLEAR) : text((text_id_t)band_name(band)), cmp.on ? text(T_SAVED_CURVE) : text(T_KEY_BAND), 1, 0, KEY_NORMAL },
                      { text(T_KEY_RIGHT), NULL, 0, 36, band_step_target(+1) >= 0 ? KEY_NORMAL : KEY_OFF },
                      { text(uncal ? T_KEY_CAL : T_KEY_SAVE), NULL, 0, 62, uncal || can_save() ? KEY_MAIN : KEY_OFF } },
                    K_N };
  return &screens_keys;
}

// Back to the menu; the band kept for the next time (Settings.last_band), saved if it changed
static void leave(void) {
  UI_DID("menu");
  if (settings.last_band != band_at_enter) config_save();
  screen_back();
}

static bool key_usable(int i) { return i == K_N || keys()->key[i].kind != KEY_OFF; }   // K_N: the help mark

static void cal(void) {
  UI_DID("cal");
  screen_open(&screen_calibrate);
}

static void press(int k) {
  switch (k) {
    case K_MENU:   leave(); break;
    case K_PREV:   step_band(-1); break;
    case K_NEXT:   step_band(+1); break;
    case K_BAND:   if (cmp.on) { UI_DID("clear"); cmp.on = false; } else { UI_DID("bands"); screen_open(&screen_bands); } break;
    case K_ACTION: if (cal_now() == MEASURE_CAL_NONE) cal(); else if (can_save()) {
                     uint32_t seq;
                     int rc = save(&seq);          // the result is off the stack before the next screen reads the card
                     saved_open(rc, seq);
                   }
                   break;
    case K_N:      screens_help(); return;
  }
  // a key that went off (the end of the bands) does not keep the frame
  if (keys_on && !key_usable(key_sel)) keys_on = false;
}

static void keys_move(int d) {
  for (int i = 0; i <= K_N; i++) {           // the keys, then the help mark
    key_sel = (uint8_t)((key_sel + K_N + 1 + d) % (K_N + 1));
    if (key_usable(key_sel)) return;
  }
}

//------------------------------------------------------------------------------
// The target and MODE
//------------------------------------------------------------------------------
static void move_target(int d) {
  freq_t step = (hi - lo) / 50 ? (hi - lo) / 50 : 1;
  UI_DID("target");
  if (d > 0) {
    if (target + step > hi) { if (step_band(+1)) target = lo; return; }   // past the top: the next band
    target += step;
  } else {
    if (target < lo + step) { if (step_band(-1)) target = hi; return; }   // past the bottom: the one below
    target -= step;
  }
}

static void next_mode(void) {
  if (band < 0) { mode = BAND_MODE_BAND; return; }
  mode = band_mode_next(band, region(), mode, +1);
  target = band_target(band, region(), mode);
  UI_DID("mode");
}

// The jog's push: the next MODE; after the last, the key bar (KEYS); from there, BAND again
static void push(void) {
  if (keys_on) { press(key_sel); return; }
  if (keys_place) { keys_place = false; mode = BAND_MODE_BAND; target = band >= 0 ? band_target(band, region(), mode) : lo + (hi - lo) / 2; UI_DID("mode"); return; }
  if (band < 0 || band_mode_next(band, region(), mode, +1) == BAND_MODE_BAND) {
    keys_on = keys_place = true;
    key_sel = K_N - 1;
    if (!key_usable(key_sel)) keys_move(+1);
    return;
  }
  next_mode();
}

static void typed(freq_t f) {
  int b = band_at(f, region());
  if (b >= 0 && b == band) { target = f; return; }
  if (b < 0) {                               // in no band: a custom range around it
    freq_t m = f / 40 > 25000 ? f / 40 : 25000;
    settings.custom_lo = f > FREQUENCY_MIN + m ? f - m : FREQUENCY_MIN;
    settings.custom_hi = f + m < FREQUENCY_MAX ? f + m : FREQUENCY_MAX;
  }
  mode = BAND_MODE_BAND;
  select_band(b);
  target = f;
}

static void type_target(void) {
  UI_DID("target");
  keypad_open(T_KEYPAD_TITLE, target, T_KEYPAD_CUSTOM_NOTE, typed);
}

//------------------------------------------------------------------------------
// Drawing
//------------------------------------------------------------------------------
static measure_cal_t shown_cal;
#define trace_v screens_trace                // a trace's SWR values, on their way to the chart (shared, screens.c)
_Static_assert(TRACE_N <= SCREENS_TRACE, "the trace fits the shared buffer");
_Static_assert(TRACE_N >= RESULT_CURVE, "a saved curve fits the trace buffer");

static void analyse(void) {
  static const antenna_sweep_t sw = { 0, measure_freq, measure_s11, 0 };
  antenna_sweep_t s = sw;
  s.points = measure_points();
  s.z0 = screens_z0();                      // Settings' reference
  shown_cal = cal_now();
  antenna_analyze(&s, target, lo, hi, shown_cal, &res);
  have = true;
}

static const char *fmt_mhz(freq_t f) {     // to the nearest kHz
  char s[16];
  f = f < FREQUENCY_MAX - 500 ? f + 500 : f;
  plot_printf(s, sizeof s, "%u.%03u", (unsigned)(f / 1000000u), (unsigned)(f / 1000u % 1000u));
  return gfx_strdup(s);
}
static const char *fmt_swr(float v) {
  char s[16];
  if (!(v < 99.99f)) return gfx_strdup(">99");
  int c = (int)(v * 100 + 0.5f);
  plot_printf(s, sizeof s, "%d.%02d", c / 100, c % 100);
  return gfx_strdup(s);
}
static const char *fmt_z(float r, float x) {
  char s[32];
  int rr = (int)(r * 10 + 0.5f), xx = (int)((x < 0 ? -x : x) * 10 + 0.5f);
  if (rr > 99999) rr = 99999;
  if (xx > 99999) xx = 99999;
  plot_printf(s, sizeof s, "%d.%d %s j%d.%d \xCE\xA9", rr / 10, rr % 10, x < 0 ? "\xE2\x88\x92" : "+", xx / 10, xx % 10);
  return gfx_strdup(s);
}

// One cell of the 2 x 2 figures: a label, a value and its unit
static void cell(int x, int y, int w, int h, text_id_t label, const char *value, const char *unit) {
  const font_t *lf = font(F_MONO_10), *vf = font(F_MONO_13);
  gfx_rect(x, y, w, h, theme->bg);
  int ly, vy;
  gfx_text_mid2(lf, vf, 6, y, h, &ly, &vy);
  gfx_text(x + 6, ly, lf, theme->text_dim, GFX_LEFT, text(label));
  gfx_text(x + 6, vy, vf, theme->text, GFX_LEFT, value);
  if (unit) gfx_text(x + 6 + gfx_text_width(vf, value) + 4, gfx_text_baseline(vf, vy, lf), lf, theme->text_dim, GFX_LEFT, unit);
}

static int px_of(const scr_chart_t *c, freq_t f) {
  if (f <= s_lo) return 0;
  if (f >= s_hi) return c->w - 1;
  return (int)((uint64_t)(f - s_lo) * (uint64_t)(c->w - 1) / (s_hi - s_lo));
}

typedef struct {
  antenna_result_t res;
  freq_t target;
  int16_t band, vbat;
  uint8_t mode, keys_on, key_sel, cal, have, cmp;
} shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  if (measure_fresh() && measure_freq(0) == s_lo && (!have || (redraw & REDRAW_PLOT) || res.target != target)) analyse();
  shown_t v;
  memset(&v, 0, sizeof v);
  if (have) v.res = res;
  v.target = target; v.band = (int16_t)band; v.vbat = (int16_t)screens_vbat();
  v.mode = (uint8_t)mode; v.keys_on = keys_on; v.key_sel = key_sel; v.cal = (uint8_t)cal_now(); v.have = have; v.cmp = cmp.on;
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;

  bool uncal = v.cal == MEASURE_CAL_NONE, open = have && (res.flags & ANT_OPEN);
  const char *wait = text(T_READOUT_WAIT);
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_CHECK_TITLE), true, text((text_id_t)band_name(band)), (int8_t)v.cal,
                      screens_cal_text(v.cal), v.vbat };
  scr_status(&st);

  // TARGET, and the MODE tag on the right
  const font_t *hf = font(F_MONO_11B), *vf = font(F_MONO_13);
  int y = TARGET_Y;
  gfx_text(8, y, hf, theme->accent_deep, GFX_LEFT, text(T_CHECK_TARGET));
  char s[40];
  plot_printf(s, sizeof s, "%s MHz", fmt_mhz(target));
  gfx_text(80, gfx_text_baseline(hf, y, vf), vf, theme->text, GFX_LEFT, gfx_strdup(s));
  const char *m = text((text_id_t)(band >= 0 ? band_mode_name(mode) : T_CHECK_CUSTOM));
  int mw = gfx_text_width(hf, m) + 10;
  gfx_rect(SCR_W - 8 - mw, y - 2, mw, hf->height + 4, theme->accent);
  gfx_text(SCR_W - 8 - mw / 2, gfx_text_mid(hf, y - 2, hf->height + 4), hf, theme->on_accent, GFX_CENTER, m);
  y += 20;

  // The SWR at the target, rated or marked
  int rating = have && !uncal && !open && !(res.flags & ANT_FLAT) ? res.rating : 0;   // no dip, no rating (DipStick's)
  scr_big_t big = { text(T_CHECK_SWR), have ? fmt_swr(res.swr_target) : wait, (int8_t)rating,
                    uncal ? text(T_CHECK_UNCALIBRATED) : rating ? text((text_id_t)(T_RATING_1 + rating - 1)) : NULL, uncal };
  y += scr_big(y, &big) + 4;

  // IMPEDANCE
  const font_t *lf = font(F_MONO_10);
  const char *il = text(T_CHECK_IMPEDANCE);
  int ix = 8 + gfx_text_width(lf, il) + 10;                 // the value after the label, however wide the font
  gfx_text(8, gfx_text_baseline(vf, y, lf), lf, theme->text_dim, GFX_LEFT, il);
  gfx_text(ix > 80 ? ix : 80, y, vf, theme->text, GFX_LEFT, have && !open ? fmt_z(res.r_target, res.x_target) : wait);
  bool harmonic = measure_harmonic_from() < measure_points() && target >= measure_freq(measure_harmonic_from());
  y += vf->height + 6;

  // The SWR across the view: the band shaded, the target and the best point
  static const char *const lab[5] = { "1.0", "1.5", "2.0", "2.5", "3.0" };
  // The chart takes the height the figures and a two-line hint leave (at least CHART_H): with the
  // fallback fonts the big number is small, and the space goes to the chart (owner, 2026-12-21)
  int chart_h = SCR_KEYS_Y - 4 - y - 6 - (2 * 34 + 3) - 6 - (2 * font(F_TEXT_13B)->height + 12);
  if (chart_h < CHART_H) chart_h = CHART_H;
  scr_chart_t c = { 9, (int16_t)y, 302, (int16_t)chart_h, 1.0f, 3.0f, 4, lab, 0, 0 };
  c.band_x0 = (int16_t)px_of(&c, lo); c.band_x1 = (int16_t)px_of(&c, hi);
  scr_chart_frame(&c);
  if (cmp.on && cmp.lo == s_lo && cmp.hi == s_hi) {   // the saved curve, under the live one
    for (int i = 0; i < cmp.n; i++) trace_v[i] = cmp.curve[i] / 100.0f;   // the chart copies the points: one buffer does
    scr_chart_trace(&c, trace_v, cmp.n, theme->text_dim, 1);
  }
  if (have) {
    float *v_ = trace_v, z0 = screens_z0();
    int n = measure_points(), k = 0;
    for (int i = 0; i < n && k < TRACE_N; i += (n + TRACE_N - 1) / TRACE_N) {
      float re, im; measure_s11(i, &re, &im);
      float v = antenna_swr(re, im, z0);
      v_[k++] = v < 99.0f ? v : 99.0f;
    }
    scr_chart_trace(&c, v_, k, theme->accent, 2);
    gfx_vline(c.x + px_of(&c, target), c.y, c.h, 1, theme->text);
    if (harmonic)                          // FR-001: in the chart's empty top-left corner, where it always fits
      gfx_text(c.x + 4, c.y + 2, lf, theme->accent_deep, GFX_LEFT, text(T_READOUT_HARMONIC));
    if (!open) {
      float sb = res.swr_dip < 3.0f ? res.swr_dip : 3.0f;
      int by = c.y + c.h - 1 - (int)((sb - 1.0f) / 2.0f * (c.h - 1));
      gfx_rect(c.x + px_of(&c, res.f_dip) - 2, by - 2, 5, 5, theme->accent);
    }
  }
  y += chart_h + 6;

  // BEST, 2:1 WIDTH, LOW EDGE, HIGH EDGE
  int cw = (SCR_W - 16 - 1) / 2, ch = 34;
  gfx_rect(8, y, SCR_W - 16, 2 * ch + 3, theme->line);
  char at[24], w2[16];
  plot_printf(at, sizeof at, "at %s", fmt_mhz(res.f_dip));
  if (have && (res.flags & ANT_BW_VALID)) {
    freq_t bw = res.bw_hi - res.bw_lo;
    const char *more = (res.flags & (ANT_BW_EDGE_LO | ANT_BW_EDGE_HI)) ? "+" : "";
    if (bw < 10000000u) plot_printf(w2, sizeof w2, "%u%s", (unsigned)(bw / 1000u), more);
    else plot_printf(w2, sizeof w2, "%u.%u%s", (unsigned)(bw / 1000000u), (unsigned)(bw / 100000u % 10u), more);   // 10 MHz and up: MHz
  } else strcpy(w2, have ? "\xE2\x80\x93" : wait);
  cell(9, y + 1, cw, ch, T_CHECK_BEST, have && !open ? fmt_swr(res.swr_dip) : wait, have && !open ? gfx_strdup(at) : NULL);
  cell(9 + cw + 1, y + 1, cw, ch, T_CHECK_WIDTH, gfx_strdup(w2),
       have && (res.flags & ANT_BW_VALID) ? (res.bw_hi - res.bw_lo < 10000000u ? "kHz" : "MHz") : NULL);
  plot_printf(at, sizeof at, "at %s", fmt_mhz(lo));
  cell(9, y + ch + 2, cw, ch, T_CHECK_LOW_EDGE, have ? fmt_swr(res.swr_edge_lo) : wait, gfx_strdup(at));
  plot_printf(at, sizeof at, "at %s", fmt_mhz(hi));
  cell(9 + cw + 1, y + ch + 2, cw, ch, T_CHECK_HIGH_EDGE, have ? fmt_swr(res.swr_edge_hi) : wait, gfx_strdup(at));
  y += 2 * ch + 3 + 6;

  // The hint, or why there is none
  const char *hint = NULL;
  int dir = 0;
  if (uncal) hint = text(T_CHECK_NO_VERDICT);
  else if (open) hint = text(T_CHECK_OPEN);
  else if (have && (res.flags & ANT_FLAT)) hint = text(T_CHECK_FLAT);
  else if (have && res.swr_dip >= ANT_NO_MATCH) hint = text(T_CHECK_NO_MATCH);
  else if (have && res.hint == ANT_ON_TARGET) hint = text(T_CHECK_RESONANT);
  else if (have && (res.hint == ANT_SHORTEN || res.hint == ANT_LENGTHEN)) {
    dir = res.hint == ANT_SHORTEN ? -1 : 1;
    freq_t d = res.f_dip > target ? res.f_dip - target : target - res.f_dip;
    plot_printf(s, sizeof s, text(dir < 0 ? T_CHECK_SHORTEN : T_CHECK_LENGTHEN), (unsigned)((d + 500) / 1000));
    hint = gfx_strdup(s);
  }
  if (hint) {
    const font_t *tf = font(F_TEXT_13B);
    int tx = dir ? 32 : 14;
    // one line, or two when it is long (the no-verdict note); the box fits the text
    int lines = gfx_text_width(tf, hint) > SCR_W - 8 - tx - 6 ? 2 : 1;
    int bh = lines * tf->height + 12;
    if (bh > SCR_KEYS_Y - 4 - y) bh = SCR_KEYS_Y - 4 - y;
    gfx_rect(8, y, SCR_W - 16, bh, theme->surface);
    gfx_frame(8, y, SCR_W - 16, bh, 1, dir ? theme->accent_deep : theme->line_2);
    if (dir) {                                // a chevron: up to lengthen, down to shorten
      int cx = 20, cy = y + bh / 2;
      int16_t pts[6] = { (int16_t)(cx - 5), (int16_t)(cy + 3 * dir), (int16_t)cx, (int16_t)(cy - 2 * dir), (int16_t)(cx + 5), (int16_t)(cy + 3 * dir) };
      gfx_polyline(pts, 3, 2, theme->accent);
    }
    screens_wrap(tx, lines == 1 ? gfx_text_mid(tf, y, bh) : y + 6, SCR_W - 8 - tx - 6, tf, theme->text, hint);
  }

  scr_keys(keys());
  if (keys_on) scr_jog_frame(keys(), key_sel);   // the jog's frame on the key bar or the help mark
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

//------------------------------------------------------------------------------
// Input
//------------------------------------------------------------------------------
static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN:
      if (keys_on) keys_move(ev->dir);
      else move_target(ev->dir);
      break;
    case INPUT_PUSH: push(); break;
    case INPUT_BACK:
      if (keys_on) { keys_on = false; break; }
      leave();
      break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      if (k >= 0) { keys_on = false; press(k); break; }
      if (ev->y >= TARGET_Y - 4 && ev->y < TARGET_Y + 16) {
        if (ev->x >= SCR_W - 80) { if (band >= 0) next_mode(); }   // the MODE tag
        else type_target();
      }
      break;
    }
  }
}

// The MODE tag held: the band's modes (those that have a target in it)
FLYOUT_CODE static int mode_at(int i) { int m = BAND_MODE_BAND; while (i--) m = band_mode_next(band, region(), m, +1); return m; }
FLYOUT_CODE static void options(flyout_t *f, int x, int y) {
  if (x >= 0) f->id = band >= 0 && x >= SCR_W - 80 && y >= TARGET_Y - 4 && y < TARGET_Y + 16;
  if (!f->id) return;
  do {
    int m = mode_at(f->n);
    if (m == mode) f->sel = f->n;
    f->opt[f->n++] = text((text_id_t)band_mode_name(m));
  } while (f->n < BAND_MODES && mode_at(f->n) != BAND_MODE_BAND);
}
FLYOUT_CODE static void pick(int id, int i) {
  (void)id;
  keys_on = keys_place = false;
  mode = (uint8_t)mode_at(i);
  target = band_target(band, region(), mode);
  UI_DID("mode");
}

const screen_t screen_check = { "check", enter, draw, event, "check", options, pick, screen_always };

void check_forget(void) { have = false; target = 0; cmp.on = false; }

// SAVE: a calibrated sweep with something on the port
static bool can_save(void) { return have && !(res.flags & ANT_OPEN) && shown_cal != MEASURE_CAL_NONE; }

// The result as it stands, kept on the card; Saved Results says how that went
static __attribute__((noinline)) int save(uint32_t *seq) {
  result_t r;
  memset(&r, 0, sizeof r);
  r.band = settings.last_band;
  r.band_lo = lo; r.band_hi = hi; r.sweep_lo = s_lo; r.sweep_hi = s_hi;
  r.best_swr100 = res.swr_dip < 99.99f ? (uint16_t)(res.swr_dip * 100 + 0.5f) : 65535;
  r.f_best = res.f_dip;
  r.saved_at = get_fattime();
  int np = measure_points();
  r.curve_n = (uint8_t)(np < RESULT_CURVE ? np : RESULT_CURVE);
  for (int i = 0; i < r.curve_n; i++) {
    float re, im;
    measure_s11(i * (np - 1) / (r.curve_n - 1), &re, &im);
    float v = antenna_swr(re, im, screens_z0());
    if (v > 999.0f) v = 999.0f;
    r.curve[i] = v < 600.0f ? (uint16_t)(v * 100 + 0.5f) : 65535;
  }
  UI_DID("save");
  int rc = results_save(&r);
  *seq = r.seq;
  return rc;
}

// Saved Results' COMPARE: Antenna Check on the result's band, its curve under the live one
void check_compare(const result_t *r) {
  cmp.on = true; cmp.band = r->band; cmp.lo = r->sweep_lo; cmp.hi = r->sweep_hi; cmp.n = r->curve_n; cmp.saved_at = r->saved_at;
  memcpy(cmp.curve, r->curve, sizeof cmp.curve);
  settings.last_band = r->band;
  if (r->band >= BAND_COUNT) { settings.custom_lo = r->band_lo; settings.custom_hi = r->band_hi; }
}

const uint16_t *check_compare_curve(int *n, uint32_t *lo, uint32_t *hi, uint32_t *saved_at) {
  if (!cmp.on || cmp.band != settings.last_band) return NULL;
  *n = cmp.n; *lo = cmp.lo; *hi = cmp.hi; *saved_at = cmp.saved_at;
  return cmp.curve;
}

// Where Tune Mode starts (DipStick's): the best point of the last sweep when it found one inside
// the view, else the target; 0 before Antenna Check has been opened. A flat sweep has no best
// point worth tuning to (its lowest SWR is anywhere): the target then.
freq_t check_tune_start(void) {
  if (have && (res.flags & ANT_VALID) && !(res.flags & (ANT_OPEN | ANT_FLAT)) && res.f_dip >= s_lo && res.f_dip <= s_hi) return res.f_dip;
  return target;
}

#ifdef UI_COVERAGE
// For the simulator's coverage walk: the screen's place, without the target (every step of it
// would be a state of its own)
uint32_t check_cov_state(void) {
  return (uint32_t)(band + 1) | (uint32_t)mode << 8 | (uint32_t)keys_on << 12 | (uint32_t)keys_place << 13 | (uint32_t)key_sel << 16;
}
// For the simulator's checks: the last analysis's reading at the target (swr -1: none yet)
void check_cov_reading(float *swr, float *r, float *x) { *swr = have ? res.swr_target : -1; *r = res.r_target; *x = res.x_target; }
#endif
