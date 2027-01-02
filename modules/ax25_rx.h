/* GrimoireVNA: packets of 1200 baud (Bell 202) out of an FM channel (owner, 2027-01-02). GPL v3 or later. */
// 24,000 values a second of fm_rx.h: 20 a bit. How much of 1200 and of 2200 Hz there is in the last 20; which is more
// is the tone. Transmitters raise the higher tone by up to 6 dB or do not, so there are three judges, who want the
// higher one 6 dB stronger, as strong, or may have it 6 dB weaker; each has a bit clock, takes the frame apart (NRZI,
// the stuffed 0s, the flags: AX.25 2.2) and checks its FCS. The same frame from a second judge is dropped.
//   ax_block() runs in the stream's thread; ax_get() hands the frames over to the module.
#ifndef AX25_RX_H
#define AX25_RX_H
#define FM_MOST 24
#include "fm_rx.h"
#define AX_RATE   24000u
#define AX_MOST   332                          // bytes of a frame: 10 addresses, control, PID, 256, FCS
#define AX_JUDGES 3
#define AX_WAIT   2                            // frames that wait to be fetched
#define AX_N      20

static struct { float clock; uint8_t tone, was, ones, in; uint16_t bits; uint8_t f[AX_MOST]; } ax_j[AX_JUDGES];
static struct { uint16_t n; float power, off; uint8_t f[AX_MOST]; } ax_q[AX_WAIT];
static volatile uint8_t ax_put, ax_got;        // frames handed in and out
static uint32_t ax_phase[2], ax_last_at, ax_now; static uint16_t ax_last;
static int32_t ax_ring[AX_N][4], ax_sum[4]; static uint8_t ax_at;
static float ax_mean;                          // the carrier's own frequency: how far the other side is off

static int ax_fcs(const uint8_t *p, int n) {   // right: 0
  uint16_t c = 0xFFFF;
  while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (uint16_t)(c & 1 ? c >> 1 ^ 0x8408 : c >> 1); }
  return c ^ 0xF0B8;
}
static void ax_start(void) {
  fm_start(AX_RATE, 6500);
  for (int j = 0; j < AX_JUDGES; j++) { ax_j[j].clock = 0; ax_j[j].in = ax_j[j].ones = 0; ax_j[j].bits = 0; }
  for (int i = 0; i < AX_N; i++) for (int k = 0; k < 4; k++) ax_ring[i][k] = 0;
  for (int k = 0; k < 4; k++) ax_sum[k] = 0;
  ax_at = 0; ax_mean = 0; ax_put = ax_got = 0; ax_phase[0] = ax_phase[1] = 0; ax_last_at = ax_now = 0;
}
static void ax_frame(const uint8_t *f, int n) {
  if (n < 17 || ax_fcs(f, n)) return;
  uint16_t sum = (uint16_t)(f[n - 2] | f[n - 1] << 8);
  if (sum == ax_last && ax_now - ax_last_at < AX_RATE / 5) return;   // another judge had it
  ax_last = sum; ax_last_at = ax_now;
  if ((uint8_t)(ax_put - ax_got) >= AX_WAIT) return;
  int k = ax_put % AX_WAIT;
  for (int i = 0; i < n - 2; i++) ax_q[k].f[i] = f[i];
  ax_q[k].n = (uint16_t)(n - 2); ax_q[k].power = fm_power; ax_q[k].off = ax_mean;
  ax_put++;
}
static void ax_bit(int j, int b) {
  uint8_t *f = ax_j[j].f;
  int bits = ax_j[j].bits;
  if (b) { if (++ax_j[j].ones > 6) ax_j[j].in = 0; }
  else {
    int ones = ax_j[j].ones;
    ax_j[j].ones = 0;
    if (ones == 5) return;                     // stuffed
    if (ones == 6) {                           // a flag: its first seven bits went in as data
      if (ax_j[j].in && bits >= 7 && (bits - 7) % 8 == 0) ax_frame(f, (bits - 7) / 8);
      ax_j[j].in = 1; ax_j[j].bits = 0;
      return;
    }
  }
  if (!ax_j[j].in) return;
  if (bits >= 8 * AX_MOST) { ax_j[j].in = 0; return; }
  f[bits / 8] = (uint8_t)(f[bits / 8] >> 1 | b << 7);
  ax_j[j].bits = (uint16_t)(bits + 1);
}
static void ax_block(float *iq, int n) {
  static const float want[AX_JUDGES] = { 0.25f, 1, 4 };   // the higher tone's power against the lower one's
  fm_block(iq, n);
  for (int i = 0; i < n; i++) {
    ax_mean += (fm_out[i] - ax_mean) * (1.0f / 400);
    float v = fm_out[i] - ax_mean;
    int32_t x = (int32_t)(v > 12000 ? 12000 : v < -12000 ? -12000 : v), *r = ax_ring[ax_at];
    for (int k = 0; k < 2; k++) {
      ax_phase[k] += (uint32_t)(((uint64_t)(k ? 2200 : 1200) << 32) / AX_RATE);
      int32_t c = x * (int32_t)(1024 * fm_sine(ax_phase[k] + 0x40000000u)), s = x * (int32_t)(1024 * fm_sine(ax_phase[k]));
      ax_sum[2 * k] += c - r[2 * k]; ax_sum[2 * k + 1] += s - r[2 * k + 1];
      r[2 * k] = c; r[2 * k + 1] = s;
    }
    if (++ax_at == AX_N) ax_at = 0;
    ax_now++;
    float lo = (float)ax_sum[0] * (float)ax_sum[0] + (float)ax_sum[1] * (float)ax_sum[1], hi = (float)ax_sum[2] * (float)ax_sum[2] + (float)ax_sum[3] * (float)ax_sum[3];
    for (int j = 0; j < AX_JUDGES; j++) {
      int tone = lo * want[j] > hi;
      float c = ax_j[j].clock + 1.0f / AX_N;
      if (tone != ax_j[j].tone) { ax_j[j].tone = (uint8_t)tone; c += (0.5f - c) * 0.25f; }   // a change belongs half way between two looks
      if (c >= 1) { c -= 1; ax_bit(j, tone == ax_j[j].was); ax_j[j].was = (uint8_t)tone; }
      ax_j[j].clock = c;
    }
  }
}
#endif
