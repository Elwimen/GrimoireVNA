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

// Without a gap, and while the screen, the keys and the card go on (owner, 2027-01-02): what is `shift` Hz over the LO
// (under it: a minus) comes to 0 Hz, `rate` complex values a second (96,000, or that halved up to four times; stream.h),
// and block() gets those of each millisecond, real and imaginary in turn, in counts. It runs in a thread of its own over
// the sweep's: it must be done within the millisecond on the average, and call nothing of the firmware. The LO is tuned
// before (receiver_tune) and may be during it; a capture, or the LO off, ends it. rx_buffer's room is the stream's. 0: not
// with this rate, or the receiver is off. block NULL: ends it, and returns how many milliseconds were lost.
// rate 192,000: the samples as they are, iq points to 192 of 16 bits, and one call may take up to 7 ms
uint32_t receiver_stream(uint32_t rate, float shift, void (*block)(float *iq, int n));

// The same for a PC (gv_iq; owner, 2027-01-02): PORT 2 around f Hz as 16-bit pairs, low byte first, through put(), until
// get() gives a 'q'; digits and an end of line from there are another frequency. Returns how many milliseconds were lost
uint32_t receiver_to_pc(uint32_t f, uint32_t rate, int gain, int (*get)(void), void (*put)(const void *p, uint32_t n));

// The other way round (Generator; owner, 2027-01-01): PORT 1 gives a signal of f Hz, the LO is off, nothing
// sweeps. drive 0 .. 3: 2, 4, 6, 8 mA; -1: all set up but silent, and no sweep either. 0 Hz: off, as a sweep needs it. Returns f, or 0 when out of range
#define SOURCE_MIN 10000u
#define SOURCE_MAX 290000000u
uint32_t source_set(uint32_t f, int drive);
// Every 250 us (the codec's buffers: the same crystal as the signal) next() is asked with the number of the
// buffer since the start for millihertz from f, or SOURCE_OFF (keyed off) or SOURCE_END. Late, it is not asked
// for the ones gone by. Until SOURCE_END, which leaves the signal as it was last: 1; or until a key or a touch: 0
#define SOURCE_OFF INT32_MIN
#define SOURCE_END (INT32_MIN + 1)
int source_play(int32_t (*next)(uint32_t slot));
// The same with per_second values, 100 to 50,000, by the CPU's own clock (its 8 MHz crystal: some tens of ppm). *late:
// how many were not asked for, as the one before had not gone out yet (drivers/i2c.h says how fast orders go)
// Between two of the chip's steps (4.3 Hz apart at 144 MHz) it goes to and fro, so that on the average it is right.
int source_stream(int32_t (*next)(uint32_t n), uint32_t per_second, uint32_t *late);

// The I2S interrupt hands each half of its buffer over here while a capture runs (measure/sweep.c)
extern void (*volatile receiver_tap)(const int16_t *stereo);
#endif
