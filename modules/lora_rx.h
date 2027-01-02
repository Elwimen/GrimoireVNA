/* GrimoireVNA: LoRa packets, 62.5 kHz wide, spreading factor 8, out of the stream (owner, 2027-01-02). GPL v3 or later. */
// 96,000 values a second of the stream, the channel's middle at 0 Hz. Made into one value a chip (62,500 a second), 256
// of them a symbol; turned against a chirp, a symbol is a tone, and a Fourier transform says which.
//   1. Looking: the same tone in four symbols running is a preamble. The next ones are taken so that it is tone 0.
//   2. After it two symbols (the sync word, 0x12 for private networks: 8 and 16) and two and a quarter chirps downwards.
// A rising chirp takes a frequency error and a late start for the same thing, a falling one for the opposite: both
// together tell them apart.
//   3. Eight symbols with six bits each: the header. Then the rest, eight bits each: Gray, a diagonal interleaver, a
// Hamming code of 4/5 to 4/8, whitening, a CRC.
// The coding is the firmware's (firmware/measure/tools.c).
//   lora_block() runs in the stream's thread; a good packet waits in lora_p until lora_full is taken back.
#ifndef LORA_RX_H
#define LORA_RX_H
#include "fm_rx.h"
#define L_N     256
#define L_TAPS  12
#define L_PHASES 32
#ifndef L_WORD
#define L_WORD0 8                              // the sync word's two symbols, 8 times its halves: 0x12. (The halves count as signed: Meshtastic's 0x2B is 16 and 216, heard from a T1000-E, 2027-01-02)
#define L_WORD  16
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
static uint16_t l_sym[8]; static uint8_t l_nsym;
static struct { uint8_t data[GV_LORA_MOST]; uint8_t len; float power, off, snr; } lora_p; static volatile uint8_t lora_full; static volatile uint16_t lora_heads, lora_bad;   // headers seen, packets whose CRC was wrong

static gv_lora_t lo; static int (*l_coding)(gv_lora_t *, const uint16_t *, int, int, int);

static void lora_start(const gv_api_t *api, float rf) {             // rf: the frequency, as the sender's one crystal makes its chips too
  // A windowed sinc, a little under half the chips' rate wide
  for (int p = 0; p <= L_PHASES; p++) for (int k = 0; k < L_TAPS / 2; k++) {
    const float x = (float)k + (float)p / L_PHASES, t = 0.345f * 2 * x, w = x / (L_TAPS / 2);   // from the middle
    float turns = t / 2; turns -= (float)(int)turns;
    const float s = t < 1e-4f ? 1 : fm_sine((uint32_t)(turns * 4294967000.0f)) / (3.14159265f * t);
    l_fir[p][k] = w >= 1 ? 0 : 0.69f * s * (0.54f + 0.46f * fm_sine((uint32_t)(w * 2147483000.0f) + 0x40000000u));
  }
  for (unsigned i = 0; i < sizeof l_in / sizeof l_in[0]; i++) l_in[i] = 0;
  l_coding = api->lora; l_rf = rf; l_step = 1.536f;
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
// Symbol after symbol
//------------------------------------------------------------------------------
static int near_(int a, int b) { const int d = (a - b) & (L_N - 1); return d <= 1 || d == L_N - 1; }
static void l_look(void) { l_state = L_LOOK; l_same = 0; l_was = -1; l_cfo = 0; l_step = 1.536f; }
static void l_symbol(void) {
  float m, a, part;
  if (l_state == L_SYNC) {                     // still the preamble, or the two symbols of the sync word, one behind the other?
    // One transform a symbol, no more: with three, to compare rising with falling, the unit did not keep up (2027-01-02)
    l_transform(1);
    const int at = l_peak(&m, &a, &part);
    if (near_(at, 0)) { l_up += (((at + 1) % L_N) - 1 + part - l_up) * 0.3f; l_power = m / L_N / L_N; l_noise = m / (a - m + 1e-9f); }
    if (near_(at, L_WORD) && near_(l_was, L_WORD0)) { l_state = L_DOWN; l_same = 1; return; }
    l_was = (int16_t)at;
    if (++l_same > 40) l_look();
    return;
  }
  if (l_state == L_DOWN) {
    if (l_same) { l_same = 0; return; }        // the first falling one may have something of the sync word in it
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
  const int head = l_state == L_HEAD, v = head || L_BITS == 6 ? ((at - 1 + 2) & (L_N - 1)) >> 2 : (at - 1) & (L_N - 1), n = head ? 8 : 4 + lo.cr;
  l_sym[l_nsym] = (uint16_t)(v ^ v >> 1);
  if (++l_nsym < n) return;
  l_nsym = 0;
  const int got = l_coding(&lo, l_sym, head ? 6 : L_BITS, n, head);
  if (head && got != GV_LORA_NOT && got != GV_LORA_LONG) { lora_heads++; l_state = L_BODY; }
  if (got == GV_LORA_MORE) return;
  if (got == GV_LORA_BAD) lora_bad++;
  if (got == GV_LORA_GOOD && !lora_full) {
    for (int i = 0; i < lo.len; i++) lora_p.data[i] = lo.buf[i];
    lora_p.len = lo.len; lora_p.power = l_power; lora_p.off = l_ppm; lora_p.snr = l_noise;
    lora_full = 1;
  }
  l_look();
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
