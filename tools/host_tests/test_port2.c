/* GrimoireVNA: host test of the PORT 2 analysis, firmware/analysis/port2.c (T083, part). GPL v3 or later. */
// FR-042, Story 5 scenarios 3 and 4, on made-up transmissions exact at every frequency:
//   - a 3rd order Butterworth low-pass at 7.3 MHz (|H|^2 = 1 / (1 + (f/fc)^6), 0.5 dB through):
//     LOW, the 3 dB point, the loss at the 2nd and 3rd harmonics of 7.1 MHz;
//   - the same as a high-pass, and a band-pass (both): HIGH, BAND and their edges;
//   - a notch (a 30 dB dip at 14.2 MHz): NOTCH and its edges;
//   - a 6 dB attenuator: FLAT; nothing connected (-60 dB): NOSIG;
//   - a closer sweep measured down from the first sweep's least loss (ref);
//   - chokes of 300, 3000 and 10000 ohm: their |Z| back from S21 = 100 / (100 + Z), and 30 dB at
//     about 3 k ohm.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "port2.h"
#include "port2.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

enum { F_LOW, F_HIGH, F_BAND, F_NOTCH, F_ATT, F_NONE, F_TILT, F_TWO };
static double tilt;                       // dB lost from the sweep's one end to the other
static struct { int kind; double fc, fc2, through_db; } flt;
static uint32_t sw_lo, sw_hi;
static int sw_n;

static freq_t t_freq(int i) {
  return sw_lo + (freq_t)(((uint64_t)(sw_hi - sw_lo) * (uint64_t)i + (uint64_t)(sw_n - 1) / 2) / (uint64_t)(sw_n - 1));
}
static double lp2(double f, double fc) { return 1.0 / (1.0 + pow(f / fc, 6)); }   // |H|^2, 3rd order
static double h2(double f) {
  switch (flt.kind) {
    case F_LOW:   return lp2(f, flt.fc);
    case F_HIGH:  return lp2(flt.fc, f);
    case F_BAND:  return lp2(flt.fc, f) * lp2(f, flt.fc2);
    case F_NOTCH: { double x = (f - flt.fc) / flt.fc2; return 1.0 - 0.999 / (1.0 + x * x); }   // 30 dB deep
    case F_TILT:  { double x = (f - flt.fc) / flt.fc2, t = (f - sw_lo) / (double)(sw_hi - sw_lo);   // a notch, more loss up the range
                    return (1.0 - 0.999 / (1.0 + x * x)) * pow(10, -tilt * t / 10); }
    case F_TWO:   return lp2(5e6, f) * lp2(f, 7e6) + lp2(14e6, f) * lp2(f, 18e6);                // two passbands
    case F_ATT:   return 0.25;                                                                  // 6 dB
    default:      return 1e-6;                                                                  // -60 dB
  }
}
static void t_s21(int i, float *re, float *im) {
  double a = sqrt(h2(t_freq(i))) * pow(10, -flt.through_db / 20);
  *re = (float)a; *im = 0;
}
static const port2_sweep_t sweep = { 0, t_freq, t_s21 };
static void run(port2_filter_t *r, double lo, double hi, float ref) {
  sw_lo = (uint32_t)(lo * 1e6); sw_hi = (uint32_t)(hi * 1e6); sw_n = 201;
  port2_sweep_t s = sweep; s.points = 201;
  port2_filter(&s, ref, r);
}
static double db_exact(double f) { return 10 * log10(h2(f)) - flt.through_db; }
static float mhz(freq_t f) { return f / 1e6f; }

static void filters(void) {
  port2_filter_t r;
  printf("filters: 3rd order Butterworth, 0.5 dB through\n");
  flt.kind = F_LOW; flt.fc = 7.3e6; flt.through_db = 0.5;
  run(&r, 2.4, 22.2, -200);                                     // a third of 7.1 MHz to three times it
  CHECK(r.type == PORT2_LOW, "a 7.3 MHz low-pass: LOW (type %d)", r.type);
  CHECK(fabsf(mhz(r.f_hi) - 7.3f) < 0.06f, "its 3 dB point %.3f MHz (7.3)", mhz(r.f_hi));
  CHECK(fabsf(r.peak_db + 0.5f) < 0.02f, "the loss through %.2f dB (0.5)", -r.peak_db);
  port2_sweep_t s = sweep; s.points = 201;
  float h2nd = port2_db_at(&s, 14200000), h3rd = port2_db_at(&s, 21300000);
  CHECK(fabsf(h2nd - (float)db_exact(14.2e6)) < 0.3f && fabsf(h3rd - (float)db_exact(21.3e6)) < 0.3f,
        "the 2nd and 3rd harmonics of 7.1 MHz: %.1f and %.1f dB (%.1f, %.1f)", h2nd, h3rd, db_exact(14.2e6), db_exact(21.3e6));

  flt.kind = F_HIGH; flt.fc = 7.0e6;
  run(&r, 2.4, 22.2, -200);
  CHECK(r.type == PORT2_HIGH && fabsf(mhz(r.f_lo) - 7.0f) < 0.06f, "a 7 MHz high-pass: HIGH, 3 dB at %.3f MHz", mhz(r.f_lo));

  flt.kind = F_BAND; flt.fc = 6.0e6; flt.fc2 = 9.0e6;
  run(&r, 2.4, 22.2, -200);
  CHECK(r.type == PORT2_BAND, "a 6-9 MHz band-pass: BAND (type %d)", r.type);
  {                                          // the exact edges: 3 dB under the model's own peak, by bisection
    double pk = -1e9, fp = 0;
    for (double f = 2.4e6; f <= 22.2e6; f += 1e3) if (db_exact(f) > pk) { pk = db_exact(f); fp = f; }
    double a = 2.4e6, b = fp, c = fp, d = 22.2e6;
    for (int k = 0; k < 60; k++) { double m = (a + b) / 2; if (db_exact(m) < pk - 3) a = m; else b = m; }
    for (int k = 0; k < 60; k++) { double m = (c + d) / 2; if (db_exact(m) < pk - 3) d = m; else c = m; }
    CHECK(fabsf(mhz(r.f_lo) - (float)(a / 1e6)) < 0.05f && fabsf(mhz(r.f_hi) - (float)(d / 1e6)) < 0.08f,
          "its edges %.3f and %.3f MHz (%.3f, %.3f: 3 dB under its %.1f dB peak; the two skirts overlap)",
          mhz(r.f_lo), mhz(r.f_hi), a / 1e6, d / 1e6, pk);
  }

  flt.kind = F_NOTCH; flt.fc = 14.2e6; flt.fc2 = 0.05e6;
  run(&r, 13.8, 14.6, -200);
  CHECK(r.type == PORT2_NOTCH && fabsf(mhz(r.f_notch) - 14.2f) < 0.01f && r.notch_db < -25,
        "a notch at 14.2 MHz: NOTCH at %.3f MHz, %.1f dB", mhz(r.f_notch), r.notch_db);
  CHECK(mhz(r.f_lo) < 14.2f && mhz(r.f_hi) > 14.2f, "its edges either side: %.3f, %.3f MHz", mhz(r.f_lo), mhz(r.f_hi));

  // With a loss of its own, falling off to one side: still a notch, not a low- or a high-pass
  for (int k = 0; k < 2; k++) {
    flt.kind = F_TILT; tilt = k ? -5 : 5;
    run(&r, 13.8, 14.6, -200);
    CHECK(r.type == PORT2_NOTCH && fabsf(mhz(r.f_notch) - 14.2f) < 0.01f, "tilted by %.0f dB: NOTCH at %.3f MHz (type %d)", tilt, mhz(r.f_notch), r.type);
    CHECK(mhz(r.f_lo) > 13.9f && mhz(r.f_lo) < 14.2f && mhz(r.f_hi) > 14.2f && mhz(r.f_hi) < 14.5f, "its edges: %.3f, %.3f MHz", mhz(r.f_lo), mhz(r.f_hi));
  }
  flt.kind = F_TWO;
  run(&r, 2.4, 40, -200);
  CHECK(r.type == PORT2_BAND, "two passbands with a gap: not a notch (type %d)", r.type);

  flt.kind = F_ATT; flt.through_db = 0;
  run(&r, 1, 30, -200);
  CHECK(r.type == PORT2_FLAT && fabsf(r.peak_db + 6.02f) < 0.05f, "a 6 dB attenuator: FLAT, %.2f dB", r.peak_db);
  flt.kind = F_NONE;
  run(&r, 1, 30, -200);
  CHECK(r.type == PORT2_NOSIG, "nothing between the ports: NOSIG");

  // A closer sweep of the low-pass's edge, from the first sweep's least loss
  flt.kind = F_LOW; flt.fc = 7.3e6; flt.through_db = 0.5;
  run(&r, 6.5, 8.0, -0.5f);
  CHECK(fabsf(mhz(r.f_hi) - 7.3f) < 0.01f, "a closer sweep from the same reference: 3 dB at %.4f MHz", mhz(r.f_hi));
}

static void chokes(void) {
  printf("chokes: S21 = 100 / (100 + Z)\n");
  static const float zs[] = { 300, 3000, 10000 };
  for (int k = 0; k < 3; k++) {
    float z = zs[k], re = 100.0f / (100.0f + z);
    CHECK(fabsf(port2_choke_z(re, 0) - z) < z * 0.001f, "%.0f ohm resistive: %.1f ohm back", z, port2_choke_z(re, 0));
  }
  // 3 k ohm reactive: S21 = 100 / (100 + j3000)
  float d = 100.0f * 100.0f + 3000.0f * 3000.0f, re = 100.0f * 100.0f / d, im = -100.0f * 3000.0f / d;
  CHECK(fabsf(port2_choke_z(re, im) - 3000.0f) < 3.0f, "j3000 ohm: |Z| %.1f", port2_choke_z(re, im));
  float db30 = 10 * log10f(re * re + im * im);
  CHECK(fabsf(db30 + 29.5f) < 0.6f, "3 k ohm is about 30 dB down (%.1f dB)", db30);
}

int main(void) {
  filters();
  chokes();
  printf("%d checks, %d failed\n%s\n", checks, fails, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
