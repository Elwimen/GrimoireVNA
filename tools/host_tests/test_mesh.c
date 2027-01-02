/* GrimoireVNA: host test of Mesh, modules/mesh.c and lora_rx.h (owner, 2027-01-02). GPL v3 or later. */
// A LoRa sender written for the test (lora_tx.h) puts packets on the made-up receiver, at every coding rate and length, a
// crystal up to 12 ppm off, weak ones; then MeshCore's packets: a node's advert with its name and place, a message, one that
// came through others, a damaged one. SDRangel's modulator: tools/sdr/check.py mesh_in.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../firmware/measure/tools.c"
#include "../../modules/mesh.c"
#include "../sim/radio.h"
#include "lora_tx.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { CHECK(!lo || port == 2, "port"); radio.gain = gain; return radio_tune(lo, uhz); }
static void t_tick(uint32_t ms) { (void)ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static char file_[20000]; static int n_file;
static int t_open(const char *a, int p) { if (strstr(a, ".SET")) return -1; CHECK(p == 1 && !strcmp(a, "MESH.TXT"), "the file"); return 0; }
static int t_write(const void *p, uint32_t n) { if (n_file + (int)n < (int)sizeof file_) { memcpy(file_ + n_file, p, n); n_file += (int)n; file_[n_file] = 0; } return (int)n; }
static void t_close(void) {}
static int t_read(const char *a, uint32_t o, void *d, uint32_t n) { (void)a; (void)o; (void)d; (void)n; return -1; }
static int t_now(gv_time_t *t) { *t = (gv_time_t){ 2027, 1, 2, 12, 34, 56 }; return 1; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .clock_ppb = t_ppb, .rx = t_rx, .rx_stream = radio_stream, .file_open = t_open, .file_write = t_write, .file_close = t_close, .file_read = t_read, .now = t_now, .turn = tool_turn, .fourier = tool_fourier, .aes = tool_aes, .lora = tool_lora };
#define AR 250000
static float turn_[AR * 2], size_[AR * 2]; static int na;
static double db(double c) { return 20 * log10(c / 32768) + 11.8; }
static void on_air(const uint8_t *p, int n, int cr, double ppm, double counts) {
  static float w[AR * 2]; int k = lora_send(w, AR * 2 - 6000, AR, p, n, cr, 869618000, ppm); na = 0; for (int i = 0; i < 2000 + rand() % 1500; i++) { turn_[na] = 0; size_[na++] = 0; } for (int i = 0; i < k; i++) { turn_[na] = w[i]; size_[na++] = 1; } for (int i = 0; i < 1500; i++) { turn_[na] = 0; size_[na++] = 0; }
  memset(&radio.sig, 0, sizeof radio.sig); radio.at = 0; radio.noise = 1.07; radio.sig[0].f = 869618000; radio.sig[0].a = counts; radio.n = 1; radio.turn = turn_; radio.size = size_; radio.n_wave = na; radio.wave_rate = AR;
}
static void run_(void) { double end = (double)na / AR + 0.02; while (radio.at < end) { radio_run(40); tick(); gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(v.n_rows <= GV_ROWS && strlen(note) < sizeof note && strlen(title) < sizeof title, "view"); for (int i = 0; i < 10; i++) CHECK(strlen(rv[i]) < sizeof rv[i], "row"); for (int i = 0; i < n_heard; i++) CHECK(strlen(lab[i]) < sizeof lab[i], "label"); } }
static uint8_t pk[256];
static int advert(const char *who, int kind, double lat, double lon, int hops) { int n = 0; pk[n++] = 4 << 2 | 1; pk[n++] = (uint8_t)hops; for (int i = 0; i < hops; i++) pk[n++] = (uint8_t)(0xA0 + i); for (int i = 0; i < 100; i++) pk[n++] = (uint8_t)(i * 37 + 0x5C); pk[n++] = (uint8_t)(0x90 | kind); int32_t a = (int32_t)lrint(lat * 1e6), b = (int32_t)lrint(lon * 1e6); memcpy(pk + n, &a, 4); memcpy(pk + n + 4, &b, 4); n += 8; n += sprintf((char *)pk + n, "%s", who); return n; }

int main(void) {
  CHECK(mesh_header_init(&t_api) != 0, "starts"); srand(6); action(); CHECK(hearing, "listens");
  int good = 0, all = 0; for (int i = 0; i < 48; i++) { int n = i < 4 ? i + 2 : 2 + rand() % 250; for (int k = 0; k < n; k++) pk[k] = (uint8_t)rand(); double ppm = (rand() % 2401 - 1200) / 100.; uint32_t was = n_all; lora_p.len = 0; on_air(pk, n, 1 + i % 4, ppm, 100); run_(); int ok = n_all == was + 1 && lora_p.len == n && !memcmp(lora_p.data, pk, (size_t)n); good += ok; all++; CHECK(ok && fabs(lora_p.off - ppm) < 0.3, "%d bytes at 4/%d, %+.1f ppm: %s, %.1f ppm", n, 5 + i % 4, ppm, ok ? "read" : "not read", lora_p.off); }
  printf("  strong: %d of %d, 2 to 251 bytes, every coding rate, up to 12 ppm off\n", good, all);
  for (double c = 3.5; c > 1; c /= 1.26) { int g = 0; for (int i = 0; i < 20; i++) { for (int k = 0; k < 60; k++) pk[k] = (uint8_t)rand(); uint32_t was = n_all; on_air(pk, 60, 1, (rand() % 2001 - 1000) / 100., c); run_(); g += n_all == was + 1; } printf("  %6.1f dBm: %d of 20\n", db(c), g); if (c > 2.7) CHECK(g >= 19, "%.1f dBm: %d", db(c), g); }
  action(); action(); n_file = 0;
  int n = advert("KRAKOW HILL", 2, 50.0625, 19.9375, 3); on_air(pk, n, 4, 5, 300); run_(); printf("%.200s\n", file_);
  CHECK(n_heard == 1 && heard[0].type == 4 && heard[0].hops == 3 && !strcmp(heard[0].name, "KRAKOW HILL") && heard[0].lat == 50062500 && strstr(file_, "2027-01-02 12:34:56 advert, hops 3") && strstr(file_, "KRAKOW HILL, 50.0625N 19.9375E: 1103A0A1A2"), "an advert: '%s', %s", heard[0].name, file_);
  n = advert("\xF0\x9F\x8C\xB2 \xC5\x81ysa", 1, -33.5, -70.25, 0); on_air(pk, n, 1, 0, 300); run_(); CHECK(!strcmp(heard[0].name, "* *ysa") && heard[0].lon == -70250000, "a picture and a Polish letter in the name: '%s'", heard[0].name);
  uint8_t msg[] = { 2 << 2 | 2, 0x41, 1, 2, 0x77, 0x33, 9, 9, 1, 2, 3, 4, 5, 6, 7, 8 }; on_air(msg, sizeof msg, 4, 0, 300); run_(); CHECK(heard[0].type == 2 && heard[0].hops == 1 && heard[0].from == 0x33 && heard[0].to == 0x77, "a message, two bytes a hop: %02X to %02X, %d hops", heard[0].from, heard[0].to, heard[0].hops);
  pick(2); { gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(detail == 3 && v.n_rows == 9 && !strcmp(rv[5], "KRAKOW HILL") && !strcmp(rv[6], "repeater"), "its page: %s, %s", rv[5], rv[6]); } on_air(msg, sizeof msg, 4, 0, 300); run_(); CHECK(detail == 4, "another comes: the page stays with its packet"); action(); CHECK(!detail && hearing, "LIST");
  uint8_t odd[] = { 0xFF, 0xFF }; on_air(odd, 2, 4, 0, 300); run_(); CHECK(n_heard == 5, "nonsense, two bytes long: taken without harm");
  n = advert("X", 9, 0, 0, 0); pk[0] = 4 << 2; on_air(pk, 60, 2, 0, 300); run_(); CHECK(heard[0].type == 4 && !heard[0].name[0], "an advert cut short");
  { uint32_t was = n_all; uint16_t b = lora_bad; on_air(msg, sizeof msg, 1, 0, 300); for (int i = na - 9000; i < na - 7000; i++) size_[i] = 0; run_(); CHECK(n_all == was && lora_bad == b + 1, "a hole in it: damaged, not shown (%d)", lora_bad - b); }
  { uint32_t was = n_all; memset(size_, 0, sizeof size_); na = AR * 2; radio.at = 0; radio.n_wave = na; for (int k = 0; k < 10; k++) { radio.at = 0; run_(); } CHECK(n_all == was, "20 s of noise: nothing"); }
  mod.leave(); CHECK(!radio.lo, "left"); printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED"); return fails != 0;
}
