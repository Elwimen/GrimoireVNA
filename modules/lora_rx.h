/* GrimoireVNA: LoRa packets, 62.5 kHz wide, spreading factor 8, out of the stream (owner, 2027-01-02). GPL v3 or later. */
// 96,000 values a second of the stream, the channel's middle at 0 Hz. Made into one value a chip (62,500 a second), 256
// of them a symbol; turned against a chirp, a symbol is a tone, and a Fourier transform says which.
//   1. Looking: the same tone in four symbols running is a preamble. The next ones are taken so that it is tone 0.
//   2. After it two symbols (the sync word, 0x12 for private networks: 8 and 16) and two and a quarter chirps downwards.
// A rising chirp takes a frequency error and a late start for the same thing, a falling one for the opposite: both
// together tell them apart.
//   3. Eight symbols with six bits each: the header. Then the rest, eight bits each: Gray, a diagonal interleaver, a
// Hamming code of 4/5 to 4/8, whitening, a CRC.
// The coding as gr-lora_sdr has it (EPFL, J. Tapparel, GPL v3): read, and its figures taken; the code is written anew.
//   lora_block() runs in the stream's thread; a good packet waits in lora_p until lora_full is taken back.
#ifndef LORA_RX_H
#define LORA_RX_H
#include "fm_rx.h"
#define L_N     256
#define L_TAPS  12
#define L_PHASES 32
#define L_MOST  255
#ifndef L_WORD
#define L_WORD  16                             // the sync word's second symbol: 8 times its lower half, 0x12; 88 for Meshtastic's 0x2B
#endif
#ifndef L_BITS
#define L_BITS  8                              // good ones in a symbol of the text; 6 with the reduced rate, which SDRangel's encoder needs (tools/sdr/check.py)
#endif

static float l_fir[L_PHASES + 1][L_TAPS / 2];  // half of each: the other half is another phase's, backwards
static float l_in[2 * (L_TAPS + 96)];          // what the stream gave, with the last of the block before
static float l_x[2 * L_N]; static uint16_t l_n; // the symbol under way
static float l_pos, l_step, l_rf;              // where its next value is, in l_in, and how far it is to the one after; Hz
static float l_cfo, l_ppm;                     // how far the sender is off, in tones of 244 Hz; the same in parts of a million, of the packet
enum { L_LOOK, L_SYNC, L_DOWN, L_HEAD, L_BODY };
static uint8_t l_state, l_same; static int16_t l_was, l_skip; static float l_up, l_power, l_noise;
static uint8_t l_sym[8], l_nsym; static uint16_t l_nib, l_need; static uint8_t l_len, l_cr, l_crc;
static uint8_t l_buf[L_MOST + 2];
static struct { uint8_t data[L_MOST]; uint8_t len; float power, off, snr; } lora_p; static volatile uint8_t lora_full; static volatile uint16_t lora_heads, lora_bad;   // headers seen, packets whose CRC was wrong

static void lora_start(float rf) {             // rf: the frequency, as the sender's one crystal makes its chips too
  // A windowed sinc, a little under half the chips' rate wide
  for (int p = 0; p <= L_PHASES; p++) for (int k = 0; k < L_TAPS / 2; k++) {
    const float x = (float)k + (float)p / L_PHASES, t = 0.345f * 2 * x, w = x / (L_TAPS / 2);   // from the middle
    float turns = t / 2; turns -= (float)(int)turns;
    const float s = t < 1e-4f ? 1 : fm_sine((uint32_t)(turns * 4294967000.0f)) / (3.14159265f * t);
    l_fir[p][k] = w >= 1 ? 0 : 0.69f * s * (0.54f + 0.46f * fm_sine((uint32_t)(w * 2147483000.0f) + 0x40000000u));
  }
  for (unsigned i = 0; i < sizeof l_in / sizeof l_in[0]; i++) l_in[i] = 0;
  l_rf = rf; l_step = 1.536f;
  l_n = 0; l_pos = L_TAPS / 2; l_state = L_LOOK; l_same = 0; l_was = -1; l_skip = 0; l_cfo = 0; l_noise = l_power = 0;
  lora_full = 0; lora_heads = lora_bad = 0;
}

// l_x turned against a chirp (up: a rising one is heard). The phase of a chirp: n^2 / 2N - n / 2 turns
static void l_turn(int up) {
  const uint32_t per = 4294967296.0 / L_N;
  uint32_t ph = 0, step = (uint32_t)(per / 2) - 0x80000000u;   // from n to n + 1
  if (!up) step = 0u - step;
  const uint32_t off = (uint32_t)(int32_t)(l_cfo * (float)per), turn = up ? per : 0u - per;
  for (int n = 0; n < L_N; n++) {
    const float c = fm_sine(ph + 0x40000000u), s = fm_sine(ph), re = l_x[2 * n], im = l_x[2 * n + 1];
    l_x[2 * n] = re * c + im * s; l_x[2 * n + 1] = im * c - re * s;
    ph += step + off; step += turn;
  }
}
// Transformed in place
static void l_fourier(void) {
  for (int i = 1, j = 0; i < L_N; i++) {
    int b = L_N >> 1;
    for (; j & b; b >>= 1) j ^= b;
    j ^= b;
    if (i < j) for (int k = 0; k < 2; k++) { const float v = l_x[2 * i + k]; l_x[2 * i + k] = l_x[2 * j + k]; l_x[2 * j + k] = v; }
  }
  for (int len = 2; len <= L_N; len <<= 1) for (int k = 0; k < len / 2; k++) {
    const uint32_t a = (uint32_t)(-(int64_t)k * (4294967296LL / len));
    const float wr = fm_sine(a + 0x40000000u), wi = fm_sine(a);
    for (int i = k; i < L_N; i += len) {
      float *p = &l_x[2 * i], *q = &l_x[2 * (i + len / 2)];
      const float xr = q[0] * wr - q[1] * wi, xi = q[0] * wi + q[1] * wr;
      q[0] = p[0] - xr; q[1] = p[1] - xi; p[0] += xr; p[1] += xi;
    }
  }
}
static void l_transform(int up) { l_turn(up); l_fourier(); }
// The strongest tone, its power, all the power; *part: how far beside the whole number
static int l_peak(float *most, float *all, float *part) {
  int at = 0; float m = 0, a = 0;
  for (int i = 0; i < L_N; i++) { const float p = l_x[2 * i] * l_x[2 * i] + l_x[2 * i + 1] * l_x[2 * i + 1]; a += p; if (p > m) { m = p; at = i; } }
  const float *x = &l_x[2 * at], *b = &l_x[2 * ((at + L_N - 1) % L_N)], *c = &l_x[2 * ((at + 1) % L_N)];
  const float dr = 2 * x[0] - b[0] - c[0], di = 2 * x[1] - b[1] - c[1], nr = b[0] - c[0], ni = b[1] - c[1], d = dr * dr + di * di;
  *part = d > 0 ? (nr * dr + ni * di) / d : 0;
  if (*part > 0.5f) *part = 0.5f;
  if (*part < -0.5f) *part = -0.5f;
  *most = m; *all = a;
  return at;
}

//------------------------------------------------------------------------------
// The code
//------------------------------------------------------------------------------
static const uint8_t l_words[16] = { 0x00, 0x17, 0x2D, 0x3A, 0x4E, 0x59, 0x63, 0x74, 0x8B, 0x9C, 0xA6, 0xB1, 0xC5, 0xD2, 0xE8, 0xFF };
static int l_nibble(int w, int n) {            // the nearest of the sixteen, its four bits backwards
  int best = 99, at = 0;
  for (int i = 0; i < 16; i++) {
    int c = l_words[i] >> (8 - n);
    if (n == 5) { const int d = l_words[i] >> 4; c = d << 1 | (__builtin_popcount((unsigned)d) & 1); }
    const int e = __builtin_popcount((unsigned)(w ^ c));
    if (e < best) { best = e; at = l_words[i] >> 4; }
  }
  return (at & 1) << 3 | (at & 2) << 1 | (at & 4) >> 1 | at >> 3;
}
static void l_done(void) {
  uint8_t w = 0xFF;
  for (int i = 0; i < l_len; i++) { l_buf[i] ^= w; w = (uint8_t)(w << 1 | ((w >> 7 ^ w >> 5 ^ w >> 4 ^ w >> 3) & 1)); }
  uint16_t c = 0;
  for (int i = 0; i < l_len - 2; i++) { c ^= (uint16_t)(l_buf[i] << 8); for (int k = 0; k < 8; k++) c = (uint16_t)(c & 0x8000 ? c << 1 ^ 0x1021 : c << 1); }
  c ^= l_buf[l_len - 1];
  if (l_len > 1) c ^= (uint16_t)(l_buf[l_len - 2] << 8);
  if (l_crc && c != (l_buf[l_len] | l_buf[l_len + 1] << 8)) { lora_bad++; return; }
  if (lora_full) return;
  for (int i = 0; i < l_len; i++) lora_p.data[i] = l_buf[i];
  lora_p.len = l_len; lora_p.power = l_power; lora_p.off = l_ppm; lora_p.snr = l_noise;
  lora_full = 1;
}
static void l_put(int nib) { if (l_nib < l_need) { uint8_t *b = &l_buf[l_nib / 2]; if (l_nib & 1) *b |= (uint8_t)(nib << 4); else *b = (uint8_t)nib; } l_nib++; }   // the low half first
// A block of symbols, `bits` of them good in each: as many words of n bits. 0: this packet is over, or nothing
static int l_take(int bits, int n) {
  uint8_t h[5] = { 0 };
  for (int r = 0; r < bits; r++) {
    int w = 0;
    for (int i = 0; i < n; i++) { const int j = ((i - 1 - r) % bits + bits) % bits; w = w << 1 | (l_sym[i] >> (bits - 1 - j) & 1); }
    const int v = l_nibble(w, n);
    if (l_state == L_BODY) l_put(v); else if (r < 5) h[r] = (uint8_t)v; else l_sym[7] = (uint8_t)v;
  }
  if (l_state == L_BODY) { if (l_nib < l_need) return 1; l_done(); return 0; }
  // The header: length, coding rate, whether there is a CRC, and five bits that check them
  const int a = h[0], b = h[1], c = h[2];
#define BIT(v, k) ((v) >> (k) & 1)
  const int chk = (BIT(a, 3) ^ BIT(a, 2) ^ BIT(a, 1) ^ BIT(a, 0)) << 4 | (BIT(a, 3) ^ BIT(b, 3) ^ BIT(b, 2) ^ BIT(b, 1) ^ BIT(c, 0)) << 3 | (BIT(a, 2) ^ BIT(b, 3) ^ BIT(b, 0) ^ BIT(c, 3) ^ BIT(c, 1)) << 2 |
                  (BIT(a, 1) ^ BIT(b, 2) ^ BIT(b, 0) ^ BIT(c, 2) ^ BIT(c, 1) ^ BIT(c, 0)) << 1 | (BIT(a, 0) ^ BIT(b, 1) ^ BIT(c, 3) ^ BIT(c, 2) ^ BIT(c, 1) ^ BIT(c, 0));
  l_len = (uint8_t)(a << 4 | b); l_cr = (uint8_t)(c >> 1); l_crc = c & 1;
  if (chk != ((h[3] & 1) << 4 | h[4]) || l_cr < 1 || l_cr > 4 || l_len < 1) return 0;
  lora_heads++;
  l_need = (uint16_t)(2 * (l_len + (l_crc ? 2 : 0))); l_nib = 0;
  l_state = L_BODY;
  l_put(l_sym[7]);                             // the sixth word is the text's first
  return 1;
}

//------------------------------------------------------------------------------
// Symbol after symbol
//------------------------------------------------------------------------------
static int near_(int a, int b) { const int d = (a - b) & (L_N - 1); return d <= 1 || d == L_N - 1; }
static void l_look(void) { l_state = L_LOOK; l_same = 0; l_was = -1; l_cfo = 0; l_step = 1.536f; }
static void l_symbol(void) {
  float m, a, part;
  if (l_state == L_SYNC) {                     // rising still, or falling already?
    l_transform(1);
    const int at = l_peak(&m, &a, &part);
    // Back to where it was: real and imaginary part exchanged, the same transform is the way back; then the other chirp
    for (int k = 0; k < 2; k++) { for (int i = 0; i < L_N; i++) { const float v = l_x[2 * i]; l_x[2 * i] = l_x[2 * i + 1] * (k ? 1.0f / L_N : 1); l_x[2 * i + 1] = v * (k ? 1.0f / L_N : 1); } if (!k) l_fourier(); }
    l_turn(0);
    float md, ad, pd;
    l_transform(0); l_peak(&md, &ad, &pd);
    if (md > m) { l_state = L_DOWN; if (!near_(l_was, L_WORD)) l_look(); return; }
    if (near_(at, 0)) { l_up += (((at + 1) % L_N) - 1 + part - l_up) * 0.3f; l_power = m / L_N / L_N; l_noise = m / (a - m + 1e-9f); }
    l_was = (int16_t)at;
    if (++l_same > 40) l_look();
    return;
  }
  if (l_state == L_DOWN) {
    l_transform(0);
    int at = l_peak(&m, &a, &part);
    if (at >= L_N / 2) at -= L_N;
    // Rising: error + late = l_up; falling, its tones counted the same way: error - late
    const float down = (float)at + part, cfo = (l_up + down) / 2, late = (l_up - down) / 2;
    l_cfo = cfo; l_ppm = cfo * (62500.0f / L_N) * 1e6f / l_rf; l_step = 1.536f * (1 - l_ppm * 1e-6f);
    // A quarter of a symbol more of it, less what we are late, and the symbols begin; a chip is 1.536 of the stream's values
    const float go = L_N / 4 - late;
    l_skip = (int16_t)go; l_pos += (go - (float)l_skip) * 1.536f;
    l_state = L_HEAD; l_nsym = 0;
    return;
  }
  l_transform(1);
  const int at = l_peak(&m, &a, &part);
  if (l_state == L_LOOK) {
    if (m > 0.025f * a && l_was >= 0 && near_(at, l_was)) l_same++; else l_same = 0;
    l_was = (int16_t)at;
    if (l_same >= 3) { l_skip = (int16_t)((L_N - at) % L_N); l_state = L_SYNC; l_same = 0; l_up = part; l_was = 0; }
    return;
  }
  // The sender's clock and ours go apart slowly: the tones' places say so
  l_cfo += 0.1f * part;
  // (In the header two bits of eight are not used: the tones are four apart)
  if (l_state == L_HEAD) { l_sym[l_nsym] = (uint8_t)(((at - 1 + 2) & (L_N - 1)) >> 2); l_sym[l_nsym] ^= l_sym[l_nsym] >> 1; }
  else { const uint8_t v = L_BITS == 6 ? (uint8_t)(((at - 1 + 2) & (L_N - 1)) >> 2) : (uint8_t)(at - 1); l_sym[l_nsym] = (uint8_t)(v ^ v >> 1); }
  const int n = l_state == L_HEAD ? 8 : 4 + l_cr;
  if (++l_nsym < n) return;
  l_nsym = 0;
  if (!l_take(l_state == L_HEAD ? 6 : L_BITS, n)) l_look();
}
static void lora_block(float *iq, int n) {
  float *in = l_in + 2 * L_TAPS;
  for (int i = 0; i < 2 * n; i++) in[i] = iq[i];
  while (l_pos < (float)(n + L_TAPS / 2)) {
    const int k = (int)l_pos; const float f = (l_pos - (float)k) * L_PHASES; int p = (int)(f + 0.5f);
    l_pos += l_step;
    if (l_skip > 0) { l_skip--; continue; }
    const float *x = l_in + 2 * k, *u = l_fir[p], *v = l_fir[L_PHASES - p];   // x is at or before the place, x + 1 after it
    float re = 0, im = 0;
    for (int t = 0; t < L_TAPS / 2; t++) { re += u[t] * x[-2 * t] + v[t] * x[2 + 2 * t]; im += u[t] * x[1 - 2 * t] + v[t] * x[3 + 2 * t]; }
    l_x[2 * l_n] = re; l_x[2 * l_n + 1] = im;
    if (++l_n == L_N) { l_n = 0; l_symbol(); }
  }
  l_pos -= (float)n;
  for (int i = 0; i < 2 * L_TAPS; i++) l_in[i] = l_in[2 * n + i];
}
#endif
