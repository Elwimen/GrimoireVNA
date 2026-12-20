/* GrimoireVNA: the M0 readout, SWR, R and X at one frequency (T047; replaced in US2, T064). GPL v3 or later. */
// The unit sweeps the one frequency (CW, 21 points, averaged) and this screen shows the SWR big,
// R and X below, and whether a calibration covers it (FR-007: uncalibrated readings are marked,
// never rated). Jog: turn to move the frequency by the step, push for the next step and, after
// 10 MHz, TYPE: a push there opens the keypad (owner, 2026-12-20); a long push goes back.
// Touch: MENU, -, STEP (as the push), + along the bottom; a tap on the frequency opens the
// keypad (as the design canvas's Tune board has it).
//
// The calibration is chosen for the sweep from the card (measure/calstore.c): a frequency no
// calibration of this unit covers reads uncalibrated.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "screen.h"
#include "screens.h"

#define DEFAULT_F   14200000u
#define POINTS      MEASURE_POINTS_MIN
static const uint32_t steps[] = { 1000, 10000, 100000, 1000000, 10000000 };
#define N_STEPS     (sizeof steps / sizeof steps[0])
#define STEP_TYPE   N_STEPS             // the push cycle's last place: a push types a frequency

static freq_t f;
static freq_t last;              // the frequency last shown (0: none since the start)
static uint8_t step;
// The last reading, and the frequency it was made at (0: none yet for this frequency)
static struct { freq_t at; int32_t swr_x100, r_x10, x_x10; } reading;

static void tune(freq_t to) {
  if (to < FREQUENCY_MIN) to = FREQUENCY_MIN;
  if (to > FREQUENCY_MAX) to = FREQUENCY_MAX;
  f = last = to;
  measure_set_range(f, 0, POINTS);
}

void readout_forget(void) { last = 0; }

static void enter(void) {
  // Carry on at the frequency being swept, if it is one frequency (the readout's own, or a shell
  // `sweep`); else at the one shown last (owner, 2026-12-20); else a common one
  int n = measure_points();
  freq_t lo = measure_freq(0), hi = measure_freq(n - 1);
  step = 1;
  reading.at = 0;
  if (n == POINTS && lo == hi && lo >= FREQUENCY_MIN) f = last = lo;
  else tune(last ? last : DEFAULT_F);
}

// The reading from a completed sweep: S11 averaged over the points
static void read(void) {
  int n = measure_points();
  float gr = 0, gi = 0;
  for (int i = 0; i < n; i++) { float re, im; measure_s11(i, &re, &im); gr += re; gi += im; }
  gr /= n; gi /= n;
  float m2 = gr * gr + gi * gi, m = vna_sqrtf(m2), d = (1 - gr) * (1 - gr) + gi * gi;
  reading.swr_x100 = m < 0.99f ? (int32_t)(100 * (1 + m) / (1 - m) + 0.5f) : 99999;
  float r = d > 1e-9f ? 50 * (1 - m2) / d : 1e6f, x = d > 1e-9f ? 50 * 2 * gi / d : 0;
  if (r > 99999) r = 99999;
  if (x > 99999) x = 99999;
  if (x < -99999) x = -99999;
  reading.r_x10 = (int32_t)(r * 10 + (r >= 0 ? 0.5f : -0.5f));
  reading.x_x10 = (int32_t)(x * 10 + (x >= 0 ? 0.5f : -0.5f));
  reading.at = f;
}

static const char *fmt_freq(freq_t v) {
  char s[24];
  plot_printf(s, sizeof s, "%u.%03u.%03u", (unsigned)(v / 1000000u), (unsigned)(v / 1000u % 1000u), (unsigned)(v % 1000u));
  return gfx_strdup(s);
}
static const char *fmt_swr(int32_t v) {
  char s[16];
  if (v >= 9999) return gfx_strdup(">99");
  plot_printf(s, sizeof s, "%d.%02d", (int)(v / 100), (int)(v % 100));
  return gfx_strdup(s);
}
static const char *fmt_ohm(int32_t v, bool sign) {    // tenths of an ohm
  char s[24];
  if (v >= 99990 || v <= -99990) return gfx_strdup(v > 0 ? ">9999 \xCE\xA9" : "<\xE2\x88\x92" "9999 \xCE\xA9");
  int32_t a = v < 0 ? -v : v;
  plot_printf(s, sizeof s, "%s%d.%d \xCE\xA9", v < 0 ? "\xE2\x88\x92" : sign ? "+" : "", (int)(a / 10), (int)(a % 10));
  return gfx_strdup(s);
}

static const scr_keys_t *keys(void) {
  static scr_keys_t k;
  static char st[16];
  uint32_t v = steps[step < N_STEPS ? step : 0];
  if (step == STEP_TYPE) plot_printf(st, sizeof st, "%s", text(T_READOUT_TYPE));
  else if (v >= 1000000u) plot_printf(st, sizeof st, "%u MHz", (unsigned)(v / 1000000u));
  else plot_printf(st, sizeof st, "%u kHz", (unsigned)(v / 1000u));
  k = (scr_keys_t){ { { text(T_KEY_MENU), NULL, 0, 62, KEY_NORMAL }, { text(T_KEY_MINUS), NULL, 0, 62, KEY_NORMAL },
                      { st, text(T_TUNE_STEP), 1, 0, KEY_NORMAL }, { text(T_KEY_PLUS), NULL, 0, 62, KEY_MAIN } }, 4 };
  return &k;
}

// The frequency's label and value, from the top: a tap there types a frequency
#define FREQ_Y0  (SCR_STATUS_H + 8)
static int freq_y1(void) { return FREQ_Y0 + font(F_MONO_11B)->height + 2 + font(F_MONO_26)->height + 6; }

typedef struct { freq_t f, at; uint8_t step, harmonic; int8_t cal, covers; int32_t swr, r, x; int16_t vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  // A completed sweep of this frequency: read it, and again after each new sweep (live)
  if (measure_fresh() && (reading.at != f || (redraw & REDRAW_PLOT))) read();
  shown_t v;
  memset(&v, 0, sizeof v);
  v.f = f; v.step = step; v.vbat = (int16_t)screens_vbat();
  v.covers = measure_cal_covers(f, f);
  v.cal = v.covers ? (int8_t)measure_cal_state() : MEASURE_CAL_NONE;
  v.harmonic = measure_harmonic_from() < measure_points();
  if (reading.at == f) { v.at = f; v.swr = reading.swr_x100; v.r = reading.r_x10; v.x = reading.x_x10; }
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;

  bool have = v.at == f, uncal = v.cal == MEASURE_CAL_NONE;
  const char *wait = text(T_READOUT_WAIT);
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_READOUT_TITLE), false, NULL, v.cal, text(uncal ? T_STATUS_NO_CAL : T_STATUS_CAL), v.vbat };
  scr_status(&st);
  int y = FREQ_Y0;
  const font_t *lf = font(F_MONO_11B), *ff = font(F_MONO_26), *uf = font(F_MONO_13);
  gfx_text(8, y, lf, theme->accent_deep, GFX_LEFT, text(T_TUNE_FREQUENCY));
  y += lf->height + 2;
  const char *fs = fmt_freq(f);
  gfx_text(8, y, ff, theme->text, GFX_LEFT, fs);
  gfx_text(8 + gfx_text_width(ff, fs) + 6, y + ff->height - uf->height - 2, uf, theme->text_dim, GFX_LEFT, "MHz");
  y += ff->height + 6;

  scr_big_t big = { text(T_CHECK_SWR), have ? fmt_swr(v.swr) : wait, 0,
                    uncal ? text(T_CHECK_UNCALIBRATED) : NULL, uncal };
  y += scr_big(y, &big) + 6;

  int cal_text = v.cal == MEASURE_CAL_OK ? T_READOUT_CAL_OK : v.cal == MEASURE_CAL_ROUGH ? T_READOUT_CAL_ROUGH : T_READOUT_CAL_NONE;
  scr_row_t rows[4] = {
    { text(T_READOUT_R), have ? fmt_ohm(v.r, false) : wait, NULL, NULL, NULL, 0 },
    { text(T_READOUT_X), have ? fmt_ohm(v.x, true) : wait, NULL, NULL, NULL, 0 },
    { text(T_READOUT_CAL), text((text_id_t)cal_text), NULL, NULL, NULL, 0 },
    { text(T_READOUT_HARMONIC), NULL, NULL, NULL, NULL, 0 },
  };
  scr_list_t l = { rows, (uint8_t)(v.harmonic ? 4 : 3), 255, 0, 30, false };
  scr_list(y, SCR_KEYS_Y, &l);
  scr_keys(keys());
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void move(int d) {
  freq_t s = steps[step < N_STEPS ? step : N_STEPS - 1];
  tune(d > 0 ? (f <= FREQUENCY_MAX - s ? f + s : FREQUENCY_MAX) : (f > s ? f - s : FREQUENCY_MIN));
  UI_DID(d > 0 ? "freq.up" : "freq.down");
}
static void next_step(void) { step = (uint8_t)((step + 1) % (N_STEPS + 1)); UI_DID("step"); }
static void typed(freq_t to) { tune(to); }
static void type(void) {
  UI_DID("keypad");
  keypad_open(T_KEYPAD_FREQ_TITLE, f, T_KEYPAD_HOWTO, typed);
}
static void push(void) { if (step == STEP_TYPE) type(); else next_step(); }
static void back(void) { UI_DID("menu"); screen_back(); }

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: move(ev->dir); break;
    case INPUT_PUSH: push(); break;
    case INPUT_BACK: back(); break;
    case INPUT_TAP:
      switch (scr_key_at(keys(), ev->x, ev->y)) {
        case 0: back(); break;
        case 1: move(-1); break;
        case 2: push(); break;
        case 3: move(+1); break;
        default: if (ev->y >= FREQ_Y0 && ev->y < freq_y1()) type(); break;
      }
      break;
  }
}

const screen_t screen_readout = { "readout", enter, draw, event };
