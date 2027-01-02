/* GrimoireVNA: host test of Meshtastic, modules/meshtas.c, fold_rx.h, and the firmware's tools.c (owner, 2027-01-02). GPL v3 or later. */
// The Fourier transform against one by the book, AES against FIPS 197's example. Then a LoRa sender written for the test
// (lora_tx.h) puts packets of 250 kHz on the made-up receiver, whose codec hears 96: every preset and coding rate, crystals
// up to 15 ppm off, weak ones; and Meshtastic's packets, encrypted as it does: a message, a place, a name, a battery, one
// with another key, damaged ones. Names and numbers are made up.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../firmware/measure/tools.c"
#include "../../modules/meshtas.c"
#include "../sim/radio.h"
#include "lora_tx.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { CHECK(!lo || port == 2, "port"); radio.gain = gain; return radio_tune(lo, uhz); }
static void t_tick(uint32_t ms) { (void)ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, (double)v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static char file_[20000]; static int n_file;
static int t_open(const char *a, int p) { if (strstr(a, ".SET")) return -1; CHECK(p == 1 && !strcmp(a, "MESHTAST.TXT"), "the file"); return 0; }
static int t_write(const void *p, uint32_t n) { if (n_file + (int)n < (int)sizeof file_) { memcpy(file_ + n_file, p, n); n_file += (int)n; file_[n_file] = 0; } return (int)n; }
static void t_close(void) {}
static int t_read(const char *a, uint32_t o, void *d, uint32_t n) { (void)a; (void)o; (void)d; (void)n; return -1; }
static int t_now(gv_time_t *t) { *t = (gv_time_t){ 2027, 1, 2, 12, 34, 56 }; return 1; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .fmt_fixed = t_fixed, .clock_ppb = t_ppb, .rx = t_rx, .rx_stream = radio_stream, .file_open = t_open, .file_write = t_write, .file_close = t_close, .file_read = t_read, .now = t_now, .turn = tool_turn, .fourier = tool_fourier, .aes = tool_aes, .lora = tool_lora };
#define AR 500000
static float turn_[AR * 5], size_[AR * 5]; static int na;
static double db(double c) { return 20 * log10(c / 32768) + 11.8; }
static void on_air(const uint8_t *p, int n, int cr, double ppm, double counts) {
  static float w[AR * 5]; int k = lora_send(w, AR * 5 - 20000, AR, p, n, cr, freq, ppm); na = 0;
  for (int i = 0; i < 2000 + rand() % 9000; i++) { turn_[na] = 0; size_[na++] = 0; } for (int i = 0; i < k; i++) { turn_[na] = w[i]; size_[na++] = 1; } for (int i = 0; i < 4000; i++) { turn_[na] = 0; size_[na++] = 0; }
  memset(&radio.sig, 0, sizeof radio.sig); radio.at = 0; radio.noise = 1.07; radio.sig[0].f = freq; radio.sig[0].a = counts; radio.n = 1; radio.turn = turn_; radio.size = size_; radio.n_wave = na; radio.wave_rate = AR; radio.wide = 1;
}
static void look(void) {
  gv_view_t v; memset(&v, 0, sizeof v); build(&v);
  CHECK(v.n_rows <= GV_ROWS && strlen(note) < sizeof note && strlen(title) < sizeof title, "view");
  for (int i = 0; i < 8; i++) CHECK(strlen(rv[i]) < sizeof rv[i], "row");
  for (int i = 0; i < n_heard; i++) CHECK(strlen(lab[i]) < sizeof lab[i] && strlen(heard[i].what) <= KEEPS, "label");
}
static uint8_t kept_[256]; static int n_kept;
static void run_(void) { double end = (double)na / AR + 0.02; while (radio.at < end) { radio_run(40); if (fold_full) { memcpy(kept_, lo.buf, 255); n_kept = lo.len; } tick(); look(); } }
// A packet as Meshtastic makes it
static uint8_t pk[256];
static int packet(uint32_t from, uint32_t to, uint32_t id, int left, int start, int port, const uint8_t *d, int n, int spoil) {
  uint8_t *q = pk; memcpy(q, &to, 4); memcpy(q + 4, &from, 4); memcpy(q + 8, &id, 4); q[12] = (uint8_t)(left | start << 5); q[13] = 8; q[14] = q[15] = 0; q += 16;
  *q++ = 8; *q++ = (uint8_t)port; *q++ = 0x12; if (n > 127) { *q++ = (uint8_t)(n | 128); *q++ = (uint8_t)(n >> 7); } else *q++ = (uint8_t)n; memcpy(q, d, (size_t)n); q += n; *q++ = 0x48; *q++ = 1;
  const int all = (int)(q - pk) - 16;
  for (int i = 0; i < all; i += 16) { uint8_t s[16] = { 0 }, key[16]; memcpy(key, public_key, 16); key[3] ^= (uint8_t)spoil; memcpy(s, &id, 4); memcpy(s + 8, &from, 4); s[15] = (uint8_t)(i / 16); tool_aes(key, s); for (int k = i; k < all && k < i + 16; k++) pk[16 + k] ^= s[k - i]; }
  return 16 + all;
}

#define WITAJ "Witaj \xC5\x9Bwiecie, this is a long message that goes on for a while"

int main(void) {
  srand(7);
  // The firmware's tools
  { uint8_t k[16], b[16]; static const uint8_t is[16] = { 0x69, 0xc4, 0xe0, 0xd8, 0x6a, 0x7b, 0x04, 0x30, 0xd8, 0xcd, 0xb7, 0x80, 0x70, 0xb4, 0xc5, 0x5a }; for (int i = 0; i < 16; i++) { k[i] = (uint8_t)i; b[i] = (uint8_t)(i * 17); } tool_aes(k, b); CHECK(!memcmp(b, is, 16), "AES, FIPS 197 C.1"); }
  for (int go = 0; go < 40; go++) {
    const int n = go & 1 ? 128 : 256;
    uint32_t z[256], e[2]; double x[256][2], most = 0, all = 0; int at = 0;
    const int f = rand() % n; const double a = go < 4 ? 22000 : 3000, r = go < 4 ? 0 : 3000;
    for (int i = 0; i < n; i++) { const double p = 2 * M_PI * f * i / n + go; x[i][0] = rint(a * cos(p) + r * (rand() / (double)RAND_MAX - .5)); x[i][1] = rint(a * sin(p) + r * (rand() / (double)RAND_MAX - .5)); z[i] = (uint32_t)((int)x[i][0] & 0xFFFF) | (uint32_t)(int)x[i][1] << 16; }
    for (int k = 0; k < n; k++) { double re = 0, im = 0; for (int i = 0; i < n; i++) { const double p = -2 * M_PI * k * i / n; re += x[i][0] * cos(p) - x[i][1] * sin(p); im += x[i][0] * sin(p) + x[i][1] * cos(p); } re /= 8 * n; im /= 8 * n; const double w = re * re + im * im; all += w; if (w > most) { most = w; at = k; } }
    const int got = tool_fourier(z, n, e); CHECK(got == at && fabs(e[0] - most) < 0.01 * most && fabs(e[1] - all) < 0.02 * all + 300, "a transform: place %d, %d; %u, %.0f; %u, %.0f", got, at, e[0], most, e[1], all);
  }
  CHECK(meshtas_header_init(&t_api) != 0, "starts"); look();
  for (int s = 0; s < 6; s++) {
    ltx_as.sf = presets[s].sf; ltx_as.bw = s == 1 ? 125000 : 250000; ltx_as.a = 16; ltx_as.b = (1 << ltx_as.sf) - 40;
    CHECK(preset == s, "preset"); action(); CHECK(hearing, "listens");
    int good = 0, all = 0;
    for (int i = 0; i < (s ? 12 : 16); i++) {
      int n = 16 + (i < 3 ? i : rand() % (s > 1 ? 200 : s ? 40 : 100)); for (int k = 0; k < n; k++) pk[k] = (uint8_t)rand();
      const double ppm = (rand() % 3001 - 1500) / 100.; const uint32_t was = n_all; n_kept = 0; on_air(pk, n, 1 + i % 4, ppm, 100); run_();
      const int ok = n_all == was + 1 && n_kept == n && !memcmp(kept_ , pk, 16); good += ok; all++;
      CHECK(ok && fabs(fold_p.ppm - ppm) < 0.5 && abs(heard[0].dbm - (int)lrint(db(100))) <= 3, "%s: %d bytes at 4/%d, %+.1f ppm: %s, %.1f ppm, %d dBm", presets[s].name, n, 5 + i % 4, ppm, ok ? "read" : "not read", fold_p.ppm, heard[0].dbm);
    }
    printf("  %s: %d of %d, every coding rate, up to 15 ppm off, at %.0f dBm\n", presets[s].name, good, all, db(100));
    for (double c = s == 5 ? 9 : s == 4 ? 4.5 : s > 1 ? 2.8 : 1.8, k = 0; k < (s ? 2 : 3); k++, c /= 1.41) { int g = 0; for (int i = 0; i < 10; i++) { for (int j = 0; j < 40; j++) pk[j] = (uint8_t)rand(); const uint32_t was = n_all; on_air(pk, 40, 1, (rand() % 2001 - 1000) / 100., c); run_(); g += n_all == was + 1; } printf("    %6.1f dBm: %d of 10\n", db(c), g); if (!k) CHECK(g >= 9, "%s at %.1f dBm: %d", presets[s].name, db(c), g); }
    action(); pick(1);
  }
  CHECK(preset == 0, "the presets in turn"); ltx_as.sf = 11; ltx_as.b = 2048 - 40; action(); n_file = 0; file_[0] = 0; n_heard = 0; n_all = 0;
  int n = packet(0x12345678, 0xFFFFFFFF, 0xCAFE0001, 2, 3, 1, (const uint8_t *)WITAJ, sizeof WITAJ - 1, 0); on_air(pk, n, 1, 4, 300); run_();
  CHECK(n_heard == 1 && heard[0].kind == TEXT && heard[0].from == 0x12345678 && heard[0].hops == 1 && heard[0].of == 3 && !strncmp(heard[0].what, "Witaj *wiecie, this", 19) && strlen(heard[0].what) == KEEPS, "a message: '%s', %d headers, %d damaged", heard[0].what, fold_heads, fold_bad);
  CHECK(strstr(file_, "2027-01-02 12:34:56 !12345678 to everybody, hops 1 of 3, -") && strstr(file_, "message: Witaj \xC5\x9Bwiecie, this is a long message that goes on for a while\r\n"), "and in the file: %s", file_);
  { uint8_t u[] = "\x0A\x09!12345678\x12\x0BKrakow Hill\x1A\x02KH"; n = packet(0x12345678, 0xFFFFFFFF, 2, 3, 3, 4, u, sizeof u - 1, 0); on_air(pk, n, 1, 0, 300); run_(); CHECK(heard[0].kind == NODE && !strcmp(heard[0].what, "Krakow Hill") && heard[0].hops == 0, "a node: '%s'", heard[0].what); look(); CHECK(!strcmp(lab[1], "Krakow Hill") && !strcmp(rv[1], "Witaj *wiecie, this i"), "its name from now on: %s: %s", lab[1], rv[1]); }
  { uint8_t u[16]; int32_t a = 500625000, b = -199375000; u[0] = 0x0D; memcpy(u + 1, &a, 4); u[5] = 0x15; memcpy(u + 6, &b, 4); u[10] = 0x18; u[11] = 0xDC; u[12] = 1; n = packet(0x0A0B0C0D, 0x12345678, 3, 3, 3, 3, u, 13, 0); on_air(pk, n, 1, 0, 300); run_(); CHECK(heard[0].kind == PLACE && !strcmp(heard[0].what, "50.0625N 19.9375W, 220 m"), "a place: '%s'", heard[0].what); }
  { uint8_t u[] = { 0x0D, 1, 2, 3, 4, 0x12, 7, 0x08, 87, 0x15, 0, 0, 0, 0 }; float v = 4.05f; memcpy(u + 10, &v, 4); n = packet(0x0A0B0C0D, 0xFFFFFFFF, 4, 3, 3, 67, u, sizeof u, 0); on_air(pk, n, 1, 0, 300); run_(); CHECK(heard[0].kind == VALUES && !strcmp(heard[0].what, "battery 87 %, 4.05 V"), "a battery: '%s'", heard[0].what); }
  { uint8_t u[] = { 0x1A, 15, 0x0D, 0, 0, 0, 0, 0x15, 0, 0, 0, 0, 0x1D, 0, 0, 0, 0 }; float v[3] = { -3.5f, 81, 1013 }; memcpy(u + 3, v, 4); memcpy(u + 8, v + 1, 4); memcpy(u + 13, v + 2, 4); n = packet(0x0A0B0C0D, 0xFFFFFFFF, 5, 3, 3, 67, u, sizeof u, 0); on_air(pk, n, 1, 0, 300); run_(); CHECK(!strcmp(heard[0].what, "\xE2\x88\x92" "3.5 \xC2\xB0" "C, 81 %, 1013 hPa"), "the weather: '%s'", heard[0].what); }
  n = packet(0x0A0B0C0D, 0xFFFFFFFF, 6, 3, 3, 70, (const uint8_t *)"", 0, 0); on_air(pk, n, 1, 0, 300); run_(); CHECK(heard[0].kind == OTHER && !strcmp(heard[0].what, "kind 70"), "another kind: %s", heard[0].what); CHECK(n_heard == HEARD, "the list is full");
  n = packet(0x0A0B0C0D, 0x12345678, 7, 3, 3, 1, (const uint8_t *)"secret", 6, 1); on_air(pk, n, 1, 0, 300); run_(); CHECK(heard[0].kind == CLOSED && !strstr(file_, "secret") && strstr(file_, "encrypted: "), "another key: %s", heard[0].what);
  pick(2); look(); CHECK(detail == 3 && !strcmp(note, heard[2].what) && !strcmp(rv[2], "everybody"), "its page"); on_air(pk, n, 1, 0, 300); run_(); CHECK(detail == 4, "another comes: the page stays with its packet"); action(); CHECK(!detail && hearing, "LIST");
  { const uint32_t was = n_all; const uint16_t b = fold_bad; on_air(pk, n, 1, 0, 300); for (int i = na - 90000; i < na - 60000; i++) size_[i] = 0; run_(); CHECK(n_all == was && fold_bad == b + 1, "a hole in it: damaged, not shown (%d)", fold_bad - b); }
  { const uint32_t was = n_all; on_air(pk, 9, 1, 0, 300); run_(); CHECK(n_all == was && !fold_full, "too short to be one"); on_air(pk, n, 1, 0, 300); run_(); CHECK(n_all == was + 1, "and the next is heard"); }
  { const uint32_t was = n_all; memset(size_, 0, sizeof size_); na = AR * 5; radio.n_wave = na; for (int k = 0; k < 4; k++) { radio.at = 0; run_(); } CHECK(n_all == was, "20 s of noise: nothing"); }
  // Whatever comes, nothing is read past its end
  for (int k = 0; k < 200000; k++) { uint8_t *b = malloc(64), h[16] = { 0 }; const int m = rand() % 64; for (int i = 0; i < 16; i++) h[i] = 0; uint8_t s[16]; for (int i = 0; i < m; i++) { if (!(i & 15)) { memset(s, 0, 16); s[15] = (uint8_t)(i >> 4); tool_aes(public_key, s); } b[i] = (uint8_t)((i ? i == 1 ? "\x01\x03\x04\x43\x05"[rand() % 5] : i == 2 ? 0x12 : i == 3 ? m - 4 + rand() % 2 : rand() % 3 ? rand() % 40 : rand() : 8) ^ s[i & 15]); } uint8_t *c = realloc(b, (size_t)(m ? m : 1)); heard[0].what[0] = 0; read(c, m, h); CHECK(strlen(heard[0].what) <= KEEPS, "it fits"); free(c); }
  mod.leave(); CHECK(!radio.lo, "left"); printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED"); return fails != 0;
}
