/* GrimoireVNA: the host tests' model of the STM32F303's flash (T037, T042). GPL v3 or later. */
// 2 KB pages at BASE; erasing sets a page to 0xFF; every half-word may be programmed once after
// its page is erased (a second program is counted as a fault, whatever the value: the chip
// refuses it, except possibly 0x0000, which nothing may rely on), and bits only go from 1 to 0.
// `budget` cuts the power after that many steps (an erased page or a programmed half-word); a
// cut part way through erasing a page leaves half of it erased.
#ifndef FLASH_MODEL_H
#define FLASH_MODEL_H
#include <string.h>
#include "gvc1.h"

#ifndef BASE
#define BASE   0x0803F000u
#endif
#ifndef AREA
#define AREA   0x1000u                        // two pages
#endif
#define PAGE   0x800u
static uint8_t mem[AREA];
static uint8_t programmed[AREA / 2];
static int faults;                            // a program the chip would refuse
static long budget = -1;                      // steps left before the power goes (-1: no cut)
static long steps;

static bool power(void) { steps++; if (budget < 0) return true; if (budget == 0) return false; budget--; return true; }

static void f_erase(uint32_t addr, uint32_t size) {
  if (addr < BASE || addr + size > BASE + AREA || (addr - BASE) % PAGE || size % PAGE) { faults++; return; }
  for (uint32_t p = addr - BASE; p < addr - BASE + size; p += PAGE) {
    if (!power()) {                           // cut part way through this page
      memset(&mem[p], 0xFF, PAGE / 2);
      return;
    }
    memset(&mem[p], 0xFF, PAGE);
    memset(&programmed[p / 2], 0, PAGE / 2);
  }
}
static void f_program(uint32_t addr, const uint16_t *data, uint32_t n) {
  if (addr < BASE || addr + 2 * n > BASE + AREA || (addr & 1)) { faults++; return; }
  for (uint32_t i = 0; i < n; i++) {
    uint32_t o = addr - BASE + 2 * i;
    if (programmed[o / 2]) { faults++; continue; }
    if (!power()) return;
    programmed[o / 2] = 1;
    mem[o] &= (uint8_t)data[i]; mem[o + 1] &= (uint8_t)(data[i] >> 8);   // bits only go 1 -> 0
  }
}
static const uint8_t *f_map(uint32_t addr) { return &mem[addr - BASE]; }
static bool battery_low;                      // power_ok(): the battery could not finish a save
static bool f_power_ok(void) { return !battery_low; }
static const gvc1_flash_t fl = { f_erase, f_program, f_map, f_power_ok };

static void wipe(void) { memset(mem, 0xFF, sizeof mem); memset(programmed, 0, sizeof programmed); faults = 0; budget = -1; battery_low = false; }

#endif
