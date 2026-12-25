/* GrimoireVNA: host test of Crystal, modules/crystal.c (T106). GPL v3 or later. */
// Story 7 scenario 3: made-up crystals (Rm, Lm and fs in series, C0 across), exact in double precision, as
// the unit would read them: rounded to its floats, whole hertz, noise, a wrong port impedance. What
// the module says must be what they are made of, within what each allows.
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/crystal.c"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static double x_r, x_l, x_fs, x_c0, noise, r_ports = 50;
static int there = 1, cal = 15, covered = 1;
static uint32_t t_lo, t_hi; static int t_n, sweeps;
static int t_sweep(uint32_t lo, uint32_t hi, uint16_t n) { CHECK(lo < hi && lo > 0, "sweep %u..%u", lo, hi); t_lo = lo; t_hi = hi; t_n = n; sweeps++; return covered ? n : 0; }
static uint32_t t_freq(int i) { return t_lo + (uint32_t)((uint64_t)(t_hi - t_lo) * (unsigned)i / (unsigned)(t_n - 1)); }
static double rnd(void) { return 2.0 * rand() / RAND_MAX - 1; }
static void t_s21(int i, float *re, float *im) {
  double w = 2 * M_PI * t_freq(i), ws = 2 * M_PI * x_fs;
  double complex zm = x_r + I * x_l * (w - ws * ws / w), y = there ? 1 / zm + I * w * x_c0 : 1e-7;
  double complex s = 2 * r_ports / (2 * r_ports + 1 / y) + noise * (rnd() + I * rnd());
  *re = (float)creal(s); *im = (float)cimag(s);
}
static int t_steps(void) { return cal; }
static void t_redraw(void) {}
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, v); }
static int t_bands(int g, int k, uint32_t *lo, uint32_t *hi, const char **n) { (void)g; (void)k; (void)lo; (void)hi; (void)n; return 0; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .sweep = t_sweep, .s21 = t_s21, .freq = t_freq, .cal_steps = t_steps, .redraw = t_redraw,
                                .fmt_uint = t_uint, .fmt_fixed = t_fixed, .bands = t_bands, .view_size = sizeof(gv_view_t) };

static double off(double a, double b) { return fabs(a / b - 1) * 100; }
static void crystal(const char *what, double printed_khz, double f, double r, double l, double c, double tol) {
  x_fs = f; x_r = r; x_l = l; x_c0 = c; khz = (uint32_t)printed_khz; sweeps = 0;
  measure();
  double w = 2 * M_PI * f, m = 1 / (w * w * l), p = f * sqrt(1 + m / c), qq = w * l / r;
  CHECK(state == S_DONE, "%s: state %d", what, state);
  if (state != S_DONE) return;
  printf("  %-28s fs %+.1f Hz, fp %+.1f Hz, Rm %.2f %%, Lm %.2f %%, Cm %.2f %%, C0 %.2f %%, Q %.2f %%, %d sweeps\n", what,
         fs - f, fp - p, off(rm, r), off(lm, l), off(cm, m), off(c0, c), off(q, qq), sweeps);
  double width = (100 + r) / (2 * M_PI * l);      // the resonance as wide as the ports make it
  CHECK(fabs(fs - f) < 1 + width * tol / 200, "%s: fs %u, is %.1f", what, fs, f);
  CHECK(noise > 0 || r_ports != 50 || fabs(fp - p) < 4, "%s: fp %u, is %.1f, with nothing in the way", what, fp, p);
  CHECK(fabs(fp - p) < 2 + width * tol / 200 + (p - f) * tol / 50, "%s: fp %u, is %.1f", what, fp, p);
  CHECK(off(lm, l) < tol && off(cm, m) < tol && off(c0, c) < tol, "%s: Lm %g, Cm %g, C0 %g", what, lm, cm, c0);
  CHECK(fabs(rm - r) < tol / 100 * (r + 10), "%s: Rm %g, is %g", what, rm, r);
}

int main(void) {
  CHECK(crystal_header_init(&t_api) != 0, "starts");
  printf("exact readings\n");
  crystal("10 MHz",               10000, 9.99712e6, 8, 12e-3, 4.2e-12, 1);
  crystal("4 MHz",                4000, 3.99815e6, 30, 120e-3, 4e-12, 1);
  crystal("14.31818 MHz",         14318, 14.31412e6, 12, 6.5e-3, 5e-12, 1);
  crystal("27 MHz",               27000, 26.9907e6, 15, 2.1e-3, 5.5e-12, 1);
  crystal("48 MHz",               48000, 47.9802e6, 25, 1.4e-3, 3e-12, 1.5);
  crystal("1.8432 MHz",           1843, 1.84287e6, 250, 0.6, 3.5e-12, 1.5);
  crystal("a tired one, 180 ohm", 10000, 9.9969e6, 180, 25e-3, 3e-12, 1);
  crystal("8 MHz printed 0.8 % off", 8064, 8.0002e6, 10, 18e-3, 4e-12, 1);
  printf("noise of 0.003 on S21\n");
  srand(1); noise = 0.003;
  for (int k = 0; k < 20; k++) crystal("10 MHz", 10000, 9.99712e6 + 37 * k, 8 + k, 12e-3 + 1e-3 * k, 4.2e-12, 6);
  crystal("4 MHz", 4000, 3.99815e6, 30, 120e-3, 4e-12, 10);
  noise = 0;
  printf("ports of 52 ohm\n");
  r_ports = 52; crystal("10 MHz", 10000, 9.99712e6, 8, 12e-3, 4.2e-12, 30); r_ports = 50;

  printf("nothing to measure\n");
  khz = 10000; x_fs = 11e6; measure(); CHECK(state == S_NOTHING, "a crystal 10 %% off is not found: %d", state);
  there = 0; measure(); CHECK(state == S_NOTHING, "no crystal: %d", state);
  srand(2); noise = 0.003; measure(); CHECK(state == S_NOTHING, "no crystal, noise: %d", state); noise = 0;
  x_r = 0; there = 1; x_l = 1e-12; x_c0 = 1e-6; measure(); CHECK(state == S_NOTHING, "a wire: %d", state);
  cal = 7; measure(); CHECK(state == S_NOTHRU, "no THRU: %d", state); cal = 15;
  covered = 0; measure(); CHECK(state == S_NOCAL, "no calibration: %d", state); covered = 1;

  printf("what is shown\n");
  crystal("10 MHz", 10000, 9.99712e6, 8, 12e-3, 4.2e-12, 1);
  gv_view_t v; memset(&v, 0, sizeof v); build(&v);
  CHECK(!strcmp(v.rows[0].value, "9.997120 MHz") && v.n_circuit == 4 && !strcmp(v.circuit[1].value, "12.0 mH") && !strcmp(v.circuit[2].value, "21.1 fF") &&
        !strcmp(v.circuit[3].value, "4.20 pF") && !strcmp(v.circuit[0].value, "8.00 " GV_OHM), "%s, %s, %s, %s, %s", v.rows[0].value, v.circuit[0].value, v.circuit[1].value, v.circuit[2].value, v.circuit[3].value);
  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
