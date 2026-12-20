/* GrimoireVNA: host test of the calibration wizard, firmware/measure/calwizard.c (T045); the H4 readings from DipStick's tools/sim/dt_sim.c (DT-2.0 test 7). GPL v3 or later. See CREDITS.md. */
// The part check, on raw readings recorded from a real NanoVNA-H4 (hardware 4.3_MS, DipStick 1.12)
// at the OPEN, SHORT and LOAD steps of the three ranges, and on a unit whose raw signal is weak
// (an OPEN reads about 0.09, DipStick issue #45):
//   - the right parts pass at SHORT and LOAD on HF, VHF/UHF and LoRa;
//   - a LOAD or the OPEN again at the SHORT step, the OPEN or the SHORT again at the LOAD step,
//     and a LOAD at the OPEN step (caught at SHORT, or where the signal is weak at LOAD, as
//     DipStick's notes say) are each named;
// and the flow, with a fake unit:
//   - a refused part keeps the step; an OPEN that was a LOAD goes back to OPEN;
//   - THRU measured or skipped finishes; the kind saved is the range's; BACK saves nothing and
//     lets the store choose again; the store is held from the first step to the end.
#include <stdio.h>
#include <string.h>
#include <complex.h>
#include <math.h>
#include "calwizard.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

// Hz, then open re im, short re im, load re im, as DipStick's simulator has them
static const double h4_raw[][7] = {
  {1.5e6, 0.6606, -0.0001, -0.8798, -0.0051, 0.0088, -0.0012},
  {31e6, 0.6589, -0.0609, -0.8747, 0.0874, 0.0087, -0.0052},
  {45e6, 0.6564, -0.0884, -0.8697, 0.1262, 0.0146, -0.0083},
  {152.5e6, 0.5961, -0.2726, -0.7656, 0.3772, 0.0070, -0.0268},
  {260e6, 0.4918, -0.4483, -0.5944, 0.5897, -0.0086, -0.0416},
  {367.5e6, 0.3243, -0.5658, -0.3425, 0.6930, -0.0288, -0.0480},
  {475e6, 0.1641, -0.6363, -0.1328, 0.7086, -0.0507, -0.0490},
  {800e6, -0.3129, -0.5914, 0.2461, 0.4881, -0.1092, -0.0102},
  {850e6, -0.3685, -0.5612, 0.2674, 0.4497, -0.1161, -0.0032},
  {900e6, -0.4159, -0.5338, 0.2809, 0.4175, -0.1223, 0.0032},
  {901e6, -0.4454, -0.4631, 0.2982, 0.3621, -0.1181, 0.0128},
  {950e6, -0.4763, -0.4105, 0.3013, 0.3210, -0.1199, 0.0214},
  {1000e6, -0.4975, -0.3659, 0.3004, 0.2858, -0.1206, 0.0286},
};
enum { P_OPEN, P_SHORT, P_LOAD };
static double complex h4(int part, double f) {
  int n = (int)(sizeof h4_raw / sizeof h4_raw[0]), k = 0, col = 1 + 2 * part;
  while (k < n - 2 && f > h4_raw[k + 1][0]) k++;
  double t = (f - h4_raw[k][0]) / (h4_raw[k + 1][0] - h4_raw[k][0]);
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  return (h4_raw[k][col] + t * (h4_raw[k + 1][col] - h4_raw[k][col])) + I * (h4_raw[k][col + 1] + t * (h4_raw[k + 1][col + 1] - h4_raw[k][col + 1]));
}
// A weak unit: the ideal part through a small gain and the path delay
static double complex weak(int part, double f) {
  double complex g = part == P_OPEN ? 1 : part == P_SHORT ? -1 : 0;
  return 0.09 * g * cexp(-I * 2 * M_PI * f * 1.2e-9) + 0.002;
}

#define N 201
static float meas[3][N][2];                  // what the OPEN, SHORT, LOAD steps read
static double complex (*unit)(int, double);
static void put(int step, int part, double lo, double hi) {
  for (int i = 0; i < N; i++) {
    double complex v = unit(part, lo + (hi - lo) * i / (N - 1));
    meas[step][i][0] = (float)creal(v); meas[step][i][1] = (float)cimag(v);
  }
}
static uint8_t at(uint8_t step) { return calw_check(step, N, meas[0], meas[1], step == CALW_LOAD ? meas[2] : 0); }

static void check_range(const char *name, double lo, double hi) {
  put(0, P_OPEN, lo, hi); put(1, P_SHORT, lo, hi); put(2, P_LOAD, lo, hi);
  uint8_t s = at(CALW_SHORT), l = at(CALW_LOAD);
  put(1, P_LOAD, lo, hi);  uint8_t load_at_short = at(CALW_SHORT);
  put(1, P_OPEN, lo, hi);  uint8_t open_at_short = at(CALW_SHORT);
  put(1, P_SHORT, lo, hi);
  put(2, P_OPEN, lo, hi);  uint8_t open_at_load = at(CALW_LOAD);
  put(2, P_SHORT, lo, hi); uint8_t short_at_load = at(CALW_LOAD);
  put(0, P_LOAD, lo, hi);  uint8_t load_at_open = at(CALW_SHORT);
  put(1, P_SHORT, lo, hi); put(2, P_LOAD, lo, hi);
  uint8_t load_at_open_later = at(CALW_LOAD);      // if SHORT could not tell, the LOAD step does
  CHECK(s == CALW_RIGHT && l == CALW_RIGHT, "%s: the right parts pass (%d, %d)", name, s, l);
  CHECK(load_at_short == CALW_READS_LOAD && open_at_short == CALW_READS_OPEN,
        "%s, SHORT step: a LOAD reads like a LOAD, the OPEN again like an OPEN (%d, %d)", name, load_at_short, open_at_short);
  CHECK(open_at_load == CALW_READS_OPEN && short_at_load == CALW_READS_SHORT,
        "%s, LOAD step: the OPEN and the SHORT again are named (%d, %d)", name, open_at_load, short_at_load);
  CHECK(load_at_open == CALW_OPEN_WAS_LOAD || (load_at_open == CALW_RIGHT && load_at_open_later == CALW_OPEN_WAS_LOAD),
        "%s: a LOAD at the OPEN step is caught at the SHORT step, or else at the LOAD step (%d, %d)", name, load_at_open, load_at_open_later);
}

//------------------------------------------------------------------------------
// A fake unit for the flow: the part on PORT 1 is `on`
//------------------------------------------------------------------------------
static int on, collected, computed, saves, saved_kind, holds, released, resets;
static void f_set_range(uint32_t lo, uint32_t hi) { (void)lo; (void)hi; }
static void f_reset(void) { resets++; }
static void f_collect(uint8_t step) { collected++; if (step < 3) put(step, on, 1.5e6, 31e6); }
static const float (*f_raw(uint8_t step))[2] { return (const float (*)[2])meas[step < 3 ? step : 0]; }
static int f_points(void) { return N; }
static void f_compute(void) { computed++; }
static int f_save(uint8_t kind) { saves++; saved_kind = kind; return 0; }
static void f_hold(bool o) { if (o) holds++; else released++; }
static const calw_ops_t fake = { f_set_range, f_reset, f_collect, f_raw, f_points, f_compute, f_save, f_hold };

static void flow(void) {
  printf("the flow\n");
  unit = h4;
  holds = released = saves = computed = 0;
  calw_begin(&fake, CALW_HF, 0, 0);
  CHECK(calw_step() == CALW_OPEN && holds == 1 && calw_lo() == 1500000 && calw_hi() == 31000000, "HF begins at OPEN, the store held");
  on = P_OPEN;  calw_measure();
  on = P_LOAD;  uint8_t r = calw_measure();
  CHECK(r == CALW_READS_LOAD && calw_step() == CALW_SHORT, "a LOAD at the SHORT step is refused, the step stays (%d)", r);
  on = P_SHORT; calw_measure();
  on = P_LOAD;  calw_measure();
  CHECK(calw_step() == CALW_THRU && calw_done_mask() == 7 && !saves, "OPEN, SHORT, LOAD done: THRU is next, nothing saved yet");
  calw_skip();
  CHECK(calw_step() == CALW_FINISHED && computed == 1 && saves == 1 && saved_kind == CAL_KIND_HF && released == 1 && calw_saved() == 0,
        "SKIP finishes: computed, saved as HF, the store released");

  calw_begin(&fake, CALW_VHF_UHF, 0, 0);
  on = P_LOAD;  calw_measure();                 // the wrong part at OPEN: not judged alone
  on = P_SHORT; r = calw_measure();
  CHECK(r == CALW_OPEN_WAS_LOAD && calw_step() == CALW_OPEN && calw_done_mask() == 0, "an OPEN that was a LOAD: back to OPEN (%d)", r);
  on = P_OPEN; calw_measure(); on = P_SHORT; calw_measure(); on = P_LOAD; calw_measure();
  calw_measure();                               // THRU measured
  CHECK(calw_step() == CALW_FINISHED && saved_kind == CAL_KIND_VHF_UHF && calw_done_mask() == 15, "THRU measured: VHF/UHF saved with all four");

  saves = 0; released = 0;
  calw_begin(&fake, CALW_BAND, 14000000, 14350000);
  on = P_OPEN; calw_measure();
  calw_abort();
  CHECK(!saves && released == 1 && calw_step() == CALW_FINISHED && calw_lo() == 14000000, "BACK: nothing saved, the store chooses again");
}

int main(void) {
  printf("the part check, a real H4\n");
  unit = h4;
  check_range("HF", 1.5e6, 31e6);
  check_range("VHF/UHF", 45e6, 475e6);
  check_range("LoRa", 800e6, 1000e6);
  printf("the part check, a weak unit\n");
  unit = weak;
  check_range("HF", 1.5e6, 31e6);
  check_range("LoRa", 800e6, 1000e6);
  flow();
  printf("%s: %d of %d checks failed\n", fails ? "FAILED" : "ALL PASSED", fails, checks);
  return fails != 0;
}
