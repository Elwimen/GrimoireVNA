/* GrimoireVNA: host test of calibration choice and interpolation, firmware/measure/calsel.c (T038, written before T044). GPL v3 or later. */
// data-model.md "Calibration", FR-004, FR-009:
//   - the narrowest covering calibration; Wide only where nothing else covers;
//   - calibrated, rough or none; the chip-changed flag;
//   - a calibration from another unit, one that did not read back (CRC), one without OPEN, SHORT
//     and LOAD, or any calibration without a card, is never chosen; THRU is optional;
//   - between calibration points: a point exactly hit is used as it is, terms linear in the
//     frequency come out exact, and no term is taken from across a band-table row change.
// Until calsel.c exists this does not build: the tests are written first (tasks.md, US1).
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "calsel.h"
#include "calsel.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

#define MHZ(x) ((uint32_t)((x) * 1000000.0 + 0.5))
static const uint8_t me[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
static const uint8_t other[12] = { 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9 };
#define ALL (CAL_STEPS_NEEDED | CAL_STEP_THRU)

static calsel_cal_t cal(double lo, double hi, uint8_t kind, uint8_t steps, uint8_t chip, const uint8_t *id, bool readable) {
  calsel_cal_t c;
  memset(&c, 0, sizeof c);
  c.lo = MHZ(lo); c.hi = MHZ(hi); c.points = 201; c.kind = kind; c.steps = steps; c.clock_chip = chip; c.readable = readable;
  memcpy(c.unit_id, id, 12);
  return c;
}

static calsel_unit_t unit = { true, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }, 1 };

static void choosing(void) {
  printf("choosing\n");
  calsel_cal_t c[8];
  c[0] = cal(1.5, 31, CAL_KIND_HF, ALL, 1, me, true);
  c[1] = cal(14.0, 14.35, CAL_KIND_BAND, CAL_STEPS_NEEDED, 1, me, true);   // no THRU: still valid
  c[2] = cal(45, 475, CAL_KIND_VHF_UHF, ALL, 1, me, true);
  c[3] = cal(1.5, 1000, CAL_KIND_WIDE, ALL, 1, me, true);
  calsel_choice_t r;

  r = calsel_choose(c, 4, MHZ(14.1), MHZ(14.2), &unit);
  CHECK(r.index == 1 && r.state == CALSEL_OK && !r.chip_changed, "20m inside both HF and the band's own: the narrower, band only (%d)", r.index);
  r = calsel_choose(c, 4, MHZ(13.9), MHZ(14.2), &unit);
  CHECK(r.index == 0 && r.state == CALSEL_OK, "past the band's edge: HF (%d)", r.index);
  r = calsel_choose(c, 4, MHZ(144), MHZ(146), &unit);
  CHECK(r.index == 2 && r.state == CALSEL_OK, "2m: VHF/UHF, not the Wide one (%d)", r.index);
  r = calsel_choose(c, 4, MHZ(28), MHZ(50), &unit);
  CHECK(r.index == 3 && r.state == CALSEL_ROUGH, "28-50 MHz, covered only by Wide: Wide, rough (%d, %d)", r.index, r.state);
  r = calsel_choose(c, 3, MHZ(28), MHZ(50), &unit);
  CHECK(r.index == -1 && r.state == CALSEL_NONE, "and without Wide: none (%d)", r.index);
  r = calsel_choose(c, 4, MHZ(900), MHZ(1100), &unit);
  CHECK(r.index == -1 && r.state == CALSEL_NONE, "past every range: none");
  r = calsel_choose(c, 4, MHZ(1.5), MHZ(31), &unit);
  CHECK(r.index == 0, "a range exactly a calibration's: covered (%d)", r.index);

  c[4] = cal(0.1, 900, CAL_KIND_FULL, ALL, 1, me, true);
  r = calsel_choose(c, 5, MHZ(28), MHZ(50), &unit);
  CHECK(r.index == 4 && r.state == CALSEL_OK, "28-50 MHz with the full range too: that one, calibrated, before Wide (%d, %d)", r.index, r.state);
  r = calsel_choose(c, 5, MHZ(144), MHZ(146), &unit);
  CHECK(r.index == 2 && r.state == CALSEL_OK, "2m: still VHF/UHF, the narrower (%d)", r.index);

  // Never chosen
  calsel_cal_t d[2] = { c[0], cal(14.0, 14.35, CAL_KIND_BAND, ALL, 1, other, true) };
  r = calsel_choose(d, 2, MHZ(14.1), MHZ(14.2), &unit);
  CHECK(r.index == 0, "a narrower calibration made on another unit is passed over (%d)", r.index);
  d[1] = cal(14.0, 14.35, CAL_KIND_BAND, ALL, 1, me, false);
  r = calsel_choose(d, 2, MHZ(14.1), MHZ(14.2), &unit);
  CHECK(r.index == 0, "one that did not read back (CRC) is passed over (%d)", r.index);
  d[1] = cal(14.0, 14.35, CAL_KIND_BAND, CAL_STEP_OPEN | CAL_STEP_SHORT | CAL_STEP_THRU, 1, me, true);
  r = calsel_choose(d, 2, MHZ(14.1), MHZ(14.2), &unit);
  CHECK(r.index == 0, "one without LOAD is passed over (%d)", r.index);
  calsel_unit_t nocard = unit;
  nocard.card = false;
  r = calsel_choose(c, 4, MHZ(14.1), MHZ(14.2), &nocard);
  CHECK(r.index == -1 && r.state == CALSEL_NONE, "no card: none, whatever the list says");
  r = calsel_choose(c, 0, MHZ(14.1), MHZ(14.2), &unit);
  CHECK(r.index == -1 && r.state == CALSEL_NONE, "an empty card: none");

  // The chip setting changed since
  calsel_unit_t swc = unit;
  swc.clock_chip = 2;
  r = calsel_choose(c, 4, MHZ(14.1), MHZ(14.2), &swc);
  CHECK(r.index == 1 && r.state == CALSEL_ROUGH && r.chip_changed, "made with another chip: still used, rough, flagged (%d, %d, %d)", r.index, r.state, r.chip_changed);
}

// Band-table rows for the interpolation: a change at 290.00011 MHz (Si5351, MS5351) or at
// 300.00011 MHz (SWC5351), and the second harmonic's change at twice that
static uint32_t level_290(uint32_t f) { return f > 580000220u ? 2 : f > 290000110u ? 1 : 0; }
static uint32_t level_300(uint32_t f) { return f > 600000220u ? 2 : f > 300000110u ? 1 : 0; }

// Error terms linear in f within each row, with a jump between rows
static double term(uint32_t f, calsel_level_fn level) { return level(f) * 10.0 + f / 1e8; }

static int interp_case(uint32_t lo, uint32_t hi, uint16_t points, calsel_level_fn level, const char *name) {
  static double a[1001];
  for (int k = 0; k < points; k++) a[k] = term(calsel_point_freq(lo, hi, points, (uint16_t)k), level);
  int crossed = 0, off = 0, exact_bad = 0;
  uint32_t step = (hi - lo) / 997;               // not a divisor of the point spacing
  for (uint32_t f = lo; f <= hi && f >= lo; f += step) {
    calsel_interp_t p = calsel_interp(lo, hi, points, f, level);
    uint32_t f0 = calsel_point_freq(lo, hi, points, p.i0), f1 = calsel_point_freq(lo, hi, points, p.i1);
    if (level(f0) != level(f) || level(f1) != level(f)) crossed++;
    double v = a[p.i0] + p.t * (a[p.i1] - a[p.i0]);
    if (fabs(v - term(f, level)) > 1e-5) off++;
  }
  for (uint16_t k = 0; k < points; k++) {
    uint32_t f = calsel_point_freq(lo, hi, points, k);
    calsel_interp_t p = calsel_interp(lo, hi, points, f, level);
    double v = a[p.i0] + p.t * (a[p.i1] - a[p.i0]);
    if (v != a[k]) exact_bad++;
  }
  CHECK(crossed == 0, "%s: no terms from across a band-table change (%d)", name, crossed);
  CHECK(off == 0, "%s: terms linear in f come out exact between points (%d off)", name, off);
  CHECK(exact_bad == 0, "%s: a frequency on a calibration point uses that point as it is (%d)", name, exact_bad);
  return crossed + off + exact_bad;
}

static void interpolation(void) {
  printf("interpolation\n");
  CHECK(calsel_point_freq(MHZ(1), MHZ(31), 201, 0) == MHZ(1) && calsel_point_freq(MHZ(1), MHZ(31), 201, 200) == MHZ(31) &&
        calsel_point_freq(MHZ(1), MHZ(31), 201, 100) == MHZ(16), "points spaced from lo to hi");
  interp_case(MHZ(1.5), MHZ(31), 201, level_290, "HF, 201 points");
  interp_case(MHZ(250), MHZ(350), 101, level_290, "250-350 MHz across 290 MHz");
  interp_case(MHZ(250), MHZ(350), 101, level_300, "250-350 MHz across 300 MHz (SWC5351)");
  interp_case(MHZ(45), MHZ(1000), 1001, level_290, "45-1000 MHz, 1,001 points, two changes");
  interp_case(MHZ(289), MHZ(292), 21, level_290, "289-292 MHz, a change between close points");
  // Just above the change: the point below is on the fundamental, so the two above are used
  calsel_interp_t p = calsel_interp(MHZ(250), MHZ(350), 101, MHZ(290.5), level_290);
  CHECK(p.i0 >= 41 && p.i1 >= 41 && p.t < 0, "290.5 MHz: from 291 and 292 MHz, extrapolated (%u, %u, %.2f)", p.i0, p.i1, p.t);
}

int main(void) {
  choosing();
  interpolation();
  printf("%s: %d of %d checks failed\n", fails ? "FAILED" : "ALL PASSED", fails, checks);
  return fails != 0;
}
