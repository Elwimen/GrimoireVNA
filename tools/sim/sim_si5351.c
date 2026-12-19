/* GrimoireVNA: the simulator's build of firmware/drivers/si5351.c, for the clock chips' band tables (T035). GPL v3 or later. */
// si5351.c is built unchanged, with nothing on the I2C bus (as tools/host_tests/test_bandtables.c
// does), so the chip setting selects the real band table and harmonic threshold. Screens ask
// measure_harmonic_from() where the harmonic readings start; it is measure/sweep.c's, copied
// below with its getFrequency(), until the simulator builds the sweep code itself.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "hw_quirks.h"
bool i2c_transfer(uint8_t addr, const uint8_t *w, size_t wn) { (void)addr; (void)w; (void)wn; return true; }
bool i2c_receive(uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn) {
  (void)addr; (void)w; (void)wn; memset(r, 0, rn); return true;
}
void tlv320aic3204_set_gain(uint8_t lgain, uint8_t rgain) { (void)lgain; (void)rgain; }
void generate_DSP_Table(int offset) { (void)offset; }
#define chThdSleepMicroseconds(us) ((void)(us))
#define US2ST(us) (us)
#include "si5351.c"

void hwq_set_chip(int mode) {
  config._band_mode = (uint8_t)mode;
  config._harmonic_freq_threshold = si5351_default_threshold((uint16_t)mode);
  si5351_set_band_mode((uint16_t)mode);
}

// measure/sweep.c (copied): the sweep's frequencies, and the first point measured on a harmonic
freq_t getFrequency(uint16_t idx) {
  freq_t span = frequency1 - frequency0, n = sweep_points - 1;
  freq_t delta = span / n, error = span % n;
  return frequency0 + delta * idx + (n / 2 + error * idx) / n;
}
int measure_harmonic_from(void) {
  freq_t limit = config._harmonic_freq_threshold;
  int i;
  for (i = 0; i < sweep_points; i++)
    if (getFrequency(i) > limit) break;
  return i;
}
