/* GrimoireVNA simulator: the receiver alone (firmware/measure/receiver.h), on the made-up radio of radio.h. GPL v3 or later. */
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "receiver.h"
#include "radio.h"
#include "sim.h"
float measured[2][SWEEP_POINTS_MAX][2];             // measure/sweep.c: the room rx_buffer() lends
void sim_radio(double err, double noise) { memset(&radio, 0, sizeof radio); radio.err = err; radio.noise = noise; }
void sim_radio_add(double f, double counts) { radio.sig[radio.n].f = f; radio.sig[radio.n++].a = counts; }
void sim_radio_move(double hz) { radio.sig[0].f += hz; }
uint32_t receiver_tune(uint32_t lo, int port, int gain, uint32_t *uhz) { (void)port; (void)gain; return radio_tune(lo, uhz); }
bool receiver_on(void) { return radio.lo > 0; }
int receiver_samples(int16_t *dst, int n, int skip) { return operation_requested ? 0 : radio_samples(dst, n, skip); }
int receiver_iq(float *dst, int n, int buffers, int skip) { return operation_requested ? 0 : radio_iq(dst, n, buffers, skip); }
