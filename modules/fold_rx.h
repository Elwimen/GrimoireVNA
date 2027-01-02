/* GrimoireVNA: LoRa packets wider than the codec hears, out of folded samples (owner, 2027-01-02). GPL v3 or later. */
// Meshtastic's channels are 250 kHz wide, the codec hears 96 kHz. The LO goes into the channel's middle: what is above it
// and what is under it fall on each other. A rising chirp's mirror picture is a falling one; turned against a chirp it is
// spread over all tones like noise, and the symbol still stands out. What is beyond some 90 kHz is lost, a third.
//   The mixer's own samples, 192,000 a second, become one value a chip. A symbol has N = 2^sf of them, 256 J, and
// wants a transform over all N, for which there is no room. But against the chirp c(n) = n^2 / 2N - n / 2 the value
// n + 256 j stands as n does, turned by n j / J: so for tone J m + b
//     X = sum over n of  c*(n) e^(-2 pi i n b / N) Y(n, (n + b) mod J) e^(-2 pi i n m / 256),
// where Y(n, q) is the transform over the J values n, n + 256, n + 512 ... J transforms of 256 points do it, one after
// the other in the same room, and only the strongest tone is kept. The processor has 8 ms for it all: everything is in
// pairs of 16 bits (simd.h).
//   Folded, a rising and a falling chirp look alike: after the preamble it goes by the two symbols of the sync word.
//   fold_block() runs in the stream's thread; a good packet, lo.buf and lo.len, waits with fold_p until fold_full is taken
// back, and the next one is let go by (it takes 16 symbols and more to come).
#ifndef FOLD_RX_H
#define FOLD_RX_H
#include "fm_rx.h"
#include "simd.h"
#define F_N     2048                           // the most chips in a symbol
#define F_TAPS  10
#define F_PHASES 16

static int8_t f_y[F_N] __attribute__((aligned(4)));   // the symbol, as strong as 8 bits like it: the J values n, n + 256 ... side by side, by eights
static uint32_t f_w[8][8];                     // their weights: real for 0 and 2, 1 and 3, 4 and 6, 5 and 7, then imaginary
static uint32_t f_z[256];                      // one of its transforms
static const uint32_t *f_turn;                 // the firmware's: a turn, cosine and sine
static int (*f_fourier)(uint32_t *z, uint32_t *power);
static int16_t f_in[F_TAPS + 192] __attribute__((aligned(4)));
static uint8_t f_sf, f_ldro; static uint16_t f_len, f_n; static uint32_t f_pos, f_step;   // (in 2^-24 samples)
static float f_step0, f_scale, f_mean, f_rms, f_tone, f_rf;
enum { F_LOOK, F_SYNC, F_DOWN, F_DOWN2, F_HEAD, F_BODY };
static uint8_t f_state, f_same; static int16_t f_was; static uint16_t f_skip; static int16_t f_off; static float f_cfo, f_up, f_ppm, f_size; static uint16_t f_sym[8]; static uint8_t f_nsym;
static struct { float size, ppm; } fold_p; static volatile uint8_t fold_full; static volatile uint16_t fold_heads, fold_bad, fold_long;   // headers, damaged ones, ones with the long interleaver

static gv_lora_t lo; static int (*l_coding)(gv_lora_t *, const uint16_t *, int, int, int);
// Between two samples, in 16 steps: a sinc up to 0.48 of the samples' rate under a Hamming window, 32000 for 1. Wider than
// the chips' rate asks for: for channels of 184 kHz and more
static const int16_t f_fir[F_PHASES + 1][F_TAPS] __attribute__((aligned(4))) = {
  { -206, 497, -864, 1164, 30720, 1164, -864, 497, -206, 0 },
  { -122, 237, -206, -543, 30528, 3097, -1565, 771, -295, 121 },
  { -46, 0, 389, -2004, 29955, 5228, -2286, 1049, -385, 144 },
  { 21, -208, 906, -3206, 29016, 7522, -3001, 1319, -473, 164 },
  { 78, -382, 1335, -4144, 27733, 9940, -3680, 1569, -555, 180 },
  { 123, -519, 1668, -4821, 26137, 12435, -4292, 1784, -624, 193 },
  { 157, -619, 1904, -5246, 24265, 14957, -4805, 1951, -677, 201 },
  { 181, -682, 2044, -5434, 22161, 17455, -5186, 2058, -707, 202 },
  { 196, -710, 2092, -5406, 19874, 19874, -5406, 2092, -710, 196 },
  { 202, -707, 2058, -5186, 17455, 22161, -5434, 2044, -682, 181 },
  { 201, -677, 1951, -4805, 14957, 24265, -5246, 1904, -619, 157 },
  { 193, -624, 1784, -4292, 12435, 26137, -4821, 1668, -519, 123 },
  { 180, -555, 1569, -3680, 9940, 27733, -4144, 1335, -382, 78 },
  { 164, -473, 1319, -3001, 7522, 29016, -3206, 906, -208, 21 },
  { 144, -385, 1049, -2286, 5228, 29955, -2004, 389, 0, -46 },
  { 121, -295, 771, -1565, 3097, 30528, -543, -206, 237, -122 },
  { 0, -206, 497, -864, 1164, 30720, 1164, -864, 497, -206 } };
static uint32_t f_pair(float lo, float hi) { return (uint32_t)((int)lo & 0xFFFF) | (uint32_t)(int)hi << 16; }
static void fold_start(const gv_api_t *api, int sf, uint32_t bw, float rf) {
  f_turn = api->turn; f_fourier = api->fourier; l_coding = api->lora;
  f_sf = (uint8_t)sf; f_len = (uint16_t)(1u << sf); f_ldro = (float)f_len / (float)bw > 0.016f; f_step0 = 192000.0f / (float)bw * 16777216.0f; f_step = (uint32_t)f_step0; f_tone = (float)bw / (float)f_len; f_rf = rf;
  for (int i = 0; i < F_TAPS + 192; i++) f_in[i] = 0;
  memset(f_y, 0, sizeof f_y); f_n = 0; f_pos = F_TAPS / 2 << 24; f_scale = 1; f_mean = f_rms = 0; f_state = F_LOOK; f_same = 0; f_was = -1; f_skip = 0; f_off = 0; f_cfo = 0;
  fold_full = 0; fold_heads = fold_bad = fold_long = 0;
}
#pragma GCC push_options
#pragma GCC optimize("O2")                     // (the rest of a module is made small)
// The J values n, n + 256 ... with the weights for each (n + b) mod J, and turned against the chirp: into f_z
static void f_weigh(int b, uint32_t st, uint32_t per) {
  const int more = f_len / 256 - 1; uint32_t ph = 0x00800000u;
  const int8_t *y = f_y;
  for (int n = 0; n < 256; n++, y += 8) {
    const uint32_t *w = f_w[(n + b) & more], y0 = sd_get(y), y1 = sd_get(y + 4);
    const uint32_t v0 = __sxtb16(y0), v1 = __sxtb16(sd_ror(y0, 8)), v2 = __sxtb16(y1), v3 = __sxtb16(sd_ror(y1, 8));
    const int re = __smlad(v3, w[3], __smlad(v2, w[2], __smlad(v1, w[1], __smuad(v0, w[0]))));
    const int im = __smlad(v3, w[7], __smlad(v2, w[6], __smlad(v1, w[5], __smuad(v0, w[4]))));
    f_z[n] = sd_back(((uint32_t)im << 11 & 0xFFFF0000u) | ((uint32_t)re >> 5 & 0xFFFF), f_turn[ph >> 24]);
    ph += st; st += per;
  }
}
// How far the sender is off: the whole tones are taken off after it (f_off), the fraction here (f_cfo), in the chirp and in
// the weights of the J values. (Not by taking the samples earlier: where a chirp starts again from below, that turns it)
static uint32_t f_per(void) { return 0xFFFFFFFFu / f_len + 1; }
static uint32_t f_first(int tone) { const uint32_t per = f_per(); return per / 2 - 0x80000000u + (uint32_t)(int32_t)(f_cfo * (float)per) + (uint32_t)tone * per; }   // the chirp, the sender's error, the tone
// The strongest tone of the symbol in f_y, and its share of all of them
static int f_tone_of(float *share) {
  const int J = f_len / 256;
  uint32_t most = 0; float all = 0; int at = 0;
  for (int q = 0; q < J; q++) for (int i = 0; i < 4; i++) {   // e^(-2 pi i j (q + f_cfo) / J)
    const int j = (i & 1) + (i & 2) * 2; uint32_t a[2];
    for (int k = 0; k < 2; k++) a[k] = (uint32_t)(int32_t)(((float)(((j + 2 * k) * q) & (J - 1)) + (float)(j + 2 * k) * f_cfo) / (float)J * 2147483648.0f) * 2u;
    f_w[q][i] = f_pair(4096 * fm_sine(a[0] + 0x40000000u), 4096 * fm_sine(a[1] + 0x40000000u));
    f_w[q][4 + i] = f_pair(-4096 * fm_sine(a[0]), -4096 * fm_sine(a[1]));
  }
  for (int b = 0; b < J; b++) {
    uint32_t p[2];
    f_weigh(b, f_first(b), f_per());
    const int i = f_fourier(f_z, p);
    all += (float)p[1];
    if (p[0] > most) { most = p[0]; at = i * J + b; }
  }
  *share = (float)most / (all + 1);
  f_size = __builtin_sqrtf((float)most) * 32 / (float)f_len / f_scale;
  return at;
}
#pragma GCC pop_options
// How far it is beside the whole number: the two halves of the symbol, the tone taken off, stand as far apart
__attribute__((noinline)) static float f_part(int at) {
  int h[2][2] = { { 0, 0 }, { 0, 0 } }; const uint32_t per = f_per(); uint32_t ph = 0x00800000u, st = f_first(at);
  for (int n = 0; n < f_len; n += 128) {
    const int8_t *y = f_y + (n & 255) * 8 + (n >> 8); int re = 0, im = 0;
    for (int i = 0; i < 128; i++, y += 8) { const uint32_t w = f_turn[ph >> 24]; re += *y * (int16_t)w; im -= *y * (int16_t)(w >> 16); ph += st; st += per; }
    int *v = h[n >= f_len / 2]; v[0] += re; v[1] += im;
  }
  const float a = (float)h[0][0], b = (float)h[0][1], c = (float)h[1][0], d = (float)h[1][1];
  return vna_atan2f(d * a - c * b, c * a + d * b) * (1 / 3.14159265f);
}

static int f_signed(int v) { return v >= f_len / 2 ? v - f_len : v; }
static int f_near(int a, int b) { const int d = (a - b) & (f_len - 1); return d <= 1 || d == f_len - 1; }
static void f_look(void) { f_state = F_LOOK; f_same = 0; f_was = -1; f_off = 0; f_cfo = 0; f_step = (uint32_t)f_step0; }
__attribute__((noinline)) static void f_symbol(void) {
  float share, part;
  if (f_state == F_DOWN) { f_state = F_DOWN2; return; }   // the first falling chirp: nothing to learn
  const int at = f_tone_of(&share), s = f_signed(at);
  if (f_state == F_LOOK) {
    f_same = f_was >= 0 && f_near(at, f_was) && share > 9.0f / f_len ? (uint8_t)(f_same + 1) : 0;
    f_was = (int16_t)at;
    if (f_same >= 3) { part = f_part(at); f_skip = (uint16_t)((f_len - at) % f_len); f_state = F_SYNC; f_up = part; f_was = 0; f_same = 0; }
    return;
  }
  // (in the packet every fourth symbol says how far it is off: the clocks go apart slowly, and it is a tenth of the work)
  part = f_state >= F_HEAD && ++f_same & 3 ? 0 : f_part(at);
  if (f_state == F_SYNC) {
    const int by = (int)(f_up + 8.5f) - 8;     // the preamble's place: half a tone beside at the start, and it drifts
    if (s <= 2 && s >= -2) { f_up += ((float)s + part - f_up) * 0.3f; if (!fold_full) fold_p.size = f_size; }
    if (f_near(at, f_len - 40 + by) && f_near(f_was, 16 + by)) { f_state = F_DOWN; return; }   // 0x2B: 16 and, its half counted as signed, -40
    f_was = (int16_t)at;
    if (++f_same > 24) f_look();
  } else if (f_state == F_DOWN2) {             // folded, a falling chirp's tone is a rising one's the other way round
    const float down = -((float)s + part), late = (f_up - down) / 2, cfo = (f_up + down) / 2;
    f_off = (int16_t)(cfo < 0 ? cfo - 0.5f : cfo + 0.5f);
    f_cfo = cfo - (float)f_off;
    const float go = (float)(f_len / 4) - late;
    f_ppm = cfo * f_tone * 1e6f / f_rf; f_step = (uint32_t)(f_step0 * (1 - f_ppm * 1e-6f));
    f_skip = (uint16_t)go; f_pos += (uint32_t)((go - (float)f_skip) * (float)f_step);
    f_state = F_HEAD; f_nsym = 0;
  } else {
    const int head = f_state == F_HEAD, red = head || f_ldro, n = head ? 8 : 4 + lo.cr;
    f_cfo += 0.3f * part;
    const int t = at - f_off, v = red ? ((t + 1) & (f_len - 1)) >> 2 : (t - 1) & (f_len - 1);
    f_sym[f_nsym++] = (uint16_t)(v ^ v >> 1);
    if (f_nsym < n) return;
    f_nsym = 0;
    if (fold_full) { f_look(); return; }
    const int r = l_coding(&lo, f_sym, red ? f_sf - 2 : f_sf, n, head);
    if (head) { if (r == GV_LORA_LONG) fold_long++; if (r != GV_LORA_MORE) f_look(); else { fold_heads++; f_state = F_BODY; } return; }
    if (r == GV_LORA_MORE) return;
    if (r == GV_LORA_BAD) fold_bad++;
    else { fold_p.ppm = f_ppm; fold_full = 1; }
    f_look();
  }
}
#pragma GCC push_options
#pragma GCC optimize("O2")
// Values at the chips' rate out of f_in, until the symbol is whole (1) or the samples are used up
static int f_chips(int32_t scale) {
  uint32_t pos = f_pos; const uint32_t step = f_step; int n = f_n; const int len = f_len;
  int8_t *y = f_y + (n & 255) * 8 + (n >> 8), *const end = f_y + sizeof f_y;
  while (n < len && pos < (192u + F_TAPS / 2) << 24) {
    const int16_t *x = f_in + (pos >> 24) - (F_TAPS / 2 - 1); const uint32_t *h = (const uint32_t *)(const void *)f_fir[((pos & 0xFFFFFF) + (1 << 19)) >> 20];
    const int s = __smlad(sd_get(x + 8), h[4], __smlad(sd_get(x + 6), h[3], __smlad(sd_get(x + 4), h[2], __smlad(sd_get(x + 2), h[1], __smuad(sd_get(x), h[0])))));
    const int q = (int)((int64_t)s * scale >> 32);
    *y = (int8_t)__ssat(q, 8); y += 8;
    if (y >= end) y -= sizeof f_y - 1;
    n++; pos += step;
  }
  f_pos = pos; f_n = (uint16_t)n;
  return n == len;
}
static void fold_block(float *raw, int n) {    // (the stream's raw blocks: 192 of 16 bits)
  const uint8_t *x = (const uint8_t *)(const void *)raw; int16_t *in = f_in + F_TAPS;
  const uint32_t mean = f_pair(f_mean, f_mean);
  int64_t sq = 0; int m = 0;
  for (int i = 0; i < n; i += 2) { const uint32_t v = __ssub16(sd_get(x + 2 * i), mean); __builtin_memcpy(in + i, &v, 4); m = __smlad(v, 0x00010001u, m); sq = __smlald(v, v, sq); }
  f_mean += (float)m / (float)n * 0.05f;
  // As strong as fits: rms of 20 in eight bits; at once when it gets stronger, slowly back
  const float rms = __builtin_sqrtf((float)(int32_t)(sq >> 8) * 256 / (float)n) + 0.1f;
  f_rms = rms > f_rms ? rms : f_rms + (rms - f_rms) * 0.02f;
  f_scale = 20 / f_rms;
  while (f_pos < (192u + F_TAPS / 2) << 24) {
    while (f_skip && f_pos < (192u + F_TAPS / 2) << 24) { f_skip--; f_pos += f_step; }
    if (f_chips((int32_t)(f_scale * (4294967296.0f / 32000)))) { f_n = 0; f_symbol(); }
  }
  f_pos -= 192u << 24;
  for (int i = 0; i < F_TAPS; i++) f_in[i] = f_in[n + i];
}
#pragma GCC pop_options
#endif
