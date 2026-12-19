/* GrimoireVNA: CRC-32. GPL v3 or later. */
// See crc32.h. Bitwise, no table: small in flash; checking 40 KB takes a few milliseconds.
#include "crc32.h"

uint32_t crc32_update(uint32_t crc, const void *data, uint32_t n) {
  const uint8_t *p = (const uint8_t *)data;
  crc = ~crc;
  while (n--) {
    crc ^= *p++;
    for (int k = 0; k < 8; k++)
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}
