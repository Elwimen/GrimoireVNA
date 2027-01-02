/* GrimoireVNA: host test of Pictures, modules/picrx.c (owner, 2027-01-02). GPL v3 or later. */
// Senders written for the test: SSTV pictures with their header, after N7CXI's paper, and a weather fax with its start
// tone, phasing and stop; with a clock that is off, tuned wrong, in noise, as SSB and as FM. What is in the BMP the
// module writes is compared with what was sent, and so is what it shows.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/picrx.c"
#include "../sim/radio.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; if (fails < 40) { printf("  FAIL " __VA_ARGS__); printf("\n"); } } } while (0)
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { CHECK(!lo || port == 2, "port"); radio.gain = gain; return radio_tune(lo, uhz); }
static uint32_t t_ms(void) { return (uint32_t)(radio.at * 1000); }
static void t_tick(uint32_t ms) { (void)ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static uint8_t file_[1400000]; static int n_file, open_, files; static char fname[16];
static int t_open(const char *a, int p) { if (strstr(a, ".SET")) return -1; CHECK(!open_, "one at a time"); if (!p) { n_file = 0; strcpy(fname, a); files++; } else CHECK(p == 1 && !strcmp(a, fname), "behind it"); open_ = 1; return 0; }
static int t_write(const void *p, uint32_t n) { CHECK(open_ && n_file + (int)n <= (int)sizeof file_, "open"); memcpy(file_ + n_file, p, n); n_file += (int)n; return (int)n; }
static void t_close(void) { open_ = 0; }
static int t_read(const char *a, uint32_t o, void *d, uint32_t n) { (void)a; (void)o; (void)d; (void)n; return -1; }
static uint16_t shown[400][W]; static int n_shown;
static void t_pic(int y, const uint16_t *row) { CHECK(!open_ && y >= 0 && y < 400, "row %d", y); memcpy(shown[y], row, sizeof shown[0]); n_shown++; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .clock_ppb = t_ppb, .ms = t_ms, .rx = t_rx, .rx_stream = radio_stream, .file_open = t_open, .file_write = t_write, .file_close = t_close, .file_read = t_read, .picture = t_pic };

#define AR 48000
#define MOST (AR * 130)
static float turn_[MOST]; static int na; static double ph, sph, owed, clock_, tune; static int as_fm;
static void tone(double hz, double ms) { owed += ms * AR / 1000 * clock_; for (; owed >= 1 && na < MOST; owed--) { if (as_fm) { sph += hz / AR; ph += 3000 * sin(2 * M_PI * sph) / AR; } else ph += (hz + tune) / AR; turn_[na++] = (float)(ph - floor(ph / 1024) * 1024); } }
static void begin(double ppm, double t, int f) { na = 0; ph = sph = owed = 0; clock_ = 1 + ppm * 1e-6; tune = t; as_fm = f; }
static void rgb(int x, int y, double *c) { c[0] = 127 + 110 * sin(x * 0.05); c[1] = 127 + 110 * sin(y * 0.06 + 1); c[2] = 127 + 110 * sin((x + y) * 0.04 + 2); }
static void scan(double ms, int y, int what) { for (int x = 0; x < 320; x++) { double c[3], d[3], v; rgb(x, y, c); if (what < 3) v = c[what]; else if (what == 3) v = 16 + 0.003906 * (65.738 * c[0] + 129.057 * c[1] + 25.064 * c[2]); else { rgb(x, y ^ 1, d); for (int k = 0; k < 3; k++) c[k] = (c[k] + d[k]) / 2; v = 128 + 0.003906 * (what == 4 ? 112.439 * c[0] - 94.154 * c[1] - 18.285 * c[2] : -37.945 * c[0] - 74.494 * c[1] + 112.439 * c[2]); } tone(1500 + v * 3.1372549, ms / 320); } }
static void send(int m) {
  static const int vis[] = { 44, 60, 8 }; tone(1700, 400); tone(1900, 300); tone(1200, 10); tone(1900, 300); tone(1200, 30); int o = 0; for (int i = 0; i < 7; i++) { int b = vis[m] >> i & 1; o ^= b; tone(b ? 1100 : 1300, 30); } tone(o ? 1100 : 1300, 30); tone(1200, 30);
  if (m == 1) tone(1200, 9);
  for (int y = 0; y < (m == 2 ? 240 : 256); y++) {
    if (m == 0) { tone(1200, 4.862); tone(1500, 0.572); for (int k = 0; k < 3; k++) { scan(146.432, y, (k + 1) % 3); tone(1500, 0.572); } }
    else if (m == 1) { tone(1500, 1.5); scan(138.24, y, 1); tone(1500, 1.5); scan(138.24, y, 2); tone(1200, 9); tone(1500, 1.5); scan(138.24, y, 0); }
    else { tone(1200, 9); tone(1500, 3); scan(88, y, 3); tone(y & 1 ? 2300 : 1500, 4.5); tone(1900, 1.5); scan(44, y, y & 1 ? 5 : 4); }
  }
  tone(1500, 500);
}
static void listen_(int k, double f, double counts, double noise) {
  memset(&radio, 0, sizeof radio); radio.noise = noise; radio.sig[0].f = f; radio.sig[0].a = counts; radio.n = 1; radio.turn = turn_; radio.n_wave = na; radio.wave_rate = AR;
  kind = (uint8_t)k; files = n_shown = 0; n_file = 0; listen(); CHECK(hearing, "listens"); int i = 0;
  while (radio.at < (double)na / AR + 0.3) { radio_run(rand() % 5 ? 30 : 180); tick(); if (++i % 20 == 0) { gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(strlen(note) < sizeof note && strlen(title) < sizeof title && v.pic_h, "view"); } }   // now and then the screen takes its time
  CHECK(!lost, "%u gaps", lost);
}
static double db(double c) { return 20 * log10(c / 32768) + 11.8; }

int main(void) {
  CHECK(picrx_header_init(&t_api) != 0, "starts"); srand(3); CHECK(!freq[0] == 0, "a frequency"); freq[K_SSTV] = 14230000; freq[K_SSTV_FM] = 144500000;
  static const struct { int m; double ppm, tune, counts; int fm; double most; } c[] = { { 0, 0, 0, 300, 0, 4 }, { 0, 100, 40, 300, 0, 5 }, { 1, 0, 0, 300, 0, 4 }, { 1, -80, -60, 300, 0, 5 }, { 2, 0, 0, 300, 0, 8 }, { 2, 60, 30, 300, 0, 8 }, { 0, 50, 0, 10, 0, 7 }, { 1, 0, 20, 2, 0, 16 }, { 0, 50, 0, 300, 1, 5 }, { 2, 0, 0, 300, 1, 9 }, { 1, 0, 0, 20, 1, 7 } };
  for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
    begin(c[i].ppm, c[i].tune, c[i].fm); send(c[i].m); listen_(c[i].fm ? K_SSTV_FM : K_SSTV, c[i].fm ? 144500000 : 14230000, c[i].counts, 1.07);
    int rows_ = c[i].m == 2 ? 240 : 256; CHECK(files == 1 && !busy && n_file == 54 + 320 * 3 * rows_, "%s: %d files, %d bytes, line %d", modes[c[i].m].name, files, n_file, line);
    double e = 0, last = 0; int n = 0, nl = 0, scr = 0; if (n_file > 100000) for (int y = 0; y < rows_; y++) for (int x = 2; x < 318; x++) { double w[3]; rgb(x, y, w); for (int k = 0; k < 3; k++) { double d = fabs(file_[54 + (y * 320 + x) * 3 + 2 - k] - w[k]); e += d; n++; if (y > rows_ - 20) { last += d; nl++; } } const uint8_t *q = file_ + 54 + (y * 320 + x) * 3; scr += shown[y][x] != GV_RGB(q[2], q[1], q[0]); }
    printf("  %-10s %s %+4.0f ppm, %+3.0f Hz, %6.1f dBm: off by %.1f of 255 on the average, the last lines %.1f\n", modes[c[i].m].name, c[i].fm ? "FM " : "SSB", c[i].ppm, c[i].tune, db(c[i].counts), n ? e / n : -1, nl ? last / nl : -1);
    CHECK(n && e / n < c[i].most && last / nl < c[i].most * 1.5, "the picture"); CHECK(!scr, "the screen: %d other points", scr); stop();
  }
  // Two one after another; one stopped in the middle is filled up; noise and a carrier start nothing
  begin(0, 0, 0); send(2); send(2); listen_(K_SSTV, 14230000, 300, 1.07); CHECK(files == 2 && !busy, "two pictures: %d", files); stop();
  begin(0, 0, 0); send(2); na = AR * 15; listen_(K_SSTV, 14230000, 300, 1.07); CHECK(busy, "half a picture"); stop(); CHECK(n_file == 54 + 320 * 3 * 240, "filled up: %d", n_file);
  begin(0, 0, 0); tone(1900, 20000); listen_(K_SSTV, 14230000, 300, 1.07); CHECK(!files, "a carrier"); stop(); listen_(K_SSTV, 14230000, 0, 1.07); CHECK(!files, "noise"); stop();
  printf("fax\n");
  for (int i = 0; i < 2; i++) {                // a ramp, squares, a slanting line; once found by its tones, once from START
    begin(i ? 0 : 5, 0, 0); tone(1900, 300); if (!i) { for (int k = 0; k < 1500; k++) { tone(1500, 1 / .6); tone(2300, 1 / .6); } for (int k = 0; k < 60; k++) { tone(2300, 12.5); tone(1500, 475); tone(2300, 12.5); } }
    for (int y = 0; y < 120; y++) for (int x = 0; x < 452; x++) { int v = y < 30 ? x * 255 / 451 : y < 60 ? ((x / 30 + y / 10) & 1) * 255 : abs(x - y * 3) < 4 ? 0 : 255; tone(1500 + v * 3.1372549, 500. / 452); }
    if (!i) for (int k = 0; k < 2250; k++) { tone(1500, 1 / .9); tone(2300, 1 / .9); }
    freq[K_FAX] = 7878100; want_start = 0; memset(&radio, 0, sizeof radio); radio.noise = 1.07; radio.sig[0].f = 7878100; radio.sig[0].a = 100; radio.n = 1; radio.turn = turn_; radio.n_wave = na; radio.wave_rate = AR; kind = K_FAX; files = 0; listen(); if (i) key2();
    while (radio.at < (double)na / AR - (i ? 0.1 : 0)) { radio_run(40); tick(); } int found_ = rows; CHECK(files == 1, "a file"); if (!i) CHECK(!busy, "the stop tone ends it"); stop(); CHECK(n_file == 54 + 1024 + FAX_W * FAX_ROWS, "a whole BMP: %d", n_file);
    double best = 1e9; int at = 0, sh = 0; for (int r0 = 0; r0 < 40; r0++) for (int s = i ? -452 : -40; s <= (i ? 451 : 40); s += 1) { double e = 0; int n = 0; for (int y = 2; y < 58; y += 3) for (int x = 50; x < 850; x += 9) { int yy = y < 30 ? y : y, xx = x / 2, v = yy < 30 ? xx * 255 / 451 : ((xx / 30 + yy / 10) & 1) * 255; int q = (x + s + FAX_W) % FAX_W; e += abs(file_[1078 + (r0 + y / 2) * FAX_W + q] - v); n++; } if (e / n < best) { best = e / n; at = r0; sh = s; } }
    printf("  %s: %d rows, the picture from row %d, %d points to the side, off by %.1f\n", i ? "START" : "by its tones, phased", found_, at, sh, best); CHECK(best < 20 && (i || abs(sh) < 12), "the fax");
  }
  mod.leave(); CHECK(!radio.lo, "left"); printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED"); return fails != 0;
}
