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

// Try the RAM with bus faults held back: at FAULTMASK's priority, with BFHFNMIGN, an access that nothing
// answers does not stop the processor; it is only noted in CFSR (the Cortex-M4's CCR and CFSR registers). Interrupts
// are off with it, about a millisecond.
#define BUS_FAULTS  0x0000FF00u        // CFSR's bus fault byte
static bool faulted(void) { __DSB(); __ISB(); return (SCB->CFSR & BUS_FAULTS) != 0; }

static chip_ram_t try_high(void) {
  volatile uint32_t *const p = (volatile uint32_t *)(MM_RAM_BASE + MM_RAM_GUARANTEED);
  const uint32_t n = (MM_RAM_SIZE - MM_RAM_GUARANTEED) / 4;
  for (uint32_t i = 0; i < n; i += 256) { (void)p[i]; if (faulted()) return CHIP_RAM_NONE; }
  // The lower RAM showing up again there? One word tried against its place 8, 16 and 32 KB down, and put
  // back: writing all 8 KB would overwrite the stacks
  volatile uint32_t *const last = (volatile uint32_t *)(MM_RAM_BASE + MM_RAM_SIZE - 4);
  for (uint32_t down = 0x2000; down <= 0x8000; down *= 2) {
    volatile uint32_t *const low = (volatile uint32_t *)((uint32_t)last - down);
    uint32_t keep = *low;
    *last = ~keep;
    __DSB();
    bool same = *low != keep;
    *low = keep;
    if (same) return CHIP_RAM_NONE;
  }
  if (faulted()) return CHIP_RAM_NONE;
  // Every word written before any is read back, with its own address (a word that answers for another
  // shows) and then the opposite (every bit both ways)
  chip_ram_t r = CHIP_RAM_OK;
  for (uint32_t flip = 0; ; flip = ~flip) {
    for (uint32_t i = 0; i < n; i++) p[i] = (uint32_t)&p[i] ^ flip;
    __DSB();
    for (uint32_t i = 0; i < n; i++) if (p[i] != ((uint32_t)&p[i] ^ flip)) r = CHIP_RAM_BAD;
    if (flip) break;
  }
  return faulted() ? CHIP_RAM_BAD : r;
}

void chip_check(void) {
  uint32_t ccr = SCB->CCR;
  SCB->CFSR = BUS_FAULTS;              // written 1: cleared
  __set_FAULTMASK(1);
  SCB->CCR = ccr | SCB_CCR_BFHFNMIGN_Msk;
  __DSB(); __ISB();
  high = (uint8_t)try_high();
  __DSB();
  SCB->CFSR = BUS_FAULTS;
  SCB->CCR = ccr;
  __DSB(); __ISB();
  __set_FAULTMASK(0);
}

void chip_ram_text(char *s, int size) {
  bool rated = FLASH_KB >= 256;
  plot_printf(s, size, "%s", high == CHIP_RAM_OK ? (rated ? "40 KB (tested)" : "40 KB (tested, 32 rated)") :
              high == CHIP_RAM_NONE ? "32 KB (tried: no more)" : high == CHIP_RAM_BAD ? "32 KB (8 more FAILED)" : "not tested");
}
