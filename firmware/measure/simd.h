/* GrimoireVNA: the processor's instructions for two 16-bit values at a time; on a PC the same in C. GPL v3 or later. */
// A word holds a pair, the low half first: real and imaginary, or cosine and sine. Names as ARM has them (ACLE).
#ifndef SIMD_H
#define SIMD_H
#include <stdint.h>
#include <string.h>
#if defined(__ARM_FEATURE_SIMD32)
#include <arm_acle.h>
#else
static inline int sd_lo(uint32_t v) { return (int16_t)v; }
static inline int sd_hi(uint32_t v) { return (int16_t)(v >> 16); }
static inline uint32_t sd_two(int lo, int hi) { return (uint32_t)(lo & 0xFFFF) | (uint32_t)hi << 16; }
#define __shadd16(a, b) sd_two((sd_lo(a) + sd_lo(b)) >> 1, (sd_hi(a) + sd_hi(b)) >> 1)
#define __shsub16(a, b) sd_two((sd_lo(a) - sd_lo(b)) >> 1, (sd_hi(a) - sd_hi(b)) >> 1)
#define __shasx(a, b)   sd_two((sd_lo(a) - sd_hi(b)) >> 1, (sd_hi(a) + sd_lo(b)) >> 1)
#define __shsax(a, b)   sd_two((sd_lo(a) + sd_hi(b)) >> 1, (sd_hi(a) - sd_lo(b)) >> 1)
#define __ssub16(a, b)  sd_two(sd_lo(a) - sd_lo(b), sd_hi(a) - sd_hi(b))
#define __smuad(a, b)   (sd_lo(a) * sd_lo(b) + sd_hi(a) * sd_hi(b))
#define __smusdx(a, b)  (sd_lo(a) * sd_hi(b) - sd_hi(a) * sd_lo(b))
#define __smlad(a, b, s) (__smuad(a, b) + (s))
#define __smlald(a, b, s) ((int64_t)sd_lo(a) * sd_lo(b) + (int64_t)sd_hi(a) * sd_hi(b) + (s))
#define __sxtb16(a)     sd_two((int8_t)(a), (int8_t)((a) >> 16))
#define __ssat(a, n)    ((a) > (1 << ((n) - 1)) - 1 ? (1 << ((n) - 1)) - 1 : (a) < -(1 << ((n) - 1)) ? -(1 << ((n) - 1)) : (a))
#endif
static inline uint32_t sd_get(const void *p) { uint32_t v; __builtin_memcpy(&v, p, 4); return v; }   // (need not begin at a word)
static inline uint32_t sd_ror(uint32_t v, int n) { return v >> n | v << (32 - n); }
// z turned back by w = (cos, sin), and halved
static inline uint32_t sd_back(uint32_t z, uint32_t w) { const uint32_t im = (uint32_t)__smusdx(w, z), re = (uint32_t)__smuad(z, w); return (im & 0xFFFF0000u) | re >> 16; }
#endif
