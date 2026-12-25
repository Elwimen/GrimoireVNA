/* GrimoireVNA: RLC Meter, a module (T110; owner, 2026-12-23). GPL v3 or later. */
// One part on PORT 1, from the centre pin to the shell: is it a capacitor, a coil or a resistor, its
// value, series resistance, Q and self-resonance. The range the tools share (RANGE) is swept in parts
// of up to a decade, again and again (api->live), so it follows what is connected; PAUSE keeps a reading.
//   - What it is: from the lowest frequencies where the part can be read at all. Higher up a
//     capacitor turns into a coil past its self-resonance, and a coil into a capacitor. A coil whose
//     wire outweighs it down there is still a coil when its reactance takes over by 10 MHz.
//   - The value: where S11 moves most for a change of the part, which is where its reactance is near
//     50 ohm; `gain` says how much. Only under half the self-resonance, whose pull (1 - (f/fr)^2) is
//     taken out. A resonance above the range pulls too: 1/C - L w^2 (a coil: 1/L - C w^2) is a
//     straight line over w^2, and its start at zero is the part without the pull.
//   - S11 is taken to be right to 0.01: the error given is that over the gain, and a series
//     resistance under what that hides is given as "under", the Q then as "over".
//   - The self-resonance is then swept again, closely, for its exact frequency.
// CHART: the impedance on log scales, where a capacitor falls, a coil rises, a resistor is flat, and
// the self-resonance is the valley (capacitor) or the peak (coil); at the marker, what the part is
// there: the ohms, and the capacitance or inductance they make.
// Built in only: with the chart it is over a card module's 6 KB.
#include "gv_mod.h"

#define PER_PART 40
#define PARTS    4                             // 100 kHz to 900 MHz; the last part takes what is left
#define G_ERR    0.01f                         // what S11 is taken to be right to
#define GAIN_MIN 0.02f                         // under this the part cannot be read: 0.5 ohm, 5 k ohm
#define TWO_PI   6.2831853f

static const gv_api_t *api;
// The curve: S11 in 1/16384 (2 is the edge), its frequencies by part
#define UNIT 16384.0f
static int16_t c[PER_PART * PARTS][2];
static struct { uint32_t f0, step; } part[PARTS];
static int n, shown;                           // points in the curve; in the one shown
static uint32_t res_step;                      // the curve's points at the self-resonance are this far apart
#define N_CHART 101
static float lz[N_CHART];                      // log10 of |Z|, log frequency scale
static uint8_t chart;
enum { S_NONE, S_DONE, S_NOCAL, S_OPEN, S_SHORT, S_NEAR };
enum { T_C, T_L, T_R };
typedef struct {
  uint8_t state, type, near;                   // near: read over half its self-resonance, the range starts too high
  float value, r_s, r_min, q, err;             // farad, henry or ohm; ohm; ohm; -; percent
  uint32_t f_at, f_res;                        // where it was read; the self-resonance (0: not in the range)
} result_t;
static result_t w, d;                          // being worked out, and shown (whole results only)
static uint8_t paused, step;                   // step: the part being swept, or REFINE
#define REFINE PARTS
static uint32_t lo, hi, at;                    // the range, and where the next part starts
static const char near_note[] = "Read close to its self-resonance: rough. Set a range that starts lower with RANGE.";
static char big[12], rv[4][20], note[160];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static float absf(float x) { return x < 0 ? -x : x; }
static char *mhz(char *p, uint32_t f) { return cat(api->fmt_fixed(p, f / 1e6f, f >= 100000000u ? 1 : f >= 1000000u ? 2 : 3), " MHz"); }

static uint32_t part_end(uint32_t f, uint32_t hi) {
  uint32_t d = 1000;
  while (d <= f && d < 1000000000u) d *= 10;
  return d > hi || hi - d < d / 5 ? hi : d;
}

static uint32_t c_f(int i) { return part[i / PER_PART].f0 + part[i / PER_PART].step * (uint32_t)(i % PER_PART); }

// The impedance S11 re, im is, and how much S11 moves for a relative change of it: 100 |Z| / |Z + 50|^2
static float z_of(float re, float im, float *r, float *x) {
  float d = (1 - re) * (1 - re) + im * im;
  if (d < 1e-9f) d = 1e-9f;
  *r = 50 * (1 - re * re - im * im) / d;
  *x = 100 * im / d;
  float a = *r + 50, m = a * a + *x * *x;
  return m > 1 ? 100 * __builtin_sqrtf(*r * *r + *x * *x) / m : 0;
}
static float z_at(int i, float *r, float *x) { return z_of(c[i][0] / UNIT, c[i][1] / UNIT, r, x); }
static float r_hidden(float r, float x) { return G_ERR * ((r + 50) * (r + 50) + x * x) / 100; }   // the ohms S11 cannot tell

static float log2_(float v) {                  // v > 0
  union { float f; uint32_t u; } b = { v };
  int e = (int)(b.u >> 23) - 127;
  b.u = (b.u & 0x7FFFFF) | 0x3F800000;
  float t = (b.f - 1) / (b.f + 1), s = t * t;
  return (float)e + 2.8853901f * t * (1 + s * (1 / 3.0f + s * (0.2f + s / 7)));
}
static float exp2_(float v) {
  union { float f; uint32_t u; } b;
  int e = (int)v;                              // v >= 0 here
  float y = (v - (float)e) * 0.6931472f;
  b.u = (uint32_t)(e + 127) << 23;
  return b.f * (1 + y * (1 + y / 2 * (1 + y / 3 * (1 + y / 4 * (1 + y / 5 * (1 + y / 6))))));
}
static uint32_t chart_f(int k) {
  float l0 = log2_((float)c_f(0)), l1 = log2_((float)c_f(n - 1));
  return (uint32_t)exp2_(l0 + (l1 - l0) * (float)k / (N_CHART - 1));
}
// The impedance at f, between the curve's points
static void z_near(uint32_t f, float *r, float *x) {
  int i = 0;
  while (i < n - 2 && c_f(i + 1) < f) i++;
  float t = ((float)f - (float)c_f(i)) / (float)(c_f(i + 1) - c_f(i)), g[2];
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  for (int k = 0; k < 2; k++) g[k] = ((float)c[i][k] + t * (float)(c[i + 1][k] - c[i][k])) / UNIT;
  z_of(g[0], g[1], r, x);
}

// The self-resonance swept closely, around where the curve has it: X's change of sign
static void refine(float want) {
  float r, x, re, im, last = 0;
  for (int i = 0; i < PER_PART; i++) {
    api->s11(i, &re, &im);
    z_of(re, im, &r, &x);
    if (w.type == T_L) x /= r * r + x * x + 1e-9f;
    if (i && last * want > 0 && x * want <= 0) {
      w.f_res = api->freq(i - 1) + (uint32_t)((float)(api->freq(i) - api->freq(i - 1)) * last / (last - x));
      return;
    }
    last = x;
  }
}

static void analyze(void) {
  float r, x, sr = 0, sx = 0;
  int i0 = 0, k = 0;
  while (i0 < n && z_at(i0, &r, &x) < GAIN_MIN) i0++;
  if (i0 >= n - 1) {                           // never readable: nothing there, or a short
    z_at(n - 1, &r, &x);
    w.state = r * r + x * x > 2500 ? S_OPEN : S_SHORT;
    return;
  }
  for (int i = i0; i < n && k < 5; i++, k++) { z_at(i, &r, &x); sr += r; sx += x; }
  w.type = absf(sx) <= absf(sr) ? T_R : sx < 0 ? T_C : T_L;
  int i1 = i0;                                 // from here on it is what `w.type` says
  for (int i = i0; w.type == T_R && i < n - 1 && c_f(i + 1) < 10000000; i++) {
    float r1, x1;
    z_at(i, &r, &x); z_at(i + 1, &r1, &x1);
    if (x * x1 > 0 && absf(x) > absf(r) && absf(x1) > absf(r1)) { w.type = x < 0 ? T_C : T_L; i1 = i; }
  }
  w.state = S_DONE;
  w.f_res = 0; w.near = 0;

  if (w.type == T_R) {
    w.value = sr / k;
    w.f_at = c_f(i0);
    w.err = 100 * G_ERR / z_at(i0, &r, &x);
    for (int i = i0 + k; i < n && !w.f_res; i++) {   // here: up to where it stays a resistor
      z_at(i, &r, &x);
      if (absf(__builtin_sqrtf(r * r + x * x) - w.value) > 0.1f * w.value) w.f_res = c_f(i);
    }
    return;
  }

  // The self-resonance: X changes sign for good (two points). Through zero for a capacitor (X is
  // straight there), through infinity for a coil (there the susceptance is)
  float want = w.type == T_C ? -1 : 1, last = 0;
  for (int i = i1; i < n - 1; i++) {
    float r1, x1;
    z_at(i, &r, &x); z_at(i + 1, &r1, &x1);
    float y = w.type == T_C ? x : x / (r * r + x * x);
    if (i > i1 && x * want < 0 && x1 * want < 0) {
      w.f_res = c_f(i - 1) + (uint32_t)((float)(c_f(i) - c_f(i - 1)) * absf(last) / (absf(last) + absf(y)));
      res_step = c_f(i) - c_f(i - 1);
      break;
    }
    last = y;
  }

  // The best point, then the mean over those nearly as good
  int best = i1;
  float gb = 0;
  for (int i = i1; i < n && (!w.f_res || c_f(i) <= w.f_res / 2); i++) {
    float g = z_at(i, &r, &x);
    if (x * want > 0 && g > gb) { gb = g; best = i; }
  }
  if (gb == 0) gb = z_at(i1, &r, &x);

  // No resonance in the range: the straight line's pull at the best point's w^2 (t = 1 there)
  float pull1 = w.f_res ? (float)c_f(best) / (float)w.f_res : 0;
  pull1 *= pull1;
  if (!w.f_res) {
    float s0 = 0, st = 0, sy = 0, stt = 0, sty = 0;
    for (int i = i1; i < n; i++) {
      float g = z_at(i, &r, &x), t = (float)c_f(i) / (float)c_f(best), y;
      if (x * want <= 0 || g < 0.3f * gb) continue;
      y = w.type == T_C ? -x * t : 50 * t * 50 / x;   // over w: the scale does not matter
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
  for (int i = i1; i < n && (i <= best || !w.f_res || c_f(i) <= w.f_res / 2); i++) {
    float g = z_at(i, &r, &x), om = TWO_PI * (float)c_f(i), t = (float)c_f(i) / (float)c_f(best);
    if (x * want <= 0 || g < 0.8f * gb) continue;
    float pull = 1 - pull1 * t * t;
    if (pull < 0.1f) continue;
    sv += g * (w.type == T_C ? pull / (om * -x) : pull * x / om);
    sr += g * (w.type == T_C ? r : r * pull * pull);
    sw += g;
  }
  if (sw <= 0) { w.state = S_NEAR; return; }
  w.value = sv / sw;
  w.r_s = sr / sw;
  w.f_at = c_f(best);
  float om = TWO_PI * (float)w.f_at, xb = w.type == T_C ? 1 / (om * w.value) : om * w.value;
  w.r_min = r_hidden(0, xb);
  w.q = xb / (w.r_s > w.r_min ? w.r_s : w.r_min);
  w.near = w.f_res && w.f_at > w.f_res / 2;
  w.err = 100 * G_ERR / (gb * (1 - pull1) * (1 - pull1));   // the pull is only as well known as the resonance
}

// The next part of the range, or the resonance closely, to be swept by the main loop
static uint32_t part_hi;
static void ask(void) {
  part_hi = step == PARTS - 1 ? hi : part_end(at, hi);
  // A part stops one point short of the next one's first
  if (!api->live(at, part_hi == hi ? hi : part_hi - (part_hi - at) / PER_PART, PER_PART)) { d.state = S_NOCAL; api->live(0, 0, 0); }
}
static void begin(void) { api->range(&lo, &hi); step = 0; at = lo; ask(); }

static void show(void) {
  d = w;
  shown = n;
  for (int k = 0; k < N_CHART; k++) {
    float r, x;
    z_near(chart_f(k), &r, &x);
    lz[k] = log2_(r * r + x * x + 1e-6f) * 0.15051500f;   // log10 of the square root
  }
  begin();                                     // and again
}

// A sweep has ended: keep it, and ask for the next
static void tick(void) {
  if (paused) return;
  if (step == REFINE) { refine(w.type == T_C ? -1 : 1); show(); return; }
  part[step].f0 = api->freq(0);
  part[step].step = api->freq(1) - api->freq(0);
  for (int k = 0, i = step * PER_PART; k < PER_PART; k++, i++) {
    float g[2];
    api->s11(k, &g[0], &g[1]);
    for (int j = 0; j < 2; j++) c[i][j] = (int16_t)((g[j] > 1.99f ? 1.99f : g[j] < -1.99f ? -1.99f : g[j]) * UNIT);
  }
  step++;
  if (part_hi < hi) { at = part_hi; ask(); return; }
  n = step * PER_PART;
  analyze();
  if (w.state == S_DONE && w.type != T_R && w.f_res) {
    step = REFINE;
    uint32_t a = w.f_res - res_step, b = w.f_res + res_step;
    if (api->live(a < lo ? lo : a, b > hi ? hi : b, PER_PART)) return;
  }
  show();
}

// Three figures: 4.70, 47.0, 470
static char *fig3(char *p, float v) { return api->fmt_fixed(p, v, v < 9.995f ? 2 : v < 99.95f ? 1 : 0); }

// A value of the type, in the unit that gives it one to three figures before the point
static const char *scaled(char *p, int t, float s) {
  static const char *const unit[3][3] = { { "pF", "nF", "\xC2\xB5" "F" }, { "nH", "\xC2\xB5H", "mH" }, { GV_OHM, "k" GV_OHM, "k" GV_OHM } };
  s *= t == T_C ? 1e12f : t == T_L ? 1e9f : 1;
  int u = 0;
  while (u < 2 && s >= 999.5f) { s /= 1000; u++; }
  fig3(p, s);
  return unit[t][u];
}
static char *ohms(char *p, float r, float hid) {
  char v[12];
  const char *u = scaled(v, T_R, r > hid ? r : hid);
  return cat(cat(cat(r > hid ? p : cat(p, "under "), v), " "), u);
}

static void build_chart(gv_view_t *v) {
  int m = v->marker >= 0 && v->marker < N_CHART ? v->marker : N_CHART / 2;
  uint32_t f = chart_f(m);
  float r, x, om = TWO_PI * (float)f;
  z_near(f, &r, &x);
  v->kind = GV_VIEW_CHART;
  v->series[0] = lz; v->n_series = 1; v->points = N_CHART;
  v->log = 1; v->ymin = -1; v->ymax = 4; v->ylabel = "|Z| " GV_OHM;
  v->x_lo = c_f(0); v->x_hi = c_f(shown - 1);
  char *p = cat(ohms(cat(mhz(note, f), "  "), __builtin_sqrtf(r * r + x * x), 0), "  "), e[12];
  const char *u = scaled(e, x < 0 ? T_C : T_L, x < 0 ? -1 / (om * x) : x / om);
  p = cat(cat(cat(p, e), " "), u);
  v->marker_text = note;
  p = cat(ohms(cat(p + 1, "Resistance here "), r, r_hidden(r, x)), ". Falling: capacitor. Rising: coil.");
  if (d.state == S_DONE && d.type != T_R && d.f_res) cat(mhz(cat(p, " Self-resonance "), d.f_res), ".");
  v->note = note + __builtin_strlen(note) + 1;
}

static void build(gv_view_t *v) {
  uint32_t a, b;
  api->range(&a, &b);
  if (!paused && (a != lo || b != hi)) { d.state = S_NONE; begin(); }   // opened, or RANGE changed
  v->title = paused ? "RLC Meter: paused" : "RLC Meter";
  v->action = paused ? "RUN" : "PAUSE";
  v->range = 1;
  v->kind = GV_VIEW_LIST;
  if (d.state == S_NONE) { v->note = "Measuring..."; return; }
  if (shown && d.state != S_NOCAL) {
    v->key2 = chart ? "VALUE" : "CHART";
    if (chart) { build_chart(v); return; }
  }
  if (d.state != S_DONE) {
    v->note = d.state == S_NOCAL ? "No calibration covers this range. Calibrate the full range, or set a smaller one with RANGE." :
              d.state == S_OPEN  ? "Connect one part to PORT 1, from the centre pin to the shell, with short leads. (Or it is too small or too large for this range.)" :
              d.state == S_NEAR  ? near_note :
              "This reads as a short: a wire, or a part too small or too large for this range.";
    return;
  }
  v->big_unit = scaled(big, d.type, d.value);
  v->kind = GV_VIEW_BIG;
  v->big_label = d.type == T_C ? "CAPACITOR" : d.type == T_L ? "COIL" : "RESISTOR";
  v->big_value = big;
  int k = 0;
  if (d.type != T_R) {
    int hid = d.r_s <= d.r_min;
    ohms(rv[0], d.r_s, d.r_min);
    v->rows[k++] = (gv_row_t){ "Series resistance", rv[0], 0, 0, 0 };
    api->fmt_fixed(hid ? cat(rv[1], "over ") : rv[1], d.q, d.q < 10 ? 1 : 0);
    v->rows[k++] = (gv_row_t){ "Q", rv[1], 0, 0, 0 };
  }
  if (d.f_res) mhz(rv[2], d.f_res);
  else mhz(cat(rv[2], "over "), c_f(shown - 1));
  v->rows[k++] = (gv_row_t){ d.type == T_R ? "Within 10 % up to" : "Self-resonance", rv[2], 0, 0, 0 };
  mhz(rv[3], d.f_at);
  v->rows[k++] = (gv_row_t){ "Read at", rv[3], 0, 0, 0 };
  v->n_rows = (uint8_t)k;
  if (d.near) { v->note = near_note; return; }
  char *p = api->fmt_uint(cat(note, "Right to about "), (uint32_t)(d.err + 0.99f));
  cat(p, d.err > 10 ? " %: far from 50 " GV_OHM " in this range, so a rough d.value." : " %, with a good calibration. The leads count too.");
  v->note = note;
}

static void action(void) {
  paused = !paused;
  if (paused) api->live(0, 0, 0);
  else begin();
}
static void key2(void) { chart = !chart; }

static const gv_mod_t mod = { build, action, 0, tick, 0, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  api = a;
  if (!GV_API_HAS(a, live) || a->view_size < offsetof(gv_view_t, circuit)) return 0;   // an older firmware
  paused = chart = 0; d.state = S_NONE; n = shown = 0; lo = hi = 0;
  return &mod;
}

GV_MODULE_HEADER(rlc_header, "RLC Meter", "A part's value, Q and self-resonance", "RLCM", 1, init);
