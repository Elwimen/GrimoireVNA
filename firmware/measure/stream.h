/* GrimoireVNA: a part of what PORT 2 hears, without a gap, as a complex signal around 0 Hz (owner, 2027-01-02). GPL v3 or later. */
// The base of every receiver of a mode: fed with the codec's samples, 192 at a time (1 ms of 192,000 a second).
//   1. A Hilbert filter of 19 taps makes the other half of a complex signal, and every second sample is kept:
//      96,000 a second. The image is 42 dB down, from 11 to 85 kHz.
//   2. It is turned by `shift`, so that what is that far from the LO comes to 0 Hz. Under the LO: a minus.
//   3. As often as wanted it is halved: a low pass of the same 19 taps, every second value. Clean in the inner two
//      thirds: +-4 kHz of 12,000 a second. A mode's own channel filter comes after it, in the module.
// The other side of the LO is heard too, as far under as the signal is over it: one mixer cannot tell.
// On the unit in a thread of its own (receiver.c), and the same code in the tests on a PC (tools/sim/radio.h).
#ifndef STREAM_H
#define STREAM_H
#include <stdint.h>
#include <string.h>

#define STREAM_RATE 96000                  // the most; halved up to STREAM_HALVES times: 48,000 24,000 12,000 6,000
#define STREAM_HALVES 4
#define STREAM_IN   192                    // samples a call
#define STREAM_TAPS 18                     // the filters reach over so many more
typedef struct {
  float   w[2 * (STREAM_TAPS + STREAM_IN / 2)];
  float   was[STREAM_HALVES][2 * STREAM_TAPS];
  int16_t x[STREAM_TAPS];
  float   c, s, dc, ds;                    // where the turning is, and a step of it
  uint8_t halves, under;
} stream_t;

// rate: 96,000 halved up to four times; 0: not one of them. cos_, sin_: of the turn a step takes
static inline int stream_halves(uint32_t rate) { for (int i = 0; i <= STREAM_HALVES; i++) if (rate << i == STREAM_RATE) return i; return -1; }
static inline void stream_start(stream_t *d, int halves, int under, float cos_, float sin_) {
  memset(d, 0, sizeof *d);
  d->halves = (uint8_t)halves; d->under = (uint8_t)under; d->c = 1; d->dc = cos_; d->ds = under ? -sin_ : sin_;
}
// The values, real and imaginary in turn, in d->w; returns how many: 96 >> halves
static inline int stream_feed(stream_t *d, const int16_t *x) {
  static const float h[5] = { 0.628042f, 0.18751f, 0.089338f, 0.043794f, 0.021939f };
  float *w = d->w, c = d->c, s = d->s;
  for (int n = 0; n < STREAM_IN; n += 2) {
    int16_t over[2 * 9 + 1]; const int16_t *p;
    if (n < STREAM_TAPS) {                     // the first ones reach back into the samples before
      for (int j = 0; j <= STREAM_TAPS; j++) { int k = n + j; over[j] = k < STREAM_TAPS ? d->x[k] : x[k - STREAM_TAPS]; }
      p = over + 9;
    } else p = x + n - 9;
    float i = p[0], q = h[0] * (float)(p[-1] - p[1]) + h[1] * (float)(p[-3] - p[3]) + h[2] * (float)(p[-5] - p[5])
                      + h[3] * (float)(p[-7] - p[7]) + h[4] * (float)(p[-9] - p[9]);
    if (d->under) q = -q;
    *w++ = i * c + q * s; *w++ = q * c - i * s;
    float t = c * d->dc - s * d->ds; s = c * d->ds + s * d->dc; c = t;
  }
  float g = 1.5f - 0.5f * (c * c + s * s);     // it stays a turn
  d->c = c * g; d->s = s * g;
  memcpy(d->x, x + STREAM_IN - STREAM_TAPS, sizeof d->x);
  int n = STREAM_IN / 2;
  for (int k = 0; k < d->halves; k++) {
    w = d->w;
    memmove(w + 2 * STREAM_TAPS, w, 2 * (unsigned)n * sizeof *w);
    memcpy(w, d->was[k], sizeof d->was[k]);
    memcpy(d->was[k], w + 2 * n, sizeof d->was[k]);
    n /= 2;
    for (int m = 0; m < 2 * n; m++) {          // real and imaginary alike, in place: what is written is not read again
      const float *p = w + 2 * (m & ~1) + (m & 1) + STREAM_TAPS;
      w[m] = 0.49602f * (p[0] + h[0] * (p[-2] + p[2]) - h[1] * (p[-6] + p[6]) + h[2] * (p[-10] + p[10]) - h[3] * (p[-14] + p[14]) + h[4] * (p[-18] + p[18]));
    }
  }
  return n;
}
#endif
