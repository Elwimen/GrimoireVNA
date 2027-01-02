/* GrimoireVNA simulator: the receiver alone (firmware/measure/receiver.h), on the made-up radio of radio.h. GPL v3 or later. */
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "receiver.h"
#include "radio.h"
#include "input_hw.h"
#include "sim.h"
#include "hw_quirks.h"
float measured[2][SWEEP_POINTS_MAX][2];             // measure/sweep.c: the room rx_buffer() lends
void sim_radio(double err, double noise) { memset(&radio, 0, sizeof radio); radio.err = err; radio.noise = noise; }
void sim_radio_add(double f, double counts) { radio.sig[radio.n].f = f; radio.sig[radio.n++].a = counts; }
void sim_radio_move(double hz) { radio.sig[0].f += hz; }
void (*sim_source_played)(void); static bool source_quiet;
uint32_t sim_source_f; int sim_source_drive; int32_t sim_source_lo, sim_source_hi;
static uint32_t sim_source_starts;
uint32_t source_set(uint32_t f, int drive) {
  sim_source_starts++; if (f && (f < SOURCE_MIN || f > SOURCE_MAX)) return 0; source_quiet = f && drive < 0; sim_source_f = drive < 0 ? 0 : f; sim_source_drive = drive; return f; }
uint32_t receiver_tune(uint32_t lo, int port, int gain, uint32_t *uhz) { (void)port; if (!lo) radio_st.block = 0; radio.gain = gain; sim_source_f = 0; source_quiet = false; return radio_tune(lo, uhz); }
// The stream goes on as time does, whatever the screen is at
static void each_ms(void) { radio_run(1); }
uint32_t receiver_stream(uint32_t rate, float shift, void (*block)(float *iq, int n)) { hwq_each_ms = block ? each_ms : NULL; return radio_stream(rate, shift, block); }
bool receiver_on(void) { return radio.lo > 0 || sim_source_f || source_quiet; }
// A capture takes its time, as on the unit, and a key or a finger that comes meanwhile ends it
static bool take(int ms) { while (ms-- > 0 && !operation_requested && !ui_hold_due()) sim_advance(1); return operation_requested || ui_hold_due(); }
int receiver_samples(int16_t *dst, int n, int skip) { return take(4) ? 0 : radio_samples(dst, n, skip); }
int receiver_iq(float *dst, int n, int buffers, int skip) { return take(n * buffers / 4) ? 0 : radio_iq(dst, n, buffers, skip); }
int receiver_demod(float *dst, int n, int every, int skip) { return take(n * every / 96) ? 0 : radio_demod(dst, n, every, skip); }
void sim_radio_mod(double fm_dev, double fm_rate, double am, double am_rate) { radio.fm_dev = fm_dev; radio.fm_rate = fm_rate; radio.am = am; radio.am_rate = am_rate; }
// On the unit this goes on until a key; here, for the loop's sake, for 100 ms at most
int source_play(int32_t (*next)(uint32_t slot)) {
  static uint32_t at, for_f, seen;
  if (for_f != sim_source_f || seen != sim_source_starts) { at = 0; for_f = sim_source_f; seen = sim_source_starts; }
  if (sim_source_played) sim_source_played();
  sim_source_lo = INT32_MAX; sim_source_hi = -INT32_MAX;
  for (int i = 0; i < 400; i++) {
    int32_t v = next(at);
    if (v == SOURCE_END) return 1;
    if (v < sim_source_lo) sim_source_lo = v;
    if (v > sim_source_hi) sim_source_hi = v;
    at++;
    if (i % 4 == 3 && take(1)) break;
  }
  return 0;
}
#include "../host_tests/lora_tx.h"
void sim_radio_lora(double f, double counts, const uint8_t *p, int n, int cr, double ppm) {
  static float turn[500000];
  memset(&radio.sig, 0, sizeof radio.sig); radio.sig[0].f = f; radio.sig[0].a = counts; radio.n = 1; radio.size = NULL; radio.at = 0;
  radio.turn = turn; radio.n_wave = lora_send(turn, 500000, 250000, p, n, cr, f, ppm); radio.wave_rate = 250000; radio.wide = 0;
}
void sim_radio_meshtastic(double f, double counts, const uint8_t *p, int n, double ppm) {
  static float turn[1000000];
  const __typeof__(ltx_as) was = ltx_as; ltx_as.sf = 11; ltx_as.bw = 250000; ltx_as.a = 16; ltx_as.b = 2048 - 40;
  memset(&radio.sig, 0, sizeof radio.sig); radio.sig[0].f = f; radio.sig[0].a = counts; radio.n = 1; radio.size = NULL; radio.at = 0;
  radio.turn = turn; radio.n_wave = lora_send(turn, 1000000, 500000, p, n, 1, f, ppm); radio.wave_rate = 500000; radio.wide = 1;
  ltx_as = was;
}
static const float still_[600000];
void sim_radio_size(const float *size, int n, double rate) { radio.turn = still_; radio.size = size; radio.n_wave = n; radio.wave_rate = rate; radio.at = 0; }
void sim_radio_key(const char *s, double wpm) {
  static const char *const m[] = { ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--..",
    "-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----." };
  static float still[40000], size[40000]; int n = 500; const int u = (int)(1200 / wpm);   // a value a millisecond
  memset(size, 0, sizeof size);
  for (; *s && n < 39000; s++) {
    if (*s == ' ') { n += 4 * u; continue; }
    for (const char *c = *s == '=' ? "-...-" : m[*s >= 'A' ? *s - 'A' : *s - '0' + 26]; *c; c++) { int k = (*c == '-' ? 3 : 1) * u; while (k-- > 0 && n < 39000) size[n++] = 1; n += u; }
    n += 2 * u;
  }
  radio.turn = still; radio.size = size; radio.n_wave = 40000; radio.wave_rate = 1000; radio.at = 0;
}
// What source_stream gave last, so that it can be put on PORT 2
#define AIR 520000
static float air[AIR]; static int n_air; static uint32_t air_rate;
void sim_radio_echo(double f, double counts) {
  static float turn[AIR]; double t = 0;
  for (int i = 0; i < n_air; i++) { t += air[i] / air_rate; turn[i] = (float)t; }
  memset(&radio.sig, 0, sizeof radio.sig); radio.sig[0].f = f; radio.sig[0].a = counts; radio.n = 1;
  radio.turn = turn; radio.size = NULL; radio.n_wave = n_air; radio.wave_rate = air_rate; radio.at = 0;
}
// To its end, or to a key, as on the unit; two minutes at most
int source_stream(int32_t (*next)(uint32_t n), uint32_t per_second, uint32_t *late) {
  if (late) *late = 0;
  if (sim_source_played) sim_source_played();
  sim_source_lo = INT32_MAX; sim_source_hi = -INT32_MAX;
  n_air = 0; air_rate = per_second;
  for (uint32_t i = 0; i < 120 * per_second; i++) {
    int32_t v = next(i);
    if (v == SOURCE_END) return 1;
    if (n_air < AIR) air[n_air++] = v == SOURCE_OFF ? 0 : v / 1000.0f;
    if (v < sim_source_lo) sim_source_lo = v;
    if (v > sim_source_hi) sim_source_hi = v;
    if (i % (per_second / 100) == 0 && take(10)) break;
  }
  return 0;
}
