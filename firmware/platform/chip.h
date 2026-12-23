/* GrimoireVNA: which version of the chip this unit has (owner, 2026-12-23). GPL v3 or later. */
// ST sells the STM32F303Cx in two versions (DS9118, table 2): 256 KB of flash with 40 KB of RAM, and
// 128 KB with 32 KB. H4s have either (the owner's 4.3_MS: 128 KB). The chip says which it is (RM0316,
// 34.2; the bootloader's DFU description is the same for both). The RAM above 32 KB (memmap.h
// MM_RAM_GUARANTEED) is tried at every start, on both versions; only card modules over 6 KB use it, and
// only when it passed (constitution II; the owner's 128 KB unit has it, and it works).
#ifndef CHIP_H
#define CHIP_H

#include <stdint.h>

typedef enum {
  CHIP_RAM_NOT_TESTED,
  CHIP_RAM_OK,                         // every word keeps what is written
  CHIP_RAM_NONE,                       // no memory answers there (a bus fault), or it is the lower RAM again
  CHIP_RAM_BAD,                        // it answers, and does not keep what is written
} chip_ram_t;

void chip_check(void);                 // at start, before anything could use that RAM
uint16_t chip_flash_kb(void);          // what the chip says it has
chip_ram_t chip_ram_high(void);        // the 8 KB above 32 KB
// "40 KB (tested)" into s (at least 32 bytes)
void chip_ram_text(char *s, int size);

#endif
