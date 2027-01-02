/* GrimoireVNA: Modulation, a module (owner, 2026-12-30). GPL v3 or later. */
// What modulates a signal on PORT 2: FM (deviation), AM (depth), how fast, and a picture of it.
//   The LO goes 48 kHz under the signal and stays there. The firmware gives its frequency and its amplitude
// without a gap (firmware/measure/demod.h), 96,000 values a second or means of so many; 400 pairs are one
// capture. Six lengths of capture, 4 ms to 3.2 s, cover rates from some 1 Hz to 10 kHz and more: at first, and
// when nothing fits any longer, each is tried, and the one kept in which the modulation shows best.
//   In a capture the strongest rhythm is found (a DFT with a window), and a sine fitted to it: its size is the
// deviation or the depth, its harmonics tell whether the modulation is a sine at all; if not, the
// deviation is half of what lies between the highest and the lowest.
//   FIND takes the strongest signal of RANGE: the LO steps through it, and where most comes out,
// a look from below tells where.
#include "gv_mod.h"
#include "vna_math.h"
#include "port2rx.h"

#define NP      400                            // pairs a capture
#define NC      101                            // points of the chart
#define K_MAX   120                            // cycles in a capture that are looked for, in the shortest one; a third of it in the others: 10 points a cycle
#define IF_HZ   48000
#define F_MIN   150000u                        // under it the LO itself comes through
#define F_H1    289800000u                     // above it the LO's 3rd harmonic listens
#define F_MAX   869900000u
#define STEP    35000u                         // of the LO, finding
#define WEAK    -60.0f                         // dBm: the noise of all 96 kHz is some 10 dB under this
#define PI      3.14159265f

static const gv_api_t *api;
static float *buf;                             // the pairs (rx_buffer)
static float col[NC];
static uint8_t gain;                           // RX_GAIN, or 0 for a strong one
enum { S_START, S_FIND, S_SIDE, S_RUN };
static uint8_t state, found, weak;
static uint32_t f_now, s_lo, s_hi, s_f, top_lo; static float top;   // the signal; finding: the range, the LO, the best so far
static const uint16_t every[] = { 1, 4, 16, 64, 256, 768 };
#define NE      (sizeof every / sizeof every[0])
typedef struct { float dc, size, rate, off, half; uint8_t ok; } wave_t;   // the mean, the sine, its Hz, its harmonics (of it), half of highest to lowest
static uint8_t e_now, e_best, hunting, missed, strong;
static wave_t fm, am;                          // Hz; 1: 100 %
static uint8_t is_am, any;                     // which one is the greater; there is one
static float best, level, centre, noise_hz;
static char big[16], rv[4][28], yl[28], note[120];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static float absf(float v) { return v < 0 ? -v : v; }
static uint32_t lo_for(uint32_t f) { return f > F_H1 ? (f - IF_HZ) / 3 : f - IF_HZ; }

//------------------------------------------------------------------------------
// Finding the signal
//------------------------------------------------------------------------------
// How much there is at this LO, as amplitude squared; < 0: a key came
static float loud(uint32_t lo) {
  int16_t *x = (int16_t *)(void *)buf;
  for (gain = RX_GAIN;; gain = 0) {
    if (!api->rx(lo, 2, gain, 0) || api->rx_samples(x, 256, 3) < 256) return -1;
    float s = 0, m = 0;
    for (int i = 0; i < 256; i++) { m += x[i]; s += (float)x[i] * x[i]; }
    s = (s - m * m / 256) / 128;
    if (!gain) return s * RX_LOUD * RX_LOUD;
    if (s < (float)RX_MOST * RX_MOST) return s;
  }
}
static void find(void) {
  api->range(&s_lo, &s_hi);
  if (s_lo < F_MIN) s_lo = F_MIN;
  if (s_hi > F_MAX) s_hi = F_MAX;
  if (s_hi < s_lo) s_hi = s_lo;
  s_f = s_lo; top = 0; state = S_FIND;
  api->set_tick(20);
}
static void run(uint32_t f) {
  f_now = f; gain = RX_GAIN; state = S_RUN; found = 0; hunting = 1; e_now = 0; best = 0; any = 0; weak = 0;
  api->set_tick(20);
}
static void finding(void) {
  uint32_t t0 = api->ms();
  while (api->ms() - t0 < 300) {
    uint32_t h = s_f > F_H1 ? 3 : 1;
    float p = loud(s_f / h);
    if (p < 0) return;
    if (h == 3) p *= 9;
    if (p > top) { top = p; top_lo = s_f; }
    if (s_f > s_hi) { state = S_SIDE; return; }
    s_f += STEP;
  }
}
// The signal is within a step of the loudest LO, on either side: from 46 kHz lower it is above for sure
static void side(void) {
  uint32_t h = top_lo > F_H1 ? 3 : 1, lo = api->rx((top_lo - 46000) / h, 2, gain, 0);
  if (!lo || !api->rx_demod(buf, 64, 16, 8)) return;
  float at = IF_HZ;
  for (int i = 0; i < 64; i++) at += buf[2 * i] / 64;
  run(lo * h + (uint32_t)at);
}

//------------------------------------------------------------------------------
// One capture
//------------------------------------------------------------------------------
// For 0 to 2 radians
static void sincos_(float x, float *s, float *c) {
  float q = x * x, a = 1, b = 1;
  for (int n = 12; n >= 2; n -= 2) { a = 1 - q / (float)(n * (n + 1)) * a; b = 1 - q / (float)(n * (n - 1)) * b; }
  *s = x * a; *c = b;
}
// The sine of `turns` cycles in the capture that fits x best (every second float of buf from c on), and what is
// left: the square sum of the rest
static float fit(int c, float mean, float turns, float *dc, float *size, float *phase) {
  float cw, sw, cs, sn;
  sincos_(2 * PI * turns / NP, &sw, &cw);
  sincos_(PI * turns / NP, &sn, &cs);
  // From the middle outwards: i = +-0.5, 1.5 ...: sine and cosine do not mix there
  float sc = 0, scc = 0, sss = 0, sx = 0, sxc = 0, sxs = 0, sxx = 0;
  for (int i = 0; i < NP / 2; i++) {
    float a = buf[2 * (NP / 2 + i) + c] - mean, b = buf[2 * (NP / 2 - 1 - i) + c] - mean;
    sc += 2 * cs; scc += 2 * cs * cs; sss += 2 * sn * sn;
    sx += a + b; sxc += (a + b) * cs; sxs += (a - b) * sn; sxx += a * a + b * b;
    float t = cs * cw - sn * sw; sn = cs * sw + sn * cw; cs = t;
  }
  float det = NP * scc - sc * sc, d = (sx * scc - sxc * sc) / det, p = (NP * sxc - sx * sc) / det, q = sxs / sss;
  *dc = mean + d; *size = __builtin_sqrtf(p * p + q * q); *phase = vna_atan2f(q, p);
  float rest = sxx - d * sx - p * sxc - q * sxs;
  return rest > 0 ? rest : 0;
}

static void wave(int c, float step, int k_max, wave_t *v) {   // step: seconds a pair
  float mean = 0, lo = 1e30f, hi = -1e30f;
  for (int i = 0; i < NP; i++) { float x = buf[2 * i + c]; mean += x / NP; if (x < lo) lo = x; if (x > hi) hi = x; }
  v->half = (hi - lo) / 2; v->ok = 0; v->size = 0; v->rate = 0; v->dc = mean; v->off = 0;
  // The strongest of 1 .. K_MAX cycles, with a Hann window; and how far it stands out of the rest
  float pk = 0, sum = 0, around = 0;
  static float p[K_MAX + 2];
  int k0 = 0;
  float cw, sw, hc, hs;
  sincos_(2 * PI / NP, &hs, &hc);
  for (int k = 1; k <= K_MAX + 1; k++) {
    sincos_(2 * PI * (float)k / NP, &sw, &cw);
    float s1 = 0, s2 = 0, c2 = 2 * cw, wc = hc, ws = hs;   // Goertzel
    for (int i = 0; i < NP; i++) {
      float s0 = (buf[2 * i + c] - mean) * (0.5f - 0.5f * wc) + c2 * s1 - s2, t = wc * hc - ws * hs;
      ws = wc * hs + ws * hc; wc = t;
      s2 = s1; s1 = s0;
    }
    p[k] = s1 * s1 + s2 * s2 - c2 * s1 * s2;
    sum += p[k];
  }
  for (int k = 2; k <= k_max; k++) if (p[k] > pk) { pk = p[k]; k0 = k; }
  for (int k = k0 - 2; k <= k0 + 2; k++) if (k >= 1 && k <= K_MAX + 1) around += p[k];
  if (!k0 || pk < 30 * (sum - around) / (K_MAX - 4) * (k_max < K_MAX ? 0.4f : 1) || pk < p[k0 - 1]) return;
  // Its exact place: a third off the search each time
  float a = (float)k0 - 1, b = (float)k0 + 1, dc, size, phase;
  for (int i = 0; i < 22; i++) {
    float m = a + (b - a) * 0.42f, n = a + (b - a) * 0.58f;
    if (fit(c, mean, m, &dc, &size, &phase) < fit(c, mean, n, &dc, &size, &phase)) b = n; else a = m;
  }
  float turns = (a + b) / 2, rest = fit(c, mean, turns, &v->dc, &v->size, &phase);
  if (turns < 2.2f) return;                    // too little of it to be sure
  float one = 0, more = 0;                     // its own harmonics, 2 to 5, against it: none in a sine
  for (int m = 1; m <= 5; m++) {
    int k = (int)((float)m * turns + 0.5f);
    if (k <= K_MAX) *(m == 1 ? &one : &more) += p[k - 1] + p[k] + p[k + 1];
  }
  v->off = __builtin_sqrtf(turns < 4.5f ? 2 * rest / NP / (v->size * v->size) : more / one);   // (few cycles: they run into each other)
  float x = PI * turns / NP;                   // each pair is a mean, which makes a fast sine smaller
  float sn, cs;
  sincos_(x, &sn, &cs);
  v->size *= x / sn;
  v->rate = turns / (NP * step);
  v->ok = 1;
}

// The chart: some 4 cycles from a rise through the mean on, or all of it
static float t_shown;
static void chart(const wave_t *v, int c, float step) {
  float per = v->ok ? 1 / (v->rate * step) : NP, n = 4 * per;
  int i0 = 0;
  if (n > NP * 0.7f) n = v->ok && 3 * per < NP * 0.7f ? 3 * per : NP - 1;
  if (n > NP - 1) n = NP - 1;
  if (v->ok && n < NP - 1) for (i0 = 1; (float)i0 + n < NP - 1; i0++) if (buf[2 * i0 - 2 + c] < v->dc && buf[2 * i0 + c] >= v->dc) break;
  if ((float)i0 + n > NP - 1) i0 = 0;
  for (int i = 0; i < NC; i++) {
    float x = (float)i0 + n * (float)i / (NC - 1);
    int k = (int)x;
    if (k > NP - 2) k = NP - 2;
    float y = buf[2 * k + c] + (buf[2 * k + 2 + c] - buf[2 * k + c]) * (x - (float)k);
    col[i] = c ? 100 * y : (y - v->dc) / 1000;
  }
  t_shown = n * step;
}

static void measure(void) {
  uint32_t uhz, h = f_now > F_H1 ? 3 : 1, lo = api->rx(lo_for(f_now), 2, gain, &uhz);
  if (!lo || !api->rx_demod(buf, NP, every[e_now], 8)) return;
  const float step = (float)every[e_now] / 96000;
  // The level, put right for the receiver's fall at the frequency of the moment; where it is all but gone (AM of
  // 100 %), the frequency is only noise: as it was before
  float mean = 0, most = 0;
  for (int i = 0; i < NP; i++) { mean += buf[2 * i + 1] / NP; if (buf[2 * i + 1] > most) most = buf[2 * i + 1]; }
  // Too strong for the gain: without it from now on, until it is far weaker (AM's peaks are twice the mean)
  if (gain && most > RX_MOST) { gain = 0; return; }
  if (!gain && most < RX_MOST / (RX_LOUD * 2.5f)) { gain = RX_GAIN; return; }
  for (int i = 0; i < NP; i++) {
    if (i && buf[2 * i + 1] < 0.08f * mean) buf[2 * i] = buf[2 * i - 2];
    buf[2 * i + 1] *= rx_gain(buf[2 * i] + IF_HZ);
  }
  mean = 0;
  for (int i = 0; i < NP; i++) mean += buf[2 * i + 1] / NP;
  level = 2 * vna_log10f_x_10((gain ? 1 : RX_LOUD) * mean + 1e-3f) - 15 * 6.0206f + FULL_DBM + (h == 3 ? 9.5f : 0);
  weak = level < WEAK;
  if (weak) { found = 1; any = 0; hunting = 1; e_now = 0; best = 0; return; }
  float fs_ = 0, as = 0;                       // the carrier's frequency, where AM leaves the most of it
  for (int i = 0; i < NP; i++) { float p = (buf[2 * i + 1] /= mean); p *= p; as += p; fs_ += p * buf[2 * i]; }
  wave_t f, a;
  const int k_max = e_now ? K_MAX / 3 : K_MAX;
  wave(0, step, k_max, &f); wave(1, step, k_max, &a);
  // The demodulator's image of a carrier off the middle: small, at twice as far as it is off
  if (f.ok && f.size < 0.03f * f.rate && absf(f.rate - 2 * absf(f.dc)) < 0.03f * f.rate + 10) f.ok = 0;
  if (a.ok && a.size < 0.03f && absf(a.rate - 2 * absf(f.dc)) < 0.03f * a.rate + 10) a.ok = 0;
  if (a.ok) a.size /= a.dc;                  // of the carrier itself, not of the mean of what was captured
  // Of the two the one with the stronger sidebands: FM's are as strong as AM's at deviation / rate = depth. The
  // frequency modulation that a tilt of the receiver makes of AM, and the other way round, is far smaller
  float qf = f.ok ? f.size / f.rate : 0, qa = a.ok ? a.size : 0;
  const float least = e_now < 2 ? 0.012f : 0.003f;   // that image makes up to 0.8 % at any fast rate
  int now_am = qa > qf, ok = now_am ? qa > least : qf > least && f.size > 2;
  float q = !ok ? 0 : now_am ? a.size : f.size;
  if (hunting) {
    if (q > 0.97f * best || (is_am != now_am && ok && !any)) { best = q; strong = (now_am ? qa : qf) > 0.1f; e_best = e_now; is_am = (uint8_t)now_am; any = 1; }
    if (any && e_best == e_now) goto take;     // the best so far is shown at once
    if (!any && e_now == 3) goto take;         // a plain carrier so far: from 0.3 s of it
  next:
    if (++e_now >= NE || (any && e_now > e_best + 1 && strong)) {   // all tried, or the one after the best was worse
      if (any) { hunting = 0; missed = 0; e_now = e_best; }
      else { e_now = 0; best = 0; }
    }
    return;
  }
  if (!ok || now_am != is_am || q < 0.7f * best) { if (++missed < 2) return; hunting = 1; e_now = 0; best = 0; any = 0; return; }   // changed: from the start
  best = q; missed = 0;
take:
  found = 1;
  fm = f; am = a;
  centre = (float)(int32_t)(lo * h + IF_HZ - f_now) + (float)uhz * 1e-6f * (float)h + (now_am || !ok ? fs_ / as : f.dc);
  noise_hz = f.half;
  chart(is_am && any ? &a : &f, is_am && any, step);
  if (absf(centre) > 3000 && (any || e_now > 2)) { f_now += (uint32_t)(int32_t)centre; centre = 0; }   // the LO after it
  if (hunting) goto next;
}

static void tick(void) { if (state == S_FIND) finding(); else if (state == S_SIDE) side(); else if (state == S_RUN) measure(); }

//------------------------------------------------------------------------------
// The view
//------------------------------------------------------------------------------
static char *mhz(char *p, uint32_t f, int digits) {
  p = api->fmt_uint(p, f / 1000000); *p++ = '.';
  uint32_t r = f % 1000000;
  for (uint32_t d = 100000; digits--; d /= 10) { *p++ = (char)('0' + r / d % 10); if (d == 1000 && digits) *p++ = ' '; }
  *p = 0;
  return p;
}
static char *num(char *p, float v) { return api->fmt_fixed(p, v, v < 10 ? 3 : v < 100 ? 2 : v < 1000 ? 1 : 0); }   // four figures
static char *hz(char *p, float v) { return v < 1000 ? cat(num(p, v), " Hz") : cat(num(p, v / 1000), " kHz"); }
static float size_of(const wave_t *v) { return v->off < 0.15f ? v->size : v->half; }   // a sine's, or half of what it covers

static void build(gv_view_t *v) {
  v->title = "Modulation";
  v->key2 = "FREQ"; v->action = "FIND"; v->range = 1;
  v->note = note;
  if (state != S_RUN || !found || weak) {
    v->kind = GV_VIEW_LIST;
    if (state == S_START) v->note = "FM or AM on a signal at PORT 2. FIND takes the strongest in RANGE, FREQ goes straight to one. From -55 dBm up, no more than 0 dBm.";
    else if (state != S_RUN) { char *p = mhz(cat(note, "Looking for the strongest: "), s_f, 1); cat(p, " MHz."); v->action = 0; v->key2 = 0; v->range = 0; }
    else { char *p = mhz(cat(note, found ? "Too weak at " : "Measuring at "), f_now + 500, 3); cat(p, " MHz."); }
    return;
  }
  v->kind = GV_VIEW_BIG;
  const wave_t *w = is_am ? &am : &fm;
  if (!any) { v->big_label = "NO MODULATION FOUND YET"; cat(big, "--"); }
  else if (is_am) { v->big_label = "AM DEPTH, %"; api->fmt_fixed(big, 100 * size_of(&am), 1); }
  else { v->big_label = size_of(&fm) < 1000 ? "FM DEVIATION, Hz" : "FM DEVIATION, kHz"; float d = size_of(&fm); num(big, d < 1000 ? d : d / 1000); }
  v->big_value = big;
  if (any) hz(rv[0], w->rate); else cat(rv[0], "--");
  if (!any) cat(rv[1], "--");
  else if (w->off < 0.15f) cat(api->fmt_fixed(cat(rv[1], "sine, "), 100 * w->off, 1), " % THD");
  else cat(rv[1], "not a sine");
  if (is_am || !any) cat(hz(rv[2], any && fm.ok ? size_of(&fm) : noise_hz), any && !fm.ok ? " noise" : "");
  else if (am.ok) cat(api->fmt_fixed(rv[2], 100 * am.size, 1), " %");
  else cat(rv[2], "none");
  float r = centre + (float)f_now * ((float)api->clock_ppb(0) * 1e-9f);
  int32_t whole = (int32_t)(r + (r < 0 ? -0.5f : 0.5f));
  cat(mhz(rv[3], f_now + (uint32_t)whole, 6), " MHz");
  v->rows[0] = (gv_row_t){ "Rate", rv[0], 0, 0, 0 };
  v->rows[1] = (gv_row_t){ "Shape", rv[1], 0, 0, 0 };
  v->rows[2] = (gv_row_t){ !any ? "Frequency noise" : is_am ? "FM with it" : "AM with it", rv[2], 0, 0, 0 };
  v->rows[3] = (gv_row_t){ "Carrier", rv[3], 0, 0, 0 };
  v->n_rows = 4;
  // The chart: FM around its middle, 1, 2 or 5 times a power of ten either way; AM from 0
  v->series[0] = col; v->points = NC;
  float most = 0, lim = is_am && any ? 100 : 0.001f;
  for (int i = 0; i < NC; i++) if (absf(col[i]) > most) most = absf(col[i]);
  for (int i = 0; lim < most * 1.02f; i++) lim *= i % 3 == 1 ? 2.5f : 2;
  v->ymin = is_am && any ? 0 : -lim; v->ymax = lim;
  char *p = cat(yl, is_am && any ? "% of the mean, " : "kHz, ");
  if (t_shown < 1) cat(num(p, 1000 * t_shown), " ms"); else cat(api->fmt_fixed(p, t_shown, 2), " s");
  v->ylabel = yl;
  p = api->fmt_fixed(cat(note, level < 0 ? "Level \xE2\x88\x92" : "Level "), absf(level), 1);
  cat(p, level > 0 ? " dBm: too strong, use an attenuator." : hunting ? " dBm. Looking for the best view..." : " dBm.");
}

static void typed(uint32_t khz) { run(khz * 1000); }
static void key2(void) { api->keypad("Signal at", f_now ? f_now / 1000 : 10000, F_MIN / 1000, F_MAX / 1000, "kHz", typed); }
static void leave(void) { api->rx(0, 0, 0, 0); }
static const gv_mod_t mod = { build, find, 0, tick, leave, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, rx_demod) || a->view_size < sizeof(gv_view_t)) return 0;   // an older firmware
  api = a; buf = a->rx_buffer(); state = S_START; f_now = 0;
  return &mod;
}

GV_MODULE_HEADER(modmeter_header, "Modulation", "FM and AM: how much, how fast", "MODU", 2, init);
