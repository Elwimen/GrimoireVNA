/* GrimoireVNA: host test of Counter, modules/counter.c (owner, 2026-12-29). GPL v3 or later. */
// On a made-up receiver (tools/sim/radio.h): the scan must find what is there and nothing else, whichever
// side of the LO and through whichever of its harmonics it comes; the reading must be right to
// hundredths of a hertz once a 10 MHz reference has put the crystal's error right, and wrong by that error before.
#include <stdio.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/counter.c"
#include "../sim/radio.h"
#define NO_GAIN 11.8                           // dBm that fills the codec without gain, which radio.h counts from

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static uint32_t r_lo = 1000000, r_hi = 60000000;
static int32_t ppb;
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { CHECK(!lo || (port == 2 && gain >= 0 && gain <= 95), "port %d gain %d", port, gain); radio.gain = gain; return radio_tune(lo, uhz); }
static void t_range(uint32_t *lo, uint32_t *hi) { *lo = r_lo; *hi = r_hi; }
static void t_none(void) {}
static void t_tick(uint32_t ms) { (void)ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, v); }
static int32_t t_ppb(const int32_t *set) { if (set) ppb = *set; return ppb; }
static float t_room[800]; static float *t_buf(void) { return t_room; }
static uint32_t t_ms(void) { return (uint32_t)(radio.at * 1000); }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .range = t_range, .redraw = t_none, .set_tick = t_tick,
                                .fmt_uint = t_uint, .fmt_fixed = t_fixed, .rx = t_rx, .rx_samples = radio_samples, .rx_iq = radio_iq, .clock_ppb = t_ppb, .ms = t_ms, .rx_buffer = t_buf };

static void on_air(double err, double noise) { memset(&radio, 0, sizeof radio); radio.err = err; radio.noise = noise; }
static void tone(double f, double a) { radio.sig[radio.n].f = f; radio.sig[radio.n++].a = a; }
static double shown(void) { gv_view_t v; memset(&v, 0, sizeof v); build(&v); if (v.kind != GV_VIEW_BIG) return 0; // "14.074 123.46" is 14 MHz, 074123.46 Hz
  char s[32], *q = s; const char *p = strchr(v.big_value, '.') + 1; for (; *p; p++) if (*p != ' ') *q++ = *p; *q = 0; return atof(v.big_value) >= 0 ? floor(atof(v.big_value)) * 1e6 + atof(s) : 0; }
static double read_at(double f) { start_one((uint32_t)f); tick(); return reading == R_OK ? shown() : 0; }

static int ticks;
static void whole(void) { scan(); for (ticks = 0; ticks < 100000 && state != S_CHART; ticks++) tick(); }
// The chart: the level at each signal, and nothing over the noise further than `near` points from one
static void chart(const char *what, int n, const double *f, const double *a, double noise_db) {
  double w = (double)(s_hi - s_lo) / (NC - 1), top = -200; int at = 0;
  for (int i = 0; i < n; i++) {
    int k = (int)((f[i] - s_lo) / w + 0.5); double want = 20 * log10(a[i] / 32768) + NO_GAIN;
    CHECK(fabs(col[k] - want) < 2, "%s: chart %.1f dB at %.4f MHz, not %.1f", what, col[k], f[i] / 1e6, want);
  }
  for (int k = 0; k < NC; k++) {
    int by = 0; for (int i = 0; i < n; i++) by |= fabs(s_lo + k * w - f[i]) < w + 4000;
    if (!by && col[k] > top) { top = col[k]; at = k; }
    CHECK(col[k] > DB_MIN, "%s: point %d never painted", what, k);
  }
  printf("  %-34s chart: the highest elsewhere %.0f dB, at %.3f MHz\n", what, top, (s_lo + at * w) / 1e6);
  CHECK(top < noise_db, "%s: %.1f dB at %.3f MHz, where nothing is", what, top, (s_lo + at * w) / 1e6);
}
static void find(const char *what, uint32_t lo, uint32_t hi, int n, const double *f) {
  r_lo = lo; r_hi = hi; whole();
  printf("  %-34s %d found:", what, nt);
  for (int i = 0; i < nt; i++) printf(" %.4f (%.0f)", t[i].f / 1e6, t[i].db);
  printf("; %d looks\n", radio.looks);
  CHECK(nt == n, "%s: %d found, not %d", what, nt, n);
  for (int i = 0; i < n; i++) { int hit = 0; for (int k = 0; k < nt; k++) hit |= fabs(t[k].f - f[i]) < 200 + fabs(radio.err) * f[i]; CHECK(hit, "%s: %.4f MHz missing", what, f[i] / 1e6); }
  for (int i = 1; i < nt; i++) CHECK(t[i].db <= t[i - 1].db, "%s: strongest first", what);
}

int main(void) {
  CHECK(counter_header_init(&t_api) != 0, "starts");
  srand(1);
  int rounds = 0, missed = 0, false_ = 0;
  printf("scanning\n");
  { on_air(0.8e-6, 2); double f[] = { 14.0741e6, 27.185e6, 7.0305e6 }; tone(f[0], 3000); tone(f[1], 300); tone(f[2], 60); find("three, 34 dB apart", 1000000, 60000000, 3, f); }
  { on_air(0, 2); find("nothing", 1000000, 60000000, 0, NULL); }
  { on_air(0, 2); radio.own_if = 31000; radio.own_a = 200; find("only the unit's own tone", 1000000, 30000000, 0, NULL); }
  { on_air(1e-6, 2); double f[] = { 10e6, 30e6, 50e6 }; tone(10e6, 12000); tone(30e6, 4000); tone(50e6, 2400); find("a 10 MHz square wave", 1000000, 60000000, 3, f);
    gv_view_t v; memset(&v, 0, sizeof v); state = S_LIST; build(&v);
    printf("    %s | %s; %s | %s; %s | %s\n", v.rows[0].label, v.rows[0].value, v.rows[1].label, v.rows[1].value, v.rows[2].label, v.rows[2].value);
    CHECK(strstr(v.rows[1].label, "H3") && strstr(v.rows[2].label, "H5") && !strstr(v.rows[0].value, "dBc"), "harmonics marked");
    CHECK(fabs(carrier - t[1].db - 9.54) < 0.7 && strstr(v.rows[1].value, "10 dBc"), "the 3rd: 10 dB under (%s)", v.rows[1].value); }
  { on_air(-2e-6, 2); double f[] = { 145.5e6, 144.8e6 }; tone(f[0], 1000); tone(f[1], 100); find("2 m", 140000000, 150000000, 2, f); }
  { on_air(1e-6, 2); double f[] = { 433.92e6, 434.5e6 }; tone(f[0], 3000); tone(f[1], 600); find("70 cm, the 3rd harmonic", 430000000, 440000000, 2, f); }
  { on_air(1e-6, 2); double f[] = { 145e6, 435e6 }; tone(f[0], 300); tone(f[1], 3000); find("across 290 MHz", 100000000, 500000000, 2, f); }
  { on_air(0, 2); double f[] = { 21.05e6 }; tone(100e6, 0); radio.n = 0; tone(f[0], 200); r_lo = 1000000; r_hi = 60000000;
    scan(); tick(); tick(); radio.looks = 0; radio.stop_after = 10; tick(); uint32_t was = s_f; tick(); CHECK(state == S_SCAN && s_f == was, "a key: waits at the same place");
    radio.stop_after = 0; for (int i = 0; i < 6; i++) tick(); action(); while (state != S_CHART) tick();
    CHECK(stopped && nt == 1 && fabs(t[0].f - f[0]) < 200, "stopped: what was found so far"); }
  double got;
  { on_air(0, 2); double f[] = { 14.1e6 }, a[] = { 3000 }; tone(f[0], a[0]); find("20 m", 14000000, 14350000, 1, f); chart("20 m", 1, f, a, -47); }
  { on_air(0, 2); double f[] = { 7.03e6, 21.2e6 }, a[] = { 3000, 300 }; tone(f[0], a[0]); tone(f[1], a[1]); find("HF", 1000000, 30000000, 2, f); chart("HF", 2, f, a, -47); }
  { on_air(0, 2); double f[] = { 145.5e6 }, a[] = { 3000 }; tone(f[0], a[0]); tone(48.4e6, 3000); find("2 m, a strong one below it", 144000000, 146000000, 1, f); chart("2 m, a strong one below it", 1, f, a, -47); }
  { on_air(0, 2); double f[] = { 433.92e6 }, a[] = { 3000 }; tone(f[0], a[0]); tone(144.5e6, 3000); find("70 cm, a strong one at a third", 432000000, 435000000, 1, f); chart("70 cm, a strong one at a third", 1, f, a, -47); }
  for (int k = 0; k < 150; k++) {              // four at random over HF: just these (no harmonics of each other, nor closer than 20 kHz)
    double f[4], a[4]; int ok = 1; on_air(1e-6, 2);
    for (int i = 0; i < 4; i++) { f[i] = 2e6 + 27e6 * rand() / RAND_MAX; a[i] = 3000 * pow(10, -1.5 * rand() / RAND_MAX);
      for (int j = 0; j < i; j++) { double r = f[i] > f[j] ? f[i] / f[j] : f[j] / f[i]; if (fabs(f[i] - f[j]) < 20e3 || fabs(r - rint(r)) < 0.02) ok = 0; } }
    if (!ok) continue;
    for (int i = 0; i < 4; i++) tone(f[i], a[i]);
    r_lo = 1000000; r_hi = 30000000; whole(); rounds++;
    for (int i = 0; i < 4; i++) { int hit = 0; for (int j = 0; j < nt; j++) hit |= fabs(t[j].f - f[i]) < 300; missed += !hit; }
    for (int j = 0; j < nt; j++) { int hit = 0; for (int i = 0; i < 4; i++) hit |= fabs(t[j].f - f[i]) < 300; false_ += !hit; }
  }
  printf("  four at random: %d rounds, %d missed, %d not there\n", rounds, missed, false_);
  CHECK(!false_ && missed <= rounds * 4 / 50, "four at random: %d missed, %d not there", missed, false_);
  // Closer and closer to each of three, the reading at the end, and OUT
  for (int k = 0; k < 3; k++) {
    on_air(0, 2); double f[] = { 7.0301234e6, 14.0741235e6, 27.1851236e6 }; tone(f[0], 100); tone(f[1], 3000); tone(f[2], 300);
    r_lo = 1000000; r_hi = 60000000; whole();
    float col0[NC]; memcpy(col0, col, sizeof col); int n0 = nt, steps = 0;
    CHECK(nt == 3, "closer: %d found", nt);
    int m = point((uint32_t)f[k]);
    while (state == S_CHART && steps < 9) {
      gv_view_t v; memset(&v, 0, sizeof v); v.marker = (int16_t)m; build(&v);
      CHECK(v.n_stops == nt, "closer: %d stops for %d", v.n_stops, nt);
      if (steps) { m = v.marker; CHECK(fabs(freq_at(m) - f[k]) < 200, "closer, %u Hz wide: marker at %u, not %.0f", s_hi - s_lo, freq_at(m), f[k]); }
      pick(m); steps++;
      for (ticks = 0; ticks < 1000 && (state == S_SCAN || state == S_SETTLE); ticks++) tick();
    }
    tick(); CHECK(state == S_ONE && reading == R_OK && fabs(shown() - f[k]) < 0.05, "closer: measured %.2f, not %.2f", shown(), f[k]);
    printf("  closer to %.4f MHz: %d pushes, %.2f Hz\n", f[k] / 1e6, steps, shown());
    action(); CHECK(state == S_CHART && zoomed, "back to the chart it came from"); key2();
    CHECK(!zoomed && nt == n0 && s_lo == 1000000 && s_hi == 60000000, "OUT: the whole range");
    for (int i = 0; i < NC; i++) CHECK(fabsf(col[i] - col0[i]) < 0.3f, "OUT: the chart as it was, %d", i);
  }
  for (int k = 0; k < 2; k++) {                // at the ends of what it reaches
    on_air(0, 2); r_lo = k ? 860000000 : 1000000; r_hi = k ? 900000000 : 2000000; whole(); pick(k ? NC - 1 : 0); while (state != S_CHART && ticks++ < 100000) tick();
    CHECK(state == S_CHART && s_lo >= F_MIN && s_hi <= F_MAX && s_hi > s_lo, "closer at the edge: %u to %u", s_lo, s_hi);
  }
  for (int k = 0; k < 60; k++) {               // wherever against the LO's steps
    on_air(0, 2); double f[] = { 14e6 + 70e3 * k / 60 + 100e3 }, a[] = { 1000 }; tone(f[0], a[0]); r_lo = 14000000; r_hi = 14350000; whole(); chart("against the steps", 1, f, a, -47);
  }
  // Anywhere against the steps of the LO: always found, always on the right side
  for (int k = 0; k < 250; k++) {
    on_air(0, 2); double f = 5e6 + 40e6 * rand() / RAND_MAX; tone(f, 500); r_lo = (uint32_t)f - 200000; r_hi = (uint32_t)f + 150000 + k * 100; whole();
    CHECK(nt == 1 && fabs(t[0].f - f) < 200, "%.6f MHz: %d found, first %.6f", f / 1e6, nt, nt ? t[0].f / 1e6 : 0);
  }

  printf("low down\n");
  { on_air(0, 2); double f[] = { 77.5e3, 17.2e3, 162e3 }, a[] = { 3000, 1500, 300 }; for (int i = 0; i < 3; i++) tone(f[i], a[i]); find("VLF and LF", 5000, 300000, 3, f); chart("VLF and LF", 3, f, a, -45); }
  for (int k = 0; k < 120; k++) {
    on_air(1e-6, 2); double f = 6e3 * pow(170, k / 119.); tone(f, 1000); r_lo = 5000; r_hi = 1200000; whole();
    CHECK(nt == 1 && fabs(t[0].f - f) < 200, "%.0f Hz: %d found, first %u", f, nt, nt ? t[0].f : 0);
    got = read_at(f + 100); CHECK(fabs(got * (1 + 1e-6) - f) < 0.03, "%.3f Hz read as %.3f", f, got);
    CHECK(fabs(level - (20 * log10(1000 / 32768.) + NO_GAIN)) < 0.5, "%.0f Hz: level %.1f", f, level);
  }
  printf("AUTO\n");
  static const double where[] = { 1.5e6, 7.3e3, 31.7e3, 77.5e3, 136.1e3, 472.3e3, 10e6, 88.31e6, 289.75e6, 145.5e6, 433.92e6, 868.3e6, 612.3456e6 };
  on_air(1e-6, 2); tone(where[0], 300); tone(27.185e6, 60); r_lo = 1000000; r_hi = 60000000; state = S_LIST; search(F_MAX);
  int looks_all = 0;
  for (unsigned i = 0; i < sizeof where / sizeof where[0]; i++) {   // the generator set to one after the other: found again each time, untouched
    radio.sig[0].f = where[i]; radio.looks = 0;
    if (i) radio.sig[1].a = 0;                 // (after a loss it would be taken: the first up to 60 MHz)
    int k = 0, was = 0; for (; k < 5000 && !(state == S_ONE && reading == R_OK && fabs(f_hz + f_rest - where[i]) < 3000); k++) {
      tick(); if (state == S_SCAN && !zoomed) { gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(v.marker >= was || v.marker == 0, "the marker goes along: %d after %d", v.marker, was); was = v.marker; if (k == 30) printf("    %s | %s\n", v.marker_text, v.note); } }
    printf("  %.4f MHz: %d ticks, %d looks, %.1f dBm\n", where[i] / 1e6, k, radio.looks, level);
    if (radio.looks > looks_all) looks_all = radio.looks;
    CHECK(state == S_ONE && reading == R_OK && fabs(f_hz + f_rest - where[i]) < 0.1 + where[i] * 1.1e-6, "AUTO at %.4f MHz: state %d, %u", where[i] / 1e6, state, f_hz);
    if (i && where[i] < F_NEAR) CHECK(radio.looks < 1000, "found again up to 60 MHz without the whole range: %d looks", radio.looks);
    CHECK(autom && fabs(level - (20 * log10(300 / 32768.) + NO_GAIN)) < 0.5, "its level: %.1f", level);
  }
  // FM as the owner's generator makes it: 18 MHz, 10 kHz either way once a second
  on_air(0, 2); tone(18e6, 300); radio.fm_dev = 10e3; radio.fm_rate = 1; search(F_MAX); int moves = 0, away = 0;
  for (int i = 0; i < 400; i++) { tick(); if (state == S_ONE) { moves += reading == R_MOVES; radio.at += 0.37; if (moves > 3 && fabs((double)f_at - 18e6) > 9e3) away++; } else if (moves) away += 100; if (moves > 60) break; }
  printf("  FM: found, %d readings that say it moves, around %.4f MHz\n", moves, f_at / 1e6);
  CHECK(moves > 60 && !away, "FM: %d readings moving, %d away", moves, away);
  CHECK(nt >= 1 && fabs(t[0].f - 18e6) < 11e3, "FM: in the list, %u", nt ? t[0].f : 0);
  action(); search(F_MAX); action(); while (state == S_SCAN || state == S_SETTLE) tick(); on_air(0, 2); tone(3e6, 300); search(F_MAX); for (int i = 0; i < 200 && state != S_ONE; i++) tick();
  action(); CHECK(state == S_CHART && !autom && zoomed, "CHART: the closer look, and by hand from here"); key2(); CHECK(!zoomed && s_lo == F_MIN && s_hi == F_MAX, "OUT: all of it");
  on_air(0, 2); search(F_MAX); for (int i = 0; i < 20; i++) tick(); action(); while (state != S_CHART && state != S_ONE) tick(); CHECK(state == S_CHART && !autom && !nt, "STOP with nothing found: stops");
  on_air(0, 2); tone(3e6, 300); search(F_MAX); for (int i = 0; i < 20; i++) tick(); action(); for (int i = 0; i < 100 && state != S_ONE; i++) tick(); CHECK(state == S_ONE && autom, "STOP with one found: goes on to it");
  action();
  double worst = 0; for (int k = 0; k < 40; k++) {   // the level of the chart and the list, wherever between two bins
    on_air(0, 2); double f = 10e6 + k * 41.7; tone(f, 3000); r_lo = 9000000; r_hi = 11000000; scan(); while (state != S_CHART) tick();
    double e = t[0].db - (20 * log10(3000 / 32768.) + NO_GAIN), c = col[point((uint32_t)f)] - (20 * log10(3000 / 32768.) + NO_GAIN); if (fabs(e) > worst) worst = fabs(e); if (fabs(c) > worst) worst = fabs(c); }
  printf("  levels of chart and list: %.2f dB off at most\n", worst); CHECK(worst < 0.8, "chart and list %.2f dB off", worst);

  printf("measuring\n");
  const double e = 1.37e-6;
  ppb = 0; on_air(e, 2); tone(14.074123456e6, 2000);
  got = read_at(14.0742e6);
  printf("  14.074123456 MHz, crystal +1.37 ppm, not put right: %+.3f Hz\n", got - 14.074123456e6);
  CHECK(fabs(got - 14.074123456e6 / (1 + e)) < 0.02, "wrong by the crystal's error alone: %.3f", got);
  on_air(e, 2); tone(10e6, 6000);
  got = read_at(10e6); CHECK(fabs(got - 10e6 / (1 + e)) < 0.02, "the reference before: %.3f", got);
  { gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(v.key2 && !strcmp(v.key2, "REF 10M"), "REF 10M offered at 10 MHz"); }
  key2();
  printf("  REF 10M: %d ppb (%.0f)\n", ppb, e * 1e9);
  CHECK(abs(ppb - 1370) <= 1, "the crystal's error: %d", ppb);
  CHECK(fabs(shown() - 10e6) < 0.011, "it reads 10 MHz now: %.3f", shown());
  static const struct { double f, a, tol; } m[] = { { 14.074123456e6, 2000, 0.03 }, { 1.8361e6, 300, 0.02 }, { 50.313000789e6, 40, 0.1 }, { 145.500012345e6, 800, 0.25 },
                                                    { 289.9e6, 800, 0.4 }, { 433.920111e6, 2000, 0.6 }, { 868.3e6, 900, 1.2 } };
  for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++) {
    on_air(e, 2); tone(m[i].f, m[i].a);
    got = read_at(m[i].f + 700);               // as the scan finds it: not exactly
    printf("  %14.6f MHz, %4.0f counts: %+.3f Hz\n", m[i].f / 1e6, m[i].a, got - m[i].f);
    CHECK(fabs(got - m[i].f) < m[i].tol, "%.6f MHz: off by %.3f Hz", m[i].f / 1e6, got - m[i].f);
  }
  for (int k = 0; k < 40; k++) {
    on_air(e, 2); double f = 2e6 + 90e6 * rand() / RAND_MAX; tone(f, 1000); got = read_at(f + 2000.0 * rand() / RAND_MAX - 1000);
    CHECK(fabs(got - f) < 0.16, "%.3f: %.3f", f, got);
  }
  for (int k = 0; k < 9; k++) {                // across where the codec's gain goes off: the level goes on without a step
    double a = 3000 * pow(10, k / 11.0); on_air(0, 2); tone(14e6, a); read_at(14e6); got = (double)f_hz + f_rest;
    CHECK(fabs(got - 14e6) < 0.03 && fabs(level - (20 * log10(a / 32768) + NO_GAIN)) < 0.1 && (gain == 0) == (4 * a > RX_MOST), "%.0f counts: %.3f Hz off, %.2f dBm, gain %d", a, got - 14e6, level, gain);
  }
  on_air(0, 2); CHECK(read_at(14e6) == 0 && reading == R_GONE, "nothing there: says so");
  on_air(0, 2); tone(14e6, 1000); radio.stop_after = 1; reading = R_NONE; read_at(14e6); CHECK(reading == R_NONE, "a key in between: no reading made up");
  printf("how clean, and how steady\n");
  static const struct { double h2, h3, noise; } c[] = { { 30, 30, 0 }, { 0, 300, 2 }, { 3, 0, 0 }, { 0, 0, 100 }, { 0, 0, 10 } };
  for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
    on_air(0, c[i].noise); tone(7.1e6, 3000); tone(14.2e6, c[i].h2); tone(21.3e6, c[i].h3); read_at(7.1e6);
    double d = (c[i].h2 * c[i].h2 + c[i].h3 * c[i].h3) / 9e6, n = 0.36 * 2 * c[i].noise * c[i].noise * 18.4 / 96 / 9e6, got_n = 0;   // 49 bins of 375 Hz, of 96 kHz; 4.4 dB better with the codec's gain
    for (int k = 0; k < 16; k++) { read_at(7.1e6); got_n += pow(10, -sinad / 10) / 16; }
    printf("  THD %.3f %% (is %.3f), SINAD %.1f dB (is %.1f)\n", 100 * sqrt(thd), 100 * sqrt(d), -10 * log10(got_n), -10 * log10(d + n + 1e-9));
    CHECK(fabs(sqrt(thd) - sqrt(d)) < 0.0005 + 0.04 * sqrt(d) + c[i].noise * 2e-5, "THD %.4f, not %.4f", sqrt(thd), sqrt(d));
    CHECK(fabs(-10 * log10(got_n) + 10 * log10(d + n + 1e-7)) < 1.2, "SINAD %.1f, not %.1f", -10 * log10(got_n), -10 * log10(d + n));
  }
  on_air(0, 2); tone(200e6, 3000); read_at(200e6); CHECK(thd < 0, "above 145 MHz no harmonic is in reach: no THD");
  for (int rounds2 = 0; rounds2 < 3; rounds2++) {   // a frequency that strays as told
    on_air(0, 0); tone(10e6, 3000); start_one(10000000);
    int n = rounds2 == 0 ? 7 : rounds2 == 1 ? 100 : 730; double x[730], s = 0, q = 0, lo = 1e9, hi = -1e9;
    for (int i = 0; i < n; i++) { x[i] = 3 * sin(i * 0.02) + 0.01 * i; radio.sig[0].f = 10e6 + x[i]; tick(); s += x[i]; if (x[i] < lo) lo = x[i]; if (x[i] > hi) hi = x[i]; }
    s /= n; for (int i = 0; i < n; i++) q += (x[i] - s) * (x[i] - s);
    q = sqrt(q / (n - 1));
    CHECK((int)n_read == n && fabs(sqrt(m2 / (n - 1)) - q) < 0.01 && fabs(low - mean - (lo - s)) < 0.01 && fabs(high - mean - (hi - s)) < 0.01, "%d readings: RMS %.3f (%.3f), %.3f to %.3f (%.3f to %.3f)", n, sqrt(m2 / (n - 1)), q, low - mean, high - mean, lo - s, hi - s);
    int pts = n_tr + (g_n > 0); CHECK(pts <= NT && (int)(n_tr * g_per + g_n) == n, "every reading is in the chart: %d x %d + %d", n_tr, g_per, g_n);
    for (int i = 0; i < n_tr; i++) { double a = 0; for (int k = 0; k < g_per; k++) a += x[i * g_per + k] - s; a /= g_per; CHECK(fabs(trend[i] - a) < 0.02, "chart point %d: %.3f, not %.3f", i, trend[i], a); }
    gv_view_t v; memset(&v, 0, sizeof v); build(&v);
    printf("  %d readings: %s | %s | %s | %.2f to %.2f, %d points\n", n, v.rows[2].value, v.rows[3].value, v.ylabel, v.ymin, v.ymax, v.points);
    CHECK(v.hold && v.ymax >= high - mean && v.ymin <= low - mean && v.points == pts, "its chart's scale");
    pick(GV_HOLD); tick(); CHECK(n_read == 1 && n_tr == 1 && m2 == 0, "a held finger: from the start");
    radio.stop_after = radio.looks + 4; double was = thd; tick(); CHECK(reading == R_OK && thd == was, "a key during the harmonics: the figures stay");
  }
  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
