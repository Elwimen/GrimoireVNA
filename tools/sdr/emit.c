/* GrimoireVNA: what a sending module gives the clock chip, as a file, for a decoder on the PC (tools/sdr/check.py). GPL v3 or later. */
// cc -DMODULE='"../../modules/packet.c"' -DINIT=packet_header_init ...; the setup is in SETUP, run after init.
// Out: int32 pairs a step: the offset from the carrier in millihertz (INT32_MIN: off) as the chip makes it, in its steps
// of 26 Hz over the division, and the steps a second.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include MODULE
static FILE *out; static uint32_t f_now, now_ms = 3600000; static int d_now = -1; static char station_[2][12];
static uint32_t t_tx(uint32_t f, int d) { f_now = f; d_now = d; return f; }
static int32_t chip(int32_t mhz) { uint32_t r = 0; while ((f_now << r) < 700000u && r < 7) r++; uint32_t d = f_now > 150000000u ? 4 : (900000000u / (f_now << r)) & ~1u; if (d > 900) d = 900;
  double step = 26000.0 / (d << r); return (int32_t)lrint(lrint(mhz / step) * step); }
static void write_(int32_t v, int32_t rate) { fwrite(&v, 4, 1, out); fwrite(&rate, 4, 1, out); }
static int t_stream(int32_t (*nx)(uint32_t), uint32_t rate, uint32_t *late) {
  int32_t over = 0; uint32_t n = 0; if (late) *late = 0;
  for (;; n++) { int32_t v = nx(n); if (v == GV_TX_END) break; if (v != GV_TX_OFF) { v += over; int32_t is = chip(v); over = v - is; v = is; } write_(v, (int32_t)rate); }
  now_ms += (uint32_t)(n * 1000ull / rate); return 1; }
static int t_play(int32_t (*nx)(uint32_t)) { return t_stream(nx, 4000, 0); }
static void t_tick(uint32_t ms) { (void)ms; }
static uint32_t t_ms(void) { return now_ms++; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static const char *t_station(int w, const char *s) { if (s) snprintf(station_[w], 12, "%s", s); return station_[w]; }
static void t_text(const char *q, char *b, int n, void (*done)(void)) { (void)q; (void)b; (void)n; done(); }
static int t_read(const char *a, uint32_t o, void *d, uint32_t n) { char p[200]; snprintf(p, sizeof p, "%s/%s", getenv("CARD") ? getenv("CARD") : ".", a); FILE *f = fopen(p, "rb"); if (!f) return -1; fseek(f, (long)o, SEEK_SET); int k = (int)fread(d, 1, n, f); fclose(f); return k; }
static int t_open(const char *a, int p) { (void)a; (void)p; return -1; }
static int t_now(gv_time_t *t) { uint32_t s = now_ms / 1000; *t = (gv_time_t){ 2027, 1, 2, (uint8_t)(s / 3600 % 24), (uint8_t)(s / 60 % 60), (uint8_t)(s % 60) }; return 1; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .fmt_fixed = t_fixed, .clock_ppb = t_ppb, .ms = t_ms,
  .tx = t_tx, .tx_play = t_play, .tx_stream = t_stream, .text = t_text, .station = t_station, .file_read = t_read, .file_open = t_open, .now = t_now };
int main(int argc, char **argv) {
  out = fopen(argc > 1 ? argv[1] : "out.i32", "wb");
  if (!INIT(&t_api)) { fprintf(stderr, "no start\n"); return 1; }
  strcpy(station_[0], "SP9ABC-9"); strcpy(station_[1], "JO90XB");
  tick();
  SETUP
  action();
  for (long i = 0; i < 400000 && ftell(out) == 0; i++) tick();
  gv_view_t v; memset(&v, 0, sizeof v); build(&v);
  fprintf(stderr, "%ld steps at %u Hz; %s\n", ftell(out) / 8, f_now, v.note ? v.note : "");
  return ftell(out) == 0;
}
