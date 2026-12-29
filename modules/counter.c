/* GrimoireVNA: Counter, a module (owner, 2026-12-29). GPL v3 or later. */
// A signal from outside on PORT 2: what is there, and its frequency to a fraction of a hertz.
//   SCAN steps the LO over the range the tools share (RANGE), 1 to 870 MHz of it, takes 512 samples at each
// step and looks for tones over the noise. The mixers have no filter before them, so a tone in the samples
// at IF may be at LO + IF or LO - IF, or come through the LO's 3rd or 5th harmonic. Each of the strongest is
// looked at once more with the LO moved a little: how far, and which way, its IF moves with it says which
// (not at all: it comes from the unit itself). Above 290 MHz the LO's 3rd harmonic is what listens.
//   A row chosen, or a frequency typed (FREQ), is measured: the LO goes 12 kHz under it and the phase of
// what comes out is followed for a second. A straight line through it is how far the frequency is off.
//   The LO and the sampling hang on the same 26 MHz crystal, so one number puts both right: REF 10M takes
// what is measured as exactly 10 MHz and keeps the crystal's error in the settings.
#include "gv_mod.h"
#include "vna_math.h"

#define FS      192000.0f
#define N       512                            // samples a look: bins of 375 Hz
#define BIN     (FS / N)
#define IF_LO   1500.0f                        // tones nearer to the LO are lost in its noise
#define IF_HI   76000.0f
#define STEP    70000u                         // half of what a look covers: every frequency is seen from two LOs
#define F_MIN   1000000u
#define F_H1    290000000u                     // up to here the LO itself, above it its 3rd harmonic
#define F_MAX   870000000u
#define MAXT    12                             // tones kept while scanning
#define NIQ     256                            // points of a measurement: with 16 buffers each, 1.02 s
#define REF     10000000u

static const gv_api_t *api;
static float buf[2 * NIQ];                     // samples, spectrum, or I and Q
typedef struct { uint32_t lo; float ifr, db; uint8_t h; uint32_t f; } tone_t;   // h: the LO's harmonic looked for; f: once known
static tone_t t[MAXT];
static uint8_t nt;
enum { S_START, S_SCAN, S_LIST, S_ONE };
static uint8_t state, stopped, chosen;
static uint32_t f_at;                          // what is being measured (Hz); scanning: how far it is
static uint32_t f_hz; static float f_rest, spread, level;   // the reading: whole hertz (without the crystal's error) and the rest
enum { R_NONE, R_OK, R_GONE };
static uint8_t reading;
static char row_l[MAXT][20], row_v[MAXT][12], big[24], rv[3][28], note[150];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static float absf(float v) { return v < 0 ? -v : v; }

//------------------------------------------------------------------------------
// One look: the power in each bin of N samples
//------------------------------------------------------------------------------
// buf: N / 2 complex numbers, in place
static void transform(void) {
  const int n = N / 2;
  for (int i = 1, j = 0; i < n; i++) {
    int b = n >> 1;
    for (; j & b; b >>= 1) j ^= b;
    j ^= b;
    if (i < j) for (int k = 0; k < 2; k++) { float v = buf[2 * i + k]; buf[2 * i + k] = buf[2 * j + k]; buf[2 * j + k] = v; }
  }
  // cos and sin of -360 / 2, 4, 8 ... 256 degrees
  static const float c[8] = { -1, 0, 0.70710678f, 0.92387953f, 0.98078528f, 0.99518473f, 0.99879546f, 0.99969882f };
  static const float s[8] = { 0, -1, -0.70710678f, -0.38268343f, -0.19509032f, -0.09801714f, -0.04906767f, -0.02454123f };
  for (int len = 2, e = 0; len <= n; len <<= 1, e++) {
    float wr = 1, wi = 0;
    for (int k = 0; k < len / 2; k++) {
      for (int i = k; i < n; i += len) {
        float *a = &buf[2 * i], *b = &buf[2 * (i + len / 2)];
        float xr = b[0] * wr - b[1] * wi, xi = b[0] * wi + b[1] * wr;
        b[0] = a[0] - xr; b[1] = a[1] - xi; a[0] += xr; a[1] += xi;
      }
      float w = wr * c[e] - wi * s[e]; wi = wr * s[e] + wi * c[e]; wr = w;
    }
  }
}

// Tune, take N samples, and leave the power of bin k (1 .. N/2 - 1) in buf[2k]; 0: a key came, or out of range
static uint32_t look(uint32_t lo, int skip) {
  lo = api->rx(lo, 2, 0, 0);
  int16_t *x = (int16_t *)(void *)buf + N;     // the samples in the upper half, spread out from the bottom
  if (!lo || api->rx_samples(x, N, skip) < N) return 0;
  const float cs = 0.99992470f, ss = 0.01227154f;   // 360 / N degrees: a Hann window
  float wc = 1, ws = 0, mean = 0;
  for (int i = 0; i < N; i++) mean += x[i];
  mean /= N;
  for (int i = 0; i < N; i++) {
    buf[i] = ((float)x[i] - mean) * (0.5f - 0.5f * wc);
    float v = wc * cs - ws * ss; ws = wc * ss + ws * cs; wc = v;
  }
  transform();
  // N real samples went through as N / 2 complex ones: taken apart, a bin from each end at a time
  wc = 1; ws = 0;
  for (int k = 1; k < N / 4 + 1; k++) {
    int m = N / 2 - k;
    float v = wc * cs - ws * ss; ws = wc * ss + ws * cs; wc = v;
    float ar = buf[2 * k], ai = buf[2 * k + 1], br = buf[2 * m], bi = -buf[2 * m + 1];
    float er = (ar + br) / 2, ei = (ai + bi) / 2, dr = (ar - br) / 2, di = (ai - bi) / 2;
    float or_ = di * wc - dr * ws, oi = -dr * wc - di * ws;
    buf[2 * k] = (er + or_) * (er + or_) + (ei + oi) * (ei + oi);
    buf[2 * m] = (er - or_) * (er - or_) + (ei - oi) * (ei - oi);
  }
  return lo;
}
static float pw(int k) { return k > 0 && k < N / 2 ? buf[2 * k] : 0; }
// The tone at bin k's peak, to a small part of a bin (Hann: the ratio to the higher neighbour)
static float peak_if(int k) {
  float a = __builtin_sqrtf(pw(k - 1)), b = __builtin_sqrtf(pw(k)), c = __builtin_sqrtf(pw(k + 1));
  float r = c > a ? c / b : -a / b, d = r < 0 ? -(2 * -r - 1) / (1 - r) : (2 * r - 1) / (1 + r);
  return ((float)k + d) * BIN;
}
// dB under the codec's full scale, put right for the receiver's fall towards 76 kHz (measured, docs/hardware/README.md)
static float level_db(float power, float f, int h) {
  static const float fall[] = { -0.7f, 1.2f, 4.2f, 6.6f, 8.6f };   // at 0, 20, 40, 60, 80 kHz
  float x = f / 20000;
  int i = (int)x;
  if (i > 3) i = 3;
  float db = vna_log10f_x_10(power) - (7 + 15) * 6.0206f;   // a tone's peak is N / 4 = 2^7 times its size; full scale is 2^15
  return db + fall[i] + (fall[i + 1] - fall[i]) * (x - (float)i) + (h == 3 ? 9.5f : 0);
}

//------------------------------------------------------------------------------
// Scanning
//------------------------------------------------------------------------------
static void keep(uint32_t lo, float ifr, float db, uint8_t h) {
  for (int i = 0; i < nt; i++) {               // the same one from the LO before: the stronger look stays
    if (t[i].h != h) continue;
    float d = (float)(int32_t)(lo - t[i].lo) * h;
    if (absf(absf(d + ifr) - t[i].ifr) > 500 && absf(absf(d - ifr) - t[i].ifr) > 500) continue;
    if (db > t[i].db) { t[i].lo = lo; t[i].ifr = ifr; t[i].db = db; }
    return;
  }
  if (nt == MAXT && t[MAXT - 1].db >= db) return;
  int i = nt < MAXT ? nt++ : MAXT - 1;
  for (; i > 0 && t[i - 1].db < db; i--) t[i] = t[i - 1];
  t[i] = (tone_t){ lo, ifr, db, h, 0 };
}

static void tones(uint32_t lo, uint8_t h) {
  const int k0 = (int)(IF_LO / BIN), k1 = (int)(IF_HI / BIN);
  float s = 0, lim;
  int n = 0;
  for (int k = k0; k <= k1; k++) s += pw(k);
  lim = 4 * s / (float)(k1 - k0 + 1); s = 0;
  for (int k = k0; k <= k1; k++) if (pw(k) < lim) { s += pw(k); n++; }
  float floor = n ? s / (float)n : 0;
  float most = 0;
  for (int k = k0; k <= k1; k++) if (pw(k) > most) most = pw(k);
  for (int k = k0; k <= k1; k++) {
    float p = pw(k);
    if (p < 40 * floor || p < 1e5f || p < most * 1e-4f) continue;   // 16 dB over the noise; not the skirts of a strong one
    if (p <= pw(k - 1) || p < pw(k + 1) || p <= pw(k - 2) || p < pw(k + 2)) continue;
    float f = peak_if(k);
    keep(lo, f, level_db(p, f, h), h);
  }
}

// What a tone really is: the LO moved by `move` moves a signal at n LO + s IF to |s IF - n move|. The move
// is one that sets all of these well apart
static int settle(tone_t *a) {
  static const uint16_t moves[] = { 5000, 7100, 3700, 9700, 6100 };
  uint32_t move = moves[0];
  for (int m = 4; m >= 0; m--) {
    float e[7], near = 1e9f;
    int n = 0;
    e[n++] = a->ifr;
    for (int k = 1; k <= 5; k += 2) for (int s = -1; s <= 1; s += 2) e[n++] = absf((float)s * a->ifr - (float)(k * moves[m]));
    for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) if (absf(e[i] - e[j]) < near) near = absf(e[i] - e[j]);
    if (near > 1500) move = moves[m];
  }
  uint32_t lo = look(a->lo + move, 6);
  if (!lo) return -1;
  float moved = (float)(int32_t)(lo - a->lo), best = 0;
  int bn = 0, bs = 0;
  for (int n = 0; n <= 5; n += n ? 2 : 1) for (int s = -1; s <= 1; s += 2) {
    float e = absf((float)s * a->ifr - (float)n * moved);
    if (e < IF_LO || e > 90000) continue;
    int k = (int)(e / BIN + 0.5f);
    float p = pw(k) > pw(k - 1) ? pw(k) : pw(k - 1);
    if (pw(k + 1) > p) p = pw(k + 1);
    if (p > best) { best = p; bn = n; bs = s; }
  }
  if (!bn || level_db(best, a->ifr, a->h) < a->db - 12) return 0;   // from the unit itself, or gone
  uint32_t base = a->lo * (uint32_t)bn;
  a->f = bs > 0 ? base + (uint32_t)a->ifr : base - (uint32_t)a->ifr;
  if (bn != a->h) a->db += bn == 1 ? 0 : (bn == 3 ? 9.5f : 14.0f) - (a->h == 3 ? 9.5f : 0);
  return 1;
}

static void scan(void) {
  uint32_t lo, hi;
  api->range(&lo, &hi);
  if (lo < F_MIN) lo = F_MIN;
  if (hi > F_MAX) hi = F_MAX;
  nt = 0; stopped = 0; state = S_SCAN; f_at = lo;
  api->redraw();
  for (uint8_t h = 1; h <= 3 && !stopped; h += 2) {
    uint32_t a = h == 1 ? lo : lo > F_H1 ? lo : F_H1, b = h == 1 ? (hi < F_H1 ? hi : F_H1) : hi, step = STEP / h;
    if (a >= b) continue;
    int k = 0;
    for (uint32_t f = a / h, end = b / h + step / 2; f < end; f += step, k++) {
      if (k && k % 256 == 0) { f_at = f * h; api->redraw(); }
      uint32_t at = look(f, 3);
      if (!at) { stopped = 1; break; }
      tones(at, h);
    }
  }
  // Which is which; then the harmonics of a stronger one left out, and each frequency once
  int n = 0;
  for (int i = 0; i < nt; i++) {
    int r = settle(&t[i]);
    if (r < 0) { stopped = 1; break; }
    if (!r || t[i].f < F_MIN / 2 || t[i].f > 1500000000u) continue;
    tone_t x = t[i];
    int j = n++;
    for (; j > 0 && t[j - 1].db < x.db; j--) t[j] = t[j - 1];
    t[j] = x;
  }
  nt = (uint8_t)n; n = 0;
  for (int i = 0; i < nt; i++) {
    int twice = 0;
    for (int j = 0; j < n && !twice; j++) {
      uint32_t m = (t[i].f + t[j].f / 2) / t[j].f;
      int32_t d = (int32_t)(t[i].f - m * t[j].f);
      twice = m >= 1 && m <= 15 && d < 1000 * (int32_t)m && d > -1000 * (int32_t)m && (m == 1 || t[i].db < t[j].db - 6);
    }
    if (!twice) t[n++] = t[i];
  }
  nt = (uint8_t)n;
  api->rx(0, 0, 0, 0);
  state = S_LIST;
}

//------------------------------------------------------------------------------
// Measuring one
//------------------------------------------------------------------------------
// n pairs of `buffers` buffers: the slope of their phase in Hz, *sd how well it is known, *amp its size
static int slope(int n, int buffers, int skip, float *hz, float *sd, float *amp) {
  if (api->rx_iq(buf, n, buffers, skip) < n) return 0;
  float last = vna_atan2f(buf[1], buf[0]), turn = 0, a = 0, sy = 0, sty = 0, syy = 0, mid = (float)(n - 1) / 2;
  const float pi = 3.14159265f;
  for (int i = 0; i < n; i++) {
    float re = buf[2 * i], im = buf[2 * i + 1], p = vna_atan2f(im, re), d = p - last;
    if (d > pi) turn -= 2 * pi;
    if (d < -pi) turn += 2 * pi;
    last = p;
    a += __builtin_sqrtf(re * re + im * im);
    buf[2 * i] = p + turn;                     // the phase, kept for the second pass
    sy += p + turn; sty += ((float)i - mid) * (p + turn);
  }
  float stt = (float)n * ((float)n * (float)n - 1) / 12, k = sty / stt, m = sy / (float)n;
  for (int i = 0; i < n; i++) { float e = buf[2 * i] - m - k * ((float)i - mid); syy += e * e; }
  const float per = 4000.0f / (float)buffers / (2 * pi);      // radians a point to Hz: a buffer is 1 / 4000 s
  *hz = k * per;
  *sd = __builtin_sqrtf(syy / (float)(n - 2) / stt) * per;
  *amp = a / (float)n;
  return 1;
}

static void one(void) {
  const uint32_t h = f_at > F_H1 ? 3 : 1;
  uint32_t uhz, lo = look((f_at - 12000) / h, 8);
  if (!lo) return;
  int best = 0;
  for (int k = 8; k <= 56; k++) if (pw(k) > pw(best)) best = k;   // within 9 kHz of where it should be
  float s = 0, hz, sd, amp;
  for (int k = 8; k <= 56; k++) if (k < best - 3 || k > best + 3) s += pw(k);
  if (pw(best) < 1e4f || pw(best) < 25 * s / 42) { reading = R_GONE; return; }
  uint32_t f = lo * h + (uint32_t)peak_if(best);
  // Nearer: 50 ms for a slope of up to 1 kHz, then a second for one of up to 100 Hz
  for (int pass = 0; pass < 2; pass++) {
    lo = api->rx((f - 12000) / h, 2, 0, &uhz);
    if (!slope(pass ? NIQ : 100, pass ? 16 : 2, 6, &hz, &sd, &amp)) return;
    if (absf(hz) > (pass ? 110 : 900)) { reading = R_GONE; return; }
    f = lo * h + 12000 + (uint32_t)(int32_t)hz;
  }
  f_hz = lo * h + 12000;
  f_rest = (float)uhz * 1e-6f * (float)h + hz;
  spread = sd;
  level = 2 * vna_log10f_x_10(amp) - 15 * 6.0206f + (h == 3 ? 9.5f : 0);
  f_at = f;                                    // follows it when it drifts
  reading = R_OK;
}

static void tick(void) { if (state == S_ONE) one(); }
static void start_one(uint32_t f) {
  f_at = f; state = S_ONE; reading = R_NONE;
  api->set_tick(1000);
}
static void stop_one(void) { api->set_tick(0); api->rx(0, 0, 0, 0); state = nt ? S_LIST : S_START; }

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
static char *db(char *p, float v) {
  if (v < 0) { p = cat(p, "\xE2\x88\x92"); v = -v; }
  return cat(api->fmt_fixed(p, v, 0), " dB");
}
static float ppm_off(void) { return (float)api->clock_ppb(0) * 1e-9f; }

static void build(gv_view_t *v) {
  v->title = "Counter";
  v->kind = GV_VIEW_LIST;
  if (state == S_SCAN) { char *p = mhz(cat(note, "Scanning, "), f_at, 0); p[-1] = 0; cat(p - 1, " MHz. A key stops it."); v->note = note; return; }
  if (state == S_ONE) {
    v->action = "LIST";
    if (reading != R_OK) {
      char *p = mhz(cat(note, reading == R_NONE ? "Measuring at " : "Nothing steady at "), f_at + 500, 3);
      cat(p, " MHz.");
      v->note = note;
      return;
    }
    float r = f_rest + ((float)f_hz + f_rest) * ppm_off();
    // Rounded once, in hundredths of a hertz (tenths from 100 MHz), then taken apart
    const int32_t part = f_hz < 100000000u ? 100 : 10, c100 = (int32_t)(r * (float)part + (r < 0 ? -0.5f : 0.5f));
    int32_t whole = c100 / part, frac = c100 % part;
    if (frac < 0) { frac += part; whole--; }
    char *p = mhz(big, f_hz + (uint32_t)whole, 6);
    *p++ = '.';
    if (part == 100) *p++ = (char)('0' + frac / 10);
    *p++ = (char)('0' + frac % 10); *p = 0;
    v->kind = GV_VIEW_BIG;
    v->big_label = "MHz";
    v->big_value = big;
    cat(api->fmt_fixed(rv[0], spread < 0.005f ? 0.005f : spread, spread < 1 ? 3 : 1), " Hz");
    db(rv[1], level);
    v->rows[0] = (gv_row_t){ "Steady to", rv[0], 0, spread > 1, 0 };
    v->rows[1] = (gv_row_t){ "Level, of full scale", rv[1], 0, level > -3, 0 };
    int32_t c = api->clock_ppb(0);
    if (c) cat(api->fmt_fixed(rv[2], (float)c / 1000, 3), " ppm");
    v->rows[2] = (gv_row_t){ "Clock put right by", c ? rv[2] : "not set", c != 0, c == 0, 0 };
    v->n_rows = 3;
    if (f_hz > REF - 1000 && f_hz < REF + 1000) v->key2 = "REF 10M";
    v->note = level > -3 ? "Too strong: put an attenuator before PORT 2." :
              c ? "As right as the reference was, while the unit stays at the same temperature." :
              "The unit's own clock is not checked yet. Measure a good 10 MHz, then press REF 10M.";
    return;
  }
  v->action = "SCAN";
  v->key2 = "FREQ";
  v->range = 1;
  for (int i = 0; state == S_LIST && i < nt && i < GV_ROWS; i++) {
    cat(mhz(row_l[i], t[i].f + 500, 3), " MHz");
    db(row_v[i], t[i].db);
    v->rows[i] = (gv_row_t){ row_l[i], row_v[i], i == 0, 0, 0 };
    v->n_rows = (uint8_t)(i + 1);
  }
  v->note = state == S_START ? "What is on PORT 2? SCAN looks through the range, FREQ goes straight to a frequency. No more than 0 dBm into the port." :
            stopped && !nt ? "Stopped." : !nt ? "Nothing found in this range." :
            stopped ? "Stopped before the end. Push on one to measure it." : "Push on one to measure it.";
}

static void action(void) { if (state == S_ONE) stop_one(); else scan(); }
static void pick(int r) { if (state == S_LIST && r < nt) { chosen = (uint8_t)r; start_one(t[r].f); } }
static void typed(uint32_t khz) { start_one(khz * 1000); }
static void key2(void) {
  if (state != S_ONE) { api->keypad("Measure at", f_at ? f_at / 1000 : REF / 1000, F_MIN / 1000, F_MAX / 1000, "kHz", typed); return; }
  if (reading != R_OK) return;
  // What the crystal must be off by for this to be 10 MHz: what was read, too low by as much as it is fast
  float e = (float)(int32_t)(REF - f_hz) - f_rest;
  int32_t ppb = (int32_t)(e * 100 + (e < 0 ? -0.5f : 0.5f));   // Hz of 10 MHz, in parts of 10^9
  api->clock_ppb(&ppb);
}
static void leave(void) { api->rx(0, 0, 0, 0); }

static const gv_mod_t mod = { build, action, pick, tick, leave, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, clock_ppb)) return 0;     // an older firmware: no receiver
  api = a; state = S_START; nt = 0; f_at = 0;
  return &mod;
}

GV_MODULE_HEADER(counter_header, "Counter", "What is on PORT 2, and its frequency", "CNTR", 1, init);
