/* GrimoireVNA: PORT 2's receiver in numbers, for the modules that listen (Counter, Modulation). GPL v3 or later. */
#ifndef PORT2RX_H
#define PORT2RX_H
// dBm at PORT 2 that would fill the codec: 500 mVpp into 50 ohm (1 Vpp with nothing on the generator), -2.04 dBm at
// 10 MHz, is 13.8 dB under that on the owner's unit (2026-12-30). Other frequencies and units are taken to be the same
// with no gain. With the codec's gain at 12 dB the mixer's noise is what counts, 5 dB better; more of it brings nothing.
// What would fill the codec then is heard once more without, and counted four times
#define RX_GAIN  24                            // in 0.5 dB steps, as api->rx takes it
#define RX_LOUD  4                             // and what it makes of an amplitude
#define RX_MOST  28000                         // samples higher than this: too strong for it
#define FULL_DBM (11.8f - 12.04f)
// How much less it hears further from the LO, as a factor that puts an amplitude right (docs/hardware/README.md)
static inline float rx_gain(float hz) {
  static const float g[] = { 0.92f, 1.0f, 1.15f, 1.62f, 2.34f, 2.69f, 3.89f, 5.0f }, at[] = { 0, 12e3f, 20e3f, 40e3f, 64e3f, 76e3f, 88e3f, 92e3f };
  int i = 0;
  while (i < 6 && hz > at[i + 1]) i++;
  if (hz < 0) hz = 0;
  if (hz > 92e3f) hz = 92e3f;
  return g[i] + (g[i + 1] - g[i]) * (hz - at[i]) / (at[i + 1] - at[i]);
}
#endif
