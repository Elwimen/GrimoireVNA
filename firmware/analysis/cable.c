/* GrimoireVNA: the cable and coax analysis (T085), from DipStick's dt_analyzer.c dt_cable_analyze, dt_loss_at and dt_coaxtest_z0 (DT-2.0 test 7). GPL v3 or later. See CREDITS.md. */
// See cable.h. vna_math's functions on the unit (no libm atan2 or log10 linked in), libm's on the host.
#include "cable.h"
#if defined(__arm__) && !defined(GV_MOD_CARD)      // (a card module: modules/Makefile gives what vna_math.h asks for)
#include "ch.h"                                 // the unit: nanovna.h sets __USE_VNA_MATH__, so vna_math's
#include "nanovna.h"                            // functions are used (no libm atan2 or log linked in)
#endif
#include "vna_math.h"

const struct cable_type cable_types[CABLE_TYPES] = {
  { "RG-58", 0.66f }, { "RG-8X", 0.78f }, { "RG-213", 0.66f }, { "LMR-240", 0.84f }, { "LMR-400", 0.85f },
  { "RG-174", 0.66f }, { "RG-316", 0.69f }, { "RG-6", 0.85f }, { "RG-59", 0.66f },
};

static float wrap(float a) {
  while (a >  VNA_PI) a -= 2 * VNA_PI;
  while (a < -VNA_PI) a += 2 * VNA_PI;
  return a;
}

static float mag_at(const antenna_sweep_t *s, int i) {
  float re, im;
  s->s11(i, &re, &im);
  return vna_sqrtf(re * re + im * im);
}

float cable_loss_at(const antenna_sweep_t *s, freq_t f) {
  int n = s->points, i = 0;
  freq_t f0 = s->freq(0), f1 = s->freq(n - 1);
  if (f1 > f0 && f > f0) i = f >= f1 ? n - 1 : (int)((uint64_t)(f - f0) * (uint64_t)(n - 1) / (f1 - f0));
  float m = 0;
  int k = 0;
  for (int j = i - 2; j <= i + 2; j++) if (j >= 0 && j < n) { m += mag_at(s, j); k++; }   // a few points: steadier
  m /= k;
  if (m > 1) m = 1;
  if (m < 1e-4f) m = 1e-4f;
  return -vna_log10f_x_10(m);              // one way: half of -20 log10 |G|
}

void cable_analyze(const antenna_sweep_t *s, freq_t f_lo, freq_t f_hi, cable_result_t *c) {
  int n = s->points;
  c->flags = 0; c->delay = 0; c->loss_lo = c->loss_hi = 0; c->f_lo = f_lo; c->f_hi = f_hi;
  if (n < 8) return;
  // Least squares on the unwrapped phase against frequency (MHz, for float range)
  float prev = 0, unw = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, mag = 0, maxstep = 0;
  for (int i = 0; i < n; i++) {
    float re, im;
    s->s11(i, &re, &im);
    float ph = vna_atan2f(im, re);
    if (i) {
      float d = wrap(ph - prev), ad = d < 0 ? -d : d;
      if (ad > maxstep) maxstep = ad;
      unw += d;
    } else unw = ph;
    prev = ph;
    float x = s->freq(i) * 1e-6f;
    sx += x; sy += unw; sxx += x * x; sxy += x * unw;
    mag += vna_sqrtf(re * re + im * im);
  }
  mag /= n;
  float den = n * sxx - sx * sx;
  if (den <= 0) return;
  float slope = (n * sxy - sx * sy) / den;  // rad per MHz
  float icpt = (sy - slope * sx) / n;       // the phase at 0 Hz
  c->flags = CABLE_VALID;
  if (mag < 0.3f) c->flags |= CABLE_LOADED;
  if (maxstep > 0.75f * VNA_PI) c->flags |= CABLE_ALIAS;
  float e = wrap(icpt);
  if (e > VNA_PI / 2 || e < -VNA_PI / 2) c->flags |= CABLE_SHORT;
  c->delay = -slope / (2 * VNA_PI) * 1e-6f;
  if (c->delay < 0) c->delay = 0;
  c->loss_lo = cable_loss_at(s, f_lo);
  c->loss_hi = cable_loss_at(s, f_hi);
}

float cable_length_m(const cable_result_t *c, float vf) { return CABLE_C * vf * c->delay / 2; }

float cable_vf(const cable_result_t *c, float length_m) {
  if (c->delay <= 0 || length_m <= 0) return 0;
  return 2 * length_m / (CABLE_C * c->delay);
}

// Impedance from a reflection, against 50 ohm
static void g2z(float gr, float gi, float *zr, float *zi) {
  float dr = 1.0f - gr, d = dr * dr + gi * gi;
  if (d < 1e-9f) d = 1e-9f;
  float nr = 1.0f + gr;                    // (1 + g) / (1 - g)
  *zr = 50.0f * (nr * dr - gi * gi) / d;
  *zi = 50.0f * (gi * dr + nr * gi) / d;
}

float cable_z0(const antenna_sweep_t *open, const antenna_sweep_t *shorted) {
  int n = open->points < shorted->points ? open->points : shorted->points, k = 0;
  float sum = 0;
  for (int i = 0; i < n; i++) {
    float gr, gi, or_, oi, sr, si;
    open->s11(i, &gr, &gi);    g2z(gr, gi, &or_, &oi);
    shorted->s11(i, &gr, &gi); g2z(gr, gi, &sr, &si);
    float mo = vna_sqrtf(or_ * or_ + oi * oi), ms = vna_sqrtf(sr * sr + si * si);
    if (mo < 1e-3f || ms < 0.1f * mo || ms > 10.0f * mo) continue;   // near a quarter-wave resonance
    sum += vna_sqrtf(mo * ms);
    k++;
  }
  return k >= 5 ? sum / k : 0;
}
