/* GrimoireVNA: the simulator's measuring, measure/measure.h on a simulated antenna (T047). GPL v3 or later. */
// What screens measure with: the sweep settings (as measure/sweep.c keeps them, in current_props),
// a sweep that completes on every pass of the main loop (sim.c), and S11 from a simulated antenna
// on PORT 1: Z = 59 + j140 (f - 14.074 MHz) ohms, the 20 m dipole of the design canvas. The
// calibration is sim_cal (measure_cal_t) over sim_cal_lo..sim_cal_hi.
#include <complex.h>
#include <math.h>
#include "ch.h"
#include "nanovna.h"
#include "measure.h"
#include "sim.h"

freq_t sim_cal_lo = 1500000, sim_cal_hi = 31000000;   // the HF range (FR-003)
bool sim_fresh;

measure_cal_t measure_cal_state(void) { return (measure_cal_t)sim_cal; }
bool measure_cal_covers(freq_t lo, freq_t hi) { return sim_cal && lo >= sim_cal_lo && hi <= sim_cal_hi; }

void measure_set_range(freq_t lo, freq_t hi, uint16_t points) {
  if (points < MEASURE_POINTS_MIN) points = MEASURE_POINTS_MIN;
  if (points > MEASURE_POINTS_MAX) points = MEASURE_POINTS_MAX;
  sweep_points = points;
  frequency0 = lo;
  frequency1 = hi ? hi : lo;
  sim_fresh = false;                       // update_frequencies()
}
bool measure_fresh(void) { return sim_fresh; }
uint16_t measure_points(void) { return sweep_points; }
freq_t measure_freq(int i) { return (uint32_t)i < sweep_points ? getFrequency((uint16_t)i) : 0; }

double complex sim_antenna_z(freq_t f) { return 59.0 + I * 140.0 * (f / 1e6 - 14.074); }

void measure_s11(int i, float *re, float *im) {
  if ((uint32_t)i >= sweep_points) { *re = *im = 0; return; }
  double complex z = sim_antenna_z(getFrequency((uint16_t)i)), g = (z - 50) / (z + 50);
  *re = (float)creal(g); *im = (float)cimag(g);
}
void measure_s21(int i, float *re, float *im) { (void)i; *re = *im = 0; }

// On the unit vna_sqrtf is the FPU's vsqrt (measure/vna_math.h), correctly rounded as sqrtf is;
// vna_math.c's software one is for units without an FPU (and shifts a negative exponent on a PC)
float vna_sqrtf(float x) { return sqrtf(x); }
