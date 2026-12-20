/* GrimoireVNA: saved results as files on the SD card (T063). GPL v3 or later. */
// FR-015, research R15, data-model.md "Saved result", contracts/storage-format.md: one GVC1 record
// (kind 3) per file, GRIMOIRE/RESULTS/RESnnnnn.GVC, numbered on from the highest on the card; as
// many as the card holds. Written as calibrations are: a .TMP file, read back and checked, then
// renamed; a .TMP left by a power cut is finished or removed at the next listing. Without a card
// nothing is saved. Card access only in the sweep thread (FatFs objects at the end of the LCD
// buffer), between draws.
#ifndef RESULTS_H
#define RESULTS_H

#include <stdbool.h>
#include <stdint.h>

#define RESULTS_DIR      "GRIMOIRE/RESULTS"
#define RESULT_CURVE     64                    // SWR points kept, as DipStick kept them

#define RESULTS_OK            0
#define RESULTS_NO_CARD      -1
#define RESULTS_IO           -2                // a read or write failed, or read back wrong
#define RESULTS_BAD          -3                // not a valid saved result
#define RESULTS_LOW_BATTERY  -4                // not started: the battery could not finish it

typedef struct {
  uint32_t seq;                    // the file's number: increasing (data-model.md Saved result.sequence)
  uint8_t  band;                   // band id (analysis/bands.h), BAND_CUSTOM for the custom range
  uint8_t  curve_n;                // points in curve, 2..RESULT_CURVE
  uint16_t best_swr100;            // the best SWR x100, 65535 beyond the scale
  uint32_t band_lo, band_hi;       // the band's edges when saved (a custom range's low and high)
  uint32_t sweep_lo, sweep_hi;     // what the curve spans
  uint32_t f_best;                 // where the best SWR is, Hz
  uint32_t saved_at;               // FAT date and time, 0 unknown
  uint16_t curve[RESULT_CURVE];    // SWR x100, evenly from sweep_lo to sweep_hi, 65535 beyond
} result_t;
_Static_assert(sizeof(result_t) == 160, "result_t is the record body: a new field goes at the end");

// Finish or remove what a power cut left (.TMP); RESULTS_NO_CARD, or how many were touched
int results_cleanup(void);
// The numbers of the newest max results, newest first; how many, or RESULTS_NO_CARD
int results_numbers(uint32_t *out, int max);
int results_read(uint32_t seq, result_t *r);
// r saved as a new file: r->seq gets its number. RESULTS_*
int results_save(result_t *r);
int results_delete(uint32_t seq);

#endif
