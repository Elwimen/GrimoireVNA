/* GrimoireVNA: work every receiver in a module wants, in the flash for all of them (owner, 2027-01-02). GPL v3 or later. */
#ifndef TOOLS_H
#define TOOLS_H
#include <stdint.h>
#include "../../modules/grimoire_module.h"
extern const uint32_t tool_turn[256];      // a turn in 256 steps: the cosine in the low half, the sine in the high one, 32767 is 1
// A Fourier transform of n pairs of 16 bits, 256 or 128, real ones low; z is used up. Returns the strongest's place; power[0]: its
// power, power[1]: that of all of them. A pair comes out as its sum over 8 n; none may be over 23,000 in size
int tool_fourier(uint32_t *z, int n, uint32_t *power);
void tool_aes(const uint8_t *key, uint8_t *block);   // AES with a key of 128 bits: 16 bytes encrypted in place
// A block of a LoRa packet's n symbols, `bits` of them good in each, Gray code off; the first block, 8 symbols, is the
// header (head 1) and sets l->cr, 1 .. 4: the next ones have 4 + cr symbols. Returns GV_LORA_*; GOOD: l->buf, l->len
int tool_lora(gv_lora_t *l, const uint16_t *sym, int bits, int n, int head);
#endif
