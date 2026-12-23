/* GrimoireVNA: host test of the antenna analysis, firmware/analysis/antenna.c (T053, written before T057). GPL v3 or later. */
// data-model.md "Analysis result" (Antenna), FR-010, constitution IV (DipStick's analysis, unchanged):
//   - the dip: the lowest SWR, refined by a parabola through its neighbours; flagged when it is the
//     first or last point (the real dip is past the sweep's edge);
//   - the 2:1 bandwidth around the dip, its ends interpolated between points, flagged when it runs
//     off either end; none when no point reaches 2:1;
//   - SWR, R and X at the target's nearest point, and the SWR at the points at both band edges;
//   - the hint: SHORTEN when the dip is below the target, LENGTHEN above, ON TARGET within 0.3 %,
//     with how far in 0.1 %; the dip past an edge gives the direction alone;
//   - the rating 0-5 of the SWR at the target, by DipStick's thresholds on the SWR as shown
//     (2 decimals); none above 3:1;
//   - flat (SWR changes by less than 0.05 over the sweep) and open (total reflection everywhere);
//   - an uncalibrated sweep gets no verdict: no rating and no hint (FR-007, data-model.md
//     "Calibration state of a reading"); a rough one does (FR-004 marks it rough instead).
// The known answers come from a series RLC antenna, whose SWR is exact at every frequency: the
// test finds its dip and 2:1 points by bisection, independently of the code under test.
// Until antenna.c exists this does not build: the tests are written first (tasks.md, US2).
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "antenna.h"
#include "antenna.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

#define MHZ(x) ((uint32_t)((x) * 1000000.0 + 0.5))

// A series RLC antenna: Z = R + j R Q (f/f0 - f0/f), fed against 50 ohm. Or a fixed Z (q = 0).
static struct { double r, q, f0, x; int open; } ant;
static uint32_t sw_lo, sw_hi;
static int sw_n;

static void z_at(double f, double *zr, double *zi) {
  *zr = ant.r;
  *zi = ant.q ? ant.r * ant.q * (f / ant.f0 - ant.f0 / f) : ant.x;
}
static double swr_exact(double f) {
  double zr, zi; z_at(f, &zr, &zi);
  double nr = zr - 50, mr = zr + 50, g = sqrt((nr * nr + zi * zi) / (mr * mr + zi * zi));
  return (1 + g) / (1 - g);
}
// The sweep as measure_freq() spaces it: lo + (hi - lo) * i / (n - 1), rounded
static freq_t t_freq(int i) {
  return sw_lo + (freq_t)(((uint64_t)(sw_hi - sw_lo) * (uint64_t)i + (uint64_t)(sw_n - 1) / 2) / (uint64_t)(sw_n - 1));
}
static void t_s11(int i, float *re, float *im) {
  if (ant.open) { *re = 1; *im = 0; return; }
  double zr, zi; z_at(t_freq(i), &zr, &zi);
  double nr = zr - 50, mr = zr + 50, d = mr * mr + zi * zi;      // (Z - 50) / (Z + 50)
  *re = (float)((nr * mr + zi * zi) / d);
  *im = (float)((zi * mr - nr * zi) / d);
}
static const antenna_sweep_t sweep = { 0, t_freq, t_s11, 0 };

static void run(antenna_result_t *r, double lo, double hi, int n, double target, double band_lo, double band_hi, measure_cal_t cal) {
  sw_lo = MHZ(lo); sw_hi = MHZ(hi); sw_n = n;
  antenna_sweep_t s = sweep; s.points = n;
  antenna_analyze(&s, MHZ(target), MHZ(band_lo), MHZ(band_hi), cal, r);
}
static double step_hz(void) { return (double)(sw_hi - sw_lo) / (sw_n - 1); }

// Where swr_exact crosses 2 between a (below 2) and b (above), by bisection
static double cross2(double a, double b) {
  for (int k = 0; k < 80; k++) { double m = (a + b) / 2; if (swr_exact(m) <= 2) a = m; else b = m; }
  return (a + b) / 2;
}

static void no_match(void) {
  printf("nothing in the band matches\n");
  ant = (typeof(ant)){ 3, 12, 14.1037e6, 0, 0 };             // 3 ohm at resonance: SWR 16.7 at best
  antenna_result_t r;
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK(r.swr_dip > 10 && r.hint != ANT_SHORTEN && r.hint != ANT_LENGTHEN && r.hint != ANT_ON_TARGET, "best SWR %.1f: no advice", (double)r.swr_dip);
  ant.r = 6;
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK(r.swr_dip < 10 && r.hint == ANT_SHORTEN, "best SWR %.1f, below the target: shorten", (double)r.swr_dip);
}

static void dip_and_bandwidth(void) {
  printf("dip and 2:1 bandwidth (20 m dipole, R 40 ohm, Q 12, resonant at 14.1037 MHz, between points)\n");
  ant = (typeof(ant)){ 40, 12, 14.1037e6, 0, 0 };
  antenna_result_t r;
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK(r.flags & ANT_VALID, "valid");
  CHECK(fabs((double)r.f_dip - ant.f0) <= step_hz() / 5, "dip %u Hz, within a fifth of a step (%.0f Hz) of 14.1037 MHz: refined between points", (unsigned)r.f_dip, step_hz() / 5);
  CHECK(fabsf(r.swr_dip - 1.25f) < 0.01f, "best SWR %.3f, the antenna's 1.25", r.swr_dip);
  CHECK(!(r.flags & (ANT_DIP_BELOW | ANT_DIP_ABOVE | ANT_FLAT | ANT_OPEN)), "no edge, flat or open flag");
  double lo2 = cross2(ant.f0, 13.6e6), hi2 = cross2(ant.f0, 14.6e6);
  CHECK(r.flags & ANT_BW_VALID, "2:1 bandwidth found");
  CHECK(fabs((double)r.bw_lo - lo2) <= step_hz() / 4 && fabs((double)r.bw_hi - hi2) <= step_hz() / 4,
        "2:1 from %u to %u Hz; exact %.0f to %.0f (within a quarter step)", (unsigned)r.bw_lo, (unsigned)r.bw_hi, lo2, hi2);
  CHECK(!(r.flags & (ANT_BW_EDGE_LO | ANT_BW_EDGE_HI)), "the 2:1 region inside the sweep");
  // 14.175 MHz lies between points (10 kHz apart): the readings are the nearest point's, 14.180
  CHECK(fabsf(r.swr_target - (float)swr_exact(14.18e6)) < 0.002f, "SWR at the target %.3f, exact at 14.180 MHz %.3f", r.swr_target, swr_exact(14.18e6));
  double zr, zi; z_at(14.18e6, &zr, &zi);
  CHECK(fabsf(r.r_target - (float)zr) < 0.05f && fabsf(r.x_target - (float)zi) < 0.05f,
        "R, X at the target %.2f %+.2f, exact at 14.180 MHz %.2f %+.2f", r.r_target, r.x_target, zr, zi);
  CHECK(fabsf(r.swr_edge_lo - (float)swr_exact(14.0e6)) < 0.02f && fabsf(r.swr_edge_hi - (float)swr_exact(14.35e6)) < 0.02f,
        "SWR at the band edges %.3f %.3f, exact %.3f %.3f", r.swr_edge_lo, r.swr_edge_hi, swr_exact(14.0e6), swr_exact(14.35e6));
}

static void hint(void) {
  printf("the hint\n");
  antenna_result_t r;
  ant = (typeof(ant)){ 40, 12, 14.1e6, 0, 0 };
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_OK);
  double pct = (1 - r.f_dip / 14.175e6) * 100;
  CHECK(r.hint == ANT_SHORTEN, "dip below the target: SHORTEN");
  CHECK(fabs(r.hint_pct10 - pct * 10) <= 1, "by %.1f %% (%.2f %% from its own dip)", r.hint_pct10 / 10.0, pct);
  ant.f0 = 14.25e6;
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK(r.hint == ANT_LENGTHEN && r.hint_pct10 >= 4 && r.hint_pct10 <= 6, "dip above: LENGTHEN by %.1f %% (about 0.5)", r.hint_pct10 / 10.0);
  ant.f0 = 14.2e6;
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK(r.hint == ANT_ON_TARGET && r.hint_pct10 == 0, "dip 0.18 %% from the target: ON TARGET");
  ant.f0 = 13.0e6;
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK((r.flags & ANT_DIP_BELOW) && r.f_dip == MHZ(13.6) && r.hint == ANT_SHORTEN && r.hint_pct10 == 0,
        "dip below the sweep: flagged, at the first point, SHORTEN with no figure");
  ant.f0 = 15.2e6;
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK((r.flags & ANT_DIP_ABOVE) && r.f_dip == MHZ(14.6) && r.hint == ANT_LENGTHEN && r.hint_pct10 == 0,
        "dip above the sweep: flagged, at the last point, LENGTHEN with no figure");
}

static void edges_and_no_bandwidth(void) {
  printf("2:1 off the ends, and none at all\n");
  antenna_result_t r;
  ant = (typeof(ant)){ 50, 3, 14.1e6, 0, 0 };                        // broad: 2:1 wider than the sweep
  run(&r, 14.0, 14.2, 51, 14.1, 14.0, 14.2, MEASURE_CAL_OK);
  CHECK((r.flags & ANT_BW_VALID) && (r.flags & ANT_BW_EDGE_LO) && (r.flags & ANT_BW_EDGE_HI) &&
        r.bw_lo == MHZ(14.0) && r.bw_hi == MHZ(14.2), "2:1 everywhere: both ends flagged, the sweep's edges");
  ant = (typeof(ant)){ 10, 12, 14.1e6, 0, 0 };                       // 5:1 at best
  run(&r, 13.6, 14.6, 101, 14.1, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK(!(r.flags & ANT_BW_VALID) && fabsf(r.swr_dip - 5.0f) < 0.02f, "best SWR %.2f: no 2:1 bandwidth", r.swr_dip);
}

static void rating(void) {
  printf("the rating, by the SWR as shown\n");
  static const struct { float swr; uint8_t stars; } t[] = {
    { 1.00f, 5 }, { 1.204f, 5 }, { 1.206f, 4 }, { 1.504f, 4 }, { 1.506f, 3 }, { 2.004f, 3 }, { 2.006f, 2 },
    { 2.504f, 2 }, { 2.506f, 1 }, { 3.004f, 1 }, { 3.006f, 0 }, { INFINITY, 0 }, { NAN, 0 },
  };
  for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++)
    CHECK(antenna_rating(t[i].swr) == t[i].stars, "SWR %.3f: %u", t[i].swr, t[i].stars);
  antenna_result_t r;
  ant = (typeof(ant)){ 40, 12, 14.1e6, 0, 0 };
  run(&r, 13.6, 14.6, 101, 14.1, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK(r.rating == antenna_rating(r.swr_target) && r.rating == 4, "the result's rating is the target's: %u (SWR %.2f)", r.rating, r.swr_target);
}

static void flat_and_open(void) {
  printf("flat and open\n");
  antenna_result_t r;
  ant = (typeof(ant)){ 50, 0, 0, 0, 0 };                             // a 50 ohm dummy load
  run(&r, 13.6, 14.6, 101, 14.1, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK((r.flags & ANT_FLAT) && r.hint == ANT_HINT_NONE, "a dummy load: flat, no hint");
  CHECK(r.rating == 5, "but its SWR at the target is still rated: %u", r.rating);
  ant = (typeof(ant)){ 0, 0, 0, 0, 1 };
  run(&r, 13.6, 14.6, 101, 14.1, 14.0, 14.35, MEASURE_CAL_OK);
  CHECK((r.flags & ANT_VALID) && (r.flags & ANT_OPEN) && r.rating == 0 && r.hint == ANT_HINT_NONE,
        "nothing connected: open, no rating, no hint");
  CHECK(!(r.flags & ANT_BW_VALID), "and no bandwidth");
}

static void verdicts_by_calibration(void) {
  printf("no verdict without a calibration\n");
  antenna_result_t r;
  ant = (typeof(ant)){ 40, 12, 14.1e6, 0, 0 };
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_NONE);
  CHECK(r.cal == MEASURE_CAL_NONE && r.rating == 0 && r.hint == ANT_HINT_NONE, "uncalibrated: no rating, no hint");
  CHECK((r.flags & ANT_BW_VALID) && fabsf(r.swr_dip - 1.25f) < 0.01f, "the readings themselves are still there");
  run(&r, 13.6, 14.6, 101, 14.175, 14.0, 14.35, MEASURE_CAL_ROUGH);
  CHECK(r.cal == MEASURE_CAL_ROUGH && r.rating > 0 && r.hint == ANT_SHORTEN, "rough: rated and hinted (marked rough on the screen)");
}

// Settings' reference (T069): SWR against 75 ohm, from a reflection measured against 50 ohm
static void g50(double zr, double zi, float *re, float *im) {
  double nr = zr - 50, mr = zr + 50, d = mr * mr + zi * zi;
  *re = (float)((nr * mr + zi * zi) / d); *im = (float)((zi * mr - nr * zi) / d);
}
static void reference(void) {
  printf("the reference: SWR against 50 or 75 ohm\n");
  float re, im;
  g50(75, 0, &re, &im);
  CHECK(fabsf(antenna_swr(re, im, 50) - 1.5f) < 1e-4f && fabsf(antenna_swr(re, im, 0) - 1.5f) < 1e-4f,
        "75 ohm: 1.5 against 50 ohm (%.4f), and with z0 0 (%.4f)", antenna_swr(re, im, 50), antenna_swr(re, im, 0));
  CHECK(fabsf(antenna_swr(re, im, 75) - 1.0f) < 1e-3f, "75 ohm against 75 ohm: 1.0 (%.4f)", antenna_swr(re, im, 75));
  g50(50, 0, &re, &im);
  CHECK(fabsf(antenna_swr(re, im, 75) - 1.5f) < 1e-3f, "50 ohm against 75 ohm: 1.5 (%.4f)", antenna_swr(re, im, 75));
  g50(75, 40, &re, &im);                    // 75 + j40 against 75: |G| = 40 / |150 + j40|
  double g = 40.0 / sqrt(150.0 * 150 + 40 * 40), want = (1 + g) / (1 - g);
  CHECK(fabsf(antenna_swr(re, im, 75) - (float)want) < 1e-3f, "75 + j40 against 75 ohm: %.4f (%.4f)", want, antenna_swr(re, im, 75));
  CHECK(antenna_swr(1, 0, 75) >= ANT_SWR_OPEN, "an open: total reflection against 75 ohm too");

  // The analysis reads its sweep against the sweep's z0: a 75 ohm resistive load, flat
  ant.open = 0; ant.r = 75; ant.q = 0; ant.x = 0;
  antenna_result_t r50, r75;
  sw_lo = MHZ(14.0); sw_hi = MHZ(14.35); sw_n = 51;
  antenna_sweep_t s = sweep; s.points = 51;
  antenna_analyze(&s, MHZ(14.175), MHZ(14.0), MHZ(14.35), MEASURE_CAL_OK, &r50);
  s.z0 = 75;
  antenna_analyze(&s, MHZ(14.175), MHZ(14.0), MHZ(14.35), MEASURE_CAL_OK, &r75);
  CHECK(fabsf(r50.swr_target - 1.5f) < 1e-3f && fabsf(r75.swr_target - 1.0f) < 1e-3f,
        "a 75 ohm load: 1.5 against 50 ohm (%.3f), 1.0 against 75 ohm (%.3f)", r50.swr_target, r75.swr_target);
  CHECK(fabsf(r50.r_target - r75.r_target) < 1e-3f && fabsf(r50.x_target - r75.x_target) < 1e-3f,
        "the impedance does not depend on the reference (%.2f%+.2fj both)", r75.r_target, r75.x_target);
}

int main(void) {
  reference();
  no_match();
  dip_and_bandwidth();
  hint();
  edges_and_no_bandwidth();
  rating();
  flat_and_open();
  verdicts_by_calibration();
  printf("%d checks, %d failed\n%s\n", checks, fails, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
