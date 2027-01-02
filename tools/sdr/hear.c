/* GrimoireVNA: what a receiving module makes of a signal another program made (tools/sdr/check.py). GPL v3 or later. */
// cc -DMODULE='"../../modules/packet.c"' -DINIT=packet_header_init -DSETUP='...' -DSTART='key2();'
// hear SIGNAL RATE HZ DBM: float32 pairs, the phase in turns and the size (1: full), RATE a second, put on HZ at PORT 2
// with DBM, through the made-up receiver of tools/sim/radio.h and the firmware's own stream. What the module writes to
// the card, and its last view, go to the output.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../firmware/measure/tools.c"
#include MODULE
#include "../sim/radio.h"
static uint32_t t_tx(uint32_t f, int d) { (void)d; return f; }
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { (void)port; radio.gain = gain; return radio_tune(lo, uhz); }
static void t_tick(uint32_t ms) { (void)ms; }
static uint32_t t_ms(void) { return (uint32_t)(radio.at * 1000); }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static const char *t_station(int w, const char *s) { (void)w; (void)s; return ""; }
static int t_open(const char *a, int p) { (void)p; return strstr(a, ".SET") ? -1 : 0; }
static int t_write(const void *p, uint32_t n) { fwrite(p, 1, n, stdout); return (int)n; }
static void t_none(void) {}
static int t_read(const char *a, uint32_t o, void *d, uint32_t n) { (void)a; (void)o; (void)d; (void)n; return -1; }
static int t_now(gv_time_t *t) { (void)t; return 0; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .fmt_fixed = t_fixed, .clock_ppb = t_ppb, .ms = t_ms, .tx = t_tx,
  .station = t_station, .file_read = t_read, .file_open = t_open, .file_write = t_write, .file_close = t_none, .redraw = t_none, .now = t_now, .rx = t_rx, .turn = tool_turn, .fourier = tool_fourier, .aes = tool_aes, .lora = tool_lora, .rx_stream = radio_stream, .rx_demod = radio_demod, .rx_samples = radio_samples };
int main(int argc, char **argv) {
  if (argc < 5) return 2;
  FILE *f = fopen(argv[1], "rb"); if (!f) return 2;
  fseek(f, 0, SEEK_END); int n = (int)(ftell(f) / 8); rewind(f);
  float *in = malloc(8u * (size_t)n), *turn = malloc(4u * (size_t)n), *size = malloc(4u * (size_t)n);
  if (fread(in, 8, (size_t)n, f) != (size_t)n) return 2;
  for (int i = 0; i < n; i++) { turn[i] = in[2 * i]; size[i] = in[2 * i + 1]; }
  if (!INIT(&t_api)) return 2;
  double hz = atof(argv[3]); (void)hz;
  SETUP
  radio.noise = 1.07;                          // with the gain -129 dBm/Hz, as measured on the owner's unit
  radio.sig[0].f = hz; radio.sig[0].a = 32768 * pow(10, (atof(argv[4]) - 11.8) / 20); radio.n = 1;
  radio.turn = turn; radio.size = size; radio.n_wave = n; radio.wave_rate = atof(argv[2]);
  START
  for (double end = n / radio.wave_rate + 0.3; radio.at < end;) { radio_run(50); tick(); }
  gv_view_t v; memset(&v, 0, sizeof v); build(&v);
  printf("\n[%s] %s\n", v.title, v.note ? v.note : "");
  mod.leave();                                 // what it still holds goes to the card
  return 0;
}
