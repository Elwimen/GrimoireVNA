/* GrimoireVNA simulator: the receiver alone (firmware/measure/receiver.h), on the made-up radio of radio.h. GPL v3 or later. */
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "receiver.h"
#include "radio.h"
#include "input_hw.h"
#include "sim.h"
float measured[2][SWEEP_POINTS_MAX][2];             // measure/sweep.c: the room rx_buffer() lends
void sim_radio(double err, double noise) { memset(&radio, 0, sizeof radio); radio.err = err; radio.noise = noise; }
void sim_radio_add(double f, double counts) { radio.sig[radio.n].f = f; radio.sig[radio.n++].a = counts; }
void sim_radio_move(double hz) { radio.sig[0].f += hz; }
uint32_t receiver_tune(uint32_t lo, int port, int gain, uint32_t *uhz) { (void)port; (void)gain; return radio_tune(lo, uhz); }
bool receiver_on(void) { return radio.lo > 0; }
// A capture takes its time, as on the unit, and a key or a finger that comes meanwhile ends it
static bool take(int ms) { while (ms-- > 0 && !operation_requested && !ui_hold_due()) sim_advance(1); return operation_requested || ui_hold_due(); }
int receiver_samples(int16_t *dst, int n, int skip) { return take(4) ? 0 : radio_samples(dst, n, skip); }
int receiver_iq(float *dst, int n, int buffers, int skip) { return take(n * buffers / 4) ? 0 : radio_iq(dst, n, buffers, skip); }
int receiver_demod(float *dst, int n, int every, int skip) { return take(n * every / 96) ? 0 : radio_demod(dst, n, every, skip); }
void sim_radio_mod(double fm_dev, double fm_rate, double am, double am_rate) { radio.fm_dev = fm_dev; radio.fm_rate = fm_rate; radio.am = am; radio.am_rate = am_rate; }
