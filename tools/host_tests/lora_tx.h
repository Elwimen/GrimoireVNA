/* GrimoireVNA: a LoRa sender for the tests of Mesh and Meshtastic. GPL v3 or later. */
// As MeshCore has it, 62.5 kHz, SF 8, sync word 0x12, or as ltx_as says: preamble, sync word, the falling chirps, header, payload, CRC, as gr-lora_sdr describes them; the
// phase from a chirp's formula, at any rate; the sender's crystal off by `ppm`, its carrier and its chips alike.
#ifndef LORA_TX_H
#define LORA_TX_H
#include <math.h>
#include <stdint.h>
static struct { int sf; double bw; int a, b; } ltx_as = { 8, 62500, 8, 16 };   // a, b: the sync word's two symbols
#define LTX_N (1 << ltx_as.sf)
typedef struct { float *turn; int n, most; double fs, ph, u, off, ck; } lora_tx_t;
static double ltx_at(int id, double u) { const double N = LTX_N, w = N - id; return u * u / (2 * N) + (id / N - .5) * u - (u > w ? u - w : 0); }
static void ltx_chirp(lora_tx_t *t, int id, int down, double part) {
  double n = LTX_N * part, step = ltx_as.bw / t->fs * t->ck, hz = t->off / ltx_as.bw / t->ck;
  for (; t->u < n; t->u += step) { double p = t->ph + (down ? -1 : 1) * ltx_at(id, t->u) + t->u * hz; if (t->n < t->most) t->turn[t->n++] = (float)(p - floor(p / 1024) * 1024); }
  t->ph += (down ? -1 : 1) * ltx_at(id, n) + n * hz; t->u -= n;
}
static int ltx_word(int nib, int n) { int d = (nib & 1) << 3 | (nib & 2) << 1 | (nib & 4) >> 1 | nib >> 3, a = d >> 3, b = d >> 2 & 1, c = d >> 1 & 1, e = d & 1; if (n == 5) return d << 1 | (a ^ b ^ c ^ e); return (d << 4 | (a ^ b ^ c) << 3 | (b ^ c ^ e) << 2 | (a ^ b ^ e) << 1 | (a ^ c ^ e)) >> (8 - n); }
static void ltx_block(lora_tx_t *t, const int *nib, int bits, int n) {
  for (int i = 0; i < n; i++) { int v = 0; for (int j = 0; j < bits; j++) v = v << 1 | (ltx_word(nib[((i - j - 1) % bits + bits) % bits], n) >> (n - 1 - i) & 1); for (int s = v >> 1, g = v; ; s >>= 1) { if (!s) { v = g; break; } g ^= s; } ltx_chirp(t, ((bits < ltx_as.sf ? 4 * v : v) + 1) & (LTX_N - 1), 0, 1); }
}
static int lora_send(float *turn, int most, double fs, const uint8_t *p, int len, int cr, double rf, double ppm) {
  lora_tx_t t = { turn, 0, most, fs, 0, 0, rf * ppm * 1e-6, 1 + ppm * 1e-6 }; static int nib[600]; int k = 0;
  for (int i = 0; i < 16; i++) ltx_chirp(&t, 0, 0, 1);
  ltx_chirp(&t, ltx_as.a, 0, 1); ltx_chirp(&t, ltx_as.b, 0, 1); ltx_chirp(&t, 0, 1, 1); ltx_chirp(&t, 0, 1, 1); ltx_chirp(&t, 0, 1, .25);
  int h[3] = { len >> 4, len & 15, cr << 1 | 1 }, c = 0; static const uint16_t rows[5] = { 0xF00, 0x8E1, 0x49A, 0x257, 0x12F };   // which of the header's twelve bits each check bit adds up
  for (int r = 0; r < 5; r++) c = c << 1 | (__builtin_popcount((unsigned)(h[0] << 8 | h[1] << 4 | h[2]) & rows[r]) & 1);
  nib[k++] = h[0]; nib[k++] = h[1]; nib[k++] = h[2]; nib[k++] = c >> 4; nib[k++] = c & 15;
  uint8_t w = 255; uint16_t r = 0; for (int i = 0; i < len - 2; i++) { r ^= (uint16_t)(p[i] << 8); for (int j = 0; j < 8; j++) r = (uint16_t)(r & 0x8000 ? r << 1 ^ 0x1021 : r << 1); } r ^= p[len - 1]; if (len > 1) r ^= (uint16_t)(p[len - 2] << 8);
  for (int i = 0; i < len; i++) { int x = p[i] ^ w; w = (uint8_t)(w << 1 | ((w >> 7 ^ w >> 5 ^ w >> 4 ^ w >> 3) & 1)); nib[k++] = x & 15; nib[k++] = x >> 4; }
  for (int i = 0; i < 16; i += 4) nib[k++] = r >> i & 15;
  for (int i = 0; i < 16; i++) nib[k + i] = 0;
  const int sf = ltx_as.sf, in = LTX_N / ltx_as.bw > 0.016 ? sf - 2 : sf; ltx_block(&t, nib, sf - 2, 8); for (int i = sf - 2; i < k; i += in) ltx_block(&t, nib + i, in, 4 + cr);   // (symbols over 16 ms: at the reduced rate)
  return t.n;
}
#endif
