/* GrimoireVNA: CRC-32. GPL v3 or later. */
// CRC-32 as zlib computes it (polynomial 0xEDB88320, reflected, initial and final XOR 0xFFFFFFFF),
// so files written on the PC (fontgen, gvm_pack) and records in flash use one check.
#ifndef CRC32_H
#define CRC32_H

#include <stdint.h>

// crc32_update(0, data, n) gives the CRC of data; pass the result back in to continue
uint32_t crc32_update(uint32_t crc, const void *data, uint32_t n);

#endif
