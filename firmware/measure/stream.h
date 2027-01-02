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

// By words, from the far end where they overlap: the C library's memmove goes byte by byte
static inline void stream_copy(float *to, const float *from, int n) { for (int i = 0; i < n; i++) to[i] = from[i]; }
static inline void stream_up(float *w, int by, int n) { for (float *p = w + n; p > w;) { p -= 4; float a = p[0], b = p[1], c = p[2], d = p[3]; p[by] = a; p[by + 1] = b; p[by + 2] = c; p[by + 3] = d; } }
// rate: 96,000 halved up to four times; 0: not one of them. cos_, sin_: of the turn a step takes
static inline int stream_halves(uint32_t rate) { for (int i = 0; i <= STREAM_HALVES; i++) if (rate << i == STREAM_RATE) return i; return -1; }
static inline void stream_start(stream_t *d, int halves, int under, float cos_, float sin_) {
  memset(d, 0, sizeof *d);
  d->halves = (uint8_t)halves; d->under = (uint8_t)under; d->c = 1; d->dc = cos_; d->ds = under ? -sin_ : sin_;
}
// The values, real and imaginary in turn, in d->w; returns how many: 96 >> halves
static inline int stream_feed(stream_t *d, const int16_t *x) {
  const float h0 = 0.628042f, h1 = 0.18751f, h2 = 0.089338f, h3 = 0.043794f, h4 = 0.021939f;
  const float g0 = 0.49602f, g1 = g0 * h0, g2 = g0 * h1, g3 = g0 * h2, g4 = g0 * h3, g5 = g0 * h4;   // the same as a low pass, 1 at 0 Hz
  float *w = d->w, c = d->c, s = d->s;
  const float dc = d->dc, ds = d->ds, sign = d->under ? -1 : 1;
  for (int n = 0; n < STREAM_IN; n += 2) {
    int16_t over[2 * 9 + 1]; const int16_t *p;
    if (n < STREAM_TAPS) {                     // the first ones reach back into the samples before
      for (int j = 0; j <= STREAM_TAPS; j++) { int k = n + j; over[j] = k < STREAM_TAPS ? d->x[k] : x[k - STREAM_TAPS]; }
      p = over + 9;
    } else p = x + n - 9;
    float i = p[0], q = h0 * (float)(p[-1] - p[1]) + h1 * (float)(p[-3] - p[3]) + h2 * (float)(p[-5] - p[5])
                      + h3 * (float)(p[-7] - p[7]) + h4 * (float)(p[-9] - p[9]);
    q *= sign;
    *w++ = i * c + q * s; *w++ = q * c - i * s;
    float t = c * dc - s * ds; s = c * ds + s * dc; c = t;
  }
  float g = 1.5f - 0.5f * (c * c + s * s);     // it stays a turn
  d->c = c * g; d->s = s * g;
  memcpy(d->x, x + STREAM_IN - STREAM_TAPS, sizeof d->x);
  int n = STREAM_IN / 2;
  for (int k = 0; k < d->halves; k++) {
    w = d->w;
    stream_up(w, 2 * STREAM_TAPS, 2 * n);      // n is 12 at the least: fours
    stream_copy(w, d->was[k], 2 * STREAM_TAPS);
    stream_copy(d->was[k], w + 2 * n, 2 * STREAM_TAPS);
    n /= 2;
    const float *p = w;                        // real and imaginary alike, in place: what is written is not read again
    const float a0 = g0, a1 = g1, a2 = g2, a3 = g3, a4 = g4, a5 = g5;
    for (int m = 0; m < n; m++, p += 4, w += 2) {
      float re = a0 * p[18] + a1 * (p[16] + p[20]) - a2 * (p[12] + p[24]) + a3 * (p[8] + p[28]) - a4 * (p[4] + p[32]) + a5 * (p[0] + p[36]);
      float im = a0 * p[19] + a1 * (p[17] + p[21]) - a2 * (p[13] + p[25]) + a3 * (p[9] + p[29]) - a4 * (p[5] + p[33]) + a5 * (p[1] + p[37]);
      w[0] = re; w[1] = im;
    }
  }
  return n;
}
#endif
