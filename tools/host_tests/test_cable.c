/* GrimoireVNA: host test of the cable and coax analysis, firmware/analysis/cable.c (T083, part). GPL v3 or later. */
// FR-040, FR-041, Story 5 scenarios 1 and 2. The known answers come from a made-up transmission line,
// exact at every frequency: Gin = GL exp(-2 alpha l) exp(-j 2 beta l), beta = 2 pi f / (vf c), the
// loss in dB per 100 m rising as sqrt(f) (RG-58: about 4.6 dB per 100 m at 10 MHz), and for the
// Coax Test a lossless line of Z0 75 ohm: Zin open -j Z0 cot(bl), shorted j Z0 tan(bl).
//   - 10 m of RG-58, open and shorted: the length, open or shorted, the loss one way;
//   - 290 m with 201 points over 1-30 MHz: the phase turns too far between points: flagged;
//   - a 50 ohm load at the far end: flagged as loaded;
//   - Z0 from the 75 ohm line open and shorted, against 50 ohm;
//   - the velocity factor back from the delay and the real length.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "antenna.h"
#include "cable.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static struct { double len, vf, db100_10, z0; int end; } line;   // end: +1 open, -1 short, 0 matched (50 ohm)
static uint32_t sw_lo, sw_hi;
static int sw_n;

static freq_t t_freq(int i) {
  return sw_lo + (freq_t)(((uint64_t)(sw_hi - sw_lo) * (uint64_t)i + (uint64_t)(sw_n - 1) / 2) / (uint64_t)(sw_n - 1));
}
// The lossy line of `line`, against 50 ohm
static void t_s11(int i, float *re, float *im) {
  double f = t_freq(i), beta = 2 * M_PI * f / (line.vf * 299792458.0);
  double alpha = line.db100_10 * sqrt(f / 10e6) / 100.0 / 8.685889638;   // Np/m
  double gl = line.end, mag = gl * exp(-2 * alpha * line.len), ph = -2 * beta * line.len;
  *re = (float)(mag * cos(ph)); *im = (float)(mag * sin(ph));
}
// The lossless line of Z0 line.z0, open (end +1) or shorted (-1), against 50 ohm
static void t_s11_z0(int i, float *re, float *im) {
  double f = t_freq(i), bl = 2 * M_PI * f / (line.vf * 299792458.0) * line.len;
  double zi = line.end > 0 ? -line.z0 / tan(bl) : line.z0 * tan(bl);   // Zin = j zi
  double d = 50 * 50 + zi * zi;                                         // (j zi - 50) / (j zi + 50)
  *re = (float)((zi * zi - 2500) / d); *im = (float)(100 * zi / d);
}
static const antenna_sweep_t lossy = { 0, t_freq, t_s11, 0 }, ideal = { 0, t_freq, t_s11_z0, 0 };

static void sweep(double lo, double hi, int n) { sw_lo = (uint32_t)(lo * 1e6); sw_hi = (uint32_t)(hi * 1e6); sw_n = n; }

static void cable_check(void) {
  printf("cable check: 10 m of RG-58 (vf 0.66, 4.6 dB/100 m at 10 MHz), 1-30 MHz, 201 points\n");
  cable_result_t c;
  antenna_sweep_t s = lossy; s.points = 201;
  sweep(1, 30, 201);
  line.len = 10; line.vf = 0.66; line.db100_10 = 4.6; line.end = +1;
  cable_analyze(&s, 10000000, 30000000, &c);
  float len = cable_length_m(&c, 0.66f);
  CHECK((c.flags & CABLE_VALID) && !(c.flags & (CABLE_SHORT | CABLE_ALIAS | CABLE_LOADED)), "open: valid, not shorted, flags %02X", c.flags);
  CHECK(fabsf(len - 10.0f) < 0.05f, "length %.3f m (10)", len);
  CHECK(fabsf(c.loss_lo - 0.46f) < 0.02f, "loss at 10 MHz %.3f dB (0.46)", c.loss_lo);
  CHECK(fabsf(c.loss_hi - 0.46f * sqrtf(3)) < 0.03f, "loss at 30 MHz %.3f dB (%.3f, as sqrt f)", c.loss_hi, 0.46f * sqrtf(3));
  CHECK(fabsf(cable_length_m(&c, 0.85f) - 10.0f * 0.85f / 0.66f) < 0.07f, "read as LMR-400 (vf 0.85): %.3f m", cable_length_m(&c, 0.85f));
  CHECK(fabsf(cable_vf(&c, 10.0f) - 0.66f) < 0.003f, "the velocity factor from the real length: %.4f (0.66)", cable_vf(&c, 10.0f));

  line.end = -1;
  cable_analyze(&s, 10000000, 30000000, &c);
  CHECK((c.flags & CABLE_SHORT) && fabsf(cable_length_m(&c, 0.66f) - 10.0f) < 0.05f, "shorted: flagged, the same length (%.3f m)", cable_length_m(&c, 0.66f));

  line.end = +1; line.len = 100;
  cable_analyze(&s, 10000000, 30000000, &c);
  CHECK(!(c.flags & CABLE_ALIAS) && fabsf(cable_length_m(&c, 0.66f) - 100.0f) < 0.5f, "100 m: %.2f m", cable_length_m(&c, 0.66f));
  // About 290 m: the phase turns about 0.85 pi between points (145 kHz apart): flagged. (Past a whole
  // turn between points a longer line looks like a shorter one, and no check of the steps can
  // tell: the sweep must be finer. cable.h says so.)
  line.len = 290; line.db100_10 = 0;
  cable_analyze(&s, 10000000, 30000000, &c);
  CHECK(c.flags & CABLE_ALIAS, "290 m: the phase turns too far between points: flagged (length read %.1f m)", cable_length_m(&c, 0.66f));
  line.db100_10 = 4.6;

  line.len = 10; line.end = 0;
  cable_analyze(&s, 10000000, 30000000, &c);
  CHECK(c.flags & CABLE_LOADED, "a 50 ohm load at the far end: loaded");
}

// The open readings kept, as the Coax Test keeps them, then served back as a sweep
static float open_re[201], open_im[201];
static void s_open(int i, float *re, float *im) { *re = open_re[i]; *im = open_im[i]; }

static float z0_of(double z0) {
  line.z0 = z0;
  line.end = +1;
  for (int i = 0; i < 201; i++) t_s11_z0(i, &open_re[i], &open_im[i]);
  line.end = -1;                                        // then shorted, read live
  antenna_sweep_t os = { 201, t_freq, s_open, 0 }, sh = ideal;
  sh.points = 201;
  return cable_z0(&os, &sh);
}

static void coax_test(void) {
  printf("coax test: 7 m of line (vf 0.66), 1-30 MHz, 201 points, open then shorted\n");
  sweep(1, 30, 201);
  line.len = 7; line.vf = 0.66;
  float z = z0_of(75);
  CHECK(fabsf(z - 75.0f) < 0.5f, "a 75 ohm line: Z0 %.2f ohm", z);
  z = z0_of(50);
  CHECK(fabsf(z - 50.0f) < 0.5f, "a 50 ohm line: Z0 %.2f ohm", z);
  z = z0_of(93);
  CHECK(fabsf(z - 93.0f) < 0.7f, "a 93 ohm line (RG-62): Z0 %.2f ohm", z);
}

int main(void) {
  cable_check();
  coax_test();
  printf("%d checks, %d failed\n%s\n", checks, fails, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
