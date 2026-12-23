/* GrimoireVNA: the antenna analysis (T057); the dip and 2:1 bandwidth from DipStick's dt_analyzer.c prepare_dt_analyzer, the rating from dt_screens.c dt_stars and the hint from its Antenna Check (DT-2.0 test 7). GPL v3 or later. See CREDITS.md. */
// See antenna.h.
#include <math.h>
#include <string.h>
#include "antenna.h"

#define SWR_OK      2.0f          // the 2:1 bandwidth's level
#define FLAT_DELTA  0.05f         // less change than this over the sweep: flat
#define ON_TARGET   0.3f          // %, a dip this close to the target is on it

// NanoVNA-D's swr(), resistance() and reactance() against 50 ohm (DipStick plot.c)
static float swr_of(float re, float im) {
  float x = sqrtf(re * re + im * im);
  if (x > 0.99f) return ANT_SWR_OPEN;
  return (1.0f + x) / (1.0f - x);
}

void antenna_gamma(float re, float im, float z0, float *gr, float *gi) {
  *gr = re; *gi = im;
  if (z0 <= 0.0f || z0 == 50.0f) return;
  float dr = 1.0f - re, di = -im, l = dr * dr + di * di;
  if (l < 1e-12f) { *gr = 1.0f; *gi = 0.0f; return; }   // an open is an open against any reference
  float zr = 50.0f * (2.0f * dr / l - 1.0f), zi = 50.0f * (2.0f * im / l);
  float nr = zr - z0, mr = zr + z0, ml = mr * mr + zi * zi;
  *gr = (nr * mr + zi * zi) / ml; *gi = (zi * mr - nr * zi) / ml;
}

float antenna_swr(float re, float im, float z0) {
  float gr, gi;
  antenna_gamma(re, im, z0, &gr, &gi);
  return swr_of(gr, gi);
}
static void z_of(float re, float im, float *r, float *x) {
  float dr = 1.0f - re, di = -im, l = dr * dr + di * di;     // get_s11_r/x(1 - re, -im, 50)
  if (l <= 0.0f) { *r = ANT_SWR_OPEN; *x = 0.0f; return; }
  *r = fabsf(2.0f * 50.0f * dr / l - 50.0f);
  *x = -2.0f * 50.0f * di / l;
}

static const antenna_sweep_t *sw;
static float swr_at(int i) { float re, im; sw->s11(i, &re, &im); return antenna_swr(re, im, sw->z0); }

// Frequency where the SWR crosses level between points i (inside) and j (outside)
static freq_t cross(int i, int j, float level) {
  float si = swr_at(i), sj = swr_at(j);
  float t = sj >= ANT_SWR_OPEN ? 0.0f : (level - si) / (sj - si);
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  int32_t df = (int32_t)sw->freq(j) - (int32_t)sw->freq(i);
  return sw->freq(i) + (int32_t)(t * df);
}

uint8_t antenna_rating(float swr) {
  if (!(swr < 3.005f)) return 0;
  return swr < 1.205f ? 5 : swr < 1.505f ? 4 : swr < 2.005f ? 3 : swr < 2.505f ? 2 : 1;
}

void antenna_analyze(const antenna_sweep_t *s, freq_t target, freq_t band_lo, freq_t band_hi,
                     measure_cal_t cal, antenna_result_t *out) {
  memset(out, 0, sizeof *out);
  out->target = target;
  out->cal = (uint8_t)cal;
  int n = s->points;
  if (n < 2) return;
  sw = s;
  freq_t f0 = s->freq(0), f1 = s->freq(n - 1);

  // The dip, the flat and open cases (prepare_dt_analyzer)
  int imin = 0;
  float smin = ANT_SWR_OPEN * 2, smax = 0.0f;
  for (int i = 0; i < n; i++) {
    float v = swr_at(i);
    if (v < smin) { smin = v; imin = i; }
    if (v > smax) smax = v;
  }
  out->flags = ANT_VALID;
  out->swr_dip = smin;
  if (smin >= ANT_SWR_OPEN) {                      // nothing usable to measure
    out->flags |= ANT_OPEN;
    out->swr_target = out->swr_edge_lo = out->swr_edge_hi = ANT_SWR_OPEN;
    return;
  }
  if (smax - smin < FLAT_DELTA) out->flags |= ANT_FLAT;
  float re, im;
  s->s11(imin, &re, &im);
  z_of(re, im, &out->r_dip, &out->x_dip);
  out->f_dip = s->freq(imin);
  if (imin == 0)          out->flags |= ANT_DIP_BELOW;
  else if (imin == n - 1) out->flags |= ANT_DIP_ABOVE;
  else {
    // A parabola through the 3 points around the minimum, for a finer dip frequency
    float y0 = swr_at(imin - 1), y1 = smin, y2 = swr_at(imin + 1);
    float den = y0 - 2.0f * y1 + y2;
    if (y0 < ANT_SWR_OPEN && y2 < ANT_SWR_OPEN && den > 0.0f) {
      float d = 0.5f * (y0 - y2) / den;
      if (d > -0.5f && d < 0.5f)
        out->f_dip = s->freq(imin) + (int32_t)(d * (float)((f1 - f0) / (freq_t)(n - 1)));
    }
  }
  if (smin <= SWR_OK) {                            // the 2:1 bandwidth around the dip
    int l = imin, r = imin;
    out->flags |= ANT_BW_VALID;
    while (l > 0     && swr_at(l - 1) <= SWR_OK) l--;
    while (r < n - 1 && swr_at(r + 1) <= SWR_OK) r++;
    if (l == 0)     { out->bw_lo = f0; out->flags |= ANT_BW_EDGE_LO; }
    else              out->bw_lo = cross(l, l - 1, SWR_OK);
    if (r == n - 1) { out->bw_hi = f1; out->flags |= ANT_BW_EDGE_HI; }
    else              out->bw_hi = cross(r, r + 1, SWR_OK);
  }

  // At the target: the nearest point (dt_at_freq)
  int it = 0;
  if (f1 > f0 && target > f0)
    it = target >= f1 ? n - 1 : (int)(((uint64_t)(target - f0) * (uint64_t)(n - 1) + (f1 - f0) / 2) / (f1 - f0));
  s->s11(it, &re, &im);
  out->swr_target = antenna_swr(re, im, s->z0);
  z_of(re, im, &out->r_target, &out->x_target);

  // At the band edges: the point at or below each (dt_swr_at_freq)
  freq_t e[2] = { band_hi > band_lo ? band_lo : f0, band_hi > band_lo ? band_hi : f1 };
  float *edge[2] = { &out->swr_edge_lo, &out->swr_edge_hi };
  for (int k = 0; k < 2; k++) {
    int ie = e[k] <= f0 ? 0 : e[k] >= f1 ? n - 1 : (int)((uint64_t)(e[k] - f0) * (uint64_t)(n - 1) / (f1 - f0));
    *edge[k] = swr_at(ie);
  }

  // The verdicts: none on an uncalibrated sweep (FR-007)
  if (cal == MEASURE_CAL_NONE) return;
  out->rating = antenna_rating(out->swr_target);
  if (!target || (out->flags & ANT_FLAT) || smin >= ANT_NO_MATCH) return;   // nowhere near a match: longer or shorter would be a guess
  // The hint (DipStick's Antenna Check action row)
  float ratio = (float)out->f_dip / (float)target;
  float pct = (ratio < 1.0f ? 1.0f - ratio : ratio - 1.0f) * 100.0f;
  if (out->flags & ANT_DIP_BELOW)      out->hint = ANT_SHORTEN;
  else if (out->flags & ANT_DIP_ABOVE) out->hint = ANT_LENGTHEN;
  else if (pct < ON_TARGET)            out->hint = ANT_ON_TARGET;
  else {
    out->hint = ratio < 1.0f ? ANT_SHORTEN : ANT_LENGTHEN;
    out->hint_pct10 = (uint16_t)(pct * 10.0f + 0.5f);
  }
}
