/* GrimoireVNA: host test of Modulation, modules/modmeter.c (owner, 2026-12-30). GPL v3 or later. */
// On the made-up receiver (tools/sim/radio.h), whose samples go through the firmware's own demodulator
// (firmware/measure/demod.h): FM and AM of known size and rate, sine and square, must read right; a plain
// carrier must show none; FIND must get to the signal from either side of the LO.
#include <stdio.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/modmeter.c"
#include "../sim/radio.h"
#define NO_GAIN 11.8                           // dBm that fills the codec without gain, which radio.h counts from

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static uint32_t r_lo = 1000000, r_hi = 60000000;
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { CHECK(!lo || port == 2, "port"); radio.gain = gain; return radio_tune(lo, uhz); }
static void t_range(uint32_t *lo, uint32_t *hi) { *lo = r_lo; *hi = r_hi; }
static void t_none(void) {}
static void t_tick(uint32_t ms) { (void)ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, v); }
static int32_t t_ppb(const int32_t *set) { (void)set; return 0; }
static float t_room[800]; static float *t_buf(void) { return t_room; }
static uint32_t t_ms(void) { return (uint32_t)(radio.at * 1000); }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .range = t_range, .redraw = t_none, .set_tick = t_tick,
                                .fmt_uint = t_uint, .fmt_fixed = t_fixed, .rx = t_rx, .rx_samples = radio_samples, .rx_iq = radio_iq, .clock_ppb = t_ppb, .ms = t_ms,
                                .rx_buffer = t_buf, .rx_demod = radio_demod };

static void on_air(double f, double a) { memset(&radio, 0, sizeof radio); radio.noise = 2; radio.sig[0].f = f; radio.sig[0].a = a; radio.n = 1; }
static int settle_(void) { int k = 0; for (; k < 60 && !(state == S_RUN && any && !hunting); k++) tick(); tick(); return k; }
static void show(const char *what, int n) {
  gv_view_t v; memset(&v, 0, sizeof v); build(&v);
  printf("  %-30s %2d captures: %s %s | %s | %s | %s %s | %s | %s\n", what, n, v.big_label ? v.big_label : v.note, v.big_value ? v.big_value : "", rv[0], rv[1], v.rows[2].label ? v.rows[2].label : "", rv[2], rv[3], yl);
}

int main(void) {
  CHECK(modmeter_header_init(&t_api) != 0, "starts");
  srand(1);
  printf("FM\n");
  static const struct { double dev, rate; } f[] = { { 10e3, 1 }, { 10e3, 1000 }, { 75e2, 400 }, { 2500, 3000 }, { 5000, 67 }, { 100, 10 }, { 25e3, 5000 }, { 30e3, 0.8 }, { 3000, 12000 }, { 50, 440 }, { 1000, 150 }, { 5000, 20 } };
  for (unsigned i = 0; i < sizeof f / sizeof f[0]; i++) {
    on_air(18e6, 700); radio.fm_dev = f[i].dev; radio.fm_rate = f[i].rate; run(18000000);
    int n = settle_(); char w[40]; sprintf(w, "%.0f Hz at %.1f Hz", f[i].dev, f[i].rate); show(w, n);
    CHECK(any && !is_am && fabs(fm.size - f[i].dev) < 0.02 * f[i].dev + 3 && fabs(fm.rate - f[i].rate) < 0.004 * f[i].rate, "%s: %.1f at %.3f", w, fm.size, fm.rate);
    CHECK(fm.off < 0.12, "%s: a sine, %.3f off", w, fm.off);
    CHECK(fabs(centre + f_now - 18e6) < 0.02 * f[i].dev + 5, "%s: carrier off by %.1f", w, centre + f_now - 18e6);
    CHECK(!am.ok || am.size < 0.04 + (f[i].dev > 2e4 ? 0.04 : 0), "%s: AM of %.1f %% that is not there", w, 100 * am.size);
  }
  printf("AM\n");
  static const struct { double m, rate; } a[] = { { 0.5, 1000 }, { 1, 1000 }, { 0.3, 400 }, { 0.8, 2 }, { 0.1, 50 }, { 0.02, 1000 }, { 0.5, 10000 }, { 0.95, 100 } };
  for (unsigned i = 0; i < sizeof a / sizeof a[0]; i++) {
    on_air(7.1e6, 700); radio.am = a[i].m; radio.am_rate = a[i].rate; run(7100000);
    int n = settle_(); char w[40]; sprintf(w, "%.0f %% at %.1f Hz", 100 * a[i].m, a[i].rate); show(w, n);
    CHECK(any && is_am && fabs(am.size - a[i].m) < 0.03 * a[i].m + 0.002 && fabs(am.rate - a[i].rate) < 0.004 * a[i].rate, "%s: %.3f at %.2f", w, am.size, am.rate);
    CHECK(fabs(centre + f_now - 7.1e6) < 8, "%s: carrier off by %.1f", w, centre + f_now - 7.1e6);
  }
  printf("others\n");
  { on_air(18e6, 700); radio.fm_dev = 3000; radio.fm_rate = 100; radio.square = 1; run(18000000); int n = settle_(); show("FSK, 3000 Hz at 100 Hz", n);
    CHECK(any && !is_am && fm.off > 0.15 && fabs(size_of(&fm) - 3000) < 200 && fabs(fm.rate - 100) < 1, "FSK: %.0f at %.1f", size_of(&fm), fm.rate); }
  { on_air(18e6, 700); run(18000000); for (int i = 0; i < 24; i++) { tick(); CHECK(!any, "a plain carrier: nothing (%d: %s %.4f at %.1f)", i, is_am ? "AM" : "FM", is_am ? am.size : fm.size, is_am ? am.rate : fm.rate); any = 0; } show("a plain carrier", 24);
    CHECK(fabs(centre + f_now - 18e6) < 5, "its frequency: %.1f off", centre + f_now - 18e6); CHECK(fabs(level - (20 * log10(700 / 32768.) + NO_GAIN)) < 0.5, "its level %.1f", level); }
  { on_air(18e6, 700); radio.fm_dev = 5000; radio.fm_rate = 1000; run(18000000); settle_(); radio.fm_dev = 0; radio.am = 0.5; radio.am_rate = 30; int n = settle_(); n += settle_(); tick(); n += settle_(); show("FM, then AM instead", n); CHECK(any && is_am && fabs(am.size - 0.5) < 0.02, "changes over"); }
  for (int k = 0; k < 3; k++) {                // strong: the gain goes off, and comes back
    on_air(7.1e6, k == 1 ? 700 : 12000); radio.am = 1; radio.am_rate = 1000; if (!k) run(7100000); else { tick(); tick(); tick(); }
    int n = settle_(); show(k == 1 ? "AM, weaker again" : "AM of 100 %, strong", n);
    CHECK(any && is_am && fabs(am.size - 1) < 0.03 && am.off < 0.05 && gain == (k == 1 ? RX_GAIN : 0), "strong AM: %.3f, gain %d", am.size, gain);
    CHECK(fabs(level - (20 * log10(radio.sig[0].a / 32768) + NO_GAIN)) < 0.5, "its level %.1f", level);
  }
  { on_air(18e6, 0); run(18000000); tick(); tick(); CHECK(weak && !any, "nothing there: too weak"); }
  printf("FIND\n");
  static const double at[] = { 18e6, 1.2e6, 55.555e6, 7.0305e6, 10.0421e6, 200e3 };
  for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) {
    on_air(at[i], 700); radio.fm_dev = 3000; radio.fm_rate = 1000; r_lo = 100000; r_hi = 60000000; find();
    int k = 0; for (; k < 400 && state != S_RUN; k++) tick();
    settle_(); CHECK(state == S_RUN && fabs(centre + f_now - at[i]) < 60 && any && fabs(fm.size - 3000) < 60, "FIND %.4f MHz: %.4f, %.0f", at[i] / 1e6, (centre + f_now) / 1e6, fm.size);
  }
  for (int i = 0; i < 40; i++) { double g = 20e6 + i * 3511.; on_air(g, 700); r_lo = 19800000; r_hi = 20400000; find(); for (int k = 0; k < 100 && !(state == S_RUN && found); k++) tick(); CHECK(state == S_RUN && fabs(centre + f_now - g) < 60, "FIND %.4f: %.4f", g / 1e6, (centre + f_now) / 1e6); }
  { on_air(433.92e6, 700); radio.fm_dev = 20e3; radio.fm_rate = 500; r_lo = 430000000; r_hi = 440000000; find(); for (int k = 0; k < 400 && state != S_RUN; k++) tick(); int n = settle_(); show("70 cm, 20 kHz at 500 Hz", n); CHECK(any && fabs(fm.size - 20e3) < 500 && fabs(centre + f_now - 433.92e6) < 300, "70 cm: %.0f", fm.size); }
  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
