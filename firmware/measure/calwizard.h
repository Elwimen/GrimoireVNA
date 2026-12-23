/* GrimoireVNA: the calibration wizard's logic (T045). GPL v3 or later. */
// FR-003, data-model.md "Calibration wizard": choose a range, then OPEN, SHORT, LOAD on PORT 1 and an
// optional THRU (PORT 1 to PORT 2), then the calibration is computed and saved to the card. A part
// that reads wrong for its step is refused and the step stays; BACK at any step leaves the old
// calibration in use (the store reads it back from the card).
//
// The part check is DipStick's (dt_ui.c dt_cal_check, DT-2.0 test 7, issues #45 and #72), judged by
// shape and not by size so it holds on every band and on weak units:
//   - a real OPEN and SHORT read nearly equal and opposite: |o + s| is small next to |o - s|;
//   - a real LOAD sits well away from both;
//   - the OPEN step is not judged alone: a wrong part there shows up at the SHORT or LOAD step.
// DipStick let the user IGNORE a warning; FR-003 refuses the part, so there is no IGNORE.
//
// The wizard reaches the unit through calw_ops_t, so the host tests and the simulator run this same
// code with parts of their own.
#ifndef CALWIZARD_H
#define CALWIZARD_H

#include <stdbool.h>
#include <stdint.h>

// The ranges of FR-003 (This band only: the caller's range)
enum { CALW_HF, CALW_VHF_UHF, CALW_LORA, CALW_FULL, CALW_BAND, CALW_RANGES };
typedef struct { uint32_t lo, hi; uint8_t kind; } calw_range_t;      // kind: CAL_KIND_* (calsel.h)
extern const calw_range_t calw_ranges[CALW_BAND];

// The full range is measured in parts, each a sweep of CALW_PART + 1 points sharing its last with the
// next one's first, by bulk calibration's flow (calbulk.h, calstore.c calb_full_ops)
#define CALW_FULL_POINTS 1001
#define CALW_PART        200
#define CALW_PARTS       ((CALW_FULL_POINTS - 1) / CALW_PART)

// The steps, in order
enum { CALW_OPEN, CALW_SHORT, CALW_LOAD, CALW_THRU, CALW_FINISHED };

// What a measured part looks like (the result of a step)
enum {
  CALW_RIGHT = 0,            // the right part: the wizard moved on
  CALW_READS_OPEN,           // that reads like an OPEN
  CALW_READS_SHORT,          // ... a SHORT
  CALW_READS_LOAD,           // ... a LOAD
  CALW_OPEN_WAS_LOAD,        // the SHORT step shows the OPEN step had the LOAD on: back to OPEN
  CALW_SAME_PAIR,            // OPEN and SHORT read alike: back to OPEN
};

// The part check alone: step SHORT or LOAD, n points of raw OPEN, SHORT and LOAD readings
uint8_t calw_check(uint8_t step, int n, const float (*open)[2], const float (*shrt)[2], const float (*load)[2]);

typedef struct {
  void (*set_range)(uint32_t lo, uint32_t hi);  // the sweep the calibration is made on
  void (*reset)(void);                          // no calibration, nothing measured
  void (*collect)(uint8_t step);                // measure the part on for this step (raw)
  const float (*(*raw)(uint8_t step))[2];       // that step's readings, points() of them
  int  (*points)(void);
  void (*compute)(void);                        // the error terms from what was measured (cal_done)
  int  (*save)(uint8_t kind);                   // to the card; 0 when saved and read back
  void (*hold)(bool on);                        // keep the store from choosing while it runs
} calw_ops_t;

void    calw_begin(const calw_ops_t *ops, uint8_t range, uint32_t lo, uint32_t hi);   // lo, hi: CALW_BAND only
uint8_t calw_measure(void);        // the current step's part: CALW_RIGHT moves on, else it stays (or goes back to OPEN)
void    calw_skip(void);           // THRU only: finish without it
void    calw_abort(void);          // BACK: the old calibration back in use
uint8_t calw_step(void);           // CALW_OPEN .. CALW_FINISHED
uint8_t calw_done_mask(void);      // 1 << step for each step measured
int     calw_saved(void);          // after CALW_FINISHED: the save's result (0 saved)
uint8_t calw_range(void);
uint32_t calw_lo(void);
uint32_t calw_hi(void);

#endif
