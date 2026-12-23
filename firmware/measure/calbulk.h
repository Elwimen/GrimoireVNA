/* GrimoireVNA: bulk calibration, many bands with one change of part per step (owner, 2026-12-21). GPL v3 or later. */
// OPEN goes on PORT 1 once, and every chosen band is swept on it; then SHORT, LOAD and THRU (PORT 1
// to PORT 2, or skipped) the same way. Each band's range is what Antenna Check sweeps for it
// (bands.h band_sweep_edges), so its readings there are calibrated, not rough. A sweep's raw
// readings are kept on the card (a spool) between the steps: RAM holds one band at a time.
//
// The part is checked on every band, as the wizard checks it (calwizard.h calw_check): the first band
// where it reads wrong stops the step, which stays (or goes back to OPEN), and says which band. At
// the end each band's error terms are computed from its readings and saved as its own file, which
// replaces only that band's earlier one (calstore.h: GRIMOIRE/CAL/BANDS/Bnn.GVC). BACK at any step
// saves nothing and leaves the calibrations as they were.
//
// The full range (calwizard.h CALW_FULL) runs through this too: its parts are the run's "bands", and
// the last one's save completes the one file.
//
// The unit is reached through calb_ops_t, so the host tests run this same code with a fake unit.
#ifndef CALBULK_H
#define CALBULK_H

#include <stdbool.h>
#include <stdint.h>

#define CALB_MAX 32                          // bands in one run (BAND_COUNT fits)
#define CALB_CARD 0x10                       // calb_measure: the card failed keeping a reading; the step stays

typedef struct {
  bool (*range)(int band, uint32_t *lo, uint32_t *hi);   // band's range (band_sweep_edges): false if none
  void (*set_range)(uint32_t lo, uint32_t hi);  // sweep lo..hi with the calibration's points
  void (*collect)(uint8_t step);                // measure the part (CALW_* step) into raw(step)
  float (*(*raw)(uint8_t step))[2];             // that step's readings, points() of them
  int  (*points)(void);
  int  (*spool_put)(int k, uint8_t step);       // raw(step) of the run's band k to the card: 0 done
  int  (*spool_get)(int k, uint8_t step);       // ... back from it into raw(step): 0 done
  void (*spool_drop)(void);                     // the spool is no longer needed
  // Band b's error terms from raw() of the steps measured (CAL_STEP_* in steps), saved as its file: 0 saved
  int  (*compute_save)(uint8_t b, uint32_t lo, uint32_t hi, uint8_t steps);
  void (*hold)(bool on);                        // keep the store from choosing while the run lasts
  void (*progress)(void);                       // a band was measured or saved (redraw)
} calb_ops_t;

// Starts a run on the bands set in mask (bit b: band b; a band with no range is left out), each on
// its range from ops->range. Returns the bands in the run.
int     calb_begin(const calb_ops_t *ops, uint32_t mask);
uint8_t calb_measure(void);        // the current step on every band: CALW_RIGHT moved on, else as calw_measure
void    calb_skip(void);           // THRU only: finish without it
void    calb_abort(void);          // BACK
uint8_t calb_step(void);           // CALW_OPEN .. CALW_FINISHED
uint8_t calb_done_mask(void);      // 1 << step for each step measured on every band
int     calb_bands(void);          // bands in the run
int     calb_band(int k);          // the run's band k (band id)
int     calb_at(void);             // while measuring or saving: the band being done (0..), else -1
bool    calb_saving(void);         // ... and it is being saved (the run's end), not measured
int     calb_failed_band(void);    // after a refused step: the band id where the part read wrong, else -1
int     calb_saved(void);          // after CALW_FINISHED: bands saved
int     calb_unsaved(void);        // ... bands not saved (the card, or the battery)
int     calb_save_error(void);     // ... the first save's error (CALFILES_*), 0 none

#endif
