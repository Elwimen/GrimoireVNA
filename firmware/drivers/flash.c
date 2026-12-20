/* Modified for GrimoireVNA: moved from DipStick NANOVNA_STM32_F303/flash.c (DT-2.0 test 7 + overlay-poc ae8c9b8), compiled on its own instead of #included into hardware.c (T021); flash_program_half_words added (T042). See CREDITS.md. */
// Program and erase the STM32F303 internal flash (2 KB pages, half-word writes). Used by
// storage/data_storage.c and the saved results; the areas are in platform/memmap.h.
#include "ch.h"
#include "hal.h"
#include "nanovna.h"

static inline void flash_wait_for_last_operation(void)
{
  while (FLASH->SR == FLASH_SR_BSY) {
    //WWDG->CR = WWDG_CR_T;
  }
//  return FLASH->SR;
}

static void flash_erase_page0(uint32_t page_address)
{
  flash_wait_for_last_operation();
  FLASH->CR|= FLASH_CR_PER;
  FLASH->AR = page_address;
  FLASH->CR|= FLASH_CR_STRT;
  flash_wait_for_last_operation();
  FLASH->CR&=~FLASH_CR_PER;
}

static inline void flash_unlock(void)
{
  // unlock sequence
  FLASH->KEYR = FLASH_KEY1;
  FLASH->KEYR = FLASH_KEY2;
}

void flash_erase_pages(uint32_t page_address, uint32_t size)
{
  // Unlock for erase
  flash_unlock();
  // erase flash pages
  size+=page_address;
  for (; page_address < size; page_address+= FLASH_PAGESIZE)
    flash_erase_page0(page_address);
}

void flash_program_half_word_buffer(uint16_t* dst, uint16_t *data, uint16_t size)
{
  uint32_t i;
  // unlock, and erase flash pages for buffer (aligned to FLASH_PAGESIZE)
  flash_erase_pages((uint32_t)dst, size);
  // Save buffer
  __IO uint16_t* p = dst;
  for (i = 0; i < size/sizeof(uint16_t); i++){
    flash_wait_for_last_operation();
    FLASH->CR|= FLASH_CR_PG;
    p[i] = data[i];
    flash_wait_for_last_operation();
    FLASH->CR&=~FLASH_CR_PG;
  }
}

// GrimoireVNA (T042): program half-words that are erased, without erasing first (storage/gvc1.c
// writes a record's kind and state last, into a page it erased itself)
void flash_program_half_words(uint32_t addr, const uint16_t *data, uint32_t n)
{
  flash_unlock();
  __IO uint16_t *p = (__IO uint16_t *)addr;
  for (uint32_t i = 0; i < n; i++) {
    flash_wait_for_last_operation();
    FLASH->CR|= FLASH_CR_PG;
    p[i] = data[i];
    flash_wait_for_last_operation();
    FLASH->CR&=~FLASH_CR_PG;
  }
}
