/* GrimoireVNA: Counter, a module (owner, 2026-12-29). GPL v3 or later. */
// A signal from outside on PORT 2: what is there, and its frequency to a fraction of a hertz.
//   SCAN steps the LO over the range the tools share (RANGE), 1 to 870 MHz of it, takes 512 samples at each
// step and looks for tones over the noise. The mixers have no filter before them, so a tone in the samples
// at IF may be at LO + IF or LO - IF, or come through the LO's 3rd or 5th harmonic. Each of the strongest is
// looked at once more with the LO moved a little: how far, and which way, its IF moves with it says which
// (not at all: it comes from the unit itself). Above 290 MHz the LO's 3rd harmonic is what listens.
//   The chart shows the level over the range as the scan goes (owner, 2026-12-30). Every frequency is heard
// from the LO below it and the one above, and the weaker of the two counts: what is not really there (the
// other side of the LO, its other harmonics, the unit's own tones) is at that place from one of them only.
//   The scan goes a slice at a time from tick(): a key pressed meanwhile is handled, then it goes on.
//   A push on a peak of the chart looks closer: a tenth of the span around it, scanned again, down to some
// 50 kHz; the next push measures it (owner, 2026-12-30). OUT shows the whole range again, as it was.
//   AUTO looks through all it can hear, goes to the strongest, wherever it is, and measures it; when that is
// gone it looks again, up to 60 MHz first and then everywhere (owner, 2026-12-30). SCAN looks through RANGE, and what follows is by hand.
//   A row chosen, or a frequency typed (FREQ), is measured: the LO goes 12 kHz under it and the phase of
// what comes out is followed for a second. A straight line through it is how far the frequency is off.
//   With each reading (owner, 2026-12-30): THD from the harmonics 2 to 5, SINAD with the noise in 18 kHz around
// the signal, and how far the frequency has strayed since the start or a reset, with a chart. The receiver's own
// 2nd harmonic is some 41 dB under a signal of -28 dBm and grows with it: a strong signal reads worse than it is.
//   The LO and the sampling hang on the same 26 MHz crystal, so one number puts both right: REF 10M takes
// what is measured as exactly 10 MHz and keeps the crystal's error in the settings.
#include "gv_mod.h"
#include "vna_math.h"
#include "port2rx.h"

#define FS      192000.0f
#define N       512                            // samples a look: bins of 375 Hz
#define BIN     (FS / (float)nn)
#define FAST    100000000u                     // over a range wider than this: half as many samples a look
#define IF_LO   1500.0f                        // tones nearer to the LO are lost in its noise
#define IF_HI   76000.0f
#define STEP    70000u                         // half of what a look covers: every frequency is seen from two LOs
#define F_MIN   5000u
#define F_NEAR  60000000u
#define F_ABOVE 150000u                        // lower than this a signal is measured with the LO above it
#define LOW_A   60000u                         // and under the first of these it is scanned from these two: the LO
#define LOW_B   67000u                         // itself comes through there, at 0 Hz of what is painted, and the sum under it
#define F_H1    289800000u                     // up to here the LO itself, above it its 3rd harmonic
#define F_MAX   869900000u                     // the last LO, a step further, is still in reach
#define MAXT    12                             // tones kept while scanning
#define NIQ     256                            // points of a measurement: with 16 buffers each, 1.02 s
#define REF     10000000u
#define NC      101                            // the chart's points
#define NB      192                            // bins that reach from one LO to the next, and a few more
#define NFAR    24                             // the last of them: a step away, and a few either side
#define SPAN_MIN 50000u                        // closer than twice this: a push measures
#define DB_MIN  -110.0f

static const gv_api_t *api;
static uint16_t nn = N;                        // samples a look, now
static uint8_t autom, gone;                    // AUTO is on; readings since it was last heard
static float *buf;                             // samples, spectrum, or I and Q
static uint8_t gain;                           // the last look's: RX_GAIN, or 0 near a strong signal
static float loud(void) { return gain ? 1 : RX_LOUD; }
typedef struct { uint32_t lo; float ifr, db; uint8_t h; uint32_t f; } tone_t;   // h: the LO's harmonic looked for; f: once known
static tone_t t[MAXT];
static uint8_t nt;
enum { S_SCAN, S_SETTLE, S_CHART, S_LIST, S_ONE };
static uint8_t state, stopped, charted, place; // charted: there is a chart; place: put its marker on the strongest
static float col[NC];                          // the chart, dB
static float *last, *before;             // NB, NFAR, in rx_buffer() too:  // the last look's power in each bin; the far end of the one's before it
static uint32_t s_lo, s_hi, s_f, d_last, lo_last;   // the range scanned, the next LO; from the LO before last to the last, the last
static uint8_t zoomed, from;                   // looking closer; where a measurement goes back to
static uint32_t aim;                           // the frequency looked at closer
static struct { uint32_t lo, hi, r_lo, r_hi, f[MAXT]; uint8_t n, stopped, db[MAXT], col[NC]; } wide;   // the whole range's scan, for OUT; half dB below 17 dBm
static uint8_t stops[MAXT];
static uint8_t s_h, s_n, ti;                   // the LO's harmonic, looks since it changed (up to 2), the tone being settled
static uint32_t f_at;                          // what is being measured (Hz)
static uint32_t f_hz; static float f_rest, level, thd, sinad;   // the reading: whole hertz (without the crystal's error) and the rest
enum { R_NONE, R_OK, R_GONE, R_MOVES };
static uint8_t reading;
static char row_l[GV_ROWS - 2][18], row_v[GV_ROWS - 2][26], mk[44], big[20], rv[4][26], yl[28], note[110];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static void start_one(uint32_t f);
static float carrier; static uint32_t carrier_f;   // the strongest signal of the whole range: dBc are under it; 0 Hz: none
static float absf(float v) { return v < 0 ? -v : v; }

//------------------------------------------------------------------------------
// One look: the power in each bin of N samples
//------------------------------------------------------------------------------
// buf: N / 2 complex numbers, in place
static void transform(void) {
  const int n = nn / 2;
  for (int i = 1, j = 0; i < n; i++) {
    int b = n >> 1;
    for (; j & b; b >>= 1) j ^= b;
    j ^= b;
    if (i < j) for (int k = 0; k < 2; k++) { float v = buf[2 * i + k]; buf[2 * i + k] = buf[2 * j + k]; buf[2 * j + k] = v; }
  }
  // The sine of -360 / 2, 4, 8 ... 512 degrees; the cosine is one less twice the square of the half's
  static const float s[9] = { 0, -1, -0.70710678f, -0.38268343f, -0.19509032f, -0.09801714f, -0.04906767f, -0.02454123f, -0.01227154f };
  for (int len = 2, e = 0; len <= n; len <<= 1, e++) {
    float wr = 1, wi = 0, c = 1 - 2 * s[e + 1] * s[e + 1];
    for (int k = 0; k < len / 2; k++) {
      for (int i = k; i < n; i += len) {
        float *a = &buf[2 * i], *b = &buf[2 * (i + len / 2)];
        float xr = b[0] * wr - b[1] * wi, xi = b[0] * wi + b[1] * wr;
        b[0] = a[0] - xr; b[1] = a[1] - xi; a[0] += xr; a[1] += xi;
      }
      float w = wr * c - wi * s[e]; wi = wr * s[e] + wi * c; wr = w;
    }
  }
}

// Tune, take N samples, and leave the power of bin k (1 .. N/2 - 1) in buf[2k]; 0: a key came, or out of range
static uint32_t look(uint32_t lo, int skip) {
  int16_t *x = (int16_t *)(void *)buf + nn;     // the samples in the upper half, spread out from the bottom
  float mean;
  for (gain = RX_GAIN;; gain = 0) {
    int most = 0;
    lo = api->rx(lo, 2, gain, 0);
    if (!lo || api->rx_samples(x, nn, skip) < nn) return 0;
    mean = 0;
    for (int i = 0; i < nn; i++) { mean += x[i]; if (x[i] > most) most = x[i]; }
    if (most < RX_MOST || !gain) break;
  }
  const float cs = nn == N ? 0.99992470f : 0.99969882f, ss = nn == N ? 0.01227154f : 0.02454123f;   // 360 / nn degrees: a Hann window
  float wc = 1, ws = 0;
  mean /= nn;
  for (int i = 0; i < nn; i++) {
    buf[i] = ((float)x[i] - mean) * (0.5f - 0.5f * wc) * loud();
    float v = wc * cs - ws * ss; ws = wc * ss + ws * cs; wc = v;
  }
  transform();
  // N real samples went through as N / 2 complex ones: taken apart, a bin from each end at a time
  wc = 1; ws = 0;
  for (int k = 1; k < nn / 4 + 1; k++) {
    int m = nn / 2 - k;
    float v = wc * cs - ws * ss; ws = wc * ss + ws * cs; wc = v;
    float ar = buf[2 * k], ai = buf[2 * k + 1], br = buf[2 * m], bi = -buf[2 * m + 1];
    float er = (ar + br) / 2, ei = (ai + bi) / 2, dr = (ar - br) / 2, di = (ai - bi) / 2;
    float or_ = di * wc - dr * ws, oi = -dr * wc - di * ws;
    buf[2 * k] = (er + or_) * (er + or_) + (ei + oi) * (ei + oi);
    buf[2 * m] = (er - or_) * (er - or_) + (ei - oi) * (ei - oi);
  }
  return lo;
}
static float pw(int k) { return k > 0 && k < nn / 2 ? buf[2 * k] : 0; }
// The tone at bin k's peak, to a small part of a bin (Hann: the ratio to the higher neighbour)
static float peak_if(int k) {
  float a = __builtin_sqrtf(pw(k - 1)), b = __builtin_sqrtf(pw(k)), c = __builtin_sqrtf(pw(k + 1));
  float r = c > a ? c / b : -a / b, d = r < 0 ? -(2 * -r - 1) / (1 - r) : (2 * r - 1) / (1 + r);
  return ((float)k + d) * BIN;
}
static float to_db(float power) { return vna_log10f_x_10(power) + FULL_DBM - (nn == N ? 7 + 15 : 6 + 15) * 6.0206f; }   // a tone's peak is nn / 4 times its size; full scale is 2^15
// dBm at PORT 2, put right for the receiver's fall towards 76 kHz (measured, docs/hardware/README.md)
static float level_db(float power, float f, int h) {
  static const float fall[] = { -0.7f, 1.2f, 4.2f, 6.6f, 8.6f };   // at 0, 20, 40, 60, 80 kHz
  float x = f / 20000;
  int i = (int)x;
  if (i > 3) i = 3;
  float d = f / BIN;
  d -= (float)(int)(d + 0.5f);                  // between two bins the window loses up to 1.4 dB
  float db = to_db(power) + 5.7f * d * d;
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
    if (p < 40 * floor || p < (nn == N ? 1e5f : 25e3f) || p < most * 1e-4f) continue;   // 16 dB over the noise; not the skirts of a strong one
    if (p <= pw(k - 1) || p < pw(k + 1) || p <= pw(k - 2) || p < pw(k + 2)) continue;
    float f = peak_if(k);
    keep(lo, f, level_db(p, f, h), h);
  }
}

// What a tone really is: the LO moved by `move` moves a signal at n LO + s IF to |s IF - n move|. The move
// is one that sets all of these well apart
static int settle(tone_t *a) {
  static const uint16_t moves[] = { 5000, 7100, 3700, 9700, 6100, 8300, 4300 };
  uint32_t move = moves[0];
  for (int m = 6; m >= 0; m--) {
    float e[8], near = 1e9f;
    int n = 0;
    e[n++] = 0; e[n++] = a->ifr;               // none too near to the LO either
    for (int k = 1; k <= 5; k += 2) for (int s = -1; s <= 1; s += 2) e[n++] = absf((float)s * a->ifr - (float)(k * moves[m]));
    for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) if (absf(e[i] - e[j]) < near) near = absf(e[i] - e[j]);
    if (near > 1500) move = moves[m];
  }
  uint32_t lo = look(a->lo + move, 6);
  if (!lo) return -1;
  float moved = (float)(int32_t)(lo - a->lo), best = 8;   // dB from the level it had: a stronger one there is another signal
  int bn = 0, bs = 0;
  for (int n = 0; n <= 5; n += n ? 2 : 1) for (int s = -1; s <= 1; s += 2) {
    float e = absf((float)s * a->ifr - (float)n * moved);
    if (e < IF_LO || e > 90000) continue;
    int k = (int)(e / BIN + 0.5f);
    float p = pw(k) > pw(k - 1) ? pw(k) : pw(k - 1);
    if (pw(k + 1) > p) p = pw(k + 1);
    float off = p > 1 ? absf(level_db(p, e, a->h) - a->db) : 99;
    if (off < best) { best = off; bn = n; bs = s; }
  }
  if (!bn) return 0;   // from the unit itself, or gone
  uint32_t base = a->lo * (uint32_t)bn;
  a->f = bs > 0 ? base + (uint32_t)a->ifr : base - (uint32_t)a->ifr;
  if (bn != a->h) a->db += bn == 1 ? 0 : (bn == 3 ? 9.5f : 14.0f) - (a->h == 3 ? 9.5f : 0);
  return 1;
}

// The chart: what is between the last LO and this one, heard from both
static float most3(const float *p, int n, int k) {
  float m = 0;
  for (int i = k - 1; i <= k + 1; i++) if (i >= 0 && i < n && p[i] > m) m = p[i];
  return m;
}
static void put(float hz, float p, uint8_t h) {   // the power at hz from the range's start: in the points a bin covers
  const float per = (float)(NC - 1) / (float)(s_hi - s_lo), wide = BIN / 2 * per + 0.5f, at = hz * per, db = p > 1 ? to_db(p) + (h == 3 ? 9.5f : 0) : DB_MIN;
  if (at + wide < 0) return;
  for (int a = at - wide + 1 < 0 ? 0 : (int)(at - wide + 1), b = (int)(at + wide); a <= b && a < NC; a++) if (db > col[a]) col[a] = db;
}
static void paint(uint32_t lo, uint8_t h) {
  // As if the receiver heard as well at 70 kHz as at 12 (level_db's fall, as power)
  static const float gain[] = { 0.85f, 1.32f, 2.63f, 4.57f, 7.24f };
  const int nb = nn == N ? NB : NB / 2, far = nb - NFAR;
  float *cur = buf;                            // in place: k never passes 2 k
  for (int k = 0; k < nb; k++) {
    float x = (float)k * (BIN / 20000);
    int i = (int)x;
    cur[k] = pw(k) * (gain[i] + (gain[i + 1] - gain[i]) * (x - (float)i));
  }
  uint32_t d = (lo - lo_last) * h;
  if (s_n && lo < lo_last) {                   // under the lowest LO: heard at LO - IF, from there and from a little higher
    for (int i = 4; i < (int)((float)lo / BIN); i++) {
      float p = cur[i], q = most3(last, nb, (int)((float)(lo_last - lo) / BIN + (float)i + 0.5f));
      put((float)(int32_t)(lo - s_lo) - (float)i * BIN, q < p ? q : p, h);
    }
    s_n = 0;
  } else if (s_n) for (int i = -3; i < (int)(d / BIN) - 3; i++) {
    float p = most3(cur, nb, (int)((float)d / BIN - (float)i + 0.5f)), q = 1e30f;
    if (i > 3) q = last[i];                    // nearer to the last LO it hears nothing: the one before it does
    else if (s_n > 1) q = most3(before, NFAR, (int)((float)d_last / BIN + (float)i + 0.5f) - far);
    if (q < p) p = q;
    put((float)(int32_t)(lo_last * h - s_lo) + (float)i * BIN, p, h);
  }
  for (int k = 0; k < nb; k++) { if (k >= far) before[k - far] = last[k]; last[k] = cur[k]; }
  d_last = d; lo_last = lo;
  if (s_n < 2) s_n++;
}

static void leg(uint8_t h) {                   // the part of the range the LO's harmonic h listens to, from a step before it
  uint32_t from = h == 1 || s_lo > F_H1 ? s_lo : F_H1;
  s_h = h; s_n = 0; s_f = h == 1 && from < LOW_A ? LOW_B : from < LOW_A + STEP ? LOW_A : (from - STEP) / h;
}
static void scan_from(uint32_t lo, uint32_t hi) {
  s_lo = lo; s_hi = hi;
  if (s_lo < F_MIN) s_lo = F_MIN;
  if (s_hi > F_MAX) s_hi = F_MAX;
  if (s_hi < s_lo + 10000) { if (s_lo > F_MAX - 10000) s_lo = F_MAX - 10000; s_hi = s_lo + 10000; }
  for (int i = 0; i < NC; i++) col[i] = DB_MIN;
  nt = 0; ti = 0; stopped = 0; charted = 1; state = S_SCAN;
  nn = s_hi - s_lo > FAST ? N / 2 : N;
  leg(s_lo < F_H1 ? 1 : 3);
  api->set_tick(20);
}
static void scan(void) {                       // SCAN: closer, the same again, unless RANGE was changed
  uint32_t lo, hi;
  autom = 0;
  api->range(&lo, &hi);
  if (zoomed && lo == wide.r_lo && hi == wide.r_hi) { scan_from(s_lo, s_hi); return; }
  zoomed = 0; wide.r_lo = lo; wide.r_hi = hi;
  scan_from(lo, hi);
}
static void search(uint32_t to) {              // AUTO: everything, F_MAX; after a loss first up to F_NEAR, some 5 s
  autom = 1; zoomed = 0; gone = 0;
  api->range(&wide.r_lo, &wide.r_hi);          // SCAN on the closer look after it: that again
  scan_from(F_MIN, to);
}
static int point(uint32_t f) {                 // the chart's point nearest to f
  float x = (float)(int32_t)(f - s_lo) / (float)(s_hi - s_lo) * (NC - 1) + 0.5f;
  return x < 0 ? 0 : x >= NC ? NC - 1 : (int)x;
}
static uint8_t half_db(float v) { v = 2 * (17 - v); return v < 0 ? 0 : v > 255 ? 255 : (uint8_t)(v + 0.5f); }
static void closer(uint32_t f, uint32_t span) {
  if (span < SPAN_MIN) span = SPAN_MIN;
  if (s_hi - s_lo <= 2 * SPAN_MIN) { from = S_CHART; start_one(f); return; }
  if (!zoomed) {
    wide.lo = s_lo; wide.hi = s_hi; wide.n = nt; wide.stopped = stopped;
    for (int i = 0; i < nt; i++) { wide.f[i] = t[i].f; wide.db[i] = half_db(t[i].db); }
    for (int i = 0; i < NC; i++) wide.col[i] = half_db(col[i]);
  }
  zoomed = 1; aim = f; place = 1;
  uint32_t lo = f > F_MIN + span / 2 ? f - span / 2 : F_MIN;
  if (lo > F_MAX - span) lo = F_MAX - span;
  scan_from(lo, lo + span);
}
static void out(void) {
  s_lo = wide.lo; s_hi = wide.hi; nt = wide.n; stopped = wide.stopped; zoomed = 0;
  for (int i = 0; i < nt; i++) { t[i].f = wide.f[i]; t[i].db = 17 - 0.5f * wide.db[i]; }
  for (int i = 0; i < NC; i++) col[i] = 17 - 0.5f * wide.col[i];
  place = 1;                                   // the marker where one was looked at
}
// The strongest first, and each frequency once
static void finish(void) {
  int n = 0;
  for (int i = 0; i < nt; i++) {
    if (i >= ti || t[i].f + 1000 < s_lo || t[i].f > s_hi + 1000) continue;   // not settled, nothing, or outside
    if (col[point(t[i].f)] < t[i].db - 10) continue;   // the chart does not have it
    tone_t x = t[i];
    int j = n++;
    for (; j > 0 && t[j - 1].db < x.db; j--) t[j] = t[j - 1];
    t[j] = x;
  }
  nt = (uint8_t)n; n = 0;
  for (int i = 0; i < nt; i++) {
    int twice = 0;
    for (int j = 0; j < n && !twice; j++) {
      int32_t d = (int32_t)(t[i].f - t[j].f);
      twice = d < 1000 && d > -1000;
    }
    if (!twice) t[n++] = t[i];
  }
  nt = (uint8_t)n;
  api->set_tick(0);
  api->rx(0, 0, 0, 0);
  state = S_CHART; place = 1;
  if (!zoomed) aim = carrier_f = nt ? t[0].f : 0;
  if (nt && (!zoomed || t[0].db > carrier)) { carrier = t[0].db; carrier_f = t[0].f; }
  for (int i = 0; i < nt; i++) if (col[point(t[i].f)] < t[i].db) col[point(t[i].f)] = t[i].db;   // the peak itself, between two bins
  if (!autom) return;
  if (!nt) { if (stopped) autom = 0; else search(F_MAX); }
  else if (!zoomed) closer(t[0].f, 10 * SPAN_MIN);
  else { from = S_CHART; start_one(t[0].f); }
}
// One that settle() does not know: its frequency may have moved in between (FM). Then the chart, which takes a
// little movement, has it, on one side of the LO or the other; 0: it has not, the unit's own or gone
static uint32_t moving(const tone_t *a) {
  for (int s = -1; s <= 1; s += 2) {
    uint32_t f = a->lo * a->h + (uint32_t)(s * (int32_t)a->ifr);
    if (f - s_lo < s_hi - s_lo && absf(col[point(f)] - a->db) < 4) return f;
  }
  return 0;
}
static void slice(void) {
  const uint32_t t0 = api->ms(), most = nn == N ? 250 : 900;   // drawing takes some 0.1 s: a wide scan shows itself less often
  while (state == S_SCAN && api->ms() - t0 < most) {
    uint32_t to = s_h == 1 && s_hi > F_H1 ? F_H1 : s_hi;
    if (s_n && lo_last * s_h > to) {           // the last LO is past the end: the next leg, or done
      if (s_h == 1 && s_hi > F_H1) leg(3); else state = S_SETTLE;
      return;
    }
    uint32_t at = look(s_f, 3);
    if (!at) return;                           // a key: the same again after it
    tones(at, s_h);
    paint(at, s_h);
    s_f = s_f == LOW_B ? LOW_A : s_f + STEP / s_h;
  }
  if (state == S_SETTLE) nn = N;
  for (; state == S_SETTLE; ti++) {            // which is which
    if (ti >= nt) { finish(); return; }
    int r = settle(&t[ti]);
    if (r < 0) return;
    if (!r) t[ti].f = moving(&t[ti]);
  }
}

//------------------------------------------------------------------------------
// Measuring one
//------------------------------------------------------------------------------
// n pairs of `buffers` buffers: the slope of their phase in Hz, *amp its size
static int slope(int n, int buffers, int skip, float *hz, float *amp) {
  if (api->rx_iq(buf, n, buffers, skip) < n) return 0;
  float last = vna_atan2f(buf[1], buf[0]), turn = 0, a = 0, sty = 0, mid = (float)(n - 1) / 2;
  const float pi = 3.14159265f;
  for (int i = 0; i < n; i++) {
    float re = buf[2 * i], im = buf[2 * i + 1], p = vna_atan2f(im, re), d = p - last;
    if (d > pi) turn -= 2 * pi;
    if (d < -pi) turn += 2 * pi;
    last = p;
    a += __builtin_sqrtf(re * re + im * im);
    sty += ((float)i - mid) * (p + turn);
  }
  float stt = (float)n * ((float)n * (float)n - 1) / 12, k = sty / stt;
  const float per = 4000.0f / (float)buffers / (2 * pi);      // radians a point to Hz: a buffer is 1 / 4000 s
  *hz = k * per;
  *amp = a / (float)n;
  return 1;
}

// The readings since the start or the last reset, as Hz from their mean: how far they stray, and a chart of it
// over time, in the room the scan's last look had. Full, two points become one
#define NT      100
#define trend   last                           // (NT of them)
static uint32_t n_read, t_reset, b_hz;
static float b_rest, mean, m2, low, high, g_sum;
static uint16_t g_n, g_per; static uint8_t n_tr;
static void stats_reset(void) { n_read = 0; }
static void stats_add(void) {
  float x = (float)(int32_t)(f_hz - b_hz) + (f_rest - b_rest);
  if (!n_read || absf(x - mean) > 1000) {      // the first; or another frequency altogether
    n_read = 0; b_hz = f_hz; b_rest = f_rest; x = mean = m2 = low = high = g_sum = 0;
    g_n = 0; g_per = 1; n_tr = 0; t_reset = api->ms();
  }
  float d = x - mean, by = d / (float)++n_read;
  mean += by; m2 += d * (x - mean);
  if (x < low) low = x;
  if (x > high) high = x;
  for (int i = 0; i < n_tr; i++) trend[i] -= by;
  g_sum += x; g_n++;
  trend[n_tr] = g_sum / (float)g_n - mean;
  if (g_n < g_per) return;
  g_n = 0; g_sum = 0;
  if (++n_tr < NT) return;
  n_tr /= 2; g_per *= 2;
  for (int i = 0; i < n_tr; i++) trend[i] = (trend[2 * i] + trend[2 * i + 1]) / 2;
}

// How clean: the harmonics 2 to 5, as far as the LO itself reaches, each heard for 32 ms, 31 Hz wide; and with
// them the noise from 3 to 21 kHz, the signal at 12 (noise: its share of the signal's power, from one()'s look)
static void clean(float noise, float amp) {
  float sum = 0;
  int n = 0;
  for (uint32_t m = 2; m <= 5 && f_hz * m < F_H1; m++, n++) {
    api->rx(f_hz * m + (uint32_t)(int32_t)(f_rest * (float)m) + (f_hz * m < F_ABOVE ? 12000 : (uint32_t)-12000), 2, gain, 0);
    if (!api->rx_iq(buf, 1, 128, 6)) return;   // a key: the figures before stay
    sum += buf[0] * buf[0] + buf[1] * buf[1];
  }
  sum /= amp * amp;
  thd = n ? sum : -1;
  sinad = -vna_log10f_x_10(noise + sum + 1e-9f);
}

static void lost(void) { reading = R_GONE; if (autom && ++gone >= 3) search(F_NEAR); }
static void one(void) {
  const uint32_t h = f_at > F_H1 ? 3 : 1;
  nn = N;
  const int up = f_at < F_ABOVE ? -1 : 1, near = up > 0 || f_at > 27 * 375 ? 24 : (int)(f_at / 375) - 3;   // the LO and the sum kept out
  uint32_t uhz, lo = look((f_at - (uint32_t)(up * 12000)) / h, 8);
  if (!lo) return;
  int best = 0;
  for (int k = 32 - near; k <= 32 + near; k++) if (pw(k) > pw(best)) best = k;   // within 9 kHz of where it should be
  float s = 0, tone = 0, hz, amp, was = 0;
  for (int k = 32 - near; k <= 32 + near; k++) if (k < best - 3 || k > best + 3) s += pw(k); else tone += pw(k);
  if (pw(best) < 1e4f || pw(best) < 25 * s / (float)(2 * near - 6)) { lost(); return; }
  uint32_t f = lo * h + (uint32_t)(up * (int32_t)peak_if(best));
  // Nearer: 50 ms for a slope of up to 1 kHz, then a second for one of up to 100 Hz
  for (int pass = 0; pass < 2; pass++) {
    if (f - F_MIN + 1000 > F_MAX) { lost(); return; }   // the LO itself, at 0 Hz
    lo = api->rx((f - (uint32_t)(up * 12000)) / h, 2, gain, &uhz);
    if (!slope(pass ? NIQ : 100, pass ? 16 : 2, 6, &hz, &amp)) return;
    if (absf(hz) > (pass ? 110 : 900) || amp * amp < 0.6f * was) {   // heard, but not standing still (the narrow look hears less of it): towards the middle of where it goes
      reading = R_MOVES; gone = 0; f_at += (uint32_t)((int32_t)(f - f_at) / 4);
      return;
    }
    was = amp * amp;
    f = lo * h + (uint32_t)(up * (12000 + (int32_t)hz));
  }
  f_hz = lo * h + (uint32_t)(up * 12000);
  f_rest = (float)uhz * 1e-6f * (float)h + (float)up * hz;
  level = 2 * vna_log10f_x_10(amp * loud()) + FULL_DBM - 15 * 6.0206f + (h == 3 ? 9.5f : 0);
  f_at = f;                                    // follows it when it drifts
  if (carrier_f - f + 2000 < 4000) carrier = level;   // the strongest itself: known better now
  stats_add();
  clean(s * (float)(2 * near + 1) / (float)(2 * near - 6) / tone, amp);
  reading = R_OK; gone = 0;
}

static void tick(void) { if (state == S_ONE) one(); else if (state == S_SCAN || state == S_SETTLE) slice(); }
static void start_one(uint32_t f) {
  f_at = f; state = S_ONE; reading = R_NONE; stats_reset(); thd = -1; sinad = 0;
  api->set_tick(1000);
}
static void stop_one(void) { autom = 0; api->set_tick(0); api->rx(0, 0, 0, 0); state = charted ? from : S_LIST; }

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
static char *dbm(char *p, float v, int digits) {
  if (v < 0) { p = cat(p, "\xE2\x88\x92"); v = -v; }
  return cat(api->fmt_fixed(p, v, digits), " dBm");
}
// The level, and how far it is under the strongest signal
static char *dbc(char *p, float v, int digits) {
  p = dbm(p, v, digits);
  if (!carrier_f || v > carrier - 2) return p;
  p = api->fmt_fixed(cat(p, "  \xE2\x88\x92"), carrier - v, 0);
  return cat(p, " dBc");
}
static float ppm_off(void) { return (float)api->clock_ppb(0) * 1e-9f; }

static uint32_t freq_at(int m) {               // the marker's: on a signal found, that signal's own
  if (state == S_CHART) for (int i = 0; i < nt; i++) if (point(t[i].f) == m) return t[i].f;
  return s_lo + (uint32_t)((float)m * ((float)(s_hi - s_lo) / (NC - 1)));
}
static void build_chart(gv_view_t *v) {
  const float w = (float)(s_hi - s_lo) / (NC - 1);
  v->kind = GV_VIEW_CHART;
  v->series[0] = col; v->n_series = 1; v->points = NC;
  v->ymin = DB_MIN; v->ymax = 10; v->ylabel = "PORT 2, dBm";
  v->x_lo = s_lo; v->x_hi = s_hi;
  if (place && aim) {                          // on the signal nearest to the one meant
    uint32_t f = aim, d = 2 * (uint32_t)w + 2000;
    for (int i = 0; i < nt; i++) { uint32_t e = t[i].f > aim ? t[i].f - aim : aim - t[i].f; if (e < d) { d = e; f = t[i].f; } }
    v->marker = (int16_t)point(f);
  }
  place = 0;
  v->marker_text = mk;
  v->note = note;
  if (state != S_CHART) {                      // the marker goes along with the scan
    uint32_t f = state == S_SETTLE ? s_hi : s_f * s_h;
    if (f < s_lo) f = s_lo;
    if (f > s_hi) f = s_hi;
    v->marker = (int16_t)point(f);
    char *p = mhz(cat(mk, "Scanning "), f, 1);
    p = api->fmt_uint(cat(p, " MHz, "), (uint32_t)v->marker);
    cat(p, " %");
    cat(note, !autom ? "The range set with RANGE." : zoomed ? "Auto: closer to the strongest." : "Auto: the strongest signal, wherever it is. STOP takes the strongest so far.");
    if (zoomed && !autom) cat(note, "Closer.");
    v->action = "STOP";
    return;
  }
  int m = v->marker >= 0 && v->marker < NC ? v->marker : NC / 2;
  dbc(cat(mhz(mk, freq_at(m) + 500, 3), " MHz  "), col[m], 0);
  v->action = "SCAN"; v->range = 1;
  v->key2 = zoomed ? "OUT" : "LIST";
  v->pick = 1; v->stops = stops;
  for (int i = 0; i < nt; i++) {               // each peak once, rising
    int k = point(t[i].f), j = v->n_stops;
    while (j > 0 && stops[j - 1] > k) j--;
    if (j > 0 && stops[j - 1] == k) continue;
    for (int e = v->n_stops++; e > j; e--) stops[e] = stops[e - 1];
    stops[j] = (uint8_t)k;
  }
  char *p = cat(note, stopped ? "Stopped before the end. " : "");
  p = !nt ? cat(p, "No signal found") : cat(api->fmt_uint(p, nt), nt == 1 ? " signal" : " signals");
  cat(p, s_hi - s_lo <= 2 * SPAN_MIN ? ". A push measures at the marker." : ". A push looks closer at the marker.");
}

static int at_ref(void) { return f_hz > REF - 1000 && f_hz < REF + 1000; }
static char *hz(char *p, float v) {
  if (v < 0) { p = cat(p, "\xE2\x88\x92"); v = -v; }
  return api->fmt_fixed(p, v, v < 10 ? 3 : 1);
}
static void build(gv_view_t *v) {
  v->title = "Counter";
  v->kind = GV_VIEW_LIST;
  if (state == S_SCAN || state == S_SETTLE || state == S_CHART) { build_chart(v); return; }
  if (state == S_ONE) {
    v->action = charted && from == S_CHART ? "CHART" : "LIST";
    if (reading != R_OK) {
      char *p = mhz(cat(note, reading == R_NONE ? "Measuring at " : reading == R_MOVES ? "It moves (FM?) around " : "Nothing at "), f_at + 500, 3);
      cat(p, autom && gone ? " MHz. Looking for another soon." : " MHz.");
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
    dbc(rv[0], level, 1);
    char *q = thd < 0 ? cat(rv[1], "--") : cat(api->fmt_fixed(rv[1], 100 * __builtin_sqrtf(thd), 2), " %");
    cat(api->fmt_fixed(cat(q, "  "), sinad, 1), " dB");
    if (n_read < 2) cat(rv[2], "--"); else cat(hz(rv[2], __builtin_sqrtf(m2 / (float)(n_read - 1))), " Hz");
    cat(hz(cat(hz(rv[3], low - mean), "  +"), high - mean), " Hz");
    v->rows[0] = (gv_row_t){ "Level, about", rv[0], 0, level > 0, 0 };
    v->rows[1] = (gv_row_t){ "THD, SINAD", rv[1], 0, 0, 0 };
    v->rows[2] = (gv_row_t){ "Deviation, RMS", rv[2], 0, 0, 0 };
    v->rows[3] = (gv_row_t){ "Lowest, highest", rv[3], 0, 0, 0 };
    v->n_rows = 4;
    // The chart: 1, 2 or 5 times a power of ten either way; over it, how long
    float most = high - mean > mean - low ? high - mean : mean - low, lim = 0.01f;
    for (int i = 0; lim < most; i++) lim *= i % 3 == 1 ? 2.5f : 2;
    v->series[0] = trend; v->points = (uint16_t)(n_tr + (g_n > 0));
    v->ymin = -lim; v->ymax = lim;
    uint32_t sec = (api->ms() - t_reset) / 1000;
    q = cat(yl, "Hz from the mean, ");
    if (sec >= 3600) { q = api->fmt_uint(q, sec / 3600); *q++ = ':'; }
    if (sec >= 3600 && sec / 60 % 60 < 10) *q++ = '0';
    q = api->fmt_uint(q, sec / 60 % 60); *q++ = ':'; *q++ = (char)('0' + sec % 60 / 10); *q++ = (char)('0' + sec % 10); *q = 0;
    v->ylabel = yl;
    v->hold = 1;
    v->key2 = at_ref() ? "REF 10M" : "RESET";
    int32_t c = api->clock_ppb(0);
    q = c ? cat(api->fmt_fixed(cat(note, c < 0 ? "Clock put right by \xE2\x88\x92" : "Clock put right by "), absf((float)c / 1000), 3), " ppm. ") :
            cat(note, "Clock not checked: measure a good 10 MHz, press REF 10M. ");
    cat(q, "Hold the screen to start over.");
    v->note = level > 0 ? "Too strong: put an attenuator before PORT 2." : note;
    return;
  }
  v->action = "SCAN";
  v->range = 1;
  if (charted) v->key2 = "CHART";
  int i = 0;
  for (; i < nt && i < GV_ROWS - 2; i++) {
    char *p = cat(mhz(row_l[i], t[i].f + 500, 3), " MHz");
    uint32_t m = carrier_f ? (t[i].f + carrier_f / 2) / carrier_f : 0;
    int32_t d = (int32_t)(t[i].f - m * carrier_f);
    if (m > 1 && m < 100 && d < 300 * (int32_t)m && d > -300 * (int32_t)m) api->fmt_uint(cat(p, "  H"), m);   // the strongest's harmonic
    dbc(row_v[i], t[i].db, 0);
    v->rows[i] = (gv_row_t){ row_l[i], row_v[i], i == 0, 0, 0 };
  }
  v->rows[i] = (gv_row_t){ "Find the strongest", "AUTO", 0, 0, 0 };
  v->rows[i + 1] = (gv_row_t){ "One frequency", "type it", 0, 0, 0 };
  v->n_rows = (uint8_t)(i + 2);
  v->note = nt ? "Push on one to measure it." :
            "What is on PORT 2? AUTO looks everywhere, 5 kHz to 870 MHz; SCAN through the range set with RANGE. No more than 0 dBm into the port.";
}

static void typed(uint32_t khz) { from = S_LIST; start_one(khz * 1000); }
static void type(void) { api->keypad("Measure at", f_at ? f_at / 1000 : REF / 1000, F_MIN / 1000, F_MAX / 1000, "kHz", typed); }
static void action(void) {
  if (state == S_ONE) stop_one();
  else if (state == S_SCAN || state == S_SETTLE) { stopped = 1; if (state == S_SCAN) { state = S_SETTLE; return; } finish(); }
  else scan();
}
static void pick(int r) {
  if (r == GV_HOLD) { if (state == S_ONE) stats_reset(); return; }
  if (state == S_CHART) { closer(freq_at(r), (s_hi - s_lo) / 10); return; }
  if (state != S_LIST) return;
  int n = nt < GV_ROWS - 2 ? nt : GV_ROWS - 2;
  if (r < n) { from = S_LIST; start_one(t[r].f); } else if (r == n) search(F_MAX); else type();
}
static void key2(void) {
  if (state == S_CHART && zoomed) { out(); return; }
  if (state == S_CHART) { state = S_LIST; return; }
  if (state == S_LIST) { state = S_CHART; return; }
  if (reading != R_OK) return;
  if (!at_ref()) { stats_reset(); return; }
  // What the crystal must be off by for this to be 10 MHz: what was read, too low by as much as it is fast
  float e = (float)(int32_t)(REF - f_hz) - f_rest;
  int32_t ppb = (int32_t)(e * 100 + (e < 0 ? -0.5f : 0.5f));   // Hz of 10 MHz, in parts of 10^9
  api->clock_ppb(&ppb);
}
static void leave(void) { api->rx(0, 0, 0, 0); }

static const gv_mod_t mod = { build, action, pick, tick, leave, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, rx_buffer) || a->view_size < sizeof(gv_view_t)) return 0;   // an older firmware: no receiver
  api = a; buf = a->rx_buffer(); last = buf + 2 * NIQ; before = last + NB; state = S_LIST; autom = 0; nt = 0; f_at = 0; charted = 0; place = 0; zoomed = 0; aim = 0; carrier_f = 0;
  return &mod;
}

GV_MODULE_HEADER(counter_header, "Counter", "What is on PORT 2, and its frequency", "CNTR", 2, init);
