/* GrimoireVNA: Tune Mode (T061), on DipStick's Tune (dt_ui.c dt_tune_open/move, dt_analyzer.c dt_tune_set/read). GPL v3 or later. See CREDITS.md. */
// FR-013, contracts/ui-screens.md, the design canvas's Tune Mode board. One frequency, swept as a
// short CW sweep (21 points, averaged, DipStick's) again and again, with the calibration that
// covers it:
//   - the frequency with the step's digit underlined, and the step;
//   - the SWR in the 72 px digits and the best SWR seen since the frequency last changed, on a
//     gauge from 1.0 to 3.0 with the 2:1 mark;
//   - impedance, |Z|, phase, return loss, the series L or C, and Q;
//   - NO CAL in the status bar when no calibration covers the frequency (FR-007).
// It opens on Antenna Check's best point when it found one, else on its target, else 14.2 MHz.
// Jog: a turn moves the frequency by the step; a push takes the next step and, after 1 MHz, KEYS:
// the frame on the key bar (the contract's rule; its last place the help mark), where FREQ types a frequency; a long push goes
// back. Touch: MENU, -, FREQ (the keypad), +; a tap on the STEP tag for the next step; a tap on
// the frequency types one.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "antenna.h"
#include "screen.h"
#include "screens.h"
#include "flyout.h"

#define POINTS      MEASURE_POINTS_MIN       // DipStick's short CW sweep
#define MAG_MAX     10000.0f                 // ohms; above it S11 is all but 1 and what is left is noise (an open port)
#define DEFAULT_F   14200000u
#define FREQ_Y      (SCR_STATUS_H + 8)
static const freq_t steps[] = { 100, 1000, 10000, 100000, 1000000 };
#define N_STEPS     (int)(sizeof steps / sizeof steps[0])

static freq_t f;
static uint8_t step;
static bool keys_on, keys_place;
static uint8_t key_sel;
// The last reading at f, and the best SWR seen there (0: none yet)
static struct { freq_t at; float swr, r, x, g; float best; } rd;

static void tune(freq_t to) {
  if (to < FREQUENCY_MIN) to = FREQUENCY_MIN;
  if (to > FREQUENCY_MAX) to = FREQUENCY_MAX;
  f = to;
  rd.at = 0; rd.best = 0;                    // a new frequency starts a new best
  measure_set_range(f, 0, POINTS);
}

static void enter(void) {
  if (screen_returning()) return;           // back from the keypad: as it was (typed() follows if one was typed)
  freq_t s = check_tune_start();
  if (!s) s = DEFAULT_F;
  step = s >= 100000000u ? 3 : 2;           // 100 kHz on VHF and up, else 10 kHz
  keys_on = keys_place = false;
  tune((s + steps[step] / 2) / steps[step] * steps[step]);
}

// The reading from a completed sweep: S11 averaged over the points
static void read(void) {
  int n = measure_points();
  float gr = 0, gi = 0;
  for (int i = 0; i < n; i++) { float re, im; measure_s11(i, &re, &im); gr += re; gi += im; }
  gr /= n; gi /= n;
  float m2 = gr * gr + gi * gi, d = (1 - gr) * (1 - gr) + gi * gi;
  float swr = antenna_swr(gr, gi, screens_z0());   // against Settings' reference; R and X are absolute
  bool open = swr >= ANT_SWR_OPEN;
  rd.swr = open ? 999.0f : swr;
  rd.g = open ? vna_sqrtf(m2) : (swr - 1) / (swr + 1);   // |G| against the reference, for the return loss
  rd.r = d > 1e-9f ? 50 * (1 - m2) / d : 1e6f;
  rd.x = d > 1e-9f ? 50 * 2 * gi / d : 0;
  if (rd.swr < 50.0f && (!rd.best || rd.swr < rd.best)) rd.best = rd.swr;
  rd.at = f;
}

//------------------------------------------------------------------------------
// The keys and the jog
//------------------------------------------------------------------------------
enum { K_MENU, K_MINUS, K_FREQ, K_PLUS, K_N };
static const scr_keys_t *keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_MENU), NULL, 0, 62, KEY_NORMAL }, { text(T_KEY_MINUS), NULL, 10, 0, KEY_NORMAL },
                      { text(T_KEY_FREQ), NULL, 14, 0, KEY_MAIN }, { text(T_KEY_PLUS), NULL, 10, 0, KEY_NORMAL } }, K_N };
  return &screens_keys;
}

static void move(int d) {
  freq_t s = steps[step];
  UI_DID(d > 0 ? "freq.up" : "freq.down");
  tune(d > 0 ? (f <= FREQUENCY_MAX - s ? f + s : FREQUENCY_MAX) : (f > FREQUENCY_MIN + s ? f - s : FREQUENCY_MIN));
}
static void next_step(void) { step = (uint8_t)((step + 1) % N_STEPS); UI_DID("step"); }

static void typed(freq_t to) {
  keys_place = false;
  while (step > 0 && steps[step] > to / 10) step--;   // a step that fits (DipStick's)
  tune(to);
}
static void type(void) {
  UI_DID("freq.type");
  keypad_open(T_KEYPAD_FREQ_TITLE, f, T_KEYPAD_HOWTO, typed);
}
static void leave(void) { UI_DID("menu"); keys_place = false; screen_back(); }

static void press(int k) {
  switch (k) {
    case K_MENU:  leave(); break;
    case K_MINUS: move(-1); break;
    case K_FREQ:  type(); break;
    case K_PLUS:  move(+1); break;
    case K_N:     screens_help(); break;
  }
}

// The push: the next step; after the last one, KEYS (the frame on the key bar); then the first
static void push(void) {
  if (keys_on) { press(key_sel); return; }
  if (keys_place) { keys_place = false; step = 0; UI_DID("step"); return; }
  if (step == N_STEPS - 1) { keys_on = keys_place = true; key_sel = K_FREQ; return; }
  next_step();
}

//------------------------------------------------------------------------------
// Drawing
//------------------------------------------------------------------------------
static const char *fmt(const char *f_, float v, int dec) {
  char s[24];
  int neg = v < 0, p = dec == 1 ? 10 : dec == 2 ? 100 : 1000;
  float a = neg ? -v : v;
  if (a > 99999) a = 99999;
  int c = (int)(a * p + 0.5f);
  if (!c) neg = 0;                           // no "-0.0"
  plot_printf(s, sizeof s, f_, neg ? "\xE2\x88\x92" : "", c / p, dec, c % p);
  return gfx_strdup(s);
}

static void stat(int x, int y, int w, int h, text_id_t label, const char *value, const char *unit) {
  const font_t *lf = font(F_MONO_10), *vf = font(F_MONO_13);
  gfx_rect(x, y, w, h, theme->bg);
  int ly, vy;
  gfx_text_mid2(lf, vf, 6, y, h, &ly, &vy);
  gfx_text(x + 6, ly, lf, theme->text_dim, GFX_LEFT, text(label));
  gfx_text(x + 6, vy, vf, theme->text, GFX_LEFT, value);
  if (unit) gfx_text(x + 6 + gfx_text_width(vf, value) + 4, gfx_text_baseline(vf, vy, lf), lf, theme->text_dim, GFX_LEFT, unit);
}

typedef struct { freq_t f, at; float swr, r, x, best; uint8_t step, keys_on, key_sel, cal; int16_t vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  if (measure_fresh() && (rd.at != f || (redraw & REDRAW_PLOT))) read();
  shown_t v;
  memset(&v, 0, sizeof v);
  v.f = f; v.step = step; v.keys_on = keys_on; v.key_sel = key_sel; v.vbat = (int16_t)screens_vbat();
  v.cal = measure_cal_covers(f, f) ? (uint8_t)measure_cal_state() : MEASURE_CAL_NONE;
  if (rd.at == f) { v.at = f; v.swr = rd.swr; v.r = rd.r; v.x = rd.x; v.best = rd.best; }
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;

  bool have = v.at == f, uncal = v.cal == MEASURE_CAL_NONE;
  const char *wait = text(T_READOUT_WAIT);
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_TUNE_TITLE), true, NULL, (int8_t)v.cal, screens_cal_text(v.cal), v.vbat };
  scr_status(&st);

  // FREQUENCY, the step's digit underlined, MHz, and the STEP tag
  const font_t *hf = font(F_MONO_11B), *ff = font(F_MONO_26), *uf = font(F_MONO_13);
  int y = FREQ_Y;
  gfx_text(8, y, hf, theme->accent_deep, GFX_LEFT, text(T_TUNE_FREQUENCY));
  y += hf->height + 2;
  char s[32];
  plot_printf(s, sizeof s, "%u.%03u %03u", (unsigned)(f / 1000000u), (unsigned)(f / 1000u % 1000u), (unsigned)(f % 1000u));
  gfx_text(8, y, ff, theme->text, GFX_LEFT, gfx_strdup(s));
  static const uint8_t from_end[N_STEPS] = { 3, 5, 6, 7, 9 };   // the step's digit, counted from the end
  int len = (int)strlen(s), at = len - from_end[step];
  char pre[32]; memcpy(pre, s, (size_t)at); pre[at] = 0;
  char dig[2] = { s[at], 0 };
  gfx_hline(8 + gfx_text_width(ff, pre), y + ff->height + 1, gfx_text_width(ff, dig), 2, theme->accent);
  int fw = gfx_text_width(ff, s);
  gfx_text(8 + fw + 6, gfx_text_baseline(ff, y, uf), uf, theme->text_dim, GFX_LEFT, "MHz");
  freq_t sv = steps[step];
  if (sv >= 1000000u) plot_printf(s, sizeof s, "%s %u MHz", text(T_TUNE_STEP), (unsigned)(sv / 1000000u));
  else if (sv >= 1000u) plot_printf(s, sizeof s, "%s %u kHz", text(T_TUNE_STEP), (unsigned)(sv / 1000u));
  else plot_printf(s, sizeof s, "%s %u Hz", text(T_TUNE_STEP), (unsigned)sv);
  int tw = gfx_text_width(hf, s) + 10;
  int ty = gfx_text_baseline(ff, y, hf);   // the tag's text on the frequency's baseline, the tag around it
  gfx_rect(SCR_W - 8 - tw, ty - 2, tw, hf->height + 4, theme->accent);
  gfx_text(SCR_W - 8 - tw / 2, gfx_text_mid(hf, ty - 2, hf->height + 4), hf, theme->on_accent, GFX_CENTER, gfx_strdup(s));
  y += ff->height + 8;

  // SWR and BEST SEEN
  const font_t *lf = font(F_MONO_10), *big = font(F_MONO_72);
  gfx_hline(8, y, SCR_W - 16, 1, theme->line);
  gfx_text(8, y + 4, lf, theme->text_dim, GFX_LEFT, text(T_CHECK_SWR));
  gfx_text(SCR_W - 8, y + 4, lf, theme->text_dim, GFX_RIGHT, text(T_TUNE_BEST_SEEN));
  int vy = y + 4 + lf->height;
  gfx_text(4, vy, big, theme->text, GFX_LEFT, have ? (v.swr < 99.99f ? fmt("%s%d.%0*d", v.swr, 2) : ">99") : wait);
  // BEST SEEN's value on the big number's baseline, but always under UNCALIBRATED: with the
  // fallback fonts (no font file) the big number is small and the two would meet
  int by = gfx_text_baseline(big, vy, ff);
  if (uncal) {
    gfx_text(SCR_W - 8, vy + 4, hf, theme->text_dim, GFX_RIGHT, text(T_CHECK_UNCALIBRATED));
    if (by < vy + 4 + hf->height + 2) by = vy + 4 + hf->height + 2;
  }
  gfx_text(SCR_W - 8, by, ff, theme->accent, GFX_RIGHT, have && v.best ? fmt("%s%d.%0*d", v.best, 2) : wait);
  y = (vy + big->height > by + ff->height ? vy + big->height : by + ff->height) + 4;

  // The gauge: 1.0 to 3.0, the 2:1 mark, the best seen
  int gx = 9, gw = SCR_W - 18;
  gfx_rect(gx, y + 6, gw, 6, theme->surface);
  gfx_frame(gx - 1, y + 5, gw + 2, 8, 1, theme->line);
  if (have) {
    float t = (v.swr - 1.0f) / 2.0f;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    gfx_rect(gx, y + 7, (int)(t * gw), 5, theme->text);
  }
  gfx_vline(gx + gw / 2, y + 3, 12, 1, theme->text_dim);
  if (have && v.best) {
    float t = (v.best - 1.0f) / 2.0f;
    if (t > 1) t = 1;
    gfx_rect(gx + (int)(t * (gw - 2)), y, 2, 18, theme->accent);
  }
  y += 20;
  gfx_text(gx, y, lf, theme->text_dim, GFX_LEFT, "1.0");
  gfx_text(gx + gw / 2, y, lf, theme->text_dim, GFX_CENTER, "2:1");
  gfx_text(gx + gw, y, lf, theme->text_dim, GFX_RIGHT, "3.0");
  y += lf->height + 6;

  // The figures, 2 x 3: their cells take the height the note under them leaves (owner, 2026-12-21:
  // use the vertical space), 34 to 60 px each
  bool harmonic = measure_harmonic_from() < measure_points();   // FR-001: on the clock chip's harmonic
  const font_t *nf = font(harmonic ? F_TEXT_13B : F_TEXT_11);
  const char *note = text(harmonic ? T_READOUT_HARMONIC : T_TUNE_HOWTO);
  int free_h = SCR_KEYS_Y - 8 - y - 4 - 6 - screens_wrap_height(SCR_W - 16, nf, note);
  int cw = (SCR_W - 16 - 1) / 2, ch = free_h / 3;
  if (ch < 34) ch = 34;
  if (ch > 60) ch = 60;
  gfx_rect(8, y, SCR_W - 16, 3 * ch + 4, theme->line);
  float mag = vna_sqrtf(v.r * v.r + v.x * v.x), w = 2 * VNA_PI * (float)f;
  bool z = have && mag < MAG_MAX;            // else a dash for what comes from the impedance
  char zs[32];
  if (z) {
    plot_printf(zs, sizeof zs, "%s %s j%s", fmt("%s%d.%0*d", v.r, 1), v.x < 0 ? "\xE2\x88\x92" : "+", fmt("%s%d.%0*d", v.x < 0 ? -v.x : v.x, 1));
  } else strcpy(zs, "\xE2\x80\x93");
  stat(9, y + 1, cw, ch, T_CHECK_IMPEDANCE, gfx_strdup(zs), z ? "\xCE\xA9" : NULL);
  stat(9 + cw + 1, y + 1, cw, ch, T_TUNE_MAG, z ? fmt("%s%d.%0*d", mag, 1) : have ? ">9999" : wait, have ? "\xCE\xA9" : NULL);
  stat(9, y + ch + 2, cw, ch, T_TUNE_PHASE, z ? fmt("%s%d.%0*d", vna_atan2f_deg(v.x, v.r), 1) : wait, z ? "\xC2\xB0" : NULL);
  stat(9 + cw + 1, y + ch + 2, cw, ch, T_TUNE_RETURN_LOSS, have && rd.g > 1e-6f ? fmt("%s%d.%0*d", -vna_log10f_x_10(rd.g * rd.g), 1) : wait, have ? "dB" : NULL);
  bool l = v.x >= 0;
  float series = l ? v.x / w * 1e6f : (v.x < -1e-6f ? -1.0f / (w * v.x) * 1e12f : 0);
  stat(9, y + 2 * ch + 3, cw, ch, l ? T_TUNE_SERIES_L : T_TUNE_SERIES_C, z ? fmt("%s%d.%0*d", series, l ? 3 : 1) : wait, z ? (l ? "\xC2\xB5H" : "pF") : NULL);
  stat(9 + cw + 1, y + 2 * ch + 3, cw, ch, T_TUNE_Q, z && v.r > 1e-3f ? fmt("%s%d.%0*d", (v.x < 0 ? -v.x : v.x) / v.r, 2) : wait, NULL);
  y += 3 * ch + 4 + 6;
  screens_wrap(8, y, SCR_W - 16, nf, harmonic ? theme->accent_deep : theme->text_dim, note);

  scr_keys(keys());
  if (keys_on) scr_jog_frame(keys(), key_sel);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN:
      if (keys_on) key_sel = (uint8_t)((key_sel + K_N + 1 + ev->dir) % (K_N + 1));   // K_N: the help mark
      else move(ev->dir);
      break;
    case INPUT_PUSH: push(); break;
    case INPUT_BACK:
      if (keys_on) { keys_on = false; break; }
      leave();
      break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      if (k >= 0) { keys_on = false; press(k); break; }
      if (ev->y >= FREQ_Y && ev->y < FREQ_Y + 50) {
        if (ev->x >= SCR_W - 110) next_step();          // the STEP tag
        else type();
      }
      break;
    }
  }
}

// The STEP tag held: every step
FLYOUT_CODE static void options(flyout_t *m, int x, int y) {
  static const char *const name[N_STEPS] = { "100 Hz", "1 kHz", "10 kHz", "100 kHz", "1 MHz" };
  if (x >= 0) m->id = x >= SCR_W - 110 && y >= FREQ_Y && y < FREQ_Y + 50;
  m->n = N_STEPS; m->sel = step;
  memcpy(m->opt, name, sizeof name);
}
FLYOUT_CODE static void pick(int id, int i) { (void)id; keys_on = keys_place = false; step = (uint8_t)i; UI_DID("step"); }

const screen_t screen_tune = { "tune", enter, draw, event, "tune", options, pick, screen_always };

#ifdef UI_COVERAGE
uint32_t tune_cov_state(void) { return step | (uint32_t)keys_on << 4 | (uint32_t)keys_place << 5 | (uint32_t)key_sel << 8; }
#endif
