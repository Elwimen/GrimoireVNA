/* GrimoireVNA: the antenna analysis (T057), from DipStick's dt_analyzer.c and dt_screens.c (DT-2.0 test 7). GPL v3 or later. See CREDITS.md. */
//
// data-model.md "Analysis result" (Antenna), for Antenna Check, Tune and Multi-band Scan (FR-010,
// FR-013, FR-014). From one sweep of S11:
//   - the dip: the lowest SWR, its frequency refined by a parabola through the points beside it,
//     flagged when it is the first or last point (the real dip lies past that edge);
//   - the 2:1 bandwidth around the dip, its ends interpolated between points, flagged when it
//     runs off either end of the sweep;
//   - SWR, R and X at the target (the nearest point), the SWR at both band edges;
//   - a hint: SHORTEN when the dip is below the target, LENGTHEN above, ON TARGET within 0.3 %;
//   - a rating 0-5 of the SWR at the target;
//   - flags for a flat response (a dummy load, a lossy feedline) and for an open (total
//     reflection everywhere: nothing connected, an open or a short).
// An uncalibrated sweep gets no verdict: no rating and no hint (FR-007). A rough one gets both;
// the screen marks it rough (FR-004).
//
// Pure: it reads the sweep through antenna_sweep_t and keeps nothing, so the host tests run it on
// synthetic antennas (tools/host_tests/test_antenna.c).
//
#ifndef ANTENNA_H
#define ANTENNA_H

#include <stdint.h>
#include "measure.h"

// The sweep to analyse: points points, from measure_freq() and measure_s11() on the unit
typedef struct {
  int    points;                                   // 2 or more
  freq_t (*freq)(int i);                            // evenly spaced, rising
  void   (*s11)(int i, float *re, float *im);       // corrected reflection, against 50 ohm
  float  z0;                                        // the reference SWR is read against: 50 or 75 ohm
                                                    // (Settings); 0 means 50
} antenna_sweep_t;

// The SWR of a reflection measured against 50 ohm (the calibration's LOAD), seen against z0 ohm:
// Z = 50 (1 + G) / (1 - G), then G' = (Z - z0) / (Z + z0) (DipStick's dt_rereference). z0 0 or 50
// gives the plain SWR. ANT_SWR_OPEN for total reflection.
float antenna_swr(float re, float im, float z0);
// The reflection itself seen against z0 (the Smith chart, drawn against Settings' reference)
void antenna_gamma(float re, float im, float z0, float *gr, float *gi);

// flags (DipStick's DT_* values)
#define ANT_DIP_BELOW   0x01      // lowest SWR at the first point: the real dip is below the sweep
#define ANT_DIP_ABOVE   0x02      // at the last point: it is above
#define ANT_BW_VALID    0x04      // SWR at most 2 somewhere: bw_lo..bw_hi hold the 2:1 bandwidth
#define ANT_BW_EDGE_LO  0x08      // the 2:1 region runs off the low end of the sweep
#define ANT_BW_EDGE_HI  0x10      // and off the high end
#define ANT_FLAT        0x20      // SWR changes by less than 0.05 over the sweep: no real dip
#define ANT_OPEN        0x40      // total reflection everywhere: nothing to measure
#define ANT_VALID       0x80      // the result holds an analysis

// hint
#define ANT_HINT_NONE   0         // no verdict (uncalibrated, open, flat) or no target
#define ANT_ON_TARGET   1
#define ANT_SHORTEN     2         // the dip is below the target: the antenna is too long
#define ANT_LENGTHEN    3

// An SWR the sweep cannot tell from total reflection (|S11| above 0.99, NanoVNA-D's limit): kept
// finite, since the firmware is built with -ffast-math
#define ANT_SWR_OPEN    1000.0f
#define ANT_NO_MATCH  10.0f     // the best SWR from here on: no advice (as DipStick 2.0 has it, its issue 324)

typedef struct {
  freq_t   target, f_dip, bw_lo, bw_hi;             // Hz
  float    swr_dip, r_dip, x_dip;                   // at the dip's point
  float    swr_target, r_target, x_target;          // at the target's point
  float    swr_edge_lo, swr_edge_hi;                // at the band edges
  uint16_t hint_pct10;                              // how far the dip is from the target, 0.1 %;
                                                    // 0 for ON TARGET and a dip past an edge
  uint8_t  hint;                                    // ANT_HINT_NONE .. ANT_LENGTHEN
  uint8_t  rating;                                  // 0 (none) .. 5
  uint8_t  flags;                                   // ANT_*
  uint8_t  cal;                                     // measure_cal_t of the sweep
} antenna_result_t;

// Analyse the sweep against the target and the band edges (band_hi 0: no band, the edge SWRs are
// the sweep's ends), with the sweep's calibration state
void antenna_analyze(const antenna_sweep_t *s, freq_t target, freq_t band_lo, freq_t band_hi,
                     measure_cal_t cal, antenna_result_t *out);

// The rating of an SWR, by the value as shown (2 decimals): 5 below 1.2, 4 to 1.5, 3 to 2,
// 2 to 2.5, 1 to 3, else 0
uint8_t antenna_rating(float swr);

#endif
