/*
 * GrimoireVNA host test (T016, research R4): the clock generator band tables from hugen79's
 * NanoVNA-H 1.2.52, selected at runtime.
 *
 * For each chip (Si5351, MS5351, SWC5351), with its default harmonic threshold
 * (290.00011 MHz, 290.00011 MHz, 300.00011 MHz) and at the limits of the allowed range
 * (267 MHz to 300.00011 MHz; hugen79's 260 MHz leaves a Si5351 row unreachable), sweeping the firmware's range (FREQUENCY_MIN to FREQUENCY_MAX):
 *   - the harmonic level (table row) never decreases as the frequency rises;
 *   - every row is used by some frequency in that range, except a top row that only starts
 *     above FREQUENCY_MAX (no unreachable row inside the range);
 *   - the default threshold of each chip is the one hugen79 ships.
 * GPL v3 or later, same as NanoVNA-D.
 */
#include <stdio.h>
#include <string.h>
#include "ch.h"
#include "nanovna.h"
config_t config;
bool i2c_transfer(uint8_t addr, const uint8_t *w, size_t wn) { (void)addr; (void)w; (void)wn; return true; }
bool i2c_receive(uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn) {
  (void)addr; (void)w; (void)wn; memset(r, 0, rn); return true;
}
void tlv320aic3204_set_gain(uint8_t lgain, uint8_t rgain) { (void)lgain; (void)rgain; }
void generate_DSP_Table(int offset) { (void)offset; }
#define chThdSleepMicroseconds(us) ((void)(us))
#define US2ST(us) (us)
#include "si5351.c"

static int fails, checks;
static void expect(const char *what, int ok) { checks++; if (!ok) { fails++; printf("FAIL %s\n", what); } }

static void check_mode(uint16_t mode, uint32_t threshold, int rows, const char *name) {
  char t[160];
  config._band_mode = mode;
  config._harmonic_freq_threshold = threshold;
  si5351_set_band_mode(mode);
  uint32_t last = 0, used = 0;
  int monotone = 1;
  for (uint64_t f = FREQUENCY_MIN; f <= FREQUENCY_MAX; f += (f < 100000 ? 100 : f < 1000000 ? 1000 : f < 100000000 ? 100000 : 1000000)) {
    uint32_t lvl = si5351_get_harmonic_lvl((uint32_t)f);
    if (lvl < last) monotone = 0;
    last = lvl;
    if (lvl < 32) used |= 1u << lvl;
  }
  snprintf(t, sizeof t, "%s at %u Hz: the row never decreases with frequency", name, threshold);
  expect(t, monotone);
  // The top row starts where the row below it ends: it is outside the range when that is >= FREQUENCY_MAX
  uint64_t below_top = band_s[rows - 2].freq; if (below_top < 20) below_top *= threshold;
  int need = below_top < FREQUENCY_MAX ? rows : rows - 1, missing = 0;
  for (int i = 1; i < need; i++) if (!(used & (1u << i))) missing++;   // row 0 is the table's start marker
  snprintf(t, sizeof t, "%s at %u Hz: rows 1-%d are all used inside the range (%d unused)", name, threshold, need - 1, missing);
  expect(t, missing == 0);
}

int main(void) {
  static const char *const names[3] = {"Si5351", "MS5351", "SWC5351"};
  expect("Si5351 default threshold is 290.00011 MHz", si5351_default_threshold(0) == 290000110U);
  expect("MS5351 default threshold is 290.00011 MHz", si5351_default_threshold(1) == 290000110U);
  expect("SWC5351 default threshold is 300.00011 MHz", si5351_default_threshold(2) == 300000110U);
  expect("the threshold is clamped to 267 MHz .. 300.00011 MHz",
         clamp_harmonic_threshold(1) == HARMONIC_THRESHOLD_MIN && clamp_harmonic_threshold(400000000U) == HARMONIC_THRESHOLD_MAX &&
         clamp_harmonic_threshold(290000110U) == 290000110U);
  const int rows[3] = { (int)(sizeof band_strategy_H4_SI5351 / sizeof band_strategy_H4_SI5351[0]),
                         (int)(sizeof band_strategy_36H_MS5351 / sizeof band_strategy_36H_MS5351[0]),
                         (int)(sizeof band_strategy_37H_SJWCH5351 / sizeof band_strategy_37H_SJWCH5351[0]) };
  for (uint16_t m = 0; m < 3; m++) {
    check_mode(m, si5351_default_threshold(m), rows[m], names[m]);
    check_mode(m, HARMONIC_THRESHOLD_MIN, rows[m], names[m]);
    check_mode(m, HARMONIC_THRESHOLD_MAX, rows[m], names[m]);
  }
  printf("%d checks, %d failed\n%s\n", checks, fails, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
