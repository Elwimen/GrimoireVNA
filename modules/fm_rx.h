/* GrimoireVNA: an FM channel on PORT 2, as its frequency from moment to moment, for the modules that receive. GPL v3 or later. */
// On the firmware's stream (api->rx_stream, firmware/measure/stream.h): a channel filter of 15 taps, as wide as the
// mode, and how far the phase turns from one value to the next. One receiver a module.
#ifndef FM_RX_H
#define FM_RX_H
#include "gv_mod.h"
#include "vna_math.h"
#include "port2rx.h"
#define FM_TAPS 15
#ifndef FM_MOST
#define FM_MOST 48                             // values a block: 48,000 a second
#endif

static float fm_h[FM_TAPS / 2 + 1];            // the filter from its middle outwards
static float fm_z[2 * (FM_TAPS - 1 + FM_MOST)], fm_was[2], fm_per;
static float fm_power;                         // what the channel holds, smoothed over some 10 ms, in counts^2
static float fm_out[FM_MOST];                  // Hz from the middle

// The sine of a turn of 2^32, within 0.1 %
static float fm_sine(uint32_t phase) {
  float x = (float)(int32_t)phase * (1.0f / 2147483648.0f), y = 4 * x * (1 - (x < 0 ? -x : x));
  return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}
// half: from the middle to where the filter is 6 dB down, in Hz
__attribute__((unused)) static void fm_start(uint32_t rate, float half) {
  float sum = 0;
  const float t = half / (float)rate;          // turns a tap
  for (int k = 0; k <= FM_TAPS / 2; k++) {
    float w = 0.54f + 0.46f * fm_sine((uint32_t)((float)k / (FM_TAPS + 1) * 4294967000.0f) + 0x40000000u);   // Hamming
    float turns = t * (float)k;
    turns -= (float)(int)turns;
    fm_h[k] = w * (k ? fm_sine((uint32_t)(turns * 4294967000.0f)) / (3.14159265f * (float)k) : 2 * t);
    sum += k ? 2 * fm_h[k] : fm_h[k];
  }
  for (int k = 0; k <= FM_TAPS / 2; k++) fm_h[k] /= sum;
  for (unsigned i = 0; i < sizeof fm_z / sizeof fm_z[0]; i++) fm_z[i] = 0;
  fm_was[0] = fm_was[1] = 0; fm_power = 0;
  fm_per = (float)rate / 6.2831853f;
}
// A block of the stream: fm_out has n values after it
__attribute__((unused)) static void fm_block(const float *iq, int n) {
  float *z = fm_z;
  for (int i = 0; i < 2 * n; i++) z[2 * (FM_TAPS - 1) + i] = iq[i];
  float a = fm_was[0], b = fm_was[1], power = 0;
  for (int i = 0; i < n; i++, z += 2) {
    const float *m = z + 2 * (FM_TAPS / 2);
    float re = fm_h[0] * m[0], im = fm_h[0] * m[1];
    for (int k = 1; k <= FM_TAPS / 2; k++) { re += fm_h[k] * (m[-2 * k] + m[2 * k]); im += fm_h[k] * (m[1 - 2 * k] + m[1 + 2 * k]); }
    fm_out[i] = vna_atan2f(im * a - re * b, re * a + im * b) * fm_per;
    a = re; b = im; power += re * re + im * im;
  }
  fm_was[0] = a; fm_was[1] = b;
  fm_power += (power / (float)n - fm_power) * 0.1f;
  for (int i = 0; i < 2 * (FM_TAPS - 1); i++) fm_z[i] = fm_z[2 * n + i];
}
// dBm at PORT 2 of a power like fm_power, `away` Hz from the LO; h3: through the LO's 3rd harmonic
__attribute__((unused)) static float fm_dbm_of(float power, float away, int h3) {
  return vna_log10f_x_10(power + 1e-3f) + 2 * vna_log10f_x_10(rx_gain(away)) + FULL_DBM - 15 * 6.0206f + (h3 ? 9.5f : 0);
}
#endif
