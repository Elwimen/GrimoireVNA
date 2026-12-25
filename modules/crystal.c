/* GrimoireVNA: Crystal, a module (T106, Story 7 scenario 3). GPL v3 or later. */
// A quartz crystal between the centre pins of PORT 1 and PORT 2: its series and parallel resonance, Q,
// and the parts of its equivalent circuit, Rm, Lm and Cm in series with C0 across them.
//   In that place it is an impedance Z in a loop of 100 ohm: S21 = 100 / (100 + Z). Without C0, whose
//   current is taken off, what is left is Zm = Rm + jX, and near the resonance X is a straight line
//   over frequency: 0 at fs, its slope 4 pi Lm. A line fitted through the points (each as heavy as it
//   is well read, |S21|^4) gives fs and Lm, the mean of the real part Rm, then Cm = 1 / (w^2 Lm).
//   - C0: from the admittance 1.5 % below and above fs, where the resonance's own pull is as large
//     one way as the other (but for Cm / 4).
//   - The resonance is some kHz wide at most, too narrow to find in a wide range: FREQ takes the
//     frequency printed on the crystal, and 0.3 %, then 1 %, on each side is searched.
//   - fs is as right as the unit's own clock; Rm, Lm and Cm depend on both ports being 50 ohm, which the
//     calibration does not correct for PORT 2: in Renode, whose ports are not quite, Lm was 7 % high.
//   - A crystal rings: 2 Lm / (100 + Rm) seconds. Longer than a point is measured, the sweep comes too
//     early for it (low frequencies), and the note says so.
#include "gv_mod.h"

#define POINTS  201
#define TWO_PI  6.2831853f
#define F_MIN   100u                           // kHz, what FREQ takes
#define F_MAX   200000u
#define X_SPAN  150.0f                         // the last sweep reaches to X = +-150 ohm
#define RING    0.004f                         // s

static const gv_api_t *api;
enum { S_NONE, S_BUSY, S_NOCAL, S_NOTHRU, S_NOTHING, S_DONE };
static uint8_t state;
static uint32_t khz;                           // as printed on it
static uint32_t fs, fp;
static float rm, lm, cm, c0, q;                // ohm, henry, farad
static char title_f[16], rv[3][20], cv[4][14];
static gv_part_t cir[4];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static float absf(float v) { return v < 0 ? -v : v; }

static int sweep(uint32_t lo, uint32_t hi) {
  int n = api->sweep(lo, hi, POINTS);
  if (!n) state = S_NOCAL;
  else if (!(api->cal_steps() & 8)) { state = S_NOTHRU; n = 0; }
  return n;
}

// The admittance S21 is, in siemens; returns |S21|^2
static float admittance(int i, float *g, float *b) {
  float re, im;
  api->s21(i, &re, &im);
  float dr = 1 - re, m = 100 * (dr * dr + im * im), p = re * re + im * im;
  if (m < 1e-6f) m = 1e-6f;
  *g = (re * dr - im * im) / m;
  *b = im / m;                                 // Im(S (1 - S*)) = Im(S)
  return p;
}

// The highest |S21| within +-span of f, in `parts` sweeps; 0: nothing stands out
static uint32_t find(uint32_t f, uint32_t span, int parts, uint32_t *step) {
  float best = 0, sum = 0;
  uint32_t at = 0, w = 2 * span / (uint32_t)parts;
  int count = 0;
  *step = w / (POINTS - 1) + 1;
  for (int k = 0; k < parts; k++) {
    int n = sweep(f - span + w * (uint32_t)k, f - span + w * (uint32_t)(k + 1));
    if (!n) return 0;
    for (int i = 0; i < n; i++) {
      float g, b, p = __builtin_sqrtf(admittance(i, &g, &b));
      sum += p; count++;
      if (p > best) { best = p; at = api->freq(i); }
    }
  }
  return best > 0.1f && best > 3 * sum / (float)count ? at : 0;
}

// The capacitance the crystal is around f
static float c_at(uint32_t f) {
  int n = sweep(f - f / 2000, f + f / 2000);
  float s = 0;
  for (int i = 0; i < n; i++) { float g, b; admittance(i, &g, &b); s += b / (TWO_PI * (float)api->freq(i)); }
  return n ? s / (float)n : 0;
}

// The line through Zm's reactance over mid +-half: fs, Lm, Rm
static int fit(uint32_t mid, uint32_t half) {
  int n = sweep(mid - half, mid + half);
  if (!n) return 0;
  float s0 = 0, sf = 0, sx = 0, sff = 0, sfx = 0, sr = 0, u = 1 / (float)half;
  for (int i = 0; i < n; i++) {
    uint32_t f = api->freq(i);
    float g, b, p = admittance(i, &g, &b);
    b -= TWO_PI * (float)f * c0;
    float m = g * g + b * b;
    if (m < 1e-8f) continue;                   // over 10 k ohm: off the resonance
    float r = g / m, x = -b / m, d = (float)(int32_t)(f - mid) * u, w = p * p;
    if (absf(x) > 4 * X_SPAN) continue;
    s0 += w; sf += w * d; sx += w * x; sff += w * d * d; sfx += w * d * x; sr += w * r;
  }
  float den = s0 * sff - sf * sf;
  if (s0 <= 0 || den <= 1e-6f * s0 * s0) return 0;
  float k = (s0 * sfx - sf * sx) / den, d0 = (sf * sfx - sff * sx) / den / k;   // x = k (d - d0)
  if (k <= 0 || absf(d0) > 2) return 0;
  fs = mid + (uint32_t)(int32_t)(d0 * (float)half + (d0 < 0 ? -0.5f : 0.5f));
  lm = k * u / (2 * TWO_PI);
  rm = sr / s0;
  return 1;
}

static void measure(void) {
  state = S_BUSY;
  api->redraw();
  uint32_t f = khz * 1000, step, at;
  at = find(f, f / 1000 * 3, 5, &step);
  if (!at && state == S_BUSY) at = find(f, f / 100, 9, &step);
  if (!at) { if (state == S_BUSY) state = S_NOTHING; return; }
  c0 = (c_at(at - at / 200 * 3) + c_at(at + at / 200 * 3)) / 2;
  // Closer each time: around the peak first, then as far as X is worth reading
  uint32_t half = 6 * step;
  for (int k = 0; k < 4 && state == S_BUSY; k++) {
    if (half < 100) half = 100;                // 1 Hz a point
    if (!fit(at, half)) { if (state == S_BUSY) state = S_NOTHING; return; }
    at = fs;
    float h = X_SPAN / (2 * TWO_PI * lm);
    if (h > (float)(at / 200)) h = (float)(at / 200);
    half = (uint32_t)h;
  }
  if (state != S_BUSY) return;
  float w = TWO_PI * (float)fs;
  cm = 1 / (w * w * lm);
  if (rm < 0.1f) rm = 0.1f;
  q = w * lm / rm;
  c0 -= cm / 4;                                // what the pull below fs is more than the one above it
  if (c0 < 1e-14f) c0 = 1e-14f;
  // fp = fs sqrt(1 + Cm / C0), as a difference: Cm / C0 is some 1 / 300
  float e = cm / c0;
  fp = fs + (uint32_t)((float)fs * e / (1 + __builtin_sqrtf(1 + e)) + 0.5f);
  state = S_DONE;
}

//------------------------------------------------------------------------------
// The view
//------------------------------------------------------------------------------
static char *mhz(char *p, uint32_t f, int digits) {   // to the Hz: a float would not hold it
  p = api->fmt_uint(p, f / 1000000);
  *p++ = '.';
  uint32_t r = f % 1000000;
  for (uint32_t d = 100000; digits--; d /= 10) *p++ = (char)('0' + r / d % 10);
  return cat(p, " MHz");
}
// Three figures, in the unit that gives one to three before the point: v in units[0]
static void three(char *p, float v, const char *const *units) {
  int u = 0;
  while (u < 2 && v >= 999.5f) { v /= 1000; u++; }
  cat(api->fmt_fixed(p, v, v < 9.995f ? 2 : v < 99.95f ? 1 : 0), units[u]);
}

static void build(gv_view_t *v) {
  v->kind = GV_VIEW_LIST;
  v->title = "Crystal";
  if (state == S_BUSY) { v->note = "Measuring..."; return; }
  v->action = "MEASURE";
  v->key2 = "FREQ";
  mhz(title_f, khz * 1000, 3);
  if (state != S_DONE) {
    v->rows[0] = (gv_row_t){ "Printed on it", title_f, 0, 0, 0 };
    v->n_rows = 1;
    v->note = state == S_NOCAL ? "No calibration covers this frequency. Calibrate the full range, or HF." :
              state == S_NOTHRU ? "PORT 2 needs a calibration with the THRU step: Calibrate again, with a cable from PORT 1 to PORT 2 at the last step." :
              state == S_NOTHING ? "No crystal found within 1 % of this frequency. Is it between the two centre pins, and FREQ what is printed on it?" :
              "Connect the crystal between the centre pins of PORT 1 and PORT 2. FREQ: the frequency printed on it. Then MEASURE.";
    return;
  }
  static const char *const ohm[] = { " " GV_OHM, " k" GV_OHM, " M" GV_OHM }, *const henry[] = { " \xC2\xB5H", " mH", " H" },
                    *const farad[] = { " fF", " pF", " nF" };
  mhz(rv[0], fs, 6);
  mhz(rv[1], fp + 50, 4);                      // known to some 100 Hz: it hangs on C0
  uint32_t d = 1;                              // Q in three figures
  while (q >= 999.5f * (float)d) d *= 10;
  api->fmt_uint(rv[2], (uint32_t)(q / (float)d + 0.5f) * d);
  v->rows[0] = (gv_row_t){ "Series resonance", rv[0], 0, 0, 0 };
  v->rows[1] = (gv_row_t){ "Parallel resonance", rv[1], 0, 0, 0 };
  v->rows[2] = (gv_row_t){ "Q", rv[2], 0, 0, 0 };
  v->n_rows = 3;
  three(cv[0], rm, ohm); three(cv[1], lm * 1e6f, henry); three(cv[2], cm * 1e15f, farad); three(cv[3], c0 * 1e15f, farad);
  cir[0] = (gv_part_t){ GV_RESISTOR, GV_SERIES, "Rm", cv[0] };
  cir[1] = (gv_part_t){ GV_COIL, GV_SERIES, "Lm", cv[1] };
  cir[2] = (gv_part_t){ GV_CAPACITOR, GV_SERIES, "Cm", cv[2] };
  cir[3] = (gv_part_t){ GV_CAPACITOR, GV_ACROSS, "C0", cv[3] };
  v->circuit = cir; v->n_circuit = 4;
  v->from = "PORT 1"; v->to = "PORT 2";
  v->note = 2 * lm / (100 + rm) > RING ? "Rough: it rings longer than each point is measured. 1 pF is 1000 fF."
                                       : "What the crystal is made of, electrically. 1 pF is 1000 fF. The holder adds to C0.";
}

static void typed(uint32_t v) { khz = v; state = S_NONE; }
static void key2(void) { api->keypad("Printed on it", khz, F_MIN, F_MAX, "kHz", typed); }

static const gv_mod_t mod = { build, measure, 0, 0, 0, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, bands)) return 0;         // an older firmware: no circuit with a part across
  api = a; state = S_NONE; khz = 10000;
  return &mod;
}

GV_MODULE_HEADER(crystal_header, "Crystal", "A crystal's resonances, Q and circuit", "XTAL", 1, init);
