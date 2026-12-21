/* GrimoireVNA: the cable and coax analysis (T085), from DipStick's dt_analyzer.c dt_cable_analyze and dt_coaxtest_z0 (DT-2.0 test 7). GPL v3 or later. See CREDITS.md. */
// FR-040, FR-041. Pure functions over a sweep (antenna.h's antenna_sweep_t: points, freq, s11 against
// 50 ohm), so the host tests run them on a made-up line of known length and loss.
//
// Cable Check: with the far end open (or shorted), a cable's reflection keeps its size but its
// phase turns steadily with frequency. The slope of the unwrapped phase is the round-trip delay;
// with the velocity factor, the length. The phase at 0 Hz says open (0) or shorted (180 degrees),
// and the reflection's size the loss: one way, half the return loss.
//
// Coax Test: a line's input impedance with the far end open is -j Z0 cot(bl), shorted j Z0 tan(bl);
// their product is Z0 squared at every frequency, whatever the length or velocity factor. Points
// near a quarter-wave resonance, where one is near 0 or infinite, are left out.
#ifndef CABLE_H
#define CABLE_H

#include <stdint.h>
#include "antenna.h"

#define CABLE_C          299792458.0f   // m/s
#define CABLE_VALID      0x01           // the sweep could be read
#define CABLE_SHORT      0x02           // the far end is shorted (else open)
#define CABLE_LOADED     0x04           // most of the signal is absorbed: a load (or a long lossy line)
#define CABLE_ALIAS      0x08           // the phase turns too far between points to follow: too long for this sweep
                                        // (seen while the phase turns 0.75 pi to pi radians a point; past a
                                        // whole turn a long line reads as a shorter one, unseen: sweep finer)

typedef struct {
  uint8_t flags;
  float delay;                          // seconds, round trip
  float loss_lo, loss_hi;               // one way, dB, at f_lo and f_hi
  freq_t f_lo, f_hi;
} cable_result_t;

// The coax types (DipStick's table): name and velocity factor
#define CABLE_TYPES 9
extern const struct cable_type { const char *name; float vf; } cable_types[CABLE_TYPES];

void  cable_analyze(const antenna_sweep_t *s, freq_t f_lo, freq_t f_hi, cable_result_t *c);
float cable_loss_at(const antenna_sweep_t *s, freq_t f);        // one way, dB (a few points averaged)
float cable_length_m(const cable_result_t *c, float vf);        // CABLE_C * vf * delay / 2

// Z0 from the same line measured open (open[i], the sweep's points, against 50 ohm) and then shorted
// (s): the mean of sqrt(|Zopen| |Zshort|) where the two are within 10 x of each other; 0 when fewer
// than 5 points qualify
float cable_z0(const antenna_sweep_t *open, const antenna_sweep_t *shorted);
// The velocity factor from a measured delay and the real length (m); 0 when either is 0
float cable_vf(const cable_result_t *c, float length_m);

#endif
