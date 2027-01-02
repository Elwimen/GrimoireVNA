/* GrimoireVNA: a made-up receiver for the tests of Counter (modules/counter.c). GPL v3 or later. */
// What firmware/measure/receiver.c gives, with signals of exact frequency on PORT 2 and a crystal that is
// off: both the LO and the sampling are off with it. Each signal comes through the LO's fundamental, 3rd and
// 5th harmonic (1, 1/3, 1/5), with the fall over the IF measured on a unit, and noise. `from the unit`:
// a tone at a fixed IF whatever the LO. The LO goes in the steps the Si5351 has (drivers/si5351.c).
#ifndef RADIO_H
#define RADIO_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include "../../firmware/measure/demod.h"
#include "../../firmware/measure/stream.h"

#define RADIO_MAX 8
#define RADIO_LEAK 300.0
static struct {
  struct { double f, a; } sig[RADIO_MAX];     // a: counts at the codec
  int n;
  double fm_dev, fm_rate, am, am_rate;        // the first signal's FM (Hz) and AM (1: 100 %)
  int square;                                 // and both as a square wave
  const float *turn, *size; int n_wave; double wave_rate;   // instead of them: its phase (turns) and its size over time, so many values a second; size may be 0
  int wide;                                   // it goes further than the codec hears: the size falls with the place it is at
  double err, noise, own_if, own_a;           // err: the crystal, relative
  double lo;                                  // as it really is; 0: off
  double at;                                  // seconds since the start, so phases go on from one capture to the next
  int gain;                                   // the codec's, in 0.5 dB steps: what is in `a` is without it
  int looks, stop_after;                      // > 0: a key comes after this many captures
} radio;

static double radio_fall(double f) {
  static const double x[] = { 0, 4, 12, 20, 40, 64, 76, 88, 96 }, db[] = { 0.7, 0.7, 0, -1.2, -4.2, -7.4, -8.6, -11.8, -20 };
  double k = f / 1000;
  if (k >= 96) return 0;
  int i = 0;
  while (k > x[i + 1]) i++;
  return pow(10, (db[i] + (db[i + 1] - db[i]) * (k - x[i]) / (x[i + 1] - x[i])) / 20);
}
static uint32_t radio_tune(uint32_t lo, uint32_t *uhz) {
  if (!lo) { radio.lo = 0; return 0; }
  if (lo < 10000u || lo > 290000000u) return 0;
  uint32_t r = 0;
  while ((lo << r) < 700000u && r < 7) r++;
  uint32_t d = lo > 150000000u ? 4 : (900000000u / (lo << r)) & ~1u;
  if (d > 900) d = 900;
  uint64_t n = ((uint64_t)(lo << r) * d + 13) / 26, f = n * 26;
  d <<= r;
  if (uhz) *uhz = (uint32_t)(f % d * 1000000u / d);
  radio.lo = (double)f / d * (1 + radio.err);
  return (uint32_t)(f / d);
}
static double radio_noise(void) { double s = 0; for (int i = 0; i < 6; i++) s += rand() / (double)RAND_MAX - 0.5; return radio.noise * s * 1.41; }
// One sample, i samples after radio.at
static double radio_sample(long i) {
  const double fs = 192000 * (1 + radio.err);
  double t = radio.at + i / fs, v = 0, fm = 0, now = 0, am = 1;               // now: how far the first signal is from its middle
  if (radio.fm_dev > 0) {                    // the phase: the integral of the frequency
    double x = fmod(radio.fm_rate * t, 1.0);
    fm = radio.square ? 2 * M_PI * radio.fm_dev / radio.fm_rate * (x < 0.5 ? x : 1 - x) : radio.fm_dev / radio.fm_rate * sin(2 * M_PI * x);
    now = radio.fm_dev * (radio.square ? (x < 0.5 ? 1 : -1) : cos(2 * M_PI * x));
  }
  if (radio.am > 0) { double c = cos(2 * M_PI * fmod(radio.am_rate * t, 1.0)); am += radio.am * (radio.square ? (c >= 0 ? 1 : -1) : c); }
  if (radio.turn) {
    double x = t * radio.wave_rate; long j = (long)x; x -= j;
    if (j >= radio.n_wave - 1) am = 0;
    else { double d = radio.turn[j + 1] - radio.turn[j]; d -= 1024 * rint(d / 1024);   // (it may begin again every 1024 turns)
      fm = 2 * M_PI * (radio.turn[j] + x * d); if (radio.wide) now = d * radio.wave_rate; if (radio.size) am = radio.size[j] + x * (radio.size[j + 1] - radio.size[j]); }
  }
  for (int k = 0; k < radio.n; k++) for (int h = 1; h <= 5; h += 2) {
    double f = radio.sig[k].f - h * radio.lo;
    if (fabs(f) < 96000) v += (k ? 1 : am) * radio.sig[k].a / h * radio_fall(fabs(f + (k ? 0 : now))) * cos(2 * M_PI * fmod(f * t, 1.0) + k + (k ? 0 : fm));
  }
  // Low down the sum of the two falls in what the codec hears too, and the LO itself comes through
  for (int k = 0; k < radio.n; k++) {
    double f = radio.sig[k].f + radio.lo;
    if (f < 96000) v += radio.sig[k].a * radio_fall(f) * cos(2 * M_PI * fmod(f * t, 1.0) + k + (k ? 0 : fm));
  }
  if (radio.lo < 96000) v += RADIO_LEAK * radio_fall(radio.lo) * cos(2 * M_PI * fmod(radio.lo * t, 1.0) + 1);
  if (radio.own_a > 0) v += radio.own_a * cos(2 * M_PI * fmod(radio.own_if * t, 1.0));
  double g = pow(10, radio.gain / 40.0);       // the noise: two thirds the codec's own, the rest the mixer's (measured: 12 dB more, 4.4 dB better)
  return v * g + radio_noise() * sqrt(0.683 + 0.317 * g * g);
}
static int radio_stop(void) { radio.looks++; return radio.stop_after && radio.looks > radio.stop_after; }
static int radio_samples(int16_t *dst, int n, int skip) {
  if (radio_stop()) return 0;
  for (int i = 0; i < n; i++) { double v = radio_sample(skip * 48L + i); v = v > 32767 ? 32767 : v < -32768 ? -32768 : v; dst[i] = (int16_t)lrint(v); }
  radio.at += (skip * 48 + n) / 192000.0 + 0.001;
  return n;
}
static float radio_atan2(float y, float x) { return atan2f(y, x); }
static int radio_demod(float *dst, int n, int every, int skip) {
  if (radio_stop()) return 0;
  static demod_t d;
  d.sum = d.amp = 0; d.k = 0; d.dst = dst; d.left = n; d.every = every; d.skip = skip < 1 ? 1 : skip;
  for (long at = 0;; at += DEMOD_IN) {
    int16_t x[DEMOD_IN];
    for (int i = 0; i < DEMOD_IN; i++) { double v = radio_sample(at + i); x[i] = (int16_t)lrint(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
    if (demod_feed(&d, x, 1, radio_atan2)) break;
  }
  radio.at += (double)n * every / 96000 + 0.001;
  return n;
}
// The stream: so many milliseconds of it, now
static struct { stream_t s; void (*block)(float *iq, int n); int raw; } radio_st;
static uint32_t radio_stream(uint32_t rate, float shift, void (*block)(float *iq, int n)) {
  radio_st.block = 0;
  if (!block) return 0;
  if (rate == 192000 && radio.lo) { radio_st.block = block; radio_st.raw = 1; return rate; }
  radio_st.raw = 0;
  int h = stream_halves(rate);
  if (h < 0 || !radio.lo) return 0;
  double a = 2 * M_PI * fabs(shift) / STREAM_RATE;
  stream_start(&radio_st.s, h, shift < 0, (float)cos(a), (float)sin(a));
  radio_st.block = block;
  return rate;
}
static void radio_run(int ms) {
  for (; ms > 0 && radio_st.block; ms--) {
    int16_t x[STREAM_IN];
    for (int i = 0; i < STREAM_IN; i++) { double v = radio_sample(i); x[i] = (int16_t)lrint(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
    radio.at += STREAM_IN / (192000 * (1 + radio.err));
    if (radio_st.raw) { radio_st.block((float *)(void *)x, STREAM_IN); continue; }
    int n = stream_feed(&radio_st.s, x);
    radio_st.block(radio_st.s.w, n);
  }
}
static int radio_iq(float *dst, int n, int buffers, int skip) {
  if (radio_stop()) return 0;
  for (int k = 0; k < n; k++) {
    double a = 0, b = 0;
    for (int i = 0; i < 48 * buffers; i++) {
      long j = (skip + (long)k * buffers) * 48 + i;
      double v = rint(radio_sample(j)), w = 2 * M_PI * (i % 16) / 16;
      a += v * cos(w); b -= v * sin(w);
    }
    dst[2 * k] = (float)(2 * a / (48 * buffers)); dst[2 * k + 1] = (float)(2 * b / (48 * buffers));
  }
  radio.at += (skip + (double)n * buffers) / 4000 + 0.001;
  return n;
}
#endif
