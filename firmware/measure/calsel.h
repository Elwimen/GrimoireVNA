/* GrimoireVNA: choosing the calibration for a sweep, and its error terms between points (interface for T044; tested by T038). GPL v3 or later. */
// data-model.md "Calibration" (FR-004, FR-009):
//   - among the readable calibrations of this unit on the card that cover the range and have
//     OPEN, SHORT and LOAD, the narrowest; the Wide kind only where no other covers it;
//   - the state of a reading: calibrated; rough with the Wide kind or when the calibration was
//     made with another clock chip setting (flagged "chip changed"); none without a card or a
//     covering calibration. A calibration from another unit, or one whose file did not read
//     back (CRC), is never chosen.
//   - a sweep frequency's error terms come from the two calibration points around it, and never
//     from across a change of band-table row (harmonic): there, from the two nearest points on
//     its own side. A frequency exactly on a calibration point uses that point.
// No hardware or firmware header: the host tests build it as it is.
#ifndef CALSEL_H
#define CALSEL_H

#include <stdbool.h>
#include <stdint.h>

// The states of a reading, numbered as measure.h's measure_cal_t
enum { CALSEL_NONE = 0, CALSEL_ROUGH = 1, CALSEL_OK = 2 };

// Calibration.kind
enum { CAL_KIND_HF = 1, CAL_KIND_VHF_UHF = 2, CAL_KIND_LORA = 3, CAL_KIND_WIDE = 4, CAL_KIND_BAND = 5,
       CAL_KIND_FULL = 6 };        // 100 kHz to 900 MHz in 1,001 points (owner, 2026-12-23), in place of Wide, which older files have
// Calibration.steps_done
#define CAL_STEP_OPEN   0x01
#define CAL_STEP_SHORT  0x02
#define CAL_STEP_LOAD   0x04
#define CAL_STEP_THRU   0x08
#define CAL_STEPS_NEEDED (CAL_STEP_OPEN | CAL_STEP_SHORT | CAL_STEP_LOAD)

// What choosing needs of one calibration on the card (from its GVC1 record)
typedef struct {
  uint32_t lo, hi;                 // range_lo, range_hi, Hz
  uint16_t points;
  uint8_t  steps;                  // CAL_STEP_*
  uint8_t  kind;                   // CAL_KIND_*
  uint8_t  clock_chip;             // the chip setting it was made with
  uint8_t  unit_id[12];            // the MCU's unique ID
  bool     readable;               // its file read back and its CRC checked
} calsel_cal_t;

// This unit
typedef struct {
  bool card;                       // an SD card is in and readable
  uint8_t unit_id[12];
  uint8_t clock_chip;              // the setting now
} calsel_unit_t;

typedef struct {
  int index;                       // into the list, or -1
  uint8_t state;                   // CALSEL_*
  bool chip_changed;
} calsel_choice_t;

calsel_choice_t calsel_choose(const calsel_cal_t *cals, int n, uint32_t lo, uint32_t hi, const calsel_unit_t *unit);

// Calibration point k's frequency: as measure/sweep.c's getFrequency() spaces a sweep's points
uint32_t calsel_point_freq(uint32_t lo, uint32_t hi, uint16_t points, uint16_t k);

// The error terms at f: term = a[i0] + t * (a[i1] - a[i0]). t is in 0..1 between two points,
// outside it when the nearest points of f's band-table row are both on one side. level(f) is the
// band table's row (si5351_get_harmonic_lvl).
typedef struct { uint16_t i0, i1; float t; } calsel_interp_t;
typedef uint32_t (*calsel_level_fn)(uint32_t f);
calsel_interp_t calsel_interp(uint32_t lo, uint32_t hi, uint16_t points, uint32_t f, calsel_level_fn level);

#endif
