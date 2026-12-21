/* GrimoireVNA: bulk calibration (owner, 2026-12-21), on the wizard's part check (calwizard.c). GPL v3 or later. */
// See calbulk.h.
#include "calbulk.h"
#include "calwizard.h"
#include "calsel.h"

static const calb_ops_t *b_ops;
static bool b_saving_now;
static uint32_t b_mask;                     // the run's bands (fixed RAM is short: no per-band arrays)
static uint8_t b_n, b_step = CALW_FINISHED, b_done;
static int8_t b_at = -1, b_failed = -1;
static int b_saved, b_unsaved, b_err;

uint8_t calb_step(void) { return b_step; }
uint8_t calb_done_mask(void) { return b_done; }
int calb_bands(void) { return b_n; }
int calb_band(int k) {
  if (k < 0 || k >= b_n) return -1;
  for (int b = 0; b < 32; b++) if ((b_mask & (1u << b)) && k-- == 0) return b;
  return -1;
}
// The run's band k on its range
static int at_band(int k) {
  int b = calb_band(k);
  uint32_t lo = 0, hi = 0;
  b_ops->range(b, &lo, &hi);
  b_ops->set_range(lo, hi);
  return b;
}
int calb_at(void) { return b_at; }
bool calb_saving(void) { return b_at >= 0 && b_step == CALW_THRU && b_saving_now; }
int calb_failed_band(void) { return b_failed; }
int calb_saved(void) { return b_saved; }
int calb_unsaved(void) { return b_unsaved; }
int calb_save_error(void) { return b_err; }

int calb_begin(const calb_ops_t *o, uint32_t mask) {
  b_ops = o;
  b_mask = 0; b_n = 0;
  uint32_t lo, hi;
  for (int b = 0; b < 32 && b_n < CALB_MAX; b++)
    if ((mask & (1u << b)) && o->range(b, &lo, &hi)) { b_mask |= 1u << b; b_n++; }
  b_done = 0; b_at = -1; b_failed = -1; b_saved = b_unsaved = b_err = 0;
  if (!b_n) { b_step = CALW_FINISHED; return 0; }
  b_ops->hold(true);                          // a calibration from the card must not mix in
  b_step = CALW_OPEN;
  return b_n;
}

static void b_finish(void) {
  static const uint8_t flag[4] = { CAL_STEP_OPEN, CAL_STEP_SHORT, CAL_STEP_LOAD, CAL_STEP_THRU };
  uint8_t steps = 0;
  for (int s = 0; s < 4; s++) if (b_done & (1 << s)) steps |= flag[s];
  b_saving_now = true;
  for (int k = 0; k < b_n; k++) {           // each band's readings back from the card, its terms, its file
    b_at = (int8_t)k;
    b_ops->progress();
    int b = at_band(k);
    uint32_t lo = 0, hi = 0;
    b_ops->range(b, &lo, &hi);
    int r = 0;
    for (uint8_t s = CALW_OPEN; s <= CALW_THRU && !r; s++) if (b_done & (1 << s)) r = b_ops->spool_get(k, s);
    if (!r) r = b_ops->compute_save((uint8_t)b, lo, hi, steps);
    if (r) { b_unsaved++; if (!b_err) b_err = r; }
    else b_saved++;
  }
  b_at = -1;
  b_saving_now = false;
  b_ops->spool_drop();
  b_ops->hold(false);
  b_step = CALW_FINISHED;
}

uint8_t calb_measure(void) {
  if (b_step >= CALW_FINISHED) return CALW_RIGHT;
  b_failed = -1;
  for (int k = 0; k < b_n; k++) {
    b_at = (int8_t)k;
    b_ops->progress();
    int b = at_band(k);
    b_ops->collect(b_step);
    uint8_t r = CALW_RIGHT;
    if (b_step == CALW_SHORT || b_step == CALW_LOAD) {    // the part checked against this band's OPEN (and SHORT)
      if (b_ops->spool_get(k, CALW_OPEN) || (b_step == CALW_LOAD && b_ops->spool_get(k, CALW_SHORT))) r = CALB_CARD;
      else r = calw_check(b_step, b_ops->points(), (const float (*)[2])b_ops->raw(CALW_OPEN), (const float (*)[2])b_ops->raw(CALW_SHORT),
                          b_step == CALW_LOAD ? (const float (*)[2])b_ops->raw(CALW_LOAD) : 0);
    }
    if (r == CALW_RIGHT && b_ops->spool_put(k, b_step)) r = CALB_CARD;   // the card b_failed: measure the b_step again
    if (r != CALW_RIGHT) {
      b_at = -1;
      b_failed = (int8_t)b;
      if (r == CALW_OPEN_WAS_LOAD || r == CALW_SAME_PAIR) { b_step = CALW_OPEN; b_done = 0; }   // as the wizard
      return r;
    }
  }
  b_at = -1;
  b_done |= (uint8_t)(1 << b_step);
  if (b_step == CALW_THRU) b_finish();
  else b_step++;
  return CALW_RIGHT;
}

void calb_skip(void) { if (b_step == CALW_THRU) b_finish(); }

void calb_abort(void) {
  if (b_step < CALW_FINISHED && b_ops) { b_ops->spool_drop(); b_ops->hold(false); }
  b_step = CALW_FINISHED;
  b_at = -1;
  b_saved = b_unsaved = 0;
}
