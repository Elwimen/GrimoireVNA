/* GrimoireVNA: host test of Nav, modules/nav.c (owner, 2027-01-02). GPL v3 or later. */
// Signals as ICAO Annex 10 describes them, made for the test, on the made-up receiver (tools/sim/radio.h): the bearing
// all around, weak ones, and the two tones of an ILS; noise and a plain carrier must give nothing.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/nav.c"
#include "../sim/radio.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { CHECK(!lo || port == 2, "port"); radio.gain = gain; return radio_tune(lo, uhz); }
static void t_tick(uint32_t ms) { (void)ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static int t_open(const char *a, int p) { (void)a; (void)p; return -1; }
static int t_read(const char *a, uint32_t o, void *d, uint32_t n) { (void)a; (void)o; (void)d; (void)n; return -1; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .fmt_fixed = t_fixed, .clock_ppb = t_ppb, .rx = t_rx, .rx_stream = radio_stream, .file_open = t_open, .file_read = t_read };
#define AR 96000
static float turn_[AR * 7], size_[AR * 7]; static const int na = AR * 7;
// The variable 30 Hz is behind the reference by the bearing; voice and the 1020 Hz ident with it
static void vor(double radial, double depth) { double t0 = rand() / (double)RAND_MAX; for (int i = 0; i < na; i++) { double t = i / (double)AR + t0, w = 2 * M_PI * 30 * t; turn_[i] = 0;
  size_[i] = (float)((1 + depth * cos(w - radial * M_PI / 180) + 0.3 * cos(2 * M_PI * 9960 * t + 16 * sin(w)) + 0.1 * cos(2 * M_PI * 1020 * t)) / 1.8); } }
static void ils(double a, double b) { for (int i = 0; i < na; i++) { double t = i / (double)AR + 0.123; turn_[i] = 0; size_[i] = (float)((1 + a * sin(2 * M_PI * 90 * t) + b * sin(2 * M_PI * 150 * t) + 0.1 * cos(2 * M_PI * 1020 * t)) / 1.6); } }
static void hear_(int k, double off, double counts, double secs) {
  kind = (uint8_t)k; memset(&radio, 0, sizeof radio); radio.noise = 1.07; radio.sig[0].f = freq[k] + off; radio.sig[0].a = counts; radio.n = 1; radio.turn = turn_; radio.size = size_; radio.n_wave = na; radio.wave_rate = AR;
  listen(); CHECK(hearing, "listens"); while (radio.at < secs) { radio_run(100); tick(); gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(strlen(note) < sizeof note && strlen(title) < sizeof title && strlen(big) < sizeof big, "view"); for (int i = 0; i < 4; i++) CHECK(strlen(rv[i]) < sizeof rv[i], "row"); }
}
static double db(double c) { return 20 * log10(c / 32768) + 11.8; }
int main(void) {
  CHECK(nav_header_init(&t_api) != 0, "starts"); srand(4); double worst = 0;
  for (double r = 0; r < 360; r += 22.5) { vor(r, 0.3); hear_(K_VOR, 500, 300, 4); double e = bearing - r; e -= 360 * rint(e / 360); if (fabs(e) > worst) worst = fabs(e); CHECK(good && fabs(e) < 0.4, "%.1f read as %.1f", r, bearing); CHECK(fabs(m30 - 0.3) < 0.02 && fabs(swing - 480) < 25, "its depths: %.3f, %.0f", m30, swing); deaf(); }
  printf("  VOR, sixteen bearings: %.2f degrees off at most; 30 Hz %.1f %%, swing %.0f Hz\n", worst, 100 * m30, swing);
  static const double c[] = { 30, 3, 2.4, 0.5 }; for (int i = 0; i < 4; i++) { vor(123, 0.3); hear_(K_VOR, -1500, c[i], 6); printf("  %6.1f dBm: %.1f for 123, %s | %s | %s\n", db(c[i] / 1.8), bearing, good ? "believed" : "not believed", rv[2], rv[3]); CHECK(i == 3 || (good && fabs(bearing - 123) < (i == 2 ? 4 : 1)), "%.1f", bearing); deaf(); }
  static const struct { int k; double a, b; const char *want; } l[] = { { K_LOC, 0.2, 0.2, "on it" }, { K_LOC, 0.25, 0.15, "left" }, { K_LOC, 0.1225, 0.2775, "right" }, { K_GLIDE, 0.4, 0.4, "on it" }, { K_GLIDE, 0.44, 0.36, "above" }, { K_GLIDE, 0.35, 0.45, "below" } };
  for (int i = 0; i < 6; i++) { ils(l[i].a, l[i].b); hear_(l[i].k, 200, l[i].k == K_GLIDE ? 100 : 30, 5); printf("  %-14s DDM %+.3f (is %+.3f): %s, %s\n", kinds[l[i].k], m90 - m150, l[i].a - l[i].b, rv[0], rv[3]); CHECK(good && fabs(m90 - m150 - (l[i].a - l[i].b)) < 0.006 && strstr(rv[0], l[i].want), "ILS %d", i); deaf(); }
  for (int i = 0; i < na; i++) { turn_[i] = 0; size_[i] = 1; } for (int k = 0; k < 2; k++) { hear_(k, 0, 100, 4); CHECK(!good, "a carrier"); deaf(); hear_(k, 0, 0, 4); CHECK(!good, "noise: %s", big); deaf(); }
  mod.leave(); CHECK(!radio.lo, "left"); printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED"); return fails != 0;
}
