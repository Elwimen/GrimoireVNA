/* GrimoireVNA: host test of the stream, firmware/measure/stream.h (owner, 2027-01-02). GPL v3 or later. */
// On the made-up receiver (tools/sim/radio.h): a tone must come out where it is meant to, as strong as it is, at every
// rate; its other side, and what the halving folds in, far under it; what is under the LO the right way round; no seam
// from one millisecond to the next.
#include <stdio.h>
#include "../sim/radio.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static float got[2 * 96000]; static int n_got;
static void block(float *iq, int n) { for (int i = 0; i < 2 * n && n_got < 2 * 96000; i++) got[n_got++] = iq[i]; }
// The size of what turns at f Hz, in a window that lets little else in
static double at(double f, double rate) {
  double a = 0, b = 0, w = 0; int n = n_got / 2;
  for (int i = 20; i < n; i++) {
    double x = (i - 20 + 0.5) / (n - 20), g = 0.35875 - 0.48829 * cos(2 * M_PI * x) + 0.14128 * cos(4 * M_PI * x) - 0.01168 * cos(6 * M_PI * x), p = 2 * M_PI * f * i / rate;
    a += g * (got[2 * i] * cos(p) + got[2 * i + 1] * sin(p)); b += g * (got[2 * i + 1] * cos(p) - got[2 * i] * sin(p)); w += g;
  }
  return sqrt(a * a + b * b) / w;
}
static void run(uint32_t rate, double lo, double shift, double f) {
  memset(&radio, 0, sizeof radio); radio.sig[0].f = f; radio.sig[0].a = 3000; radio.n = 1;
  radio_tune((uint32_t)lo, 0); n_got = 0;
  CHECK(radio_stream(rate, (float)shift, block) == rate, "%u a second", rate); radio_run(100);
  CHECK(n_got == (int)(rate / 10) * 2, "%u a second: %d", rate, n_got / 2);
}
int main(void) {
  const double lo = 9988000;
  for (uint32_t rate = 96000; rate >= 6000; rate /= 2) {
    double worst = 0, other = 0;
    for (double d = -0.3; d <= 0.3; d += 0.1) for (int side = -1; side <= 1; side += 2) {
      double off = d * rate, sh = rate > 48000 ? 48000 : 30000;
      run(rate, lo, side * sh, lo + side * sh + off);
      double want = 3000 * radio_fall(sh + side * off), db = 20 * log10(at(off, rate) / want), im = 20 * log10(at(-off, rate) / want);
      if (fabs(db) > worst) worst = fabs(db);
      if (fabs(d) > 0.05 && im > other) other = im;
      if (fabs(d) > 0.05) CHECK(im < -36, "%u: %+.0f Hz: on the other side %.1f dB", rate, off, im);
    }
    double folded = -200;                      // strong ones beside what is listened to: what of them is left in the inner two thirds
    if (rate < 96000) for (double d = 0.68; d <= 1.3; d += 0.03) {
      run(rate, lo, 30000, lo + 30000 + d * rate);
      double in = d * rate - rate, db = 20 * log10(at(in, rate) / 3000);
      if (db > folded) folded = db;
    }
    printf("  %5u a second: levels within %.2f dB, folded in %.0f dB at most\n", rate, worst, rate < 96000 ? folded : 0);
    CHECK(worst < 0.35, "%u: level %.2f dB off", rate, worst); CHECK(rate == 96000 || folded < -37, "%u: folded in %.1f dB", rate, folded);
  }
  run(12000, lo, 12345.6, lo + 12345.6 + 100);   // no seam: the phase goes on
  double most = 0; for (int i = 30; i < n_got / 2; i++) { double a = atan2(got[2 * i + 1], got[2 * i]) - atan2(got[2 * i - 1], got[2 * i - 2]) - 2 * M_PI * 100 / 12000; a -= 2 * M_PI * rint(a / 2 / M_PI); if (fabs(a) > most) most = fabs(a); }
  printf("  from one value to the next: %.4f of a turn off at most\n", most / 2 / M_PI); CHECK(most < 0.02, "a seam: %.3f", most);
  CHECK(!radio_stream(44100, 12000, block) && !radio_stream(3000, 12000, block), "other rates: no");
  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
