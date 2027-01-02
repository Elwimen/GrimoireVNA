/* GrimoireVNA: host test of SSTV out, modules/sstv.c (owner, 2027-01-02). GPL v3 or later. */
// What goes out, step by step, put together as a picture again by a receiver written for the test: the header, each
// mode's parts at their times, the colours; from BMPs the right way up and upside down, 24 and 32 bits, and its own
// picture. Steps lost while a line is read from the card fall into the sync. FM: the same tone, on the carrier.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/sstv.c"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (fails < 30) { printf("  FAIL " __VA_ARGS__); printf("\n"); } } } while (0)
static uint32_t now_ms = 5000, on_f; static int on_d = -1; static char station_[2][12]; static const char *to_type; static uint32_t key_at;
#define MOST 1600000
static float air[MOST]; static uint32_t n_air, lost; static uint32_t slow_read; static int reads, opens, closes, busy;
static uint8_t *bmp; static int bmp_n;
static uint32_t t_tx(uint32_t f, int d) { on_f = f; on_d = d; return f; }
static int t_stream(int32_t (*nx)(uint32_t), uint32_t rate, uint32_t *l) { CHECK(rate == RATE && on_d >= 0, "on"); *l = 0; uint32_t n0 = (uint32_t)((uint64_t)(now_ms - began) * 66 / 5);
  for (uint32_t n = 0; n0 + n < MOST;) { lost = 0; int32_t v = nx(n); if (v == GV_TX_END) { n_air = n0 + n; now_ms += n * 5 / 66; return 1; }
    // one that took long goes out late, and the ones it ran over are not asked for
    for (uint32_t i = 0; i < lost && n0 + n < MOST; i++, n++, ++*l) air[n0 + n] = n0 + n ? air[n0 + n - 1] : 0;
    air[n0 + n] = (float)v / 1000; n++; if (key_at && n >= key_at) { key_at = 0; now_ms += n * 5 / 66 + 3; return 0; } } return 1; }
static void t_tick(uint32_t ms) { (void)ms; }
static uint32_t t_ms(void) { return now_ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static const char *t_station(int w, const char *s) { if (s) snprintf(station_[w], 12, "%s", s); return station_[w]; }
static void t_text(const char *q, char *b, int n, void (*done)(void)) { (void)q; snprintf(b, (size_t)n, "%s", to_type); done(); }
static int t_open(const char *a, int p) { if (strstr(a, ".SET")) return -1; CHECK(p == 2 && !strcmp(a, "PIC.BMP"), "opened to read"); opens++; busy = 1; return 0; }
static void t_close(void) { closes++; busy = 0; }
static int t_write(const void *p, uint32_t n) { (void)p; return (int)n; }
static int t_read(const char *a, uint32_t o, void *d, uint32_t n) { if (strcmp(a, "PIC.BMP") || !bmp) return -1; if ((int)o > bmp_n) return 0; if (n > (uint32_t)bmp_n - o) n = (uint32_t)bmp_n - o; memcpy(d, bmp + o, n); reads++; if (busy) lost += slow_read; return (int)n; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .clock_ppb = t_ppb, .ms = t_ms, .tx = t_tx, .tx_stream = t_stream, .text = t_text, .station = t_station, .file_open = t_open, .file_read = t_read, .file_write = t_write, .file_close = t_close };
static void look(void) { gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(v.n_rows <= GV_ROWS && strlen(note) < sizeof note, "view"); for (int i = 0; i < R_N; i++) CHECK(strlen(rv[i]) < sizeof rv[i], "row %d", i); }
static void rgb(int x, int y, double *c) { c[0] = 127 + 120 * sin(x * 0.05); c[1] = 127 + 120 * sin(y * 0.06 + 1); c[2] = 127 + 120 * sin((x + y) * 0.04 + 2); }
static void make(int w, int h, int depth, int down) {
  int by = depth / 8, st = (w * by + 3) & ~3; bmp_n = 54 + st * h; bmp = realloc(bmp, (size_t)bmp_n); memset(bmp, 0, 54); bmp[0] = 'B'; bmp[1] = 'M'; bmp[10] = 54; bmp[14] = 40; bmp[18] = (uint8_t)w; bmp[19] = (uint8_t)(w >> 8); int hh = down ? -h : h; memcpy(bmp + 22, &hh, 4); bmp[26] = 1; bmp[28] = (uint8_t)depth;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { double c[3]; rgb(x * 320 / w, y * 256 / h, c); uint8_t *p = bmp + 54 + (down ? y : h - 1 - y) * st + x * by; for (int k = 0; k < 3; k++) p[2 - k] = (uint8_t)c[k]; }
}
// The middle of t ms .. t + d ms, as the mean of what is there
static double tone(double t, double d) { int a = (int)ceil(t * 13.2), b = (int)floor((t + d) * 13.2), n = 0; double s = 0; if (b <= a) b = a + 1; for (int i = a; i < b && i < (int)n_air; i++, n++) s += air[i]; return n ? s / n : 0; }
static double scan(double t, double d, int x) { return (tone(t + d * x / 320, d / 320) - 1500) / 3.1372549; }
static double ms_line(int m) { return m == 0 ? 446.446 : m == 1 ? 428.22 : 150; }
static void receive(int m, double *worst, double *mean) {
  double t = 0; static const double hd[][2] = { { 300, 1900 }, { 10, 1200 }, { 300, 1900 }, { 30, 1200 } }; for (int i = 0; i < 4; i++) { CHECK(fabs(tone(t, hd[i][0]) - hd[i][1]) < 8, "header %d: %.0f", i, tone(t, hd[i][0])); t += hd[i][0]; }
  int v = 0, ones = 0; for (int i = 0; i < 8; i++, t += 30) { double f = tone(t + 2, 26); CHECK(fabs(f - 1100) < 1 || fabs(f - 1300) < 1, "VIS bit %d: %.0f", i, f); int b = f < 1200; ones += b; v |= b << i; } CHECK((v & 127) == (m == 0 ? 44 : m == 1 ? 60 : 8) && ones % 2 == 0, "VIS %d", v & 127); CHECK(fabs(tone(t, 30) - 1200) < 8, "stop"); t += 30;
  if (m == 1) { CHECK(fabs(tone(t, 9) - 1200) < 40, "first sync"); t += 9; }
  int rows = m == 2 ? 240 : 256, n = 0; *worst = *mean = 0;
  for (int y = 0; y < rows; y++) { double at = t + y * ms_line(m), want[3], c[3];
    double sync = m == 1 ? at + 1.5 * 2 + 138.24 * 2 : at, len = m == 0 ? 4.862 : 9; CHECK(fabs(tone(sync + 0.1, len - 0.2) - 1200) < 2, "line %d: the sync %.0f", y, tone(sync + 0.1, len - 0.2));
    for (int x = 3; x < 317; x += 7) {
      if (y >= rows - 28 && x < 170) continue;  // the callsign
      rgb(x, m == 2 ? y * 256 / 240 : y, want); double e = 0;
      if (m == 0) { c[1] = scan(at + 5.434, 146.432, x); c[2] = scan(at + 5.434 + 147.004, 146.432, x); c[0] = scan(at + 5.434 + 294.008, 146.432, x); }
      else if (m == 1) { c[1] = scan(at + 1.5, 138.24, x); c[2] = scan(at + 3 + 138.24, 138.24, x); c[0] = scan(at + 13.5 + 276.48, 138.24, x); }
      else { double Y = scan(at + 12, 88, x), C = scan(at + 106, 44, x), w2[3], q[3]; rgb(x, (y ^ 1) * 256 / 240, w2); for (int k = 0; k < 3; k++) q[k] = (want[k] + w2[k]) / 2;
        double wy = 16 + 0.003906 * (65.738 * want[0] + 129.057 * want[1] + 25.064 * want[2]), wc = y & 1 ? 128 + 0.003906 * (-37.945 * q[0] - 74.494 * q[1] + 112.439 * q[2]) : 128 + 0.003906 * (112.439 * q[0] - 94.154 * q[1] - 18.285 * q[2]);
        CHECK(fabs(tone(at + 100.2, 4) - (y & 1 ? 2300 : 1500)) < 30, "which colour, line %d: %.0f", y, tone(at + 100.2, 4)); c[0] = Y; want[0] = wy; c[1] = C; want[1] = wc; c[2] = want[2] = 0; }
      for (int k = 0; k < 3; k++) { double d = fabs(c[k] - want[k]); if (d > e) e = d; }
      if (e > *worst) *worst = e;
      *mean += e; n++;
    } }
  *mean /= n;
  double all = t + rows * ms_line(m); CHECK(fabs(n_air / 13.2 - all) < 0.2, "length %.1f ms, not %.1f", n_air / 13.2, all);
}
static void go(const char *what) { action(); CHECK(!wrong, "%s: %s", what, wrong ? wrong : ""); for (int i = 0; i < 5 && sending; i++) { look(); tick(); } CHECK(!sending && on_d == -1, "sent, silent"); }

int main(void) {
  CHECK(sstv_header_init(&t_api) != 0, "starts"); tick(); CHECK(on_d == -1, "silent"); action(); CHECK(wrong && !sending, "no callsign"); to_type = "SP9ABC"; pick(R_CALL);
  to_type = "PIC"; pick(R_PIC); action(); CHECK(wrong && !sending, "no such file: %s", wrong);
  static const struct { int w, h, depth, down; } b[] = { { 320, 256, 24, 0 }, { 320, 256, 24, 1 }, { 640, 480, 24, 0 }, { 480, 360, 32, 0 }, { 100, 75, 24, 0 } };
  for (int m = 0; m < 3; m++) for (unsigned i = 0; i < 5; i++) for (int late_ = 0; late_ < 2; late_++) {
    if (late_ && i > 2) continue;
    slow_read = late_ ? 40 : 0; while (mode != m) pick(R_MODE); make(b[i].w, b[i].h, b[i].depth, b[i].down); reads = opens = closes = 0; go("a BMP"); double w, a; receive(m, &w, &a);
    if (i == 0) printf("  %-10s %.1f s, off by %.1f of 255 at most, %.2f on the average%s, %d reads\n", modes[m].name, n_air / 13200., w, a, late_ ? ", 3 ms a read" : "", reads);
    CHECK(opens == 1 && closes == 1 && a < (i < 2 ? 1.6 : i == 4 ? 17 : 7) && w < (i < 2 ? 3 : i == 4 ? 40 : 12), "%s, BMP %d%s: %.1f, %.2f", modes[m].name, i, late_ ? ", slow" : "", w, a);
  }
  slow_read = 0; while (mode) pick(R_MODE); make(320, 256, 24, 0); key_at = 500000; go("with a key in between"); { double w, a; receive(0, &w, &a); CHECK(a < 2, "a key: goes on in the right place: %.2f", a); }
  make(700, 20, 24, 0); action(); CHECK(wrong && !sending, "too wide"); make(320, 256, 24, 0); bmp[30] = 1; action(); CHECK(wrong && !sending, "compressed"); free(bmp); bmp = NULL;
  // Its own picture, with the callsign; printed small
  to_type = ""; pick(R_PIC); CHECK(!name[0], "no name"); go("its own"); double t0 = 910;
  for (int i = 0; i < 8; i++) { static const int c[8][3] = { { 1, 1, 1 }, { 1, 1, 0 }, { 0, 1, 1 }, { 0, 1, 0 }, { 1, 0, 1 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 0, 0 } }; double at = t0 + 50 * 446.446 + 5.434; for (int k = 0; k < 3; k++) { double v = scan(at + (k == 1 ? 0 : k == 2 ? 147.004 : 294.008), 146.432, i * 40 + 20); CHECK(fabs(v - 255 * c[i][k]) < 2, "bar %d: %.0f", i, v); } }
  for (int y = 229; y < 256; y += 3) { printf("    "); for (int x = 1; x < 120; x += 3) putchar(scan(t0 + y * 446.446 + 5.434, 146.432, x) > 128 ? '#' : ' '); printf("\n"); }
  // FM: the same tone
  static float hf[MOST]; memcpy(hf, air, sizeof hf); uint32_t n_hf = n_air; pick(R_AS); CHECK(freq[fm] == 144500000, "2 m"); go("FM"); CHECK(n_air == n_hf, "as long"); double ph = 0, off = 0;
  for (uint32_t i = 0; i < n_air; i++) { if (i) ph += hf[i] / 13200; double e = fabs(air[i] - 3000 * sin(2 * M_PI * ph)); if (e > off) off = e; } printf("  FM: within %.0f Hz of a 3 kHz swing by the same tone\n", off); CHECK(off < 60, "FM: %.0f off", off);
  mod.leave(); CHECK(!on_f, "left"); printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED"); return fails != 0;
}
