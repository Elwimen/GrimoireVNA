/* GrimoireVNA: the receiver alone, for signals from outside (Counter; owner, 2026-12-29). GPL v3 or later. */
// In a sweep the unit hears its own signal. Here its signal (CLK1) is off, the LO (CLK0) has PLL A to
// itself and the codec's clock (CLK2, 8 MHz) comes from PLL B, which stays put, so tuning does not disturb
// the sampling. The mixers put a signal at f on |f - LO|, and at |f - 3 LO|, |f - 5 LO| ... weaker; the
// codec takes 192,000 samples a second, all from the same crystal as the LO.
//   While it is on, the main loop does not sweep. Called from the sweep thread only.
#ifndef RECEIVER_H
#define RECEIVER_H

#include <stdbool.h>
#include <stdint.h>

#define RECEIVER_FS   192000               // samples a second
#define RECEIVER_IF   12000                // where receiver_iq() listens (Hz)
#define RECEIVER_BUF  48                   // samples a buffer: 250 us
#define RECEIVER_LO_MIN 10000u
#define RECEIVER_LO_MAX 290000000u

// The LO to lo Hz and listen on port 1 or 2 (0: the unit's own reference mixer), the codec's gain in 0.5 dB
// steps (0..95). Returns the LO as it is, whole hertz, the rest in *uhz (a crystal of exactly 26 MHz
// taken); 0 when lo is out of range. lo 0: the receiver off, everything as a sweep needs it.
uint32_t receiver_tune(uint32_t lo, int port, int gain, uint32_t *uhz);
bool receiver_on(void);
// n samples in a row, after `skip` buffers to let the LO settle. Fewer when a key or a touch comes in between
int receiver_samples(int16_t *dst, int n, int skip);
// n pairs (I, Q) of the signal around RECEIVER_IF, each the mean of `buffers` buffers, without a gap
int receiver_iq(float *dst, int n, int buffers, int skip);
// n pairs without a gap of a signal around 48 kHz (demod.h): Hz from there, and the amplitude in counts, each the
// mean over `every` of the 96,000 values a second. `skip` buffers first, one at least
int receiver_demod(float *dst, int n, int every, int skip);

// The I2S interrupt hands each half of its buffer over here while a capture runs (measure/sweep.c)
extern void (*volatile receiver_tap)(const int16_t *stereo);
#endif
