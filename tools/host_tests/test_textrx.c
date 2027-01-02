/* GrimoireVNA: host test of Text, modules/textrx.c (owner, 2027-01-02). GPL v3 or later. */
// Senders written for the test put Morse, RTTY and Navtex on the made-up receiver (tools/sim/radio.h), off the
// frequency, in noise, by different hands; what the module shows and keeps is compared with what was sent. The Navtex
// sender makes its own code from the rule of ITU-R M.625 (each character twice, five apart). Noise alone: nearly nothing.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/textrx.c"
#include "../sim/radio.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { CHECK(!lo || port == 2, "port"); radio.gain = gain; return radio_tune(lo, uhz); }
static uint32_t t_ms(void) { return (uint32_t)(radio.at * 1000); }
static void t_tick(uint32_t ms) { (void)ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static char file_[20000]; static int n_file;
static int t_open(const char *a, int p) { if (strstr(a, ".SET")) return -1; CHECK(p == 1 && !strcmp(a, "TEXT.TXT"), "the file"); return 0; }
static int t_write(const void *p, uint32_t n) { if (n_file + (int)n < (int)sizeof file_) { memcpy(file_ + n_file, p, n); n_file += (int)n; file_[n_file] = 0; } return (int)n; }
static void t_close(void) {}
static int t_read(const char *a, uint32_t o, void *d, uint32_t n) { (void)a; (void)o; (void)d; (void)n; return -1; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .fmt_fixed = t_fixed, .clock_ppb = t_ppb, .ms = t_ms, .rx = t_rx, .rx_stream = radio_stream, .file_open = t_open, .file_write = t_write, .file_close = t_close, .file_read = t_read };

#define AR 12000
#define MOST (AR * 200)
static float turn_[MOST], size_[MOST]; static int na; static double ph, lev, owed;
static void put(double hz, double size, double s) { owed += s * AR; for (; owed >= 1 && na < MOST; owed--) { ph += hz / AR; lev += (size - lev) * 0.05; turn_[na] = (float)ph; size_[na++] = (float)lev; } }   // edges of some 2 ms
static void begin(void) { na = 0; ph = lev = owed = 0; }
static void run_(double f, double counts, double noise) {
  memset(&radio, 0, sizeof radio); radio.noise = noise; radio.sig[0].f = f; radio.sig[0].a = counts; radio.n = 1; radio.turn = turn_; radio.size = size_; radio.n_wave = na; radio.wave_rate = AR;
  n_file = 0; file_[0] = 0; n_pend = 0; listen(); CHECK(hearing, "listens");
  while (radio.at < (double)na / AR + 0.5) { radio_run(100); tick(); gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(strlen(note) < sizeof note && strlen(title) < sizeof title, "view"); for (int i = 0; i < v.n_lines; i++) CHECK(strlen(v.lines[i]) <= GV_LINE, "line"); }
  stop();
}
static double db(double counts) { return 20 * log10(counts / 32768) + 11.8; }
// How many letters are wrong in the best place of it: the edit distance of `want` to any part of the file
static int wrong_(const char *want) {
  static int d[2][20001]; int w = (int)strlen(want), best = 1 << 20;
  for (int j = 0; j <= n_file; j++) d[0][j] = 0;
  for (int i = 1; i <= w; i++) { d[i & 1][0] = i; for (int j = 1; j <= n_file; j++) { int a = d[~i & 1][j - 1] + (want[i - 1] != file_[j - 1]), b = d[~i & 1][j] + 1, c = d[i & 1][j - 1] + 1; d[i & 1][j] = a < b ? a < c ? a : c : b < c ? b : c; } }
  for (int j = 0; j <= n_file; j++) if (d[w & 1][j] < best) best = d[w & 1][j];
  return best;
}
static const char *const M[] = { ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--..",
  "-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----." };
static double hand(double h) { return 1 + h * (2.0 * rand() / RAND_MAX - 1); }
static void send_morse(const char *s, double off, double wpm, double h) {
  begin(); double u = 1.2 / wpm; put(off, 0, 1);
  for (; *s; s++) {
    if (*s == ' ') { put(off, 0, 4 * u * hand(h)); continue; }
    for (const char *c = *s == '/' ? "-..-." : *s == '?' ? "..--.." : M[*s >= 'A' ? *s - 'A' : *s - '0' + 26]; *c; c++) { put(off, 1, (*c == '-' ? 3 : 1) * u * hand(h)); put(off, 0, u * hand(h)); }
    put(off, 0, 2 * u * hand(h));
  }
  put(off, 0, 1);
}
static void send_rtty(const char *s, double off, double bd, double sh, int lower) {
  static const char l[] = "\1E\nA SIU\rDRJNFCKTZLWHYPQOBG\1MXV\1", f[] = "\1" "3\n- '87\r\1" "4\1,!:(5+)2#6019?&\1./=\1";
  begin(); double up = off + (lower ? -sh : sh) / 2, dn = 2 * off - up; int fg = 0; put(up, 1, 1.5);
  for (; *s; s++) {
    int c = -1, sf = fg;
    for (int k = 1; k < 32 && c < 0; k++) if (l[k] == *s) { c = k; sf = k == 4 || k == 2 || k == 8 ? fg : 0; }
    for (int k = 1; k < 32 && c < 0; k++) if (f[k] == *s) { c = k; sf = 1; }
    int seq[2], n = 0; if (sf != fg) { seq[n++] = sf ? 27 : 31; fg = sf; } seq[n++] = c; if (c == 4) fg = 0;
    for (int i = 0; i < n; i++) { put(dn, 1, 1 / bd); for (int b = 0; b < 5; b++) put(seq[i] >> b & 1 ? up : dn, 1, 1 / bd); put(up, 1, 1.5 / bd); }
  }
  put(up, 1, 0.5);
}
static void send_navtex(const char *s, double off, int inverted, double late) {
  static const char l[] = "JFCKWYPQGMXVASIUDREN ZLH\nOBT\r", f[] = "'!:(2601&./;-\a87$43, \")#\n9?5\r";
  static const uint8_t code_[] = { 0x17, 0x1B, 0x1D, 0x1E, 0x27, 0x2B, 0x2D, 0x2E, 0x35, 0x39, 0x3A, 0x3C, 0x47, 0x4B, 0x4D, 0x4E, 0x53, 0x55, 0x56, 0x59, 0x5C, 0x63, 0x65, 0x69, 0x6C, 0x71, 0x72, 0x74, 0x78 };
  static uint8_t o[4000]; int n = 0, fg = 0;
  for (; *s; s++) { const char *a = strchr(l, *s), *b = strchr(f, *s); if (!a && !fg) { o[n++] = 0x36; fg = 1; } else if (!b && fg) { o[n++] = 0x5A; fg = 0; } o[n++] = code_[a ? a - l : b - f]; }
  begin(); put(off - 85, 1, 0.3 + late);
  for (int i = -24; i < n + 2; i++) {
    int two[2] = { i < 0 ? 0x66 : i < n ? o[i] : 0x6A, i < 2 ? 0x0F : o[i - 2] };
    for (int k = 0; k < 2; k++) for (int b = 0; b < 7; b++) put(off + ((two[k] >> b & 1) ^ inverted ? 85 : -85), 1, 0.01);
  }
  put(off, 0, 0.5);
}

int main(void) {
  CHECK(textrx_header_init(&t_api) != 0, "starts"); srand(5);
  static const char cq[] = "CQ CQ DE SP9ABC SP9ABC PSE K THE QUICK BROWN FOX JUMPS OVER 13 LAZY DOGS 73 TU";
  printf("Morse\n"); mode = M_MORSE;
  static const struct { double wpm, off, counts, hand; int most; } m[] = { { 15, 0, 300, 0, 2 }, { 20, 400, 30, 0.1, 3 }, { 12, -700, 3, 0.2, 4 }, { 30, 150, 30, 0, 4 }, { 40, 0, 30, 0, 5 }, { 7, 900, 30, 0.1, 2 }, { 20, 250, 0.5, 0, 4 }, { 20, 250, 0.25, 0, 8 } };
  for (unsigned i = 0; i < sizeof m / sizeof m[0]; i++) {
    send_morse(cq, m[i].off, m[i].wpm, m[i].hand); run_(7030000, m[i].counts, 1.07); int w = wrong_(cq);
    printf("  %2.0f WPM, %+4.0f Hz, %6.1f dBm, hand %.0f %%: %d of %d wrong, %u WPM: %s\n", m[i].wpm, m[i].off, db(m[i].counts), m[i].hand * 100, w, (int)strlen(cq), 1200u / unit, file_); CHECK(w <= m[i].most, "%d wrong", w);
  }
  printf("RTTY\n"); mode = M_RTTY;
  static const char ry[] = "RYRYRY CQ DE SP9ABC UR RST 599 IN KRAKOW QTH? 73 (TEST) 12345";
  static const struct { int b, s, low; double off, counts; int most; } r[] = { { 0, 0, 0, 0, 300, 0 }, { 0, 0, 0, 330, 30, 1 }, { 0, 0, 1, -500, 30, 1 }, { 1, 1, 0, 200, 30, 1 }, { 2, 0, 0, 0, 30, 1 }, { 1, 2, 0, -300, 30, 1 }, { 0, 0, 0, 100, 0.7, 3 }, { 0, 0, 0, 100, 0.4, 12 } };
  for (unsigned i = 0; i < sizeof r / sizeof r[0]; i++) {
    baud = (uint8_t)r[i].b; shift_ = (uint8_t)r[i].s; low = (uint8_t)r[i].low; send_rtty(ry, r[i].off, r[i].b == 0 ? 45.45 : bauds[baud] / 100., shifts[shift_], low); run_(14085000, r[i].counts, 1.07); int w = wrong_(ry + 10);
    printf("  %.2f baud, %u Hz%s, %+4.0f Hz, %6.1f dBm: %d wrong: %s\n", bauds[baud] / 100., shifts[shift_], low ? ", the other way" : "", r[i].off, db(r[i].counts), w, file_); CHECK(w <= r[i].most, "%d wrong", w);
  }
  printf("Navtex\n"); mode = M_NAVTEX;
  static const char nx[] = "ZCZC LA42\r\nNAVAREA ONE 123/27\r\nDRIFTING BUOY 54-32.1N 018-40.5E.\r\nALL SHIPS KEEP CLEAR\r\nNNNN\r\n";
  static char want[200]; int k = 0; for (const char *p = nx; *p; p++) if (*p != '\r') want[k++] = *p;
  static const struct { double off, counts, late; int inv, most; } x[] = { { 0, 300, 0, 0, 0 }, { 60, 30, 0.0033, 0, 0 }, { -400, 30, 0.007, 1, 0 }, { 30, 1, 0.005, 0, 3 }, { 30, 0.6, 0.005, 0, 12 } };
  for (unsigned i = 0; i < sizeof x / sizeof x[0]; i++) {
    send_navtex(nx, x[i].off, x[i].inv, x[i].late); run_(518000, x[i].counts, 1.07); int w = wrong_(want + 5);
    printf("  %+4.0f Hz%s, %6.1f dBm: %d wrong\n", x[i].off, x[i].inv ? ", the other way" : "", db(x[i].counts), w); CHECK(w <= x[i].most, "%d wrong: %s", w, file_);
    if (!i) for (int j = 0; j < n_lines; j++) printf("    |%s|\n", text_[(first + j) % GV_LINES]);
  }
  printf("nothing but noise, 60 s each\n");
  for (mode = 0; mode < M_N; mode++) { begin(); put(0, 0, 60); baud = shift_ = low = 0; run_(freq[mode], 0, 1.07); printf("  %s: %d letters\n", modes[mode], n_file); CHECK(n_file <= (mode == M_RTTY ? 40 : 25), "%s: %d letters out of noise", modes[mode], n_file); }
  // Long text: wrapped by words, the last lines kept
  mode = M_MORSE; n_lines = first = col = 0; hearing = 0; n_pend = 0;
  for (int i = 0; i < 400; i++) { char s[12]; sprintf(s, "W%d ", i); for (char *p = s; *p; p++) show(*p); }
  CHECK(n_lines == GV_LINES && strstr(text_[(first + GV_LINES - 1) % GV_LINES], "W399"), "scrolls: %s", text_[(first + GV_LINES - 1) % GV_LINES]);
  for (int i = 0; i < GV_LINES; i++) CHECK(text_[i][0] == 'W' && strlen(text_[i]) <= GV_LINE, "by words: '%s'", text_[i]);
  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED"); return fails != 0;
}
