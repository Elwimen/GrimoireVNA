/* GrimoireVNA: the calibration wizard's logic (T045); calw_check() from DipStick's dt_ui.c dt_cal_check (DT-2.0 test 7). GPL v3 or later. See CREDITS.md. */
// See calwizard.h.
#include "calsel.h"
#include "calwizard.h"

const calw_range_t calw_ranges[CALW_BAND] = {
  [CALW_HF]      = { 1500000,   31000000,   CAL_KIND_HF },
  [CALW_VHF_UHF] = { 45000000,  475000000,  CAL_KIND_VHF_UHF },
  [CALW_LORA]    = { 800000000, 1000000000, CAL_KIND_LORA },
  [CALW_WIDE]    = { 1500000,   1000000000, CAL_KIND_WIDE },
};

// DipStick's check (see calwizard.h): the votes of every point, the majority decides
uint8_t calw_check(uint8_t step, int n, const float (*o_)[2], const float (*s_)[2], const float (*l_)[2]) {
  int votes_load = 0, votes_open = 0, votes_short = 0, votes_open_load = 0, judged = 0, es_bad = 0;
  if (step != CALW_SHORT && step != CALW_LOAD) return CALW_RIGHT;
  for (int i = 0; i < n; i++) {
    const float *o = o_[i], *s = s_[i], *l = l_ ? l_[i] : o_[i];
    judged++;
    if (step == CALW_SHORT) {
      float sum2 = (o[0] + s[0]) * (o[0] + s[0]) + (o[1] + s[1]) * (o[1] + s[1]);
      float dif2 = (o[0] - s[0]) * (o[0] - s[0]) + (o[1] - s[1]) * (o[1] - s[1]);
      if (sum2 <= 0.81f * dif2) continue;                              // |o + s| <= 0.9 |o - s|: not clearly wrong
      float mo2 = o[0] * o[0] + o[1] * o[1], ms2 = s[0] * s[0] + s[1] * s[1];
      if (s[0] * o[0] + s[1] * o[1] > 0 && mo2 < 4 * ms2 && ms2 < 4 * mo2) votes_open++;   // the same part twice
      else if (ms2 < mo2) votes_load++;                                // this step read far smaller: a load
      else votes_open_load++;                                          // the OPEN step read far smaller
    } else {
      float span2 = (o[0] - s[0]) * (o[0] - s[0]) + (o[1] - s[1]) * (o[1] - s[1]);
      float dopen = (l[0] - o[0]) * (l[0] - o[0]) + (l[1] - o[1]) * (l[1] - o[1]);
      float dshort = (l[0] - s[0]) * (l[0] - s[0]) + (l[1] - s[1]) * (l[1] - s[1]);
      if (dopen < dshort) {                                            // within a quarter of the way: that part again
        if (dopen < 0.0625f * span2) {
          float sum2 = (o[0] + s[0]) * (o[0] + s[0]) + (o[1] + s[1]) * (o[1] + s[1]);
          if (sum2 <= 0.16f * span2) votes_open++;                     // OPEN and SHORT were a clear pair: this is the OPEN again
          else votes_open_load++;                                      // not clear which of the two was wrong
        }
      }
      else if (dshort < 0.0625f * span2) votes_short++;
      // Source match ES = (o' + s') / (o' - s'), the LOAD taken off both: a real bridge keeps |ES|
      // well under 1; the same part at OPEN and SHORT makes it huge
      float op0 = o[0] - l[0], op1 = o[1] - l[1], sp0 = s[0] - l[0], sp1 = s[1] - l[1];
      if ((op0 + sp0) * (op0 + sp0) + (op1 + sp1) * (op1 + sp1) >
          (op0 - sp0) * (op0 - sp0) + (op1 - sp1) * (op1 - sp1)) es_bad++;
    }
  }
  int half = judged / 2;
  if (!judged) return CALW_RIGHT;
  if (step == CALW_LOAD && votes_open + votes_open_load > half) return votes_open_load > votes_open ? CALW_OPEN_WAS_LOAD : CALW_READS_OPEN;
  if (votes_open_load > half) return CALW_OPEN_WAS_LOAD;
  if (votes_load > half) return CALW_READS_LOAD;
  if (votes_open > half) return CALW_READS_OPEN;
  if (votes_short > half) return CALW_READS_SHORT;
  if (step == CALW_LOAD && es_bad > half) return CALW_SAME_PAIR;
  return CALW_RIGHT;
}

//------------------------------------------------------------------------------
// The flow
//------------------------------------------------------------------------------
static const calw_ops_t *ops;
static uint8_t step = CALW_FINISHED, done, range;
static uint32_t lo, hi;
static int saved;

uint8_t calw_step(void) { return step; }
uint8_t calw_done_mask(void) { return done; }
int calw_saved(void) { return saved; }
uint8_t calw_range(void) { return range; }
uint32_t calw_lo(void) { return lo; }
uint32_t calw_hi(void) { return hi; }

void calw_begin(const calw_ops_t *o, uint8_t r, uint32_t band_lo, uint32_t band_hi) {
  ops = o;
  range = r < CALW_RANGES ? r : CALW_HF;
  lo = range == CALW_BAND ? band_lo : calw_ranges[range].lo;
  hi = range == CALW_BAND ? band_hi : calw_ranges[range].hi;
  ops->hold(true);                          // a calibration from the card must not mix in
  ops->set_range(lo, hi);
  ops->reset();
  step = CALW_OPEN;
  done = 0;
  saved = -1;
}

static void finish(void) {
  ops->compute();
  saved = ops->save(range == CALW_BAND ? CAL_KIND_BAND : calw_ranges[range].kind);
  ops->hold(false);
  step = CALW_FINISHED;
}

uint8_t calw_measure(void) {
  if (step >= CALW_FINISHED) return CALW_RIGHT;
  ops->collect(step);
  uint8_t r = step == CALW_THRU ? CALW_RIGHT :
              calw_check(step, ops->points(), ops->raw(CALW_OPEN), ops->raw(CALW_SHORT), step == CALW_LOAD ? ops->raw(CALW_LOAD) : 0);
  if (r == CALW_OPEN_WAS_LOAD || r == CALW_SAME_PAIR) { step = CALW_OPEN; done = 0; return r; }
  if (r != CALW_RIGHT) return r;            // refused: the step stays
  done |= (uint8_t)(1 << step);
  if (step == CALW_THRU) finish();
  else step++;
  return CALW_RIGHT;
}

void calw_skip(void) { if (step == CALW_THRU) finish(); }

void calw_abort(void) {
  if (step < CALW_FINISHED && ops) ops->hold(false);
  step = CALW_FINISHED;
  saved = -1;
}
