/* GrimoireVNA: what a signal's frequency and level do from one moment to the next (Modulation; owner, 2026-12-30). GPL v3 or later. */
// Fed with the codec's samples, 48 at a time, 192,000 a second, the signal around 48 kHz (a quarter of that).
// A Hilbert filter of 19 taps makes the other half of a complex signal; every second sample, 96,000 times a
// second, how far its phase has turned is its frequency, and its length the amplitude. Good from 11 to 85 kHz,
// so for a signal that strays up to 37 kHz; the filter's image is 42 dB down.
// In the I2S interrupt on the unit (receiver.c), and the same code in the tests on a PC (tools/sim/radio.h).
#ifndef DEMOD_H
#define DEMOD_H
#include <stdint.h>
#include <string.h>

#define DEMOD_IF    48000
#define DEMOD_RATE  96000                  // values a second, before the mean over `every`
#define DEMOD_IN    48                     // samples a call
typedef struct {
  int16_t w[18 + DEMOD_IN];                // the last 18 samples, then the new ones
  float   i, q, sum, amp;
  int     k, every, left, skip;            // skip: calls that only fill the filter
  float  *dst;                             // pairs: Hz from DEMOD_IF, and the amplitude in counts
} demod_t;

// The samples are p[0], p[step], ...; true once all pairs are there
static inline int demod_feed(demod_t *d, const int16_t *p, int step, float (*atan2_)(float y, float x)) {
  static const float h[5] = { 0.628042f, 0.18751f, 0.089338f, 0.043794f, 0.021939f };
  memmove(d->w, d->w + DEMOD_IN, 18 * sizeof(int16_t));
  for (int n = 0; n < DEMOD_IN; n++, p += step) d->w[18 + n] = *p;
  for (int n = 0; n < DEMOD_IN; n += 2) {
    const int16_t *c = d->w + 9 + n;
    float i = c[0], q = 0;
    for (int j = 0; j < 5; j++) q += h[j] * (float)(c[-(2 * j + 1)] - c[2 * j + 1]);
    float re = i * d->i + q * d->q, im = q * d->i - i * d->q;
    d->i = i; d->q = q;
    if (d->skip) continue;
    d->sum += atan2_(-im, -re);              // two samples at 48 kHz are half a turn: from there
    d->amp += __builtin_sqrtf(i * i + q * q);
    if (++d->k < d->every) continue;
    float s = 1.0f / (float)d->every;
    *d->dst++ = d->sum * s * (DEMOD_RATE / 6.2831853f); *d->dst++ = d->amp * s;
    d->sum = d->amp = 0; d->k = 0;
    if (--d->left == 0) return 1;
  }
  if (d->skip) d->skip--;
  return 0;
}
#endif
