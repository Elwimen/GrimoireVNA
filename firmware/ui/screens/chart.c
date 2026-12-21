/* GrimoireVNA: the charts, SWR, return loss, R and X, with two markers (T078). GPL v3 or later. */
// FR-030, FR-031, Story 4, contracts/ui-screens.md "Chart", the design canvas's Chart board. The
// band Antenna Check last showed (settings.last_band, or the custom range), swept as it sweeps it:
// half a band beside it on each side. Each completed sweep is drawn:
//   - SWR against Settings' reference (1 to 3, 5 or 10, the smallest that holds the sweep's lowest
//     part), return loss (0 to 40 or 60 dB), or R and X (R gold, X amber; a scale that holds both);
//   - the band shaded; M1 (gold) and M2 (dashed); under the chart the sweep's edges and centre;
//   - a row per marker: its frequency, SWR, impedance and return loss, read from the same point.
// Jog: a turn moves the selected marker by a point; a push shows the next chart, and after the
// last, KEYS: the frame on the key bar (the contract's rule), whose walk ends on the help mark; a
// long push leaves the key bar, or the screen. Touch: a tap on the chart puts the selected
// marker there; CHART the next chart; MARKER the other marker; BACK.
// The Smith chart, the landscape view and compare join with T079, T080 and T081.
#include <string.h>
#include <math.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "settings.h"
#include "bands.h"
#include "antenna.h"
#include "screen.h"
#include "screens.h"

enum { C_SWR, C_RL, C_RX, C_N };
enum { K_BACK, K_CHART, K_MARKER, K_N };
#define DEFAULT_BAND 5                       // 20m, as Antenna Check
#define CHT_X   7
#define CHT_Y   (SCR_STATUS_H + 22)
#define CHT_W   (SCR_W - 14)
#define CHT_H   250
#define ROWS_Y (CHT_Y + CHT_H + 20)
#define ROW_H  24

static uint8_t kind, msel, key_sel;
static bool keys_on, keys_place;            // the frame on the key bar; the push cycle at KEYS (as Antenna Check)
static int16_t mk[2];                        // the markers' points
static int band;
static freq_t lo, hi, s_lo, s_hi;

static const uint16_t kind_title[C_N] = { T_CHART_SWR, T_CHART_RL, T_CHART_RX };
static const char *const kind_short[C_N] = { "SWR", "RL", "R+jX" };

static int region(void) { return settings.itu_region; }

static void range(void) {
  int b = settings.last_band;
  if (b == BAND_CUSTOM && settings.custom_hi > settings.custom_lo) { band = -1; lo = settings.custom_lo; hi = settings.custom_hi; }
  else { band = b < BAND_COUNT ? b : DEFAULT_BAND; lo = band_lo(band, region()); hi = band_hi(band, region()); }
  freq_t m = (hi - lo) / 2;
  s_lo = lo > FREQUENCY_MIN + m ? lo - m : FREQUENCY_MIN;
  s_hi = hi + m < FREQUENCY_MAX ? hi + m : FREQUENCY_MAX;
  measure_set_range(s_lo, s_hi, MEASURE_POINTS_MAX);
}

static measure_cal_t cal_now(void) { return measure_cal_covers(s_lo, s_hi) ? measure_cal_state() : MEASURE_CAL_NONE; }
static bool have(void) { return measure_fresh() && measure_freq(0) == s_lo && measure_points() > 1; }

// A point's readings
typedef struct { float swr, rl, r, x; } reading_t;
static reading_t read_at(int i) {
  float re, im;
  measure_s11(i, &re, &im);
  reading_t v;
  v.swr = antenna_swr(re, im, screens_z0());
  float g = v.swr >= ANT_SWR_OPEN ? 1.0f : (v.swr - 1) / (v.swr + 1);
  v.rl = g > 1e-5f ? -20.0f * log10f(g) : 99.0f;
  float dr = 1 - re, l = dr * dr + im * im;
  v.r = l > 1e-9f ? 50 * (1 - re * re - im * im) / l : 1e6f;
  v.x = l > 1e-9f ? 50 * 2 * im / l : 0;
  return v;
}

static const scr_keys_t *keys(void) {
  static scr_keys_t k;
  k = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 10, 0, KEY_NORMAL }, { kind_short[kind], text(T_KEY_CHART), 12, 0, KEY_MAIN },
                      { msel ? "M2" : "M1", text(T_KEY_MARKER), 12, 0, KEY_NORMAL } }, K_N };
  return &k;
}

static void enter(void) {
  if (screen_returning()) return;            // back from help: as it was
  range();
  kind = C_SWR; msel = 0; keys_on = keys_place = false; key_sel = K_CHART;
  mk[0] = MEASURE_POINTS_MAX * 2 / 5; mk[1] = MEASURE_POINTS_MAX * 3 / 5;
}

static void back(void) { UI_DID("back"); screen_back(); }
static void next_chart(void) { kind = (uint8_t)((kind + 1) % C_N); UI_DID("chart"); }
static void other_marker(void) { msel ^= 1; UI_DID("marker"); }
static void move_marker(int d) {
  int n = measure_points(), i = mk[msel] + d;
  mk[msel] = (int16_t)(i < 0 ? 0 : i >= n ? n - 1 : i);
  UI_DID("move");
}

static void press(int k) {
  switch (k) {
    case K_BACK:   back(); break;
    case K_CHART:  next_chart(); break;
    case K_MARKER: other_marker(); break;
    case K_N:      screens_help(); break;
  }
}

static const char *mhz(freq_t f) {
  char s[16];
  plot_printf(s, sizeof s, "%u.%03u", (unsigned)(f / 1000000u), (unsigned)(f / 1000u % 1000u));
  return gfx_strdup(s);
}

// A scale for the chart: bottom, top, the grid's labels
static void scale(int n, float *ymin, float *ymax) {
  float lo_v = 1e9f, hi_v = -1e9f;
  for (int i = 0; i < n; i++) {
    reading_t v = read_at(i);
    float a = kind == C_SWR ? v.swr : kind == C_RL ? v.rl : v.r, b = kind == C_RX ? v.x : a;
    if (a < lo_v) lo_v = a;
    if (b < lo_v) lo_v = b;
    if (a > hi_v) hi_v = a;
    if (b > hi_v) hi_v = b;
  }
  if (kind == C_SWR) { *ymin = 1; *ymax = lo_v < 3 ? 3 : lo_v < 5 ? 5 : 10; return; }
  if (kind == C_RL)  { *ymin = 0; *ymax = hi_v <= 40 ? 40 : 60; return; }
  // R and X: steps of 10, 20, 50, 100 ... so that four grid steps hold both, R clamped at 1000
  if (hi_v > 1000) hi_v = 1000;
  if (lo_v < -1000) lo_v = -1000;
  if (lo_v > 0) lo_v = 0;
  static const float steps[] = { 10, 20, 50, 100, 200, 500 };
  float st = 500;
  for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; i++) if ((ceilf(hi_v / steps[i]) - floorf(lo_v / steps[i])) <= 4) { st = steps[i]; break; }
  *ymin = floorf(lo_v / st) * st; *ymax = *ymin + 4 * st;
}

static int px_of(int i, int n) { return n > 1 ? i * (CHT_W - 1) / (n - 1) : 0; }
static int band_px(freq_t f) {
  if (f <= s_lo) return 0;
  if (f >= s_hi) return CHT_W - 1;
  return (int)((uint64_t)(f - s_lo) * (uint64_t)(CHT_W - 1) / (s_hi - s_lo));
}

// What the screen shows besides the sweep; a new sweep (REDRAW_PLOT) draws it again too
typedef struct { uint8_t kind, msel, keys_on, key_sel, cal, ok; int16_t mk0, mk1, vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  shown_t v;
  memset(&v, 0, sizeof v);
  v.kind = kind; v.msel = msel; v.keys_on = keys_on; v.key_sel = key_sel; v.cal = (uint8_t)cal_now(); v.ok = have();
  v.mk0 = mk[0]; v.mk1 = mk[1]; v.vbat = (int16_t)screens_vbat();
  if (!fresh && !(v.ok && (redraw & REDRAW_PLOT)) && !(redraw & (REDRAW_CLRSCR | REDRAW_AREA)) && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  const font_t *m10 = font(F_MONO_10), *m13 = font(F_MONO_13), *m11b = font(F_MONO_11B);
  char s[40];
  bool ok = have();
  int n = ok ? measure_points() : 0;
  measure_cal_t cal = cal_now();
  gfx_begin(theme->bg);
  scr_status_t st = { text((text_id_t)kind_title[kind]), true, text((text_id_t)band_name(band)), (int8_t)cal,
                      screens_cal_text(cal), (int16_t)screens_vbat() };
  scr_status(&st);

  // The legend: LIVE, and the scale's name on the right
  int ly = SCR_STATUS_H + 6;
  gfx_hline(CHT_X, ly + m10->height / 2, 14, 2, theme->accent);
  gfx_text(CHT_X + 18, ly, m10, theme->text_dim, GFX_LEFT, text(T_CHART_LIVE));
  if (kind == C_RX) {
    gfx_hline(CHT_X + 70, ly + m10->height / 2, 14, 2, theme->accent_deep);
    gfx_text(CHT_X + 88, ly, m10, theme->text_dim, GFX_LEFT, "X");
  }
  gfx_text(CHT_X + CHT_W, ly, m10, theme->text_dim, GFX_RIGHT, kind == C_SWR ? "SWR" : kind == C_RL ? "RL dB" : "R, X \xCE\xA9");

  // The chart
  float ymin = 1, ymax = 3;
  if (ok) scale(n, &ymin, &ymax);
  else if (kind == C_RL) { ymin = 0; ymax = 40; }
  else if (kind == C_RX) { ymin = -40; ymax = 120; }
  const char *labs[5];                      // in the frame's text pool, so no RAM is kept for them
  for (int g = 0; g < 5; g++) {
    float v = ymin + (ymax - ymin) * g / 4;
    if (kind == C_SWR) plot_printf(s, sizeof s, "%d.%d", (int)v, (int)(v * 10 + 0.5f) % 10);
    else plot_printf(s, sizeof s, "%d", (int)(v + (v < 0 ? -0.5f : 0.5f)));
    labs[g] = gfx_strdup(s);
  }
  scr_chart_t c = { CHT_X, CHT_Y, CHT_W, CHT_H, ymin, ymax, 4, labs, (int16_t)band_px(lo), (int16_t)band_px(hi) };
  scr_chart_frame(&c);
  if (ok) {
    for (int pass = 0; pass < (kind == C_RX ? 2 : 1); pass++) {
      int k = 0;
      for (int i = 0; i < n && k < SCREENS_TRACE; i += (n + SCREENS_TRACE - 1) / SCREENS_TRACE) {
        reading_t v = read_at(i);
        screens_trace[k++] = kind == C_SWR ? (v.swr < 99 ? v.swr : 99) : kind == C_RL ? v.rl : pass ? v.x : v.r;
      }
      scr_chart_trace(&c, screens_trace, k, pass ? theme->accent_deep : theme->accent, 2);
    }
    scr_chart_marker(&c, px_of(mk[1] < n ? mk[1] : n - 1, n), "M2", false);
    scr_chart_marker(&c, px_of(mk[0] < n ? mk[0] : n - 1, n), "M1", true);
  }
  int fy = CHT_Y + CHT_H + 3;
  gfx_text(CHT_X, fy, m10, theme->text_dim, GFX_LEFT, mhz(s_lo));
  gfx_text(CHT_X + CHT_W / 2, fy, m10, theme->text_dim, GFX_CENTER, mhz(s_lo + (s_hi - s_lo) / 2));
  plot_printf(s, sizeof s, "%s MHz", mhz(s_hi));
  gfx_text(CHT_X + CHT_W, fy, m10, theme->text_dim, GFX_RIGHT, gfx_strdup(s));

  // The markers' rows
  for (int m = 0; m < 2; m++) {
    int y = ROWS_Y + m * ROW_H;
    gfx_frame(CHT_X - 1, y, CHT_W + 2, ROW_H + 1, 1, theme->line);
    gfx_rect(CHT_X + 3, y + 5, 22, ROW_H - 9, m ? theme->text : theme->accent);
    gfx_text(CHT_X + 14, gfx_text_mid(m11b, y + 5, ROW_H - 9), m11b, theme->on_accent, GFX_CENTER, m ? "M2" : "M1");
    if (m == msel) gfx_frame(CHT_X + 1, y + 3, 26, ROW_H - 5, 1, theme->text);
    if (!ok) { gfx_text(CHT_X + 34, gfx_text_mid(m13, y, ROW_H), m13, theme->text_dim, GFX_LEFT, text(T_READOUT_WAIT)); continue; }
    int i = mk[m] < n ? mk[m] : n - 1;
    reading_t v = read_at(i);
    int ty = gfx_text_mid(m13, y, ROW_H);
    gfx_text(CHT_X + 34, ty, m13, theme->text, GFX_LEFT, mhz(measure_freq(i)));
    if (v.swr < 99.99f) plot_printf(s, sizeof s, "%d.%02d", (int)v.swr, (int)(v.swr * 100 + 0.5f) % 100);
    else plot_printf(s, sizeof s, ">99");
    gfx_text(CHT_X + 112, ty, m13, theme->text, GFX_LEFT, gfx_strdup(s));
    int r = (int)(v.r + 0.5f), x = (int)(v.x < 0 ? -v.x + 0.5f : v.x + 0.5f);
    if (r > 9999) r = 9999;
    if (x > 9999) x = 9999;
    plot_printf(s, sizeof s, "%d%sj%d\xCE\xA9", r, v.x < 0 ? "\xE2\x88\x92" : "+", x);
    gfx_text(CHT_X + 160, gfx_text_baseline(m13, ty, m10), m10, theme->text, GFX_LEFT, gfx_strdup(s));
    plot_printf(s, sizeof s, "%d.%ddB", (int)v.rl, (int)(v.rl * 10) % 10);
    gfx_text(CHT_X + CHT_W - 4, gfx_text_baseline(m13, ty, m10), m10, theme->text_dim, GFX_RIGHT, gfx_strdup(s));
  }

  scr_keys(keys());
  if (keys_on) scr_jog_frame(keys(), key_sel);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN:
      if (keys_on) key_sel = (uint8_t)((key_sel + K_N + 1 + ev->dir) % (K_N + 1));   // K_N: the help mark
      else move_marker(ev->dir);
      break;
    case INPUT_PUSH:
      if (keys_on) { press(key_sel); break; }
      if (keys_place) { keys_place = false; next_chart(); break; }       // back from KEYS: the cycle starts again
      if (kind == C_N - 1) { keys_on = keys_place = true; key_sel = K_CHART; break; }   // after the last chart: KEYS
      next_chart();
      break;
    case INPUT_BACK:
      if (keys_on) { keys_on = false; break; }
      back();
      break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      if (k >= 0) { keys_on = false; press(k); break; }
      if (ev->x >= CHT_X && ev->x < CHT_X + CHT_W && ev->y >= CHT_Y && ev->y < CHT_Y + CHT_H) {
        int n = measure_points();
        mk[msel] = (int16_t)(n > 1 ? ((ev->x - CHT_X) * (n - 1) + (CHT_W - 1) / 2) / (CHT_W - 1) : 0);
        UI_DID("move");                      // placed: the marker moved
      } else if (ev->y >= ROWS_Y && ev->y < ROWS_Y + 2 * ROW_H) {
        msel = (uint8_t)((ev->y - ROWS_Y) / ROW_H);   // a marker's row: that marker
        UI_DID("marker");
      }
      break;
    }
  }
}

#ifdef UI_COVERAGE
uint32_t chart_cov_state(void) { return kind | (uint32_t)msel << 2 | (uint32_t)keys_on << 3 | (uint32_t)key_sel << 4; }
// For the simulator's checks: marker m's point, frequency and reading
void chart_cov_marker(int m, int *i, uint32_t *f, float *swr, float *r, float *x) {
  int n = measure_points(), k = mk[m] < n ? mk[m] : n - 1;
  reading_t v = read_at(k);
  *i = k; *f = measure_freq(k); *swr = v.swr; *r = v.r; *x = v.x;
}
#endif

const screen_t screen_chart = { "chart", enter, draw, event, T_HELP_CHART };
