/* GrimoireVNA: the tones of WSPR and JT65A (owner, 2027-01-02). GPL v3 or later. */
// WSPR, type 1: callsign, four of the locator, the power: 50 bits, a convolutional code (K 32, r 1/2), bits in reversed
// order of their number, a sync bit in each of 162 tones. JT65: 72 bits, RS(63,12) over GF(64), 7 by 9, Gray, 63 tones
// of 64 between 63 of the sync (G4JNT's paper on WSPR's coding; the JT65 paper, QEX 2005). The sync vectors, the
// polynomials and the JT65 packing are taken from JTEncode (Jason Milldrum, GPL v3 or later), read, not copied.
#ifndef SLOW_TX_H
#define SLOW_TX_H
#include <stdint.h>
#define WSPR_SYMBOLS 162
#define JT65_SYMBOLS 126

// A callsign as 28 bits: letter, digit or nothing; letter or digit; digit; three letters or nothing. 0: does not fit
static uint32_t slow_call(const char *s, int n) {
  char c[6] = { ' ', ' ', ' ', ' ', ' ', ' ' };
  int at = n > 1 && s[1] >= '0' && s[1] <= '9' && (n < 3 || s[2] > '9') ? 1 : 0;   // its digit is the third
  if (n < 3 || n + at > 6) return 0;
  for (int i = 0; i < n; i++) c[at + i] = s[i];
  uint32_t v = 0;
  for (int i = 0; i < 6; i++) {
    int d = c[i] >= '0' && c[i] <= '9' ? c[i] - '0' : c[i] >= 'A' && c[i] <= 'Z' ? c[i] - 'A' + 10 : c[i] == ' ' ? 36 : 99;
    if (d == 99 || (i == 1 && d == 36) || (i == 2 && d > 9) || (i > 2 && d < 10)) return 0;
    v = i < 2 ? v * (i ? 36 : 37) + (uint32_t)d : i == 2 ? v * 10 + (uint32_t)d : v * 27 + (uint32_t)d - 10;
  }
  return v;
}
static int slow_loc(const char *s) {           // the first four of a locator, 0 .. 32399; -1: not one
  if (s[0] < 'A' || s[0] > 'R' || s[1] < 'A' || s[1] > 'R' || s[2] < '0' || s[2] > '9' || s[3] < '0' || s[3] > '9') return -1;
  return (179 - 10 * (s[0] - 'A') - (s[2] - '0')) * 180 + 10 * (s[1] - 'A') + s[3] - '0';
}
static int slow_sync(const uint32_t *v, int i) { return (int)(v[i / 32] >> (31 - i % 32) & 1); }

static int wspr_tones(const char *call, int n_call, const char *loc, int dbm, uint8_t *tones) {
  static const uint32_t sync[6] = { 0xC08E25E0u, 0x2502CD1Au, 0x1AA92C6Au, 0x2093B347u, 0x05301AC6u, 0x00000000u };
  const uint32_t n = slow_call(call, n_call);
  const int g = slow_loc(loc);
  if (!n || g < 0) return 0;
  const uint32_t m = (uint32_t)g * 128 + (uint32_t)dbm + 64;
  uint32_t reg = 0;
  int got = 0, at = 0;
  for (int j = 0; j < 256 && got < WSPR_SYMBOLS; j++) {
    int to = 0;
    for (int k = 0; k < 8; k++) to |= (j >> k & 1) << (7 - k);
    if (to >= WSPR_SYMBOLS) continue;
    if (!(got & 1)) { reg = reg << 1 | (at < 28 ? n >> (27 - at) & 1 : at < 50 ? m >> (49 - at) & 1 : 0); at++; }
    int b = __builtin_popcount(reg & (got & 1 ? 0xE4613C47u : 0xF2D05351u)) & 1;
    tones[to] = (uint8_t)(2 * b + slow_sync(sync, to));
    got++;
  }
  return 1;
}

static int gf_mul(int a, int b) { int r = 0; for (; b; b >>= 1) { if (b & 1) r ^= a; a <<= 1; if (a & 64) a ^= 0x43; } return r; }
// CQ, a callsign and a locator as a standard message; anything else as text, 13 characters. 0: neither
static int jt65_tones(const char *s, uint8_t *tones) {
  static const uint32_t sync[4] = { 0x98FD4591u, 0xCF6F1AB3u, 0x548180D2u, 0xD53243FCu };
  static const char chars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ +-./?";
  uint8_t d[63], g[52];
  uint32_t a = 0, b = 0, c = 0;
  int n = 0, call = 0;
  while (s[n]) n++;
  if (n > 8 && s[0] == 'C' && s[1] == 'Q' && s[2] == ' ' && s[n - 5] == ' ' && slow_loc(s + n - 4) >= 0 && (b = slow_call(s + 3, n - 8)) != 0) {
    a = 262177561u; c = (uint32_t)slow_loc(s + n - 4); call = 1;
  }
  if (!call) {
    if (!n || n > 13) return 0;
    for (int i = 0; i < 13; i++) {
      int k = 0;
      while (chars[k] && chars[k] != (i < n ? s[i] : ' ')) k++;
      if (!chars[k]) return 0;
      uint32_t *v = i < 5 ? &a : i < 10 ? &b : &c;
      *v = *v * 42 + (uint32_t)k;
    }
    a = a << 1 | (c >> 15 & 1); b = b << 1 | (c >> 16 & 1); c = (c & 0x7FFF) | 0x8000;
  }
  // The 12 values are the last ones; 51 that check them go before, the code's roots a^3 .. a^53
  for (int i = 0; i < 12; i++) {
    int bit = 72 - 6 * (i + 1);
    uint64_t low = (uint64_t)b << 16 | c;
    d[51 + i] = (uint8_t)((bit >= 44 ? a >> (bit - 44) : (uint32_t)(low >> bit) | (bit > 38 ? a << (44 - bit) : 0)) & 63);
  }
  for (int i = 0; i < 51; i++) { g[i] = 0; d[i] = 0; }
  g[0] = 1; g[51] = 0;
  for (int i = 0, root = 8; i < 51; i++, root = gf_mul(root, 2)) {   // times x + root; g[k]: of x^k
    for (int k = i + 1; k > 0; k--) g[k] = (uint8_t)(g[k - 1] ^ gf_mul(g[k], root));
    g[0] = (uint8_t)gf_mul(g[0], root);
  }
  for (int i = 11; i >= 0; i--) {              // the remainder of the division by it, the highest power first
    int f = d[51 + i] ^ d[50];
    for (int k = 50; k > 0; k--) d[k] = (uint8_t)(d[k - 1] ^ gf_mul(f, g[k]));
    d[0] = (uint8_t)gf_mul(f, g[0]);
  }
  for (int i = 0, k = 0; i < JT65_SYMBOLS; i++) {
    if (slow_sync(sync, i)) { tones[i] = 0; continue; }
    int v = d[(k % 9) * 7 + k / 9];            // written by sevens, read by nines
    tones[i] = (uint8_t)((v ^ v >> 1) + 2); k++;
  }
  return 1;
}
#endif
