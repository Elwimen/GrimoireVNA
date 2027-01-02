/* GrimoireVNA: an AFSK 1200 receiver for the tests of Packet. GPL v3 or later. */
// On its own, nothing of it from modules/packet.c: from the FM signal's deviation, sample by sample, at any rate: the
// energy of 1200 and 2200 Hz over a bit, a bit clock that follows the changes, NRZI, flags, unstuffing, the FCS.
#ifndef AFSK_RX_H
#define AFSK_RX_H
#include <math.h>
#include <stdint.h>
#include <string.h>
static int afsk_fcs_ok(const uint8_t *p, int n) {        // over the frame and its FCS the remainder is always 0xF0B8
  uint16_t c = 0xFFFF;
  for (int i = 0; i < n; i++) for (int b = 0; b < 8; b++) { int x = (c ^ (p[i] >> b)) & 1; c >>= 1; if (x) c ^= 0x8408; }
  return c == 0xF0B8;
}
// The good frames in x[0..n-1] at fs; each called back, without its FCS. Returns how many
static int afsk_receive(const float *x, int n, double fs, void (*got)(const uint8_t *f, int len)) {
  int w = (int)(fs / 1200 + 0.5), frames = 0, last = 0, ones = 0, bits = 0, in = 0;
  double clock = 0; uint8_t f[400]; int prev_bit = 0;
  for (int i = w; i < n; i++) {
    double e[2];
    for (int k = 0; k < 2; k++) {
      double a = 0, b = 0, t = k ? 2200 : 1200;
      for (int j = 0; j < w; j++) { double p = 2 * M_PI * t * j / fs; a += x[i - w + j] * cos(p); b += x[i - w + j] * sin(p); }
      e[k] = a * a + b * b;
    }
    int mark = e[0] > e[1];
    clock += 1200 / fs;
    if (mark != last) { last = mark; double off = clock - floor(clock) - 0.5; clock -= off * 0.3; }   // a change belongs half way between two looks
    static double before; if (i == w) before = clock;
    if (floor(clock) == floor(before)) { before = clock; continue; }
    before = clock;
    int bit = mark == prev_bit; prev_bit = mark;
    if (bit) { ones++; if (ones > 6) in = 0; if (in) { f[bits / 8] = (uint8_t)(f[bits / 8] >> 1 | 0x80); if (++bits >= 8 * (int)sizeof f) in = 0; } continue; }
    if (ones == 5) { ones = 0; continue; }              // stuffed
    if (ones == 6) {                                    // a flag: seven bits of it went in as data
      int len = (bits - 7) / 8;
      if (in && bits > 7 && (bits - 7) % 8 == 0 && len >= 17 && afsk_fcs_ok(f, len)) { frames++; got(f, len - 2); }
      in = 1; bits = 0; ones = 0; continue;
    }
    ones = 0;
    if (in) { f[bits / 8] = (uint8_t)(f[bits / 8] >> 1); if (++bits >= 8 * (int)sizeof f) in = 0; }
  }
  return frames;
}
#endif
