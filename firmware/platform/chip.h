/* GrimoireVNA: which version of the chip this unit has (owner, 2026-12-23). GPL v3 or later. */
// ST sells the STM32F303Cx in two versions (DS9118, table 2): 256 KB of flash with 40 KB of RAM, and
// 128 KB with 32 KB. H4s with either are known. The chip says which it is (RM0316, 34.2). Nothing uses
// the RAM above 32 KB (memmap.h MM_RAM_GUARANTEED); it is tried at start, to know what units have.
#ifndef CHIP_H
#define CHIP_H

#include <stdint.h>

typedef enum { CHIP_RAM_NOT_TESTED, CHIP_RAM_OK, CHIP_RAM_BAD } chip_ram_t;

void chip_check(void);                 // at start, before anything could use that RAM
uint16_t chip_flash_kb(void);          // what the chip says it has
chip_ram_t chip_ram_high(void);        // the 8 KB above 32 KB: tried only on a chip rated for them
// "40 KB (tested)" into s (at least 32 bytes)
void chip_ram_text(char *s, int size);

#endif
