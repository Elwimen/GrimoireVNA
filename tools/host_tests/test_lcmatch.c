/* GrimoireVNA: host test of LC Match, modules/lcmatch.c (T105). GPL v3 or later. */
// Story 7 scenario 2: every L-network that matches a load, with standard parts. Each network's parts
// (coils in nH, capacitors in pF, as shown) are put in front of the load again in double precision and
// must give the reference; how many there are must be what the theory says; the standard parts must be
// E12 values with the SWR said, and no pair of neighbouring E12 values may be better.
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define GV_MOD_HOST
#include "../../modules/lcmatch.c"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (fails++ < 20) { printf("  FAIL " __VA_ARGS__); printf("\n"); } } } while (0)

static double complex load;                    // ohms
static float ref = 50;
static int covered = 1;
static int t_sweep(uint32_t lo, uint32_t hi, uint16_t n) { CHECK(lo < hi && lo >= F_MIN && hi <= F_MAX, "sweep %u..%u", lo, hi); return covered ? n : 0; }
static void t_s11(int i, float *re, float *im) { (void)i; double complex g = (load - 50) / (load + 50); *re = (float)creal(g); *im = (float)cimag(g); }
static float t_z(void) { return ref; }
static void t_redraw(void) {}
static int t_band(uint32_t *lo, uint32_t *hi, const char **name) { (void)name; *lo = 14000000; *hi = 14350000; return 1; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .sweep = t_sweep, .s11 = t_s11, .z_ref = t_z, .redraw = t_redraw, .band = t_band, .view_size = sizeof(gv_view_t) };

// |gamma| at the radio with these parts (nH, pF; 0: none), against the reference
static double seen(const net_t *t, double s, double p) {
  double w = 2 * M_PI * f;
  double complex zs = s > 0 ? is_coil(t->xs, 0) ? I * w * s * 1e-9 : 1 / (I * w * s * 1e-12) : 0;
  double complex yp = p > 0 ? is_coil(t->bp, 1) ? 1 / (I * w * p * 1e-9) : I * w * p * 1e-12 : 0;
  double complex z = t->at_load ? 1 / (1 / load + yp) + zs : 1 / (1 / (load + zs) + yp);
  return cabs((z - ref) / (z + ref));
}
static int on_e12(double v) {
  static const int e[] = { 10, 12, 15, 18, 22, 27, 33, 39, 47, 56, 68, 82 };
  double m = v / pow(10, floor(log10(v) + 1e-6)) * 10;
  for (int i = 0; i < 12; i++) if (fabs(m - e[i]) < 1e-3) return 1;
  return 0;
}

static void one(double re, double im, uint32_t hz) {
  load = re + I * im; f = hz;
  measure();
  double g = cabs((load - ref) / (load + ref));
  if (g > 0.979 || g < 0.05) return;           // the ends have their own checks
  CHECK(state == S_DONE, "%g%+gj at %u: state %d", re, im, hz, state);
  double r_ = re / ref, y = creal(1 / load) * ref;
  int want = (r_ <= 1 ? 2 : 0) + (y <= 1 ? 2 : 0);
  int edge = fabs(r_ - 1) < 0.02 || fabs(y - 1) < 0.02, left_out = 0;   // near one part alone
  for (int i = 0; i < n_net; i++) {
    const net_t *t = &net[i];
    double s = t->xs != 0 ? value(t->xs, 0) : 0, p = t->bp != 0 ? value(t->bp, 1) : 0, e = seen(t, s, p);
    int one_part = s == 0 || p == 0;
    left_out |= one_part;
    CHECK(e < (one_part ? 0.012 : 0.002), "%g%+gj at %u, network %d: |gamma| %g", re, im, hz, i, e);
    std_t b = standard(t);
    CHECK((s == 0 || on_e12(b.s)) && (p == 0 || on_e12(b.p)), "%g and %g are not E12", b.s, b.p);
    CHECK(fabs(seen(t, b.s, b.p) - b.g) < 0.003, "%g%+gj, standard parts: said %g, is %g", re, im, b.g, seen(t, b.s, b.p));
    float ns[2] = { 0, 0 }, np[2] = { 0, 0 };
    if (s > 0) e12((float)s, ns);
    if (p > 0) e12((float)p, np);
    CHECK((s == 0 || (ns[0] <= s * 1.00001 && ns[1] >= s * 0.99999)) && (p == 0 || (np[0] <= p * 1.00001 && np[1] >= p * 0.99999)), "E12 neighbours of %g, %g", s, p);
    for (int k = 0; k < 4; k++) CHECK(seen(t, ns[k & 1], np[k >> 1]) > b.g - 0.003, "a better standard pair");
    for (int j = 0; j < i; j++) CHECK(fabsf(net[j].xs - t->xs) > 1e-4f || fabsf(net[j].bp - t->bp) > 1e-4f, "%g%+gj: network %d twice", re, im, i);
  }
  if (left_out || edge) CHECK(n_net >= 1 && n_net <= want + 2, "%g%+gj: %d networks near an edge", re, im, n_net);
  else CHECK(n_net == want, "%g%+gj: %d networks, not %d", re, im, n_net, want);
}

int main(void) {
  api = &t_api;
  CHECK(lcmatch_header_init(&t_api) != 0 && f == 14175000, "opens on the middle of the band: %u", f);

  // A known one, by hand: 25 ohm at 14.2 MHz. Q = 1: 25 ohm in series and 50 ohm to ground
  load = 25; f = 14200000; measure();
  CHECK(n_net == 2, "25 ohm: two networks, %d", n_net);
  CHECK(!net[0].at_load && fabsf(value(net[0].xs, 0) - 280.2f) < 0.5f && fabsf(value(net[0].bp, 1) - 224.2f) < 0.5f && is_coil(net[0].xs, 0) && !is_coil(net[0].bp, 1),
        "25 ohm: 224 pF to ground at the radio, 280 nH in series: %g, %g", value(net[0].bp, 1), value(net[0].xs, 0));
  // 100 ohm: the part to ground at the antenna, Q = 1
  load = 100; measure();
  CHECK(n_net == 2 && net[0].at_load && fabsf(value(net[0].xs, 0) - 560.4f) < 1 && fabsf(value(net[0].bp, 1) - 112.1f) < 0.5f, "100 ohm: 560 nH in series, 112 pF to ground at the antenna");
  // 50 + j50: one capacitor alone does it, among others
  load = 50 + 50 * I; measure();
  int alone = 0;
  for (int i = 0; i < n_net; i++) alone += net[i].bp == 0 && !is_coil(net[i].xs, 0) && fabsf(value(net[i].xs, 0) - 224.2f) < 1;
  CHECK(alone == 1, "50 + j50: 224 pF alone in series, once (%d)", alone);

  // Loads all over the chart, three frequencies, both references
  srand(1);
  for (int k = 0; k < 60000; k++) {
    static const uint32_t fs[] = { 100000, 1840000, 14200000, 145000000, 900000000 };
    ref = k & 1 ? 75 : 50;
    double m = 0.975 * sqrt(rand() / (double)RAND_MAX), a = 2 * M_PI * rand() / RAND_MAX;
    double complex g = m * cexp(I * a), z = ref * (1 + g) / (1 - g);
    one(creal(z), cimag(z), fs[k % 5]);
  }
  ref = 50;
  for (double q = 0.2; q < 2500; q *= 1.07) { one(q, 0, 7100000); one(50, q, 7100000); one(50, -q, 7100000);
    double complex z = 1 / (1 / 50.0 + I / q); one(creal(z), cimag(z), 7100000); }

  // Not to be matched, matched already, not calibrated
  f = 7100000;
  load = 1e7;       measure(); CHECK(state == S_BAD && !n_net, "open");
  load = 0.001;     measure(); CHECK(state == S_BAD && !n_net, "short");
  load = -100 * I;  measure(); CHECK(state == S_BAD && !n_net, "a capacitor");
  load = -1 + 30*I; measure(); CHECK(state == S_BAD && !n_net, "R read under 0");
  load = 51;        measure(); CHECK(state == S_MATCHED && !n_net, "51 ohm: matched");
  covered = 0;      measure(); CHECK(state == S_NOCAL && !n_net, "no calibration");
  covered = 1; load = 25; f = F_MIN; measure(); CHECK(state == S_DONE, "lowest frequency");
  f = F_MAX; measure(); CHECK(state == S_DONE, "highest frequency");

  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
