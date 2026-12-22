/* GrimoireVNA: the measurement interface (T024). Written for GrimoireVNA over the sweep and calibration code moved from DipStick main.c. See CREDITS.md. */
/*
 * Copyright (c) 2026 GrimoireVNA contributors
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3, or (at your option)
 * any later version.
 *
 * The software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */
//
// What screens, analysis and modules use to measure (data-model.md "Sweep"; the module API's
// sweep, s11, s21, freq and cal_state in contracts/module-api.md are built on it):
//   - sweep a range on both ports, corrected with the calibration in use;
//   - read each point's frequency, S11 and S21;
//   - the calibration state and slot of the last sweep;
//   - the first point measured on a Si5351 harmonic (lower accuracy, FR-001).
// Implemented in measure/sweep.c, over sweep(), measured[] and the calibration in cal_apply.c.
//
// Choosing the calibration for a range (FR-004) is the caller's for now (DipStick's band code
// loads a slot, or clears CALSTAT_APPLY when none covers it); it moves here with the
// GrimoireVNA calibration store (Story 1).
//
#ifndef MEASURE_H
#define MEASURE_H

#include <stdbool.h>
#include <stdint.h>

typedef uint32_t freq_t;     // as nanovna.h has it (C11 allows the same typedef twice): this header
                             // then needs nothing else, so host tests of analysis code can use it

// Points of one sweep (data-model.md Sweep.points): NanoVNA-D's 21..201
#define MEASURE_POINTS_MIN   SWEEP_POINTS_MIN
#define MEASURE_POINTS_MAX   SWEEP_POINTS_MAX

// Calibration state of a reading (data-model.md "Calibration state of a reading")
typedef enum {
  MEASURE_CAL_NONE  = 0,    // no calibration applied: no verdict (FR-007)
  MEASURE_CAL_ROUGH = 1,    // applied, but approximate
  MEASURE_CAL_OK    = 2,    // applied, made for this range on this unit
} measure_cal_t;

// Sweep lo..hi with points points (clamped to MEASURE_POINTS_MIN..MAX) on both ports, blocking,
// in the caller's thread. Corrected when a calibration is applied, interpolated when its range
// or points differ. The range and points become the current sweep settings (as NanoVNA-D's
// set_sweep_frequency makes them: with hi below lo, the range is the single frequency hi).
// Returns the points swept (0 only if the sweep did not complete).
int measure_sweep(freq_t lo, freq_t hi, uint16_t points);

// Set what the main loop sweeps from now on, without sweeping here (a screen's event handler
// runs in the sweep thread, between sweeps): lo..hi with points points, or the single frequency
// lo when hi is 0 (CW). measure_fresh() is false until a sweep of these settings completes.
void measure_set_range(freq_t lo, freq_t hi, uint16_t points);
bool measure_fresh(void);                              // a sweep of the current settings completed

uint16_t measure_points(void);                         // points of the current sweep
freq_t   measure_freq(int i);                          // frequency of point i
void     measure_s11(int i, float *re, float *im);     // corrected S11 (reflection) of point i
void     measure_s21(int i, float *re, float *im);     // corrected S21 (transmission) of point i
measure_cal_t measure_cal_state(void);                 // of the current sweep settings
int      measure_cal_slot(void);                       // the slot loaded, or -1 (none, or not from a slot)
uint8_t  measure_cal_steps(void);                      // CAL_STEP_* of the calibration in use (calsel.h); 0 none
// Called by a slow sweep (100 Hz bandwidth and under) every few points: the interface shows it
// (ui/screens/screens.c). A completed sweep's screen is drawn again, which clears it
void     measure_progress(int done, int of);
// A calibration is applied and its range covers lo..hi: outside it the correction uses the edge
// point (cal_apply.c), so such readings are uncalibrated (until the calibration store, T044)
bool     measure_cal_covers(freq_t lo, freq_t hi);
// The calibration a sweep of lo..hi would use, before sweeping it (the band list, FR-011): its
// state, and its kind (CAL_KIND_*, calsel.h) when one covers the range
measure_cal_t measure_cal_for(freq_t lo, freq_t hi, uint8_t *kind);
// The clock chip setting (Settings): its band table and harmonic threshold from now on, and the
// calibration chosen again (one made with another chip reads rough); 0 Si5351, 1 MS5351, 2 SWC5351
void     measure_set_chip(uint8_t chip);
// The first point above the clock chip's fundamental range (its harmonic threshold, 290 or
// 300 MHz per chip), measured on a harmonic: lower accuracy (data-model.md Sweep.harmonic_from).
// measure_points() when every point is on the fundamental.
int      measure_harmonic_from(void);

#endif
