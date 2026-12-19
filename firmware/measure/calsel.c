/* GrimoireVNA: choosing the calibration for a sweep, and its error terms between points (T044). GPL v3 or later. */
// See calsel.h. No hardware or firmware header: the host tests build it as it is.
#include <string.h>
#include "calsel.h"

static bool usable(const calsel_cal_t *c, const calsel_unit_t *u, uint32_t lo, uint32_t hi) {
  return c->readable && !memcmp(c->unit_id, u->unit_id, sizeof c->unit_id) &&
         (c->steps & CAL_STEPS_NEEDED) == CAL_STEPS_NEEDED &&
         c->lo < c->hi && c->lo <= lo && c->hi >= hi && c->points >= 2;
}

calsel_choice_t calsel_choose(const calsel_cal_t *cals, int n, uint32_t lo, uint32_t hi, const calsel_unit_t *unit) {
  calsel_choice_t r = { -1, CALSEL_NONE, false };
  if (!unit->card || !cals) return r;
  int best = -1, wide = -1;
  for (int i = 0; i < n; i++) {
    const calsel_cal_t *c = &cals[i];
    if (!usable(c, unit, lo, hi)) continue;
    int *slot = c->kind == CAL_KIND_WIDE ? &wide : &best;
    if (*slot < 0 || c->hi - c->lo < cals[*slot].hi - cals[*slot].lo) *slot = i;
  }
  r.index = best >= 0 ? best : wide;          // Wide only where nothing else covers
  if (r.index < 0) return r;
  r.chip_changed = cals[r.index].clock_chip != unit->clock_chip;
  r.state = cals[r.index].kind == CAL_KIND_WIDE || r.chip_changed ? CALSEL_ROUGH : CALSEL_OK;
  return r;
}

uint32_t calsel_point_freq(uint32_t lo, uint32_t hi, uint16_t points, uint16_t k) {
  if (points < 2) return lo;
  uint32_t span = hi - lo, n = points - 1u, delta = span / n, error = span % n;   // as sweep.c's set_frequencies
  return lo + delta * k + (uint32_t)((n / 2 + (uint64_t)error * k) / n);
}

static calsel_interp_t between(uint32_t lo, uint32_t hi, uint16_t points, uint16_t i0, uint16_t i1, uint32_t f) {
  uint32_t f0 = calsel_point_freq(lo, hi, points, i0), f1 = calsel_point_freq(lo, hi, points, i1);
  calsel_interp_t r = { i0, i1, (float)(((double)f - f0) / ((double)f1 - f0)) };
  return r;
}

calsel_interp_t calsel_interp(uint32_t lo, uint32_t hi, uint16_t points, uint32_t f, calsel_level_fn level) {
  uint16_t last = points > 1 ? (uint16_t)(points - 1) : 0;
  calsel_interp_t edge = { 0, 0, 0.0f };
  if (points < 2 || f <= lo) return edge;
  if (f >= hi) { edge.i0 = edge.i1 = last; return edge; }
  // The point at or below f
  uint16_t k = (uint16_t)((uint64_t)(f - lo) * last / (hi - lo));
  while (k > 0 && calsel_point_freq(lo, hi, points, k) > f) k--;
  while (k < last && calsel_point_freq(lo, hi, points, k + 1) <= f) k++;
  if (calsel_point_freq(lo, hi, points, k) == f) { edge.i0 = edge.i1 = k; return edge; }
  // k < last here, and point k is below f, point k + 1 above it
  uint32_t lf = level(f);
  bool below = level(calsel_point_freq(lo, hi, points, k)) == lf;
  bool above = level(calsel_point_freq(lo, hi, points, k + 1)) == lf;
  if (below && above) return between(lo, hi, points, k, k + 1, f);
  if (above) {                                 // a change just below f: the two points above it
    if (k + 2 <= last && level(calsel_point_freq(lo, hi, points, k + 2)) == lf) return between(lo, hi, points, k + 1, k + 2, f);
    edge.i0 = edge.i1 = k + 1; return edge;
  }
  if (below) {                                 // a change just above f: the two points below it
    if (k >= 1 && level(calsel_point_freq(lo, hi, points, k - 1)) == lf) return between(lo, hi, points, k - 1, k, f);
    edge.i0 = edge.i1 = k; return edge;
  }
  // f's row has no point here (a row narrower than the spacing): the nearer point
  uint32_t f0 = calsel_point_freq(lo, hi, points, k), f1 = calsel_point_freq(lo, hi, points, k + 1);
  edge.i0 = edge.i1 = f - f0 <= f1 - f ? k : (uint16_t)(k + 1);
  return edge;
}
