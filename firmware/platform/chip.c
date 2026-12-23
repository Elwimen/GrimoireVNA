/* GrimoireVNA: which version of the chip this unit has (owner, 2026-12-23). GPL v3 or later. */
// See chip.h.
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "memmap.h"
#include "chip.h"

#define FLASH_KB  (*(const volatile uint16_t *)0x1FFFF7CCu)   // RM0316, 34.2

static uint8_t high;                   // chip_ram_t

uint16_t chip_flash_kb(void) { return FLASH_KB; }
chip_ram_t chip_ram_high(void) { return (chip_ram_t)high; }

// Every word written before any is read back, with its own address (a word that answers for another
// shows) and then the opposite (every bit both ways). Not on the 128 KB version: RAM that is not there
// may fault, and the unit would not start.
void chip_check(void) {
  if (FLASH_KB != 256) return;
  volatile uint32_t *const p = (volatile uint32_t *)(MM_RAM_BASE + MM_RAM_GUARANTEED);
  const uint32_t n = (MM_RAM_SIZE - MM_RAM_GUARANTEED) / 4;
  high = CHIP_RAM_OK;
  for (uint32_t flip = 0; ; flip = ~flip) {
    for (uint32_t i = 0; i < n; i++) p[i] = (uint32_t)&p[i] ^ flip;
    for (uint32_t i = 0; i < n; i++) if (p[i] != ((uint32_t)&p[i] ^ flip)) high = CHIP_RAM_BAD;
    if (flip) return;
  }
}

void chip_ram_text(char *s, int size) {
  plot_printf(s, size, "%u KB (%s)", FLASH_KB == 256 ? MM_RAM_SIZE / 1024 : MM_RAM_GUARANTEED / 1024,
              high == CHIP_RAM_OK ? "tested" : high == CHIP_RAM_BAD ? "8 of them FAILED" : "not tested");
}
