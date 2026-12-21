/* GrimoireVNA: host test of bulk calibration, firmware/measure/calbulk.c (owner, 2026-12-21). GPL v3 or later. */
// A fake unit: the part on PORT 1 reads as an H4's does (a gain and the path delay, as the wizard's
// test has it), the spool and the saves in memory. Checked:
//   - every chosen band is swept on each step, on its own range, and kept in the spool;
//   - at the end each band's terms are computed from its own readings and saved once, with the
//     steps measured (THRU, or skipped); the store is held from start to end; the spool goes;
//   - a wrong part stops the step at the band where it reads wrong, names that band, and the step
//     stays; an OPEN that was a LOAD (or the same pair) goes back to OPEN;
//   - the card failing to keep a reading keeps the step; a band that cannot be saved is counted;
//   - BACK saves nothing; no band chosen finishes at once.
#include <stdio.h>
#include <string.h>
#include <complex.h>
#include <math.h>
#include "calwizard.c"
#include "calbulk.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

#define N 201
enum { P_OPEN, P_SHORT, P_LOAD, P_THRU };
static int part;                             // on the port now
static int wrong_band = -1, wrong_part;      // a band where the part reads as another (a bad connection)
static uint32_t cur_lo, cur_hi;
static float raw[4][N][2];
static float spool[CALB_MAX][4][N][2];
static int spool_puts, spool_fail_at = -1, drops, holds, progress_calls;
static int saves, save_fail_band = -1;
static struct { uint8_t band, steps; uint32_t lo, hi; float open0; } saved_as[CALB_MAX];
static uint32_t set_lo[200];
static int n_set;

static double complex reads(int p, double f) {
  double complex g = p == P_OPEN ? 1 : p == P_SHORT ? -1 : p == P_LOAD ? 0 : 1;
  return 0.66 * g * cexp(-I * 2 * M_PI * f * 1.2e-9) + 0.01;
}
// Bands 3, 5 and 9 (40m-ish, 20m-ish, 6m-ish ranges); band 20 has no range
static const uint32_t LO[3] = { 6825000, 13825000, 48000000 }, HI[3] = { 7475000, 14525000, 56000000 };
static bool f_range(int b, uint32_t *lo, uint32_t *hi) {
  int k = b == 3 ? 0 : b == 5 ? 1 : b == 9 ? 2 : -1;
  if (k < 0) return false;
  *lo = LO[k]; *hi = HI[k];
  return true;
}
static void f_set_range(uint32_t lo, uint32_t hi) { cur_lo = lo; cur_hi = hi; if (n_set < 200) set_lo[n_set++] = lo; }
static void f_collect(uint8_t step) {
  int p = calb_at() == wrong_band ? wrong_part : part;
  for (int i = 0; i < N; i++) {
    double complex v = reads(p, cur_lo + (double)(cur_hi - cur_lo) * i / (N - 1));
    raw[step][i][0] = (float)creal(v); raw[step][i][1] = (float)cimag(v);
  }
}
static float (*f_raw(uint8_t step))[2] { return raw[step]; }
static int f_points(void) { return N; }
static int f_spool_put(int k, uint8_t step) {
  if (spool_puts++ == spool_fail_at) return -2;
  memcpy(spool[k][step], raw[step], sizeof raw[step]);
  return 0;
}
static int f_spool_get(int k, uint8_t step) { memcpy(raw[step], spool[k][step], sizeof raw[step]); return 0; }
static void f_spool_drop(void) { drops++; }
static int f_compute_save(uint8_t b, uint32_t lo, uint32_t hi, uint8_t steps) {
  if (b == save_fail_band) return -2;
  saved_as[saves].band = b; saved_as[saves].steps = steps; saved_as[saves].lo = lo; saved_as[saves].hi = hi;
  saved_as[saves].open0 = raw[CALW_OPEN][0][0];
  saves++;
  return 0;
}
static void f_hold(bool on) { holds += on ? 1 : -1; }
static int saving_seen;
static void f_progress(void) { progress_calls++; if (calb_saving()) saving_seen++; }
static const calb_ops_t fake = { f_range, f_set_range, f_collect, f_raw, f_points, f_spool_put, f_spool_get, f_spool_drop,
                                 f_compute_save, f_hold, f_progress };

static void reset(void) {
  part = P_OPEN; wrong_band = -1; n_set = 0; spool_puts = 0; spool_fail_at = -1; drops = holds = progress_calls = 0;
  saves = 0; save_fail_band = -1;
  memset(spool, 0, sizeof spool);
}
static uint8_t step_with(int p) { part = p; return calb_measure(); }

static void good_run(void) {
  printf("a run on three bands, every part right\n");
  reset();
  int n = calb_begin(&fake, (1u << 3) | (1u << 5) | (1u << 9));
  CHECK(n == 3 && calb_band(0) == 3 && calb_band(2) == 9 && calb_step() == CALW_OPEN && holds == 1, "three bands, OPEN first, the store held");
  CHECK(step_with(P_OPEN) == CALW_RIGHT && calb_step() == CALW_SHORT, "OPEN on: every band swept, SHORT next");
  CHECK(n_set == 3 && set_lo[0] == LO[0] && set_lo[1] == LO[1] && set_lo[2] == LO[2] && spool_puts == 3, "each band on its own range, each reading kept");
  CHECK(step_with(P_SHORT) == CALW_RIGHT && step_with(P_LOAD) == CALW_RIGHT && calb_step() == CALW_THRU, "SHORT and LOAD pass on every band");
  CHECK(step_with(P_THRU) == CALW_RIGHT && calb_step() == CALW_FINISHED, "THRU: finished");
  CHECK(saves == 3 && calb_saved() == 3 && calb_unsaved() == 0, "three band files saved");
  CHECK(saved_as[1].band == 5 && saved_as[1].lo == LO[1] && saved_as[1].hi == HI[1] &&
        saved_as[1].steps == (CAL_STEP_OPEN | CAL_STEP_SHORT | CAL_STEP_LOAD | CAL_STEP_THRU), "each saved with its band, range and the four steps");
  float want = (float)creal(reads(P_OPEN, LO[2]));
  CHECK(fabsf(saved_as[2].open0 - want) < 1e-6f, "each from its own readings (the last band's OPEN at its first point)");
  CHECK(holds == 0 && drops == 1 && calb_at() == -1, "the store free again, the spool dropped");
  CHECK(progress_calls >= 4 * 3 + 3 && saving_seen == 3 && !calb_saving(), "a redraw for every band measured and saved, saving told apart");
}

static void wrong_parts(void) {
  printf("wrong parts\n");
  reset();
  calb_begin(&fake, (1u << 3) | (1u << 5) | (1u << 9));
  step_with(P_OPEN);
  CHECK(step_with(P_LOAD) == CALW_READS_LOAD && calb_step() == CALW_SHORT && calb_failed_band() == 3,
        "a LOAD at SHORT: refused at the first band, named, the step stays");
  wrong_band = 1; wrong_part = P_OPEN;
  CHECK(step_with(P_SHORT) == CALW_READS_OPEN && calb_failed_band() == 5 && calb_step() == CALW_SHORT,
        "the right part, but one band reads an OPEN (a loose connector): that band named");
  wrong_band = -1;
  CHECK(step_with(P_SHORT) == CALW_RIGHT && calb_failed_band() == -1 && calb_step() == CALW_LOAD, "measured again: it passes");
  CHECK(step_with(P_OPEN) == CALW_READS_OPEN && calb_step() == CALW_LOAD, "the OPEN again at LOAD: refused");
  calb_abort();

  reset();
  calb_begin(&fake, 1u << 5);
  step_with(P_LOAD);                         // the LOAD on at the OPEN step
  uint8_t r = step_with(P_SHORT);
  CHECK((r == CALW_OPEN_WAS_LOAD || r == CALW_SAME_PAIR) && calb_step() == CALW_OPEN && calb_done_mask() == 0,
        "a LOAD at the OPEN step: back to OPEN (%d)", r);
  calb_abort();
}

static void card_and_saves(void) {
  printf("the card\n");
  reset();
  calb_begin(&fake, (1u << 3) | (1u << 5));
  spool_fail_at = 1;                         // the second band's reading not kept
  CHECK(step_with(P_OPEN) == CALB_CARD && calb_step() == CALW_OPEN && calb_failed_band() == 5, "a reading not kept: the step stays");
  CHECK(step_with(P_OPEN) == CALW_RIGHT && calb_step() == CALW_SHORT, "again: it passes");
  step_with(P_SHORT); step_with(P_LOAD);
  save_fail_band = 3;
  calb_skip();
  CHECK(calb_step() == CALW_FINISHED && calb_saved() == 1 && calb_unsaved() == 1 && calb_save_error() == -2,
        "THRU skipped; one band could not be saved: counted, its error kept");
  CHECK(saves == 1 && saved_as[0].band == 5 && saved_as[0].steps == (CAL_STEP_OPEN | CAL_STEP_SHORT | CAL_STEP_LOAD),
        "the other saved, without THRU");
}

static void back_and_empty(void) {
  printf("BACK, and nothing chosen\n");
  reset();
  calb_begin(&fake, (1u << 3) | (1u << 5));
  step_with(P_OPEN); step_with(P_SHORT);
  calb_abort();
  CHECK(calb_step() == CALW_FINISHED && saves == 0 && holds == 0 && drops == 1 && calb_saved() == 0, "BACK: nothing saved, the store free, the spool gone");
  reset();
  CHECK(calb_begin(&fake, 0) == 0 && calb_begin(&fake, 1u << 20) == 0 && calb_step() == CALW_FINISHED && holds == 0, "no band, or only one with no range: finished at once, nothing held");
}

int main(void) {
  good_run();
  wrong_parts();
  card_and_saves();
  back_and_empty();
  printf("%d checks, %d failed\n%s\n", checks, fails, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
