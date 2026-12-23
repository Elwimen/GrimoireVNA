/* GrimoireVNA: RLC Meter, a module (T110; owner, 2026-12-23). GPL v3 or later. */
// One part on PORT 1, from the centre pin to the shell: is it a capacitor, a coil or a resistor, its
// value, series resistance, Q and self-resonance. The range the tools share (RANGE) is swept in parts
// of up to a decade and a thinned curve of S11 kept.
//   - What it is: from the lowest frequencies where the part can be read at all. Higher up a
//     capacitor turns into a coil past its self-resonance, and a coil into a capacitor. A coil whose
//     wire outweighs it down there is still a coil when its reactance takes over by 10 MHz.
//   - The value: where S11 moves most for a change of the part, which is where its reactance is near
//     50 ohm; `gain` says how much. Only under half the self-resonance, whose pull (1 - (f/fr)^2) is
//     taken out. A resonance above the range pulls too: 1/C - L w^2 (a coil: 1/L - C w^2) is a
//     straight line over w^2, and its start at zero is the part without the pull.
//   - S11 is taken to be right to 0.01: the error given is that over the gain, and a series
//     resistance under what that hides is given as "under", the Q then as "over".
#include "gv_mod.h"

#define PER_PART 40
#define PARTS    4                             // 100 kHz to 900 MHz; the last part takes what is left
#define G_ERR    0.01f                         // what S11 is taken to be right to
#define GAIN_MIN 0.02f                         // under this the part cannot be read: 0.5 ohm, 5 k ohm
#define TWO_PI   6.2831853f

static const gv_api_t *api;
static struct { uint32_t f; float re, im; } c[PER_PART * PARTS];
static int n;
static uint8_t busy, state, type, near;        // near: read over half its self-resonance, the range starts too high
enum { S_NONE, S_DONE, S_NOCAL, S_OPEN, S_SHORT, S_NEAR };
enum { T_C, T_L, T_R };
static float value, r_s, r_min, q, err;        // farad, henry or ohm; ohm; ohm; -; percent
static uint32_t f_at, f_res;                   // where it was read; the self-resonance (0: not in the range)
static const char near_note[] = "Read close to its self-resonance: rough. Set a range that starts lower with RANGE.";
static char big[12], rv[4][20], note[96];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static float absf(float x) { return x < 0 ? -x : x; }
static char *mhz(char *p, uint32_t f) { return cat(api->fmt_fixed(p, f / 1e6f, f >= 100000000u ? 1 : f >= 1000000u ? 2 : 3), " MHz"); }

static uint32_t part_end(uint32_t f, uint32_t hi) {
  uint32_t d = 1000;
  while (d <= f && d < 1000000000u) d *= 10;
  return d > hi || hi - d < d / 5 ? hi : d;
}

// The impedance at point i, and how much S11 moves for a relative change of it: 100 |Z| / |Z + 50|^2
static float z_at(int i, float *r, float *x) {
  float re = c[i].re, im = c[i].im, d = (1 - re) * (1 - re) + im * im;
  if (d < 1e-9f) d = 1e-9f;
  *r = 50 * (1 - re * re - im * im) / d;
  *x = 100 * im / d;
  float a = *r + 50, m = a * a + *x * *x;
  return m > 1 ? 100 * __builtin_sqrtf(*r * *r + *x * *x) / m : 0;
}

static void analyze(void) {
  float r, x, sr = 0, sx = 0;
  int i0 = 0, k = 0;
  while (i0 < n && z_at(i0, &r, &x) < GAIN_MIN) i0++;
  if (i0 >= n - 1) {                           // never readable: nothing there, or a short
    z_at(n - 1, &r, &x);
    state = r * r + x * x > 2500 ? S_OPEN : S_SHORT;
    return;
  }
  for (int i = i0; i < n && k < 5; i++, k++) { z_at(i, &r, &x); sr += r; sx += x; }
  type = absf(sx) <= absf(sr) ? T_R : sx < 0 ? T_C : T_L;
  int i1 = i0;                                 // from here on it is what `type` says
  for (int i = i0; type == T_R && i < n - 1 && c[i + 1].f < 10000000; i++) {
    float r1, x1;
    z_at(i, &r, &x); z_at(i + 1, &r1, &x1);
    if (x * x1 > 0 && absf(x) > absf(r) && absf(x1) > absf(r1)) { type = x < 0 ? T_C : T_L; i1 = i; }
  }
  state = S_DONE;
  f_res = 0; near = 0;

  if (type == T_R) {
    value = sr / k;
    f_at = c[i0].f;
    err = 100 * G_ERR / z_at(i0, &r, &x);
    for (int i = i0 + k; i < n && !f_res; i++) {   // here: up to where it stays a resistor
      z_at(i, &r, &x);
      if (absf(__builtin_sqrtf(r * r + x * x) - value) > 0.1f * value) f_res = c[i].f;
    }
    return;
  }

  // The self-resonance: X changes sign for good (two points). Through zero for a capacitor (X is
  // straight there), through infinity for a coil (there the susceptance is)
  float want = type == T_C ? -1 : 1, last = 0;
  for (int i = i1; i < n - 1; i++) {
    float r1, x1;
    z_at(i, &r, &x); z_at(i + 1, &r1, &x1);
    float y = type == T_C ? x : x / (r * r + x * x);
    if (i > i1 && x * want < 0 && x1 * want < 0) {
      f_res = c[i - 1].f + (uint32_t)((float)(c[i].f - c[i - 1].f) * absf(last) / (absf(last) + absf(y)));
      break;
    }
    last = y;
  }

  // The best point, then the mean over those nearly as good
  int best = i1;
  float gb = 0;
  for (int i = i1; i < n && (!f_res || c[i].f <= f_res / 2); i++) {
    float g = z_at(i, &r, &x);
    if (x * want > 0 && g > gb) { gb = g; best = i; }
  }
  if (gb == 0) gb = z_at(i1, &r, &x);

  // No resonance in the range: the straight line's pull at the best point's w^2 (t = 1 there)
  float pull1 = f_res ? (float)c[best].f / (float)f_res : 0;
  pull1 *= pull1;
  if (!f_res) {
    float s0 = 0, st = 0, sy = 0, stt = 0, sty = 0;
    for (int i = i1; i < n; i++) {
      float g = z_at(i, &r, &x), t = (float)c[i].f / (float)c[best].f, y;
      if (x * want <= 0 || g < 0.3f * gb) continue;
      y = type == T_C ? -x * t : 50 * t * 50 / x;   // over w: the scale does not matter
      g *= g; t *= t;
      s0 += g; st += g * t; sy += g * y; stt += g * t * t; sty += g * t * y;
    }
    float d = s0 * stt - st * st;
    if (d > 1e-6f * s0 * s0) {
      float slope = (s0 * sty - st * sy) / d, start = (sy - slope * st) / s0;
      if (slope < 0 && start > 0) pull1 = -slope / start;
    }
    if (pull1 > 0.5f) pull1 = 0.5f;
  }
  float sw = 0, sv = 0;
  sr = 0;
  for (int i = i1; i < n && (i <= best || !f_res || c[i].f <= f_res / 2); i++) {
    float g = z_at(i, &r, &x), w = TWO_PI * (float)c[i].f, t = (float)c[i].f / (float)c[best].f;
    if (x * want <= 0 || g < 0.8f * gb) continue;
    float pull = 1 - pull1 * t * t;
    if (pull < 0.1f) continue;
    sv += g * (type == T_C ? pull / (w * -x) : pull * x / w);
    sr += g * (type == T_C ? r : r * pull * pull);
    sw += g;
  }
  if (sw <= 0) { state = S_NEAR; return; }
  value = sv / sw;
  r_s = sr / sw;
  f_at = c[best].f;
  float w = TWO_PI * (float)f_at, xb = type == T_C ? 1 / (w * value) : w * value;
  r_min = G_ERR * (xb * xb + 2500) / 100;
  q = xb / (r_s > r_min ? r_s : r_min);
  near = f_res && f_at > f_res / 2;
  err = 100 * G_ERR / (gb * (1 - pull1) * (1 - pull1));   // the pull is only as well known as the resonance
}

static void measure(void) {
  uint32_t lo, hi;
  api->range(&lo, &hi);
  busy = 1;
  api->redraw();
  n = 0;
  int parts = 0;
  for (uint32_t a = lo, b; a < hi && parts < PARTS; a = b, parts++) {
    b = parts == PARTS - 1 ? hi : part_end(a, hi);
    int got = api->sweep(a, b, 201);
    if (!got) { busy = 0; state = S_NOCAL; return; }
    for (int k = 0; k < PER_PART; k++) {
      int i = k * got / PER_PART;
      c[n].f = api->freq(i);
      api->s11(i, &c[n].re, &c[n].im);
      n++;
    }
  }
  analyze();
  busy = 0;
}

// Three figures: 4.70, 47.0, 470
static char *fig3(char *p, float v) { return api->fmt_fixed(p, v, v < 9.995f ? 2 : v < 99.95f ? 1 : 0); }

static void build(gv_view_t *v) {
  v->title = "RLC Meter";
  v->action = busy ? 0 : "MEASURE";
  v->range = !busy;
  v->kind = GV_VIEW_LIST;
  if (busy) { v->note = "Measuring..."; return; }
  if (state != S_DONE) {
    v->note = state == S_NOCAL ? "No calibration covers this range. Calibrate the full range, or set a smaller one with RANGE." :
              state == S_OPEN  ? "Nothing to read: no part, or one too small or too large for this range." :
              state == S_NEAR  ? near_note :
              state == S_SHORT ? "This reads as a short: a wire, or a part too small or too large for this range." :
              "Connect one part to PORT 1, from the centre pin to the shell, with short leads. Then MEASURE.";
    return;
  }
  // The value in the unit that gives it one to three figures before the point
  static const char *const unit[3][3] = { { "pF", "nF", "\xC2\xB5" "F" }, { "nH", "\xC2\xB5H", "mH" }, { GV_OHM, "k" GV_OHM, "k" GV_OHM } };
  float s = type == T_C ? value * 1e12f : type == T_L ? value * 1e9f : value;
  int u = 0;
  while (u < 2 && s >= 999.5f) { s /= 1000; u++; }
  fig3(big, s);
  v->kind = GV_VIEW_BIG;
  v->big_label = type == T_C ? "CAPACITOR" : type == T_L ? "COIL" : "RESISTOR";
  v->big_value = big;
  v->big_unit = unit[type][u];
  int k = 0;
  if (type != T_R) {
    int hid = r_s <= r_min;
    cat(fig3(hid ? cat(rv[0], "under ") : rv[0], hid ? r_min : r_s), " " GV_OHM);
    v->rows[k++] = (gv_row_t){ "Series resistance", rv[0], 0, 0, 0 };
    api->fmt_fixed(hid ? cat(rv[1], "over ") : rv[1], q, q < 10 ? 1 : 0);
    v->rows[k++] = (gv_row_t){ "Q", rv[1], 0, 0, 0 };
  }
  if (f_res) mhz(rv[2], f_res);
  else mhz(cat(rv[2], "over "), c[n - 1].f);
  v->rows[k++] = (gv_row_t){ type == T_R ? "Within 10 % up to" : "Self-resonance", rv[2], 0, 0, 0 };
  mhz(rv[3], f_at);
  v->rows[k++] = (gv_row_t){ "Read at", rv[3], 0, 0, 0 };
  v->n_rows = (uint8_t)k;
  if (near) { v->note = near_note; return; }
  char *p = api->fmt_uint(cat(note, "Right to about "), (uint32_t)(err + 0.99f));
  cat(p, err > 10 ? " %: far from 50 " GV_OHM " in this range, so a rough value." : " %, with a good calibration. The leads count too.");
  v->note = note;
}

static void action(void) { measure(); }

static const gv_mod_t mod = { build, action, 0, 0, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  api = a;
  if (a->size < sizeof *a) return 0;           // a firmware without range()
  busy = 0; state = S_NONE; n = 0;
  return &mod;
}

GV_MODULE_HEADER(rlc_header, "RLC Meter", "A part's value, Q and self-resonance", "RLCM", 1, init);
