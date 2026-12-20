/* GrimoireVNA: the sweep's calibration, from the files on the SD card (T043). GPL v3 or later. */
// FR-004, FR-009, research R15. The card's calibrations (storage/calfiles.c) are listed at start
// and after a save or delete. When the sweep settings change, the next sweep first chooses one
// (measure/calsel.c: the narrowest of this unit that covers the sweep) and reads, point by point,
// the calibration points around each sweep frequency into the correction table NanoVNA-D's code
// applies (current_props' cal_data, interpolated by calsel_interp, so cal_apply.c needs no
// interpolation of its own). Nothing is read from the card during a sweep or while drawing.
//
// NanoVNA-D's serial commands keep working on top: `cal load/open/...` then `cal done` make a
// calibration in RAM that stays in use until the sweep settings change; `save n` writes it as
// SLOTn.GVC; `recall n` sweeps SLOTn's range with it; `cal off` keeps the correction off (for PC
// programs that calibrate themselves) until `cal on`, `cal done` or `cal reset`.
#ifndef CALSTORE_H
#define CALSTORE_H

#include <stdbool.h>
#include <stdint.h>
#include "calfiles.h"
#include "calsel.h"

#define CALSTORE_MAX  16                  // calibrations listed from the card

void calstore_scan(bool cleanup);         // list the card (cleanup: finish or remove .TMP first)
void calstore_changed(void);              // the sweep settings changed (update_frequencies)
void calstore_prepare(void);              // before a sweep: choose and read if they changed
void calstore_user_off(bool off);         // `cal off` (true), `cal on` (false)
void calstore_ram(void);                  // `cal done` made a calibration in RAM: use it as it is
int  calstore_save_slot(int slot);        // `save n`: CALFILES_*
int  calstore_recall_slot(int slot);      // `recall n`: CALFILES_*
uint8_t calstore_state(void);             // CALSEL_* of the calibration in use
int  calstore_slot(void);                 // n when SLOTn.GVC is in use, else -1
extern uint8_t cal_steps;                 // CAL_STEP_* measured since the last reset (cal_apply.c)

// The core, for the host tests: n sweep points' terms (freq(i) gives point i's frequency) from a
// calibration with this head: read(first, count, out) reads its points, put(i, terms) takes
// point i's. Returns false if a read failed.
typedef int  (*calstore_read_fn)(uint16_t first, uint16_t n, calfile_point_t *out, void *ctx);
typedef void (*calstore_put_fn)(int i, const calfile_point_t terms, void *ctx);
bool calstore_fill(const calfile_head_t *h, int n, uint32_t (*freq)(int i), calsel_level_fn level,
                   calstore_read_fn read, calstore_put_fn put, void *ctx);

#endif
