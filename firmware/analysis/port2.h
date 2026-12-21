/* GrimoireVNA: the PORT 2 analysis, loss and gain, filters and chokes (T086), from DipStick's overlay-poc dt_analyzer.c (dt_s21_db, dt_s21_db_at, dt_filter_analyze) and dt_ui.c (dt_choke_measure). GPL v3 or later. See CREDITS.md. */
// FR-042, Story 5 scenarios 3 and 4. Pure functions over a sweep of S21 (transmission from PORT 1 to
// PORT 2, corrected with the calibration's THRU step), so the host tests run them on made-up filters.
//
// Filter Check: the passband is where the loss stays within 3 dB of the least loss, walked out
// from that point. Off both ends of the sweep it is no filter (flat), unless the sweep has a dip of
// 10 dB or more: a notch. Off the low end a low-pass, off the high end a high-pass, inside the sweep
// a band-pass. Under -40 dB everywhere: nothing is connected between the ports.
//
// Choke Check: a choke between the two centre pins is an impedance Z in series in a 100 ohm loop:
// S21 = 100 / (100 + Z), so Z = 100 (1 / S21 - 1); 30 dB down is about 3 k ohm.
#ifndef PORT2_H
#define PORT2_H

#include <stdint.h>
#include "measure.h"

typedef struct {
  int    points;                                   // 3 or more
  freq_t (*freq)(int i);                            // evenly spaced, rising
  void   (*s21)(int i, float *re, float *im);       // corrected transmission
} port2_sweep_t;

enum { PORT2_NOSIG = 1, PORT2_FLAT, PORT2_BAND, PORT2_LOW, PORT2_HIGH, PORT2_NOTCH };

typedef struct {
  uint8_t type;                // PORT2_*
  float peak_db;               // the least loss in the sweep (or the reference given)
  float notch_db;              // the most loss
  freq_t f_peak, f_notch;
  freq_t f_lo, f_hi;           // the 3 dB edges found: band-pass and notch both; low-pass f_hi; high-pass f_lo
} port2_filter_t;

float port2_db(const port2_sweep_t *s, int i);          // 20 log10 |S21|, never under -120
float port2_db_at(const port2_sweep_t *s, freq_t f);    // between the two nearest points
// ref: the least loss to measure 3 dB down from (-200: the sweep's own; a closer second sweep of
// the edges is given the first one's)
void  port2_filter(const port2_sweep_t *s, float ref, port2_filter_t *r);
// A choke's |Z| in ohms from S21 (Z = 100 (1 / S21 - 1))
float port2_choke_z(float re, float im);

#endif
