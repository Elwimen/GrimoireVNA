/* GrimoireVNA: the PORT 2 analysis (T086), from DipStick's overlay-poc dt_analyzer.c (dt_s21_db, dt_s21_db_at, dt_s21_cross, dt_filter_analyze) and dt_ui.c (dt_choke_measure's impedance). GPL v3 or later. See CREDITS.md. */
// See port2.h.
#include "port2.h"
#if defined(__arm__) && !defined(GV_MOD_CARD)      // (a card module: modules/Makefile gives what vna_math.h asks for)
#include "ch.h"                                 // the unit: nanovna.h sets __USE_VNA_MATH__, so vna_math's
#include "nanovna.h"                            // functions are used (no libm atan2 or log linked in)
#endif
#include "vna_math.h"

float port2_db(const port2_sweep_t *s, int i) {
  float re, im;
  s->s21(i, &re, &im);
  float p = re * re + im * im;
  return p < 1e-12f ? -120.0f : vna_log10f_x_10(p);
}

float port2_db_at(const port2_sweep_t *s, freq_t f) {
  int n = s->points;
  freq_t f0 = s->freq(0), f1 = s->freq(n - 1);
  if (n < 2 || f <= f0) return port2_db(s, 0);
  if (f >= f1) return port2_db(s, n - 1);
  float pos = (float)(f - f0) * (float)(n - 1) / (float)(f1 - f0);
  int i = (int)pos;
  if (i > n - 2) i = n - 2;
  float a = port2_db(s, i);
  return a + (port2_db(s, i + 1) - a) * (pos - (float)i);
}

// Where the curve crosses `level` between point i (at or above it) and point j next to it (below)
static freq_t cross(const port2_sweep_t *s, int i, int j, float level) {
  float a = port2_db(s, i), b = port2_db(s, j);
  float t = a - b > 1e-6f ? (a - level) / (a - b) : 0;
  freq_t fi = s->freq(i), fj = s->freq(j);
  return fj >= fi ? fi + (freq_t)(t * (float)(fj - fi)) : fi - (freq_t)(t * (float)(fi - fj));
}

void port2_filter(const port2_sweep_t *s, float ref, port2_filter_t *r) {
  int n = s->points, ip = 0, im = 0;
  float pk = -200, mn = 200;
  for (int i = 0; i < n; i++) {
    float d = port2_db(s, i);
    if (d > pk) { pk = d; ip = i; }
    if (d < mn) { mn = d; im = i; }
  }
  r->f_peak = s->freq(ip);
  if (ref > -199.0f) pk = ref;
  r->peak_db = pk;
  r->notch_db = mn; r->f_notch = s->freq(im);
  r->f_lo = s->freq(0); r->f_hi = s->freq(n - 1);
  if (n < 3 || pk < -40.0f) { r->type = PORT2_NOSIG; return; }
  float lim = pk - 3.0f;
  int a = ip, b = ip;
  if (port2_db(s, 0) >= lim && port2_db(s, n - 1) >= lim) {
    if (mn > pk - 10.0f) { r->type = PORT2_FLAT; return; }
    r->type = PORT2_NOTCH;                 // its 3 dB edges, walked out from the deepest point
    a = b = im;
    while (a > 0 && port2_db(s, a) < lim) a--;
    while (b < n - 1 && port2_db(s, b) < lim) b++;
    r->f_lo = cross(s, a, a + 1, lim);
    r->f_hi = cross(s, b, b - 1, lim);
    return;
  }
  while (a > 0 && port2_db(s, a - 1) >= lim) a--;
  while (b < n - 1 && port2_db(s, b + 1) >= lim) b++;
  if (a > 0) r->f_lo = cross(s, a, a - 1, lim);
  if (b < n - 1) r->f_hi = cross(s, b, b + 1, lim);
  r->type = a == 0 ? PORT2_LOW : b == n - 1 ? PORT2_HIGH : PORT2_BAND;
}

float port2_choke_z(float re, float im) {
  float p = re * re + im * im;
  if (p < 1e-12f) p = 1e-12f;
  float zr = 100.0f * (re / p - 1.0f), zi = 100.0f * -im / p;   // Z = 100 (1 / S21 - 1)
  return vna_sqrtf(zr * zr + zi * zi);
}
