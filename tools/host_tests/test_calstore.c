/* GrimoireVNA: host test of the sweep's calibration from the card, measure/calstore.c's core (T043). GPL v3 or later. */
// calstore_fill() with a calibration held in memory in place of the card:
//   - a sweep on the calibration's own points copies them exactly;
//   - a 201-point sweep inside a 1,001-point calibration, across the 290 MHz band-table change:
//     terms linear in f within each row come out exact, none taken across the change;
//   - the card is read through the window, a few points at a time, in order, not once a point;
//   - a failed read is reported.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "calsel.c"
#define CALSTORE_CORE_ONLY
#include "calstore.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static uint32_t level_290(uint32_t f) { return f > 580000220u ? 2 : f > 290000110u ? 1 : 0; }
static double value(uint32_t f, int t, int c) { return level_290(f) * 10.0 + (t + 1) * f / 1e9 + c * 0.5; }

static calfile_head_t cal;
static int reads, read_points, fail_at = -1;
static int read_cal(uint16_t first, uint16_t n, calfile_point_t *out, void *ctx) {
  (void)ctx;
  if (reads++ == fail_at) return -2;
  if (first + n > cal.points) return -3;
  read_points += n;
  for (int k = 0; k < n; k++) {
    uint32_t f = calsel_point_freq(cal.lo, cal.hi, cal.points, (uint16_t)(first + k));
    for (int t = 0; t < CALFILE_TERMS; t++) for (int c = 0; c < 2; c++) out[k][t][c] = (float)value(f, t, c);
  }
  return 0;
}
static float got[1001][CALFILE_TERMS][2];
static void put(int i, const calfile_point_t v, void *ctx) { (void)ctx; memcpy(got[i], v, sizeof got[i]); }

static uint32_t sw_lo, sw_hi; static int sw_n;
static uint32_t sweep_freq(int i) { return calsel_point_freq(sw_lo, sw_hi, (uint16_t)sw_n, (uint16_t)i); }

static void set_cal(uint32_t lo, uint32_t hi, uint16_t points) { memset(&cal, 0, sizeof cal); cal.lo = lo; cal.hi = hi; cal.points = points; }

int main(void) {
  printf("filling the sweep's terms\n");
  // The calibration's own points
  set_cal(1500000, 31000000, 201);
  sw_lo = cal.lo; sw_hi = cal.hi; sw_n = 201; reads = read_points = 0;
  CHECK(calstore_fill(&cal, sw_n, sweep_freq, level_290, read_cal, put, NULL), "fills");
  int off = 0;
  for (int i = 0; i < sw_n; i++) for (int t = 0; t < CALFILE_TERMS; t++)
    if (got[i][t][0] != (float)value(sweep_freq(i), t, 0)) off++;
  CHECK(off == 0, "a sweep on the calibration's points copies them exactly (%d off)", off);
  CHECK(read_points <= 201 + 16 && reads <= 201 / 16 + 2, "read in windows, in order: %d reads, %d points", reads, read_points);

  // Inside a dense calibration, across the change at 290 MHz
  set_cal(45000000, 1000000000, 1001);
  sw_lo = 250000000; sw_hi = 350000000; sw_n = 201; reads = read_points = 0;
  CHECK(calstore_fill(&cal, sw_n, sweep_freq, level_290, read_cal, put, NULL), "fills a 201-point sweep from 1,001 points");
  off = 0;
  for (int i = 0; i < sw_n; i++) for (int t = 0; t < CALFILE_TERMS; t++) for (int c = 0; c < 2; c++)
    if (fabs(got[i][t][c] - value(sweep_freq(i), t, c)) > 1e-4) off++;
  CHECK(off == 0, "250-350 MHz: terms linear in f exact, none taken across 290 MHz (%d off)", off);
  CHECK(reads <= 12, "reading only the points around the sweep: %d reads, %d points", reads, read_points);

  // A failed read
  set_cal(1500000, 31000000, 201);
  sw_lo = cal.lo; sw_hi = cal.hi; sw_n = 201; reads = 0; fail_at = 3;
  CHECK(!calstore_fill(&cal, sw_n, sweep_freq, level_290, read_cal, put, NULL), "a read that fails is reported");
  printf("%s: %d of %d checks failed\n", fails ? "FAILED" : "ALL PASSED", fails, checks);
  return fails != 0;
}
