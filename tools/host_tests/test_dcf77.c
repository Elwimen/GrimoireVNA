/* GrimoireVNA: host test of Radio Clock, modules/dcf77.c (owner, 2027-01-02). GPL v3 or later. */
// A DCF77 made for the test, from the PC's own calendar (gmtime), on the made-up receiver (tools/sim/radio.h), with its
// LO coming through and noise: the time must be right to some hundredths, over midnight, the year's end, 29 February and
// in summer; set as a second begins; and a wrong bit, or noise alone, must give none.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define GV_MOD_HOST
#include "../../modules/dcf77.c"
#include "../sim/radio.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { CHECK(!lo || port == 2, "port"); radio.gain = gain; return radio_tune(lo, uhz); }
static void t_tick(uint32_t ms) { (void)ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static int t_open(const char *a, int p) { (void)a; (void)p; return -1; }
static int t_read(const char *a, uint32_t o, void *d, uint32_t n) { (void)a; (void)o; (void)d; (void)n; return -1; }
static gv_time_t set_to; static double set_when; static int sets;
static void t_set(const gv_time_t *t) { set_to = *t; set_when = radio.at; sets++; }
static int t_now(gv_time_t *t) { *t = set_to; return sets; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .clock_ppb = t_ppb, .rx = t_rx, .rx_stream = radio_stream, .file_open = t_open, .file_read = t_read, .now = t_now, .set_now = t_set };

#define AR 1000
static float turn_[AR * 400], size_[AR * 400]; static int na;
static int put_bcd(uint8_t *b, int at, int n, int v) { static const int w[] = { 1, 2, 4, 8, 10, 20, 40, 80 }; int p = 0; v = v / 10 * 16 + v % 10; for (int i = 0; i < n; i++) { (void)w; b[at + i] = v >> i & 1; p ^= b[at + i]; } return p; }
// secs of it from `start` (UTC) on; spoil: one bit of every minute
static void send(time_t start, int secs, int dst, int spoil) {
  na = 0;
  for (int i = 0; i < secs; i++) {
    time_t local = start + i + (dst ? 7200 : 3600), next_ = local / 60 * 60 + 60; struct tm t = *gmtime(&next_); int s = (int)(local % 60); uint8_t b[60] = { 0 };
    for (int k = 1; k < 15; k++) b[k] = (uint8_t)((next_ / 60 * 7 + k * 5) % 3 == 0);   // the weather, or whatever it is
    b[17] = (uint8_t)dst; b[18] = (uint8_t)!dst; b[20] = 1;
    b[28] = (uint8_t)put_bcd(b, 21, 7, t.tm_min); b[35] = (uint8_t)put_bcd(b, 29, 6, t.tm_hour);
    b[58] = (uint8_t)(put_bcd(b, 36, 6, t.tm_mday) ^ put_bcd(b, 42, 3, t.tm_wday ? t.tm_wday : 7) ^ put_bcd(b, 45, 5, t.tm_mon + 1) ^ put_bcd(b, 50, 8, t.tm_year % 100));
    if (spoil) b[spoil] ^= 1;
    int down = s == 59 ? 0 : b[s] ? 200 : 100;
    for (int k = 0; k < AR; k++) { turn_[na] = 0; size_[na++] = k < down ? 0.15f : 1; }
  }
}
static void begin(double counts, double noise) {
  memset(&radio, 0, sizeof radio); radio.noise = noise; radio.err = 1.3e-6; radio.sig[0].f = 77500; radio.sig[0].a = counts; radio.n = 1; radio.turn = turn_; radio.size = size_; radio.n_wave = na; radio.wave_rate = AR;
  sets = 0; listen(); CHECK(hearing, "listens");
}
static void ms20(void) { radio_run(20); tick(); }
static void look(void) { gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(strlen(note) < sizeof note && strlen(big) < sizeof big, "view"); for (int i = 0; i < 4; i++) CHECK(strlen(rv[i]) < sizeof rv[i], "row %d", i); }

int main(void) {
  CHECK(dcf77_header_init(&t_api) != 0, "starts"); srand(7);
  static const struct { time_t at; int dst; double counts, noise; const char *what; } c[] = {
    { 1798848017, 0, 300, 1.07, "a winter's day" }, { 1798757901, 0, 30, 1.07, "over the year's end" }, { 1835391513, 0, 30, 1.07, "29 February 2028" }, { 1814396333, 1, 30, 1.07, "summer" }, { 1798848017, 0, 1, 1.07, "weak" }, { 1798848017, 0, 0.3, 1.07, "weaker" } };
  for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) for (german = 0; german < 2; german++) {
    if (german && i != 3) continue;
    send(c[i].at, 300, c[i].dst, 0); begin(c[i].counts, c[i].noise); int k = 0; for (; k < 12000 && !sure; k++) { ms20(); if (k % 25 == 0) look(); }
    for (int j = 0; j < 75 && !german; j++) { gv_time_t t; uint32_t cs; time_now(&t, &cs, 0); struct tm n = { .tm_year = t.year - 1900, .tm_mon = t.month - 1, .tm_mday = t.day, .tm_hour = t.hour, .tm_min = t.minute, .tm_sec = t.second }; double e = (double)timegm(&n) + cs / 100. - (double)c[i].at - radio.at; CHECK(fabs(e) < 0.03, "%s: shown %.2f s off", c[i].what, e); ms20(); }
    double took = radio.at; CHECK(sure, "%s: read", c[i].what); action(); for (int j = 0; j < 100 && !sets; j++) ms20();
    double is = (double)c[i].at + set_when + (german ? c[i].dst ? 7200 : 3600 : 0); struct tm w = { .tm_year = set_to.year - 1900, .tm_mon = set_to.month - 1, .tm_mday = set_to.day, .tm_hour = set_to.hour, .tm_min = set_to.minute, .tm_sec = set_to.second };
    double off = (double)timegm(&w) - is; CHECK(sets && off > -0.1 && off < 0.02, "%s: off by %.3f s", c[i].what, off); look();
    if (!german) printf("  %-20s %6.1f dBm: read after %3.0f s, set to %04d-%02d-%02d %02d:%02d:%02d UTC, %+.3f s; %s %s %s\n", c[i].what, 20 * log10(c[i].counts / 32768) + 11.8, took, set_to.year, set_to.month, set_to.day, set_to.hour, set_to.minute, set_to.second, off, rv[0], rv[1], rv[2]);
  }
  german = 0;
  static const int bad[] = { 21, 43 }; for (unsigned i = 0; i < 2; i++) { send(1798848017, 300, 0, bad[i]); begin(100, 1.07); int good = 0; for (int k = 0; k < 11000; k++) { ms20(); good |= sure; } CHECK(!good, "bit %d wrong, and believed", bad[i]); }
  // Every bit that means something, one at a time, against what the module checks
  { int seen = 0; for (int i = 0; i < 59; i++) bits[i] = 0; send(1798848017, 200, 0, 0); begin(100, 1.07); for (int k = 0; k < 10000 && !seen; k++) { ms20(); seen = sure; } uint8_t was[59]; memcpy(was, minute, 59); uint32_t m; CHECK(judge(&m), "right"); for (int i = 0; i < 59; i++) { memcpy(minute, was, 59); minute[i] ^= 1; CHECK(judge(&m) == (i >= 1 && i != 17 && i != 18 && i < 20), "bit %d", i); } }
  send(1798848017, 300, 0, 0); for (int i = 0; i < na; i++) size_[i] = 0; begin(0, 1.07); int any = 0, st = 0; for (int k = 0; k < 6000; k++) { ms20(); any |= sure; st += steady >= 5; } CHECK(!any, "noise: no time"); printf("  noise for 120 s: no time; seconds thought found %.0f %% of it\n", st / 60.);
  send(1798848017, 300, 0, 0); for (int i = 0; i < na; i++) size_[i] = 1; begin(100, 1.07); for (int k = 0; k < 1500; k++) { ms20(); CHECK(!sure && steady < 5, "a plain carrier: no seconds"); if (fails) break; }
  mod.leave(); CHECK(!radio.lo, "left"); printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED"); return fails != 0;
}
