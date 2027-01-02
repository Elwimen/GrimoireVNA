/* GrimoireVNA: the charts, SWR, return loss, R and X, Smith, with two markers (T078, T079). GPL v3 or later. */
// FR-030, FR-031, Story 4, contracts/ui-screens.md "Chart", the design canvas's Chart board. The
// range the measuring tools share (tool_range: 100 kHz to 900 MHz until the user sets it). Each
// completed sweep is drawn:
//   - SWR against Settings' reference (1 to 3, 5 or 9, the smallest that holds the sweep's lowest
//     part), return loss (0 to 40 or 60 dB), or R and X (R gold, X amber; a scale that holds both);
//   - the band shaded; M1 (gold) and M2 (dashed); under the chart the sweep's edges and centre;
//   - Smith (T079, Story 4 scenario 4): the reflection against Settings' reference on the unit
//     circle, with constant-R circles and X arcs, the 2:1 circle dashed, the trace thin and amber
//     outside it and thick and gold inside it, the markers as squares;
//   - a row per marker: its frequency, SWR, impedance and return loss, read from the same point.
// Jog: a turn moves the selected marker by a point; a push shows the next chart, and after the
// last, KEYS: the frame on the key bar (the contract's rule), whose walk ends on the help mark; a
// long push leaves the key bar, or the screen. Touch: a tap on the chart puts the selected
// marker there; CHART the next chart; MARKER the other marker; BACK.
//   - compare (T081, FR-032): the curve Saved Results' COMPARE put under Antenna Check's, while on its
//     band and span, drawn under the live one on SWR and return loss (it holds the SWR only),
//     thin and dim, with SAVED and when in the legend.
//   - the landscape view (T080, FR-021, the Chart landscape board): WIDE turns the panel and the
//     drawing to 480 x 320 (placeholder_landscape, gfx, input_set_landscape for the taps); the chart
//     the full width, the marker rows side by side; BACK there turns it back to portrait with the
//     markers kept. No help mark there (help is drawn in portrait).
#include <string.h>
#include <math.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "settings.h"
#include "bands.h"
#include "antenna.h"
#include "vna_math.h"
#include "placeholder.h"
#include "calsel.h"
#include "input.h"
#include "screen.h"
#include "screens.h"
#include "flyout.h"

// The size follows the orientation here (portrait, or the landscape view): read at run time
#undef SCR_W
#undef SCR_H
#undef SCR_KEYS_Y
#define SCR_W      gfx_width()
#define SCR_H      gfx_height()
#define SCR_KEYS_Y (SCR_H - SCR_KEYS_H)
#define LAND       (gfx_orientation() == GFX_LANDSCAPE)

enum { C_SWR, C_RL, C_RX, C_S21, C_PHASE, C_MULTI, C_SMITH, C_N };   // Smith last: it has no landscape view
enum { K_BACK, K_CHART, K_MARKER, K_SPAN, K_WIDE };  // WIDE in portrait only; then the help mark (KEYS' last place)
#define DEFAULT_BAND 5                       // 20m, as Antenna Check
#define CHT_X   7
#define CHT_Y   (SCR_STATUS_H + 22)
#define CHT_W   (SCR_W - 14)
#define ROWS_N  (LAND ? 1 : 2)               // the marker rows: stacked, or side by side in landscape
// Keys that hide (owner, 2026-12-22): the chart takes the whole height, its size fixed; the keys show over its
// bottom only for a moment after a tap or a push (KEYS_MS), or while the jog's frame is on them
// Since 2026-12-22 a setting: in landscape, portrait, both or neither, after a delay (Settings)
#define HIDING  (settings.keys_hide == SETTINGS_KEYS_BOTH || settings.keys_hide == (LAND ? SETTINGS_KEYS_LANDSCAPE : SETTINGS_KEYS_PORTRAIT))
#define ROWS_Y  (HIDING ? SCR_H - 4 - ROWS_N * ROW_H : SCR_KEYS_Y - (LAND ? 4 : 6) - ROWS_N * ROW_H)
#define KEYS_MS ((uint32_t)settings.keys_delay * 100u)
#define CHT_H   (ROWS_Y - 20 - CHT_Y)        // down to the marker rows over the keys
#define SM_R   (CHT_W - 6 < ROWS_Y - 8 - CHT_Y ? (CHT_W - 6) / 2 : (ROWS_Y - 8 - CHT_Y) / 2)   // the Smith chart: the unit circle's radius, in the chart's
#define SM_CX  (SCR_W / 2)                   // area and its frequency row (it has no frequency axis)
#define SM_CY  (CHT_Y + (ROWS_Y - 4 - CHT_Y) / 2)
#define ROW_H  24

static uint8_t kind, msel, key_sel;
static systime_t keys_at;                    // landscape: when the keys were last wanted
static bool keys_on, keys_place;            // the frame on the key bar; the push cycle at KEYS (as Antenna Check)
static int16_t mk[2];                        // the markers' points
static int band;
static freq_t lo, hi, s_lo, s_hi;
// The range (owner, 2026-12-22, as NanoVNA-D's stimulus): SPAN, or a tap on the frequency row,
// opens the Range list: START, STOP, CENTER and SPAN typed on the keypad (start keeps the stop, stop
// the start, center the span, span the center), and "around the band" in band widths around the
// band's middle (1: the band alone; 2: half a band each side, as Antenna Check sweeps it; 5; 10)
// Around the band is Antenna Check's last band (settings.last_band, or the custom range); it sets the shared
// range as typing does.
enum { Z_1, Z_2, Z_5, Z_10, Z_TYPED, Z_N };
static const uint8_t zoom_widths[Z_TYPED] = { 1, 2, 5, 10 };
static uint8_t zoom = Z_TYPED;
static bool range_changed;                  // the shared range is saved on leaving the list

void tool_range(freq_t *l, freq_t *h) {
  bool set = settings.range_hi > settings.range_lo;
  *l = set ? settings.range_lo : TOOL_RANGE_LO;
  *h = set ? settings.range_hi : TOOL_RANGE_HI;
}

// The Traces chart (owner, 2026-12-22, as NanoVNA-D's four traces): up to four quantities over one
// another, each on a scale of its own, in the setup list's rows. Told apart by colour and thickness.
enum { Q_DEFAULT, Q_OFF, Q_SWR, Q_RL, Q_R, Q_X, Q_S21, Q_PHASE, Q_N };
#define TRACES 4
#define TRACES_DEFAULT (Q_RL | Q_S21 << 4 | Q_SWR << 8 | Q_OFF << 12)
static const char *const q_name[Q_N] = { "", "", "SWR", "RL", "R", "X", "S21", "PHASE" };
static uint16_t traces(void) { return settings.chart_traces ? settings.chart_traces : TRACES_DEFAULT; }
static int trace_q(int t) { int q = traces() >> (4 * t) & 15; return q >= Q_OFF && q < Q_N ? q : Q_OFF; }
static gfx_color_t trace_color(int t) { return t == 0 ? theme->accent : t == 1 ? theme->text : t == 2 ? theme->accent_deep : theme->text_dim; }
static int trace_thick(int t) { return t < 2 ? 2 : 1; }

// The measuring bandwidth on the chart (as NanoVNA-D): narrower is slower and shows weaker signals.
// The chart's own: leaving it puts back the one every other screen measures with
static const uint16_t bws[] = { BANDWIDTH_4000, BANDWIDTH_1000, BANDWIDTH_333, BANDWIDTH_100, BANDWIDTH_30 };
#define BWS (int)(sizeof bws / sizeof bws[0])
static uint16_t bw_others;                   // the other screens' bandwidth, while the chart is open

static const uint16_t kind_title[C_N] = { T_CHART_SWR, T_CHART_RL, T_CHART_RX, T_CHART_S21, T_CHART_PHASE, T_CHART_TRACES, T_CHART_SMITH };
static const char *const kind_short[C_N] = { "SWR", "RL", "R+jX", "S21", "PHASE", "TRACES", "SMITH" };

static int region(void) { return settings.itu_region; }

static void range(void) {
  int b = settings.last_band;
  if (b == BAND_CUSTOM && settings.custom_hi > settings.custom_lo) { band = -1; lo = settings.custom_lo; hi = settings.custom_hi; }
  else { band = b < BAND_COUNT ? b : DEFAULT_BAND; lo = band_lo(band, region()); hi = band_hi(band, region()); }
  if (zoom < Z_TYPED) {                      // band widths around the band's middle, kept in the unit's range
    uint64_t half = (uint64_t)(hi - lo) * zoom_widths[zoom] / 2, mid = lo / 2 + hi / 2;
    s_lo = mid > FREQUENCY_MIN + half ? (freq_t)(mid - half) : FREQUENCY_MIN;
    s_hi = mid + half < FREQUENCY_MAX ? (freq_t)(mid + half) : FREQUENCY_MAX;
    if (s_lo != settings.range_lo || s_hi != settings.range_hi) { settings.range_lo = s_lo; settings.range_hi = s_hi; range_changed = true; }
  }
  // The band shaded only where it is a fair part of the chart
  if (hi <= s_lo || lo >= s_hi || (s_hi - s_lo) / 12 > hi - lo) lo = hi = 0;
  measure_set_range(s_lo, s_hi, MEASURE_POINTS_MAX);
}

static bool on_s21(void) { return kind == C_S21 || kind == C_PHASE; }
// S21 is corrected only by a calibration with a THRU
static measure_cal_t cal_now(void) {
  if (!measure_cal_covers(s_lo, s_hi) || (on_s21() && !(measure_cal_steps() & CAL_STEP_THRU))) return MEASURE_CAL_NONE;
  return measure_cal_state();
}
static bool have(void) { return measure_fresh() && measure_freq(0) == s_lo && measure_points() > 1; }

// A point's readings
typedef struct { float swr, rl, r, x, db, deg; } reading_t;
static reading_t read_at(int i) {
  float re, im;
  measure_s11(i, &re, &im);
  reading_t v;
  v.swr = antenna_swr(re, im, screens_z0());
  float g = v.swr >= ANT_SWR_OPEN ? 1.0f : (v.swr - 1) / (v.swr + 1);
  v.rl = g > 1e-5f ? -vna_log10f_x_10(g * g) : 99.0f;   // -20 log10 g, without libm's log10f
  float dr = 1 - re, l = dr * dr + im * im;
  v.r = l > 1e-9f ? fabsf(50 * (1 - re * re - im * im) / l) : 1e6f;   // |R|, as NanoVNA-D and antenna.c (|G| > 1 uncalibrated)
  v.x = l > 1e-9f ? 50 * 2 * im / l : 0;
  measure_s21(i, &re, &im);
  float p = re * re + im * im;
  v.db = p > 1e-12f ? vna_log10f_x_10(p) : -120;
  v.deg = vna_atan2f_deg(im, re);
  return v;
}

// A frequency, short: "350k", "3.5M", "2.6G" (the SPAN key's value)
static const char *short_hz(freq_t f) {
  char s[12];
  if (f >= 1000000000u) plot_printf(s, sizeof s, "%u.%uG", (unsigned)(f / 1000000000u), (unsigned)(f / 100000000u % 10));
  else if (f >= 10000000u) plot_printf(s, sizeof s, "%uM", (unsigned)(f / 1000000u));
  else if (f >= 1000000u) plot_printf(s, sizeof s, "%u.%uM", (unsigned)(f / 1000000u), (unsigned)(f / 100000u % 10));
  else plot_printf(s, sizeof s, "%uk", (unsigned)(f / 1000u));
  return gfx_strdup(s);
}
static const scr_keys_t *keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 9, 0, KEY_NORMAL }, { kind_short[kind], text(T_KEY_CHART), 12, 0, KEY_MAIN, true },
                      { msel ? "M2" : "M1", text(T_KEY_MARKER), 10, 0, KEY_NORMAL },
                      { short_hz(s_hi - s_lo), text(T_KEY_SPAN), 10, 0, KEY_NORMAL },
                      { text(T_KEY_WIDE), text(T_KEY_VIEW), 9, 0, kind == C_SMITH ? KEY_OFF : KEY_NORMAL } }, (uint8_t)(LAND ? 4 : 5) };
  return &screens_keys;
}
static int places(void) { return keys()->n + (LAND ? 0 : 1); }   // the keys, and in portrait the help mark
// The keys on the screen: always where they do not hide; else for KEYS_MS after they were wanted, or
// while the jog's frame is on them; under an open menu, and for KEYS_MS after it
static bool keys_shown(void) { if (flyout_shown()) keys_at = chVTGetSystemTimeX(); return !HIDING || keys_on || chVTGetSystemTimeX() - keys_at < MS2ST(KEYS_MS); }   // (ST2MS() runs over after 43 s)
static void want_keys(void) { keys_at = chVTGetSystemTimeX(); }
static int last_chart(void) { return LAND ? C_MULTI : C_SMITH; }   // the Smith chart is round: portrait only

// The landscape view on or off: the panel, the drawing and the taps turned; the markers kept
static void landscape(bool on) {
  UI_DID(on ? "landscape" : "portrait");
  if (on) { placeholder_landscape(true); gfx_set_orientation(GFX_LANDSCAPE); input_set_landscape(true); want_keys(); }
  else { gfx_set_orientation(GFX_PORTRAIT); input_set_landscape(false); placeholder_landscape(false); }
  keys_on = false; key_sel = K_CHART;
}

static void enter(void) {
  want_keys();                               // the keys shown as it opens (and back from help or the range)
  if (screen_returning()) return;            // back from help: as it was
  if (LAND) { gfx_set_orientation(GFX_PORTRAIT); input_set_landscape(false); placeholder_landscape(false); }   // always opens in portrait
  zoom = Z_TYPED;                            // the shared range, as it was left
  tool_range(&s_lo, &s_hi);
  bw_others = config._bandwidth;
  range();
  kind = C_SWR; msel = 0; keys_on = keys_place = false; key_sel = K_CHART;
  mk[0] = MEASURE_POINTS_MAX * 2 / 5; mk[1] = MEASURE_POINTS_MAX * 3 / 5;
}

static void back(void) {
  if (LAND) { landscape(false); return; }    // BACK in landscape: portrait again
  UI_DID("back");
  if (config._bandwidth != bw_others) set_bandwidth(bw_others);
  screen_back();
}
static void next_chart(void) { kind = (uint8_t)(kind >= last_chart() ? 0 : kind + 1); UI_DID("chart"); }

static void other_marker(void) { msel ^= 1; UI_DID("marker"); }
static void move_marker(int d) {
  int n = measure_points(), i = mk[msel] + d;
  mk[msel] = (int16_t)(i < 0 ? 0 : i >= n ? n - 1 : i);
  UI_DID("move");
}

// SPAN: the Range list (below)
static bool from_tool;
static void open_range(void) { UI_DID("range"); from_tool = false; screen_open(&screen_chart_range); }

static void press(int k) {
  switch (k) {
    case K_BACK:   back(); break;
    case K_CHART:  next_chart(); break;
    case K_MARKER: other_marker(); break;
    case K_SPAN:   open_range(); break;
    case K_WIDE:   if (LAND) screens_help(); else if (kind != C_SMITH) landscape(true); break;   // in landscape index 4 is past the keys
    default:       screens_help(); break;
  }
}

static const char *mhz(freq_t f) {
  char s[16];
  plot_printf(s, sizeof s, "%u.%03u", (unsigned)(f / 1000000u), (unsigned)(f / 1000u % 1000u));
  return gfx_strdup(s);
}

// One quantity of a reading, and the quantity a chart of one kind draws (R and X: q 0 and 1)
static float value(const reading_t *v, int q) {
  switch (q) {
    case Q_SWR:   return v->swr < 99 ? v->swr : 99;
    case Q_RL:    return v->rl;
    case Q_R:     return v->r;
    case Q_X:     return v->x;
    case Q_S21:   return v->db;
    default:      return v->deg;
  }
}
static int kind_q(int pass) {
  return kind == C_SWR ? Q_SWR : kind == C_RL ? Q_RL : kind == C_RX ? (pass ? Q_X : Q_R) : kind == C_S21 ? Q_S21 : kind == C_PHASE ? Q_PHASE : trace_q(pass);
}

// A quantity's trace into screens_trace: every step-th point; of S21's points between two drawn, the
// one furthest from the one before, so a narrow peak or notch is never left out
static int fill_trace(int n, int q) {
  int step = (n + SCREENS_TRACE - 1) / SCREENS_TRACE, k = 0;
  float last = 0;
  for (int i = 0; i < n && k < SCREENS_TRACE; i += step) {
    reading_t v = read_at(i);
    float a = value(&v, q);
    for (int j = i + 1; q == Q_S21 && i && j < i + step && j < n; j++) {
      reading_t w = read_at(j);
      if (fabsf(w.db - last) > fabsf(a - last)) a = w.db;
    }
    screens_trace[k++] = last = a;
  }
  return k;
}

// A scale for quantity q alone (S21, its phase, and each of the Traces): four steps
static void scale_q(int n, int q, float *ymin, float *ymax) {
  float lo_v = 1e9f, hi_v = -1e9f;
  for (int i = 0; i < n; i++) {
    reading_t v = read_at(i);
    float a = value(&v, q);
    if (a < lo_v) lo_v = a;
    if (a > hi_v) hi_v = a;
  }
  if (q == Q_PHASE) { *ymin = -180; *ymax = 180; return; }
  if (q == Q_SWR) { *ymin = 1; *ymax = lo_v < 3 ? 3 : lo_v < 5 ? 5 : 9; return; }
  if (q == Q_RL)  { *ymin = 0; *ymax = hi_v <= 40 ? 40 : 60; return; }
  if (hi_v > 1000) hi_v = 1000;
  if (lo_v < -1000) lo_v = -1000;
  if (q == Q_S21) {                          // from the 10 dB line over the highest point down
    float top = ceilf(hi_v / 10) * 10, st = 10;
    while (st < 30 && top - 4 * st > lo_v) st += st < 20 ? 10 : 5;
    *ymax = top; *ymin = top - 4 * st;
    return;
  }
  static const float steps[] = { 10, 20, 50, 100, 200, 500 };
  float st = 500;
  for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; i++) if ((ceilf(hi_v / steps[i]) - floorf(lo_v / steps[i])) <= 4) { st = steps[i]; break; }
  *ymin = floorf(lo_v / st) * st; *ymax = *ymin + 4 * st;
}

// A scale for the chart: bottom, top, the grid's labels
static void scale(int n, float *ymin, float *ymax) {
  if (kind >= C_S21) { scale_q(n, kind_q(0), ymin, ymax); return; }
  float lo_v = 1e9f, hi_v = -1e9f;
  for (int i = 0; i < n; i++) {
    reading_t v = read_at(i);
    float a = kind == C_SWR ? v.swr : kind == C_RL ? v.rl : v.r, b = kind == C_RX ? v.x : a;
    if (a < lo_v) lo_v = a;
    if (b < lo_v) lo_v = b;
    if (a > hi_v) hi_v = a;
    if (b > hi_v) hi_v = b;
  }
  if (kind == C_SWR) { *ymin = 1; *ymax = lo_v < 3 ? 3 : lo_v < 5 ? 5 : 9; return; }   // grid steps of 0.5, 1, 2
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

//------------------------------------------------------------------------------
// The Smith chart: circles as short polylines (the drawing layer has no circle). The display list
// holds GFX_MAX_POINTS / 2 = 600 points a frame: the grid takes about 360, the trace up to 101
// and its part inside 2:1 as much again (the simulator checks it fits).
//------------------------------------------------------------------------------
static void gamma_at(int i, float *gr, float *gi) {
  float re, im;
  measure_s11(i, &re, &im);
  antenna_gamma(re, im, screens_z0(), gr, gi);
}
static int16_t sx(float g) { return (int16_t)(SM_CX + g * SM_R + (g < 0 ? -0.5f : 0.5f)); }
static int16_t sy(float g) { return (int16_t)(SM_CY - g * SM_R + (g < 0 ? 0.5f : -0.5f)); }

// A circle (centre cx, cy, radius r, in reflection units) inside the unit circle, as runs of
// points; dash: every other run of `seg` points left out
// The rotation by one segment for the segment counts used, so no sine or cosine is linked in
static const struct { int16_t n; float c, s; } turn[] = {
    { 24, 0.965925826f, 0.258819045f },
    { 36, 0.984807753f, 0.173648178f },
    { 48, 0.991444861f, 0.130526192f },
};

static void smith_circle(float cx, float cy, float r, int seg_n, bool dash, gfx_color_t c) {
  int16_t xy[2 * 66];
  int k = 0, run = 0;
  float tc = 1, ts = 0, ux = 1, uy = 0;     // the step, and the point on the unit circle
  for (unsigned t = 0; t < sizeof turn / sizeof turn[0]; t++) if (turn[t].n == seg_n) { tc = turn[t].c; ts = turn[t].s; }
  for (int i = 0; i <= seg_n; i++) {
    if (i) { float nx = ux * tc - uy * ts; uy = ux * ts + uy * tc; ux = nx; }
    float gx = cx + r * ux, gy = cy + r * uy;
    bool in = gx * gx + gy * gy <= 1.0001f && (!dash || (i / 2) % 2 == 0);
    if (in && k < 66) { xy[2 * k] = sx(gx); xy[2 * k + 1] = sy(gy); k++; }
    if ((!in || i == seg_n) && k) { if (k > 1) gfx_polyline(xy, k, 1, c); k = 0; run++; }
  }
  (void)run;
}

// The arc of constant reactance x (normalised) inside the unit circle: z = rn + jx with rn from 0
// to infinity, rn = t / (N - t), denser where the arc bends
static void smith_x_arc(float x, gfx_color_t c) {
  enum { N = 16 };
  int16_t xy[2 * (N + 1)];
  for (int t = 0; t <= N; t++) {
    float rn = t < N ? (float)t / (N - t) : 1e6f;
    float nr = rn - 1, dr = rn + 1, d = dr * dr + x * x;   // (rn - 1 + jx) / (rn + 1 + jx)
    xy[2 * t] = sx((nr * dr + x * x) / d);
    xy[2 * t + 1] = sy((x * dr - nr * x) / d);
  }
  gfx_polyline(xy, N + 1, 1, c);
}

static void draw_smith(int n) {
  const font_t *m10 = font(F_MONO_10);
  int top = CHT_Y, h = ROWS_Y - 4 - CHT_Y;
  gfx_rect(CHT_X - 1, top, CHT_W + 2, h, theme->surface);
  gfx_frame(CHT_X - 1, top, CHT_W + 2, h, 1, theme->line);
  static const float grid[5] = { 0.2f, 0.5f, 1, 2, 5 };
  for (int k = 0; k < 5; k++) {
    float r = grid[k];
    smith_circle(r / (1 + r), 0, 1 / (1 + r), 24, false, theme->line);       // constant R
    smith_x_arc(r, theme->line);                                             // constant X, above
    smith_x_arc(-r, theme->line);                                            // and below
  }
  gfx_hline(SM_CX - SM_R, SM_CY, 2 * SM_R + 1, 1, theme->line);
  smith_circle(0, 0, 1, 48, false, theme->line_2);                            // the unit circle
  smith_circle(0, 0, 1.0f / 3, 36, true, theme->accent_deep);                 // 2:1
  gfx_text(sx(0.36f), sy(0.30f), m10, theme->accent_deep, GFX_LEFT, "2:1");
  gfx_text(sx(-0.04f), sy(-0.02f), m10, theme->text_dim, GFX_RIGHT, text(screens_z0() > 60 ? T_SETTINGS_REFERENCE_75 : T_SETTINGS_REFERENCE_50));
  if (n < 2) return;
  // The trace: all of it thin, then the runs inside 2:1 thick
  int16_t xy[2 * 64];
  int step = (n + SCREENS_TRACE - 1) / SCREENS_TRACE, k = 0;
  for (int i = 0; i < n; i += step) {
    float gr, gi; gamma_at(i, &gr, &gi);
    xy[2 * k] = sx(gr); xy[2 * k + 1] = sy(gi);
    if (++k == 64 || i + step >= n) { if (k > 1) gfx_polyline(xy, k, 1, theme->accent_deep); xy[0] = xy[2 * k - 2]; xy[1] = xy[2 * k - 1]; k = 1; }
  }
  k = 0;
  for (int i = 0; i < n; i += step) {
    float gr, gi; gamma_at(i, &gr, &gi);
    bool in = gr * gr + gi * gi <= 1.0f / 9;
    if (in) { xy[2 * k] = sx(gr); xy[2 * k + 1] = sy(gi); k++; }
    if ((!in || i + step >= n || k == 64) && k) { if (k > 1) gfx_polyline(xy, k, 3, theme->accent); k = 0; }
  }
  for (int m = 1; m >= 0; m--) {                                              // M2 under M1
    float gr, gi; gamma_at(mk[m] < n ? mk[m] : n - 1, &gr, &gi);
    gfx_rect(sx(gr) - 4, sy(gi) - 4, 9, 9, theme->bg);
    gfx_rect(sx(gr) - 3, sy(gi) - 3, 7, 7, m ? theme->text : theme->accent);
  }
}

// The point nearest a tap on the Smith chart
static int smith_point_at(int x, int y, int n) {
  int best = 0;
  long bd = 0x7FFFFFFF;
  for (int i = 0; i < n; i++) {
    float gr, gi; gamma_at(i, &gr, &gi);
    long dx = sx(gr) - x, dy = sy(gi) - y, d = dx * dx + dy * dy;
    if (d < bd) { bd = d; best = i; }
  }
  return best;
}

// What the screen shows besides the sweep; a new sweep (REDRAW_PLOT) draws it again too
typedef struct { uint8_t kind, msel, keys_on, key_sel, cal, ok, land, keys; int16_t mk0, mk1, vbat; } shown_t;
static shown_t shown;

// The trace the scale beside the Traces chart belongs to: the first one on
static int first_q(void) {
  for (int t = 0; t < TRACES; t++) if (trace_q(t) != Q_OFF) return trace_q(t);
  return Q_OFF;
}

static void draw(bool fresh, uint16_t redraw) {
  shown_t v;
  memset(&v, 0, sizeof v);
  v.kind = kind; v.msel = msel; v.keys_on = keys_on; v.key_sel = key_sel; v.cal = (uint8_t)cal_now(); v.ok = have();
  v.mk0 = mk[0]; v.mk1 = mk[1]; v.vbat = (int16_t)screens_vbat(); v.land = LAND; v.keys = keys_shown();
  if (!fresh && !(v.ok && (redraw & REDRAW_PLOT)) && !(redraw & (REDRAW_CLRSCR | REDRAW_AREA)) && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  const font_t *m10 = font(F_MONO_10), *m13 = font(F_MONO_13), *m11b = font(F_MONO_11B);
  char s[40];
  bool ok = have();
  int n = ok ? measure_points() : 0;
  measure_cal_t cal = cal_now();
  gfx_begin(theme->bg);
  scr_status_t st = { text((text_id_t)kind_title[kind]), !LAND, hi ? text((text_id_t)band_name(band)) : NULL, (int8_t)cal,
                      screens_cal_text(cal), (int16_t)screens_vbat() };
  scr_status(&st);

  int ly = SCR_STATUS_H + 6;
  if (kind == C_SMITH) {                     // the legend: inside 2:1, outside, the sweep
    gfx_hline(CHT_X, ly + m10->height / 2 - 1, 14, 3, theme->accent);
    gfx_text(CHT_X + 18, ly, m10, theme->text_dim, GFX_LEFT, text(T_CHART_INSIDE));
    int x2 = CHT_X + 24 + gfx_text_width(m10, text(T_CHART_INSIDE));
    gfx_hline(x2, ly + m10->height / 2, 14, 1, theme->accent_deep);
    gfx_text(x2 + 18, ly, m10, theme->text_dim, GFX_LEFT, text(T_CHART_OUTSIDE));
    plot_printf(s, sizeof s, "%s \xE2\x80\x93 %s MHz", mhz(s_lo), mhz(s_hi));
    gfx_text(CHT_X + CHT_W, ly, m10, theme->text_dim, GFX_RIGHT, gfx_strdup(s));
    draw_smith(n);
    goto rows;
  }
  // The legend: LIVE, and the scale's name on the right
  if (kind == C_MULTI) {                     // each trace's colour and name, and what a grid step is on its scale
    int x = CHT_X;
    for (int t = 0; t < TRACES; t++) {
      if (trace_q(t) == Q_OFF) continue;
      gfx_hline(x, ly + m10->height / 2, 10, trace_thick(t), trace_color(t));
      gfx_text(x + 13, ly, m10, theme->text_dim, GFX_LEFT, q_name[trace_q(t)]);
      x += 13 + gfx_text_width(m10, q_name[trace_q(t)]) + 10;
    }
  } else {
    gfx_hline(CHT_X, ly + m10->height / 2, 14, 2, theme->accent);
    gfx_text(CHT_X + 18, ly, m10, theme->text_dim, GFX_LEFT, text(T_CHART_LIVE));
  }
  if (kind == C_RX) {
    gfx_hline(CHT_X + 70, ly + m10->height / 2, 14, 2, theme->accent_deep);
    gfx_text(CHT_X + 88, ly, m10, theme->text_dim, GFX_LEFT, "X");
  }
  int cn = 0; uint32_t clo = 0, chi = 0, cat = 0;
  const uint16_t *cmp = check_compare_curve(&cn, &clo, &chi, &cat);
  // SWR and RL only, where its span lies in the chart's and is wide enough to see
  if (cmp && (kind > C_RL || clo < s_lo || chi > s_hi || band_px(chi) - band_px(clo) < 24)) cmp = NULL;
  if (cmp) {                                 // the legend: SAVED and when, beside LIVE
    gfx_hline(CHT_X + 64, ly + m10->height / 2, 14, 1, theme->text_dim);
    const char *when = screens_fattime(cat);
    plot_printf(s, sizeof s, "%s %s", text(T_CHART_SAVED), when[0] ? when + 5 : "");   // "12-18 21:40"
    gfx_text(CHT_X + 82, ly, m10, theme->text_dim, GFX_LEFT, gfx_strdup(s));
  }
  gfx_text(CHT_X + CHT_W, ly, m10, theme->text_dim, GFX_RIGHT, kind == C_SWR ? "SWR" : kind == C_RL ? "RL dB" : kind == C_RX ? "R, X \xCE\xA9" : kind == C_S21 ? "S21 dB" : kind == C_PHASE ? "S21 \xC2\xB0" : q_name[first_q()]);

  // The chart
  float ymin = 1, ymax = 3;
  if (ok) scale(n, &ymin, &ymax);
  else if (kind == C_RL) { ymin = 0; ymax = 40; }
  else if (kind == C_RX) { ymin = -40; ymax = 120; }
  else if (kind >= C_S21) {                  // no sweep yet: the scale most sweeps get
    int q = kind == C_MULTI ? first_q() : kind_q(0);
    if (q == Q_RL) { ymin = 0; ymax = 40; }
    else if (q == Q_PHASE) { ymin = -180; ymax = 180; }
    else if (q == Q_S21) { ymin = -40; ymax = 0; }
    else if (q == Q_R || q == Q_X) { ymin = -40; ymax = 120; }
  }
  const bool as_swr = kind == C_SWR || (kind == C_MULTI && first_q() == Q_SWR);
  const char *labs[5];                      // in the frame's text pool, so no RAM is kept for them
  for (int g = 0; g < 5; g++) {
    float v = ymin + (ymax - ymin) * g / 4;
    if (as_swr && ymax > 3) plot_printf(s, sizeof s, "%d", (int)(v + 0.5f));
    else if (as_swr) { int t = (int)(v * 10 + 0.5f); plot_printf(s, sizeof s, "%d.%d", t / 10, t % 10); }   // rounded once
    else plot_printf(s, sizeof s, "%d", (int)(v + (v < 0 ? -0.5f : 0.5f)));
    labs[g] = gfx_strdup(s);
  }
  scr_chart_t c = { CHT_X, CHT_Y, CHT_W, CHT_H, ymin, ymax, 4, labs, (int16_t)(hi ? band_px(lo) : 0), (int16_t)(hi ? band_px(hi) : 0) };
  scr_chart_frame(&c);
  if (cmp) {                                 // the saved curve first, under the live one
    for (int i = 0; i < cn && i < SCREENS_TRACE; i++) {
      float v = cmp[i] / 100.0f, g = (v - 1) / (v + 1);    // SWR to |G|, for return loss
      screens_trace[i] = kind == C_SWR ? v : (g > 1e-5f ? -vna_log10f_x_10(g * g) : 99.0f);
    }
    scr_chart_t own = c;
    own.x = (int16_t)(c.x + band_px(clo)); own.w = (int16_t)(band_px(chi) - band_px(clo) + 1);
    scr_chart_trace(&own, screens_trace, cn, theme->text_dim, 1);
  }
  if (ok) {
    if (kind == C_MULTI) {
      for (int t = TRACES - 1; t >= 0; t--) {   // the first on top
        if (trace_q(t) == Q_OFF) continue;
        scr_chart_t own = c;
        scale_q(n, trace_q(t), &own.ymin, &own.ymax);
        scr_chart_trace(&own, screens_trace, fill_trace(n, trace_q(t)), trace_color(t), trace_thick(t));
      }
    } else for (int pass = 0; pass < (kind == C_RX ? 2 : 1); pass++)
      scr_chart_trace(&c, screens_trace, fill_trace(n, kind_q(pass)), pass ? theme->accent_deep : theme->accent, 2);
    int p1 = px_of(mk[0] < n ? mk[0] : n - 1, n), p2 = px_of(mk[1] < n ? mk[1] : n - 1, n);
    int apart = p1 > p2 ? p1 - p2 : p2 - p1;
    scr_chart_marker_row(&c, p2, "M2", false, apart < 30 ? 1 : 0);   // close together: M2's tag a row down
    scr_chart_marker(&c, p1, "M1", true);
  }
  int fy = CHT_Y + CHT_H + 3;
  if (HIDING && keys_shown() && fy + m10->height > SCR_KEYS_Y) goto keys;   // the keys cover the frequency row and the rows
  gfx_text(CHT_X, fy, m10, theme->text_dim, GFX_LEFT, mhz(s_lo));
  gfx_text(CHT_X + CHT_W / 2, fy, m10, theme->text_dim, GFX_CENTER, mhz(s_lo + (s_hi - s_lo) / 2));
  plot_printf(s, sizeof s, "%s MHz", mhz(s_hi));
  gfx_text(CHT_X + CHT_W, fy, m10, theme->text_dim, GFX_RIGHT, gfx_strdup(s));

  // The markers' rows
rows:
  for (int m = 0; m < 2 && !(HIDING && keys_shown()); m++) {   // the keys over the markers' rows: not drawn
    // stacked full width in portrait, side by side in landscape
    int rw = LAND ? (CHT_W + 2) / 2 : CHT_W + 2, rx = CHT_X - 1 + (LAND ? m * rw : 0), y = ROWS_Y + (LAND ? 0 : m * ROW_H);
    int ox = rx + 1, xf = LAND ? 30 : 34, xs = LAND ? 92 : 112, xz = LAND ? 132 : 160;   // the columns
    gfx_frame(rx, y, rw, ROW_H + 1, 1, theme->line);
    gfx_rect(ox + 3, y + 5, 22, ROW_H - 9, m ? theme->text : theme->accent);
    gfx_text(ox + 14, gfx_text_mid(m11b, y + 5, ROW_H - 9), m11b, theme->on_accent, GFX_CENTER, m ? "M2" : "M1");
    if (m == msel) gfx_frame(ox + 1, y + 3, 26, ROW_H - 5, 1, theme->text);
    if (!ok) { gfx_text(ox + xf, gfx_text_mid(m13, y, ROW_H), m13, theme->text_dim, GFX_LEFT, text(T_READOUT_WAIT)); continue; }
    int i = mk[m] < n ? mk[m] : n - 1;
    reading_t v = read_at(i);
    int ty = gfx_text_mid(m13, y, ROW_H);
    gfx_text(ox + xf, ty, LAND ? m10 : m13, theme->text, GFX_LEFT, mhz(measure_freq(i)));
    if (on_s21() || kind == C_MULTI) {         // S21 in dB and degrees; on Traces the SWR too
      int xd = xs, d10 = (int)((v.db < 0 ? -v.db : v.db) * 10 + 0.5f), dg = (int)((v.deg < 0 ? -v.deg : v.deg) + 0.5f);
      if (kind == C_MULTI) {
        int c = (int)((v.swr < 99.99f ? v.swr : 99.99f) * 100 + 0.5f);
        plot_printf(s, sizeof s, "%d.%02d", c / 100, c % 100);
        gfx_text(ox + xs, gfx_text_baseline(m13, ty, m10), m10, theme->text, GFX_LEFT, gfx_strdup(s));
        xd = LAND ? 128 : 156;
      }
      plot_printf(s, sizeof s, "%s%d.%ddB", v.db < 0 && d10 ? "\xE2\x88\x92" : "", d10 / 10, d10 % 10);
      gfx_text(ox + xd, kind == C_MULTI || LAND ? gfx_text_baseline(m13, ty, m10) : ty, kind == C_MULTI || LAND ? m10 : m13, theme->text, GFX_LEFT, gfx_strdup(s));
      plot_printf(s, sizeof s, "%s%d\xC2\xB0", v.deg < 0 && dg ? "\xE2\x88\x92" : "", dg);
      gfx_text(rx + rw - 5, gfx_text_baseline(m13, ty, m10), m10, theme->text_dim, GFX_RIGHT, gfx_strdup(s));
      continue;
    }
    int c100 = (int)(v.swr * 100 + 0.5f);       // rounded once, then split (9.999 is 10.00, not 9.00)
    if (v.swr < 99.99f) plot_printf(s, sizeof s, "%d.%02d", c100 / 100, c100 % 100);
    else plot_printf(s, sizeof s, ">99");
    gfx_text(ox + xs, ty, LAND ? m10 : m13, theme->text, GFX_LEFT, gfx_strdup(s));
    int r = (int)(v.r + 0.5f), x = (int)(v.x < 0 ? -v.x + 0.5f : v.x + 0.5f);
    if (r > 9999) r = 9999;
    if (x > 9999) x = 9999;
    plot_printf(s, sizeof s, "%d%sj%d\xCE\xA9", r, v.x < 0 ? "\xE2\x88\x92" : "+", x);
    gfx_text(ox + xz, gfx_text_baseline(m13, ty, m10), m10, theme->text, GFX_LEFT, gfx_strdup(s));
    int c10 = (int)(v.rl * 10 + 0.5f);
    plot_printf(s, sizeof s, "%d.%ddB", c10 / 10, c10 % 10);
    gfx_text(rx + rw - 5, gfx_text_baseline(m13, ty, m10), m10, theme->text_dim, GFX_RIGHT, gfx_strdup(s));
  }

keys:
  if (keys_shown()) {                       // where they hide, over the chart's bottom, which keeps its size
    scr_keys(keys());
    if (keys_on) scr_jog_frame(keys(), key_sel);
  }
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void event(const input_event_t *ev) {
  if (HIDING) {                              // keys that hide: a tap with them hidden only shows them
    bool hidden = !keys_shown();
    if (ev->kind != INPUT_TURN || keys_on) want_keys();   // a turn moves the marker: its reading stays in view (owner's keys, 2026-12-23)
    if (hidden && ev->kind == INPUT_TAP) return;
  }
  switch (ev->kind) {
    case INPUT_TURN:
      if (keys_on) key_sel = (uint8_t)((key_sel + places() + ev->dir) % places());   // the keys, then the help mark
      else move_marker(ev->dir);
      break;
    case INPUT_PUSH:
      if (keys_on) { press(key_sel); break; }
      if (keys_place) { keys_place = false; next_chart(); break; }       // back from KEYS: the cycle starts again
      if (kind == last_chart()) { keys_on = keys_place = true; key_sel = K_CHART; break; }   // after the last chart: KEYS
      next_chart();
      break;
    case INPUT_BACK:
      if (keys_on) { keys_on = false; break; }
      back();
      break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      if (k >= 0) { keys_on = false; press(k); break; }
      if (kind == C_SMITH && have() && ev->y >= CHT_Y && ev->y < ROWS_Y - 4) {
        mk[msel] = (int16_t)smith_point_at(ev->x, ev->y, measure_points());
        UI_DID("move");
      } else if (kind != C_SMITH && ev->x >= CHT_X && ev->x < CHT_X + CHT_W && ev->y >= CHT_Y && ev->y < CHT_Y + CHT_H) {
        int n = measure_points();
        mk[msel] = (int16_t)(n > 1 ? ((ev->x - CHT_X) * (n - 1) + (CHT_W - 1) / 2) / (CHT_W - 1) : 0);
        UI_DID("move");                      // placed: the marker moved
      } else if (kind != C_SMITH && ev->y >= CHT_Y + CHT_H && ev->y < CHT_Y + CHT_H + 18) {
        open_range();                        // the frequency row under the chart: the Range list
      } else if (ev->y >= ROWS_Y && ev->y < ROWS_Y + ROWS_N * ROW_H) {
        msel = (uint8_t)(LAND ? ev->x >= SCR_W / 2 : (ev->y - ROWS_Y) / ROW_H);   // a marker's row: that marker
        UI_DID("marker");
      }
      break;
    }
  }
}

#ifdef UI_COVERAGE
uint32_t chart_cov_state(void) { return (kind & 3u) | (uint32_t)(kind >> 2) << 20 | (uint32_t)msel << 2 | (uint32_t)keys_on << 3 | (uint32_t)key_sel << 4 | (uint32_t)LAND << 8 | (uint32_t)zoom << 9; }
// For the simulator's checks: marker m's point, frequency and reading
void chart_cov_marker(int m, int *i, uint32_t *f, float *swr, float *r, float *x) {
  int n = measure_points(), k = mk[m] < n ? mk[m] : n - 1;
  reading_t v = read_at(k);
  *i = k; *f = measure_freq(k); *swr = v.swr; *r = v.r; *x = v.x;
}
#endif

// CHART held: every chart
FLYOUT_CODE static void options(flyout_t *m, int x, int y) {
  if (x >= 0) m->id = keys_shown() && scr_key_at(keys(), x, y) == K_CHART;   // hidden keys: a touch only shows them
  m->n = (uint8_t)(last_chart() + 1); m->sel = kind;
  for (int i = 0; i < m->n; i++) m->opt[i] = text((text_id_t)kind_title[i]);
}
FLYOUT_CODE static void pick(int id, int i) { (void)id; keys_on = keys_place = false; want_keys(); kind = (uint8_t)i; UI_DID("chart"); }

const screen_t screen_chart = { "chart", enter, draw, event, "chart", options, pick, screen_always };

//------------------------------------------------------------------------------
// Range: start, stop, center, span (NanoVNA-D's stimulus) and around the band
//------------------------------------------------------------------------------
enum { R_START, R_STOP, R_CENTER, R_SPAN, R_BAND, R_BW, R_T1, R_N = R_T1 + TRACES };
#define RNG_Y0  (SCR_STATUS_H + 5)
#define RNG_H   33
static uint8_t rsel;
static int8_t rkey;                          // the jog on the key bar (BACK, then the help mark), or -1
static bool traces_changed;                 // the traces are saved on leaving the list
static uint8_t edit_row;                     // the row the keypad was opened for

#define SPAN_MIN 1000u                       // a range at least 1 kHz wide
// lo..hi, kept in the unit's range and at least SPAN_MIN wide, swept from now on
static void set_range(uint64_t l, uint64_t h) {
  if (h < l + SPAN_MIN) h = l + SPAN_MIN;
  if (l < FREQUENCY_MIN) { h += FREQUENCY_MIN - l; l = FREQUENCY_MIN; }
  if (h > FREQUENCY_MAX) { l = l > h - FREQUENCY_MAX ? l - (h - FREQUENCY_MAX) : FREQUENCY_MIN; h = FREQUENCY_MAX; }
  s_lo = (freq_t)l; s_hi = (freq_t)h;
  settings.range_lo = s_lo; settings.range_hi = s_hi; range_changed = true;
  zoom = Z_TYPED;
  range();
}
static void typed(freq_t f) {                // keypad.c calls this once the Range list is current again
  uint64_t lo_ = s_lo, hi_ = s_hi, span = hi_ - lo_, mid = lo_ + span / 2;
  switch (edit_row) {
    case R_START:  set_range(f, f < hi_ ? hi_ : (uint64_t)f + span); break;          // the stop kept
    case R_STOP:   set_range(f > lo_ ? lo_ : (f > span ? f - span : 0), f); break;    // the start kept
    case R_CENTER: set_range(f > span / 2 ? f - span / 2 : 0, (uint64_t)f + span / 2); break;   // the span kept
    default:       set_range(mid > f / 2 ? mid - f / 2 : 0, mid + f / 2); break;      // the center kept
  }
  UI_DID("range.typed");
}
static const uint16_t row_title[R_N] = { T_CHART_START, T_CHART_STOP, T_CHART_CENTER, T_CHART_SPAN, T_CHART_AROUND,
                                          T_CHART_BANDWIDTH, T_CHART_TRACE_1, T_CHART_TRACE_2, T_CHART_TRACE_3, T_CHART_TRACE_4 };
static const uint16_t q_title[Q_N] = { T_CHART_OFF, T_CHART_OFF, T_CHART_SWR, T_CHART_RL, 0, 0, T_CHART_S21, T_CHART_PHASE };
static int bw_index(void) { for (int i = 0; i < BWS; i++) if (config._bandwidth <= bws[i]) return i; return BWS - 1; }
// Row r's value i: the band's widths, the bandwidths, or a trace's quantity (from Off), kept in the settings
static void row_set(int r, int i) {
  if (r == R_BAND) { zoom = (uint8_t)i; UI_DID("range.band"); range(); }
  else if (r == R_BW) { set_bandwidth(bws[i]); UI_DID("range.bandwidth"); range(); }
  else {
    int t = r - R_T1;
    settings.chart_traces = (uint16_t)((traces() & ~(15u << (4 * t))) | (unsigned)(i + Q_OFF) << (4 * t));
    traces_changed = true;
    UI_DID("range.trace");
  }
}
static void row_push(int r) {                // the next value, round again; or the keypad
  if (r == R_BAND) { row_set(r, zoom >= Z_10 ? Z_1 : zoom + 1); return; }
  if (r == R_BW) { row_set(r, (bw_index() + 1) % BWS); return; }
  if (r >= R_T1) { row_set(r, (trace_q(r - R_T1) - Q_OFF + 1) % (Q_N - Q_OFF)); return; }
  edit_row = (uint8_t)r;
  freq_t now = r == R_START ? s_lo : r == R_STOP ? s_hi : r == R_CENTER ? s_lo + (s_hi - s_lo) / 2 : s_hi - s_lo;
  UI_DID("range.keypad");
  keypad_open(row_title[r], now, T_KEYPAD_HOWTO, typed);
}

// from_tool (above): opened by a module's RANGE: the range rows alone
static int r_n(void) { return from_tool ? R_BAND + 1 : R_N; }
static void r_enter(void) { if (!screen_returning()) { rsel = 0; rkey = -1; } }
void tool_range_open(void) {
  from_tool = true;
  tool_range(&s_lo, &s_hi);
  zoom = Z_TYPED;
  range();
  screen_open(&screen_chart_range);
}

static const char *hz_text(freq_t f) {       // 14.175 000 MHz, as the keypad shows a frequency
  char s[24];
  plot_printf(s, sizeof s, "%u.%03u %03u MHz", (unsigned)(f / 1000000u), (unsigned)(f / 1000u % 1000u), (unsigned)(f % 1000u));
  return gfx_strdup(s);
}
static const scr_keys_t *r_keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 1, 0, KEY_NORMAL } }, 1 };
  return &screens_keys;
}
static const char *const zn[Z_TYPED] = { "1\xC3\x97", "2\xC3\x97", "5\xC3\x97", "10\xC3\x97" };
static const char *bw_text(uint16_t bw) {
  char s[12];
  plot_printf(s, sizeof s, "%u Hz", (unsigned)get_bandwidth_frequency(bw));
  return gfx_strdup(s);
}
static const char *q_text(int q) { return q_title[q] ? text((text_id_t)q_title[q]) : q_name[q]; }
static void r_draw(bool fresh, uint16_t redraw) {
  (void)fresh; (void)redraw;
  gfx_begin(theme->bg);
  scr_status_t st = { text(from_tool ? T_CHART_RANGE_ONLY : T_CHART_RANGE), true, zoom < Z_TYPED ? text((text_id_t)band_name(band)) : NULL, (int8_t)cal_now(), screens_cal_text(cal_now()), (int16_t)screens_vbat() };
  scr_status(&st);
  const char *v[R_N];
  v[R_START] = hz_text(s_lo); v[R_STOP] = hz_text(s_hi); v[R_CENTER] = hz_text(s_lo + (s_hi - s_lo) / 2); v[R_SPAN] = hz_text(s_hi - s_lo);
  v[R_BAND] = zoom < Z_TYPED ? zn[zoom] : text(T_CHART_OFF);
  v[R_BW] = bw_text(config._bandwidth);
  for (int t = 0; t < TRACES; t++) v[R_T1 + t] = q_text(trace_q(t));
  for (int r = 0; r < r_n(); r++) {
    screens_rows[r] = (scr_row_t){ text((text_id_t)row_title[r]), v[r], NULL, NULL, NULL, 0 };
  }
  scr_list_t l = { screens_rows, (uint8_t)r_n(), (uint8_t)(rkey < 0 ? rsel : 255), 0, RNG_H, false };
  scr_list(RNG_Y0, RNG_Y0 + r_n() * RNG_H, &l);
  screens_wrap(11, RNG_Y0 + r_n() * RNG_H + 8, SCR_W - 22, font(F_TEXT_11), theme->text_dim, text(T_CHART_RANGE_NOTE));
  scr_keys(r_keys());
  if (rkey >= 0) scr_jog_frame(r_keys(), rkey);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}
static void range_back(void) {
  UI_DID("range.back");
  if (from_tool) { if (range_changed) config_save(); range_changed = false; screen_back(); return; }
  if (traces_changed || range_changed) {                      // with the other screens' bandwidth in the record, not the chart's
    uint16_t bw = config._bandwidth;
    config._bandwidth = bw_others;
    config_save();
    config._bandwidth = bw;
    traces_changed = range_changed = false;
  }
  screen_back();
}
static void r_event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN:
      if (rkey >= 0) { int k = rkey + ev->dir; rkey = (int8_t)(k < 0 ? -1 : k > 1 ? 1 : k); break; }   // BACK, the help mark
      if (rsel + ev->dir >= r_n()) { rkey = 0; break; }
      if (rsel + ev->dir >= 0) { rsel = (uint8_t)(rsel + ev->dir); UI_DID("range.move"); }
      break;
    case INPUT_PUSH:
      if (rkey == 0) { range_back(); }
      else if (rkey == 1) screens_help();
      else row_push(rsel);
      break;
    case INPUT_BACK: if (rkey >= 0) rkey = -1; else { range_back(); } break;
    case INPUT_TAP: {
      if (scr_key_at(r_keys(), ev->x, ev->y) == 0) { range_back(); break; }
      scr_list_t l = { screens_rows, (uint8_t)r_n(), 0, 0, RNG_H, false };
      int r = scr_row_at(&l, RNG_Y0, RNG_Y0 + r_n() * RNG_H, ev->x, ev->y);
      rkey = -1;
      if (r >= 0) { if (r != rsel) UI_DID("range.move"); rsel = (uint8_t)r; row_push(r); }
      break;
    }
  }
}
// A row that steps through values, held: all of them. The menu's id is the row + 1
FLYOUT_CODE static void r_options(flyout_t *m, int x, int y) {
  if (x >= 0) {
    int r = y >= RNG_Y0 ? (y - RNG_Y0) / RNG_H : 0;
    m->id = (uint8_t)(r >= R_BAND && r < r_n() ? r + 1 : 0);
  }
  if (!m->id) return;
  int r = m->id - 1;
  m->n = r == R_BAND ? Z_TYPED : r == R_BW ? BWS : Q_N - Q_OFF;
  m->sel = (uint8_t)(r == R_BAND ? zoom : r == R_BW ? bw_index() : trace_q(r - R_T1) - Q_OFF);
  for (int i = 0; i < m->n; i++) m->opt[i] = r == R_BAND ? zn[i] : r == R_BW ? bw_text(bws[i]) : q_text(i + Q_OFF);
}
FLYOUT_CODE static void r_pick(int id, int i) { rkey = -1; rsel = (uint8_t)(id - 1); row_set(id - 1, i); }

const screen_t screen_chart_range = { "chart_range", r_enter, r_draw, r_event, "chart", r_options, r_pick };

#ifdef UI_COVERAGE
uint32_t chart_range_cov_state(void) { return rsel | (uint32_t)(rkey + 1) << 4 | (uint32_t)zoom << 8; }
#endif
