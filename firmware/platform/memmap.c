/*
 * GrimoireVNA - checks the memory map (memmap.h) and hands it to the linker.
 * Copyright (C) 2026 GrimoireVNA contributors. GPLv3 or later, see LICENSE.
 *
 * Compile time: the map is consistent with itself, and the addresses the C code computes (the
 * storage in hardware.h, the module RAM in dt_mod_api.h) are the map's.
 * Link time: every value becomes an absolute symbol __mm_*, which h4.ld compares with its memory
 * regions. This file holds no code or data.
 */
#include "memmap.h"
#include "ch.h"
#include "hal.h"
#include "nanovna.h"          /* hardware.h, with the build's settings */
#include "dt_mod_api.h"

/* ---- the map is consistent with itself ---------------------------------------------------- */
_Static_assert(MM_PART_A_BASE == MM_FLASH_BASE, "part A starts the flash");
_Static_assert(MM_PART_A_BASE + MM_PART_A_SIZE == MM_STOCK_CAL_BASE, "part A ends at the stock calibration");
_Static_assert(MM_STOCK_CAL_BASE + MM_STOCK_CAL_SIZE == MM_PART_B_BASE, "part B starts above the stock calibration");
_Static_assert(MM_PART_B_BASE + MM_PART_B_SIZE == MM_STORAGE_BASE, "storage follows part B");
_Static_assert(MM_STORAGE_BASE + MM_STORAGE_SIZE == MM_FLASH_BASE + MM_FLASH_SIZE, "storage ends at the end of flash");
_Static_assert(MM_CAL_SLOT_BASE == MM_STORAGE_BASE, "calibration slots start the storage");
_Static_assert(MM_CAL_SLOT_BASE + MM_CAL_SLOT_COUNT * MM_CAL_SLOT_SIZE == MM_RESULTS_BASE, "saved results follow the slots");
_Static_assert(MM_RESULTS_BASE + MM_RESULTS_SIZE == MM_SETTINGS_BASE, "settings follow the saved results");
_Static_assert(MM_SETTINGS_BASE + MM_SETTINGS_SIZE == MM_FLASH_BASE + MM_FLASH_SIZE, "settings end the flash");
_Static_assert(((MM_PART_A_BASE | MM_PART_A_SIZE | MM_PART_B_BASE | MM_PART_B_SIZE | MM_STORAGE_BASE |
                 MM_CAL_SLOT_SIZE | MM_RESULTS_BASE | MM_SETTINGS_BASE) & (MM_FLASH_PAGE - 1)) == 0,
               "every flash region starts and ends on a page boundary");
_Static_assert(MM_FIXED_RAM_END == MM_MODULE_RAM_BASE, "fixed RAM ends where module RAM starts");
_Static_assert(MM_MODULE_RAM_BASE + MM_MODULE_RAM_SIZE == MM_RAM_BASE + MM_RAM_GUARANTEED,
               "module RAM is the top of the guaranteed 32 KB");

/* ---- the C code's addresses are the map's ------------------------------------------------- */
_Static_assert(FLASH_START_ADDRESS == MM_FLASH_BASE && FLASH_TOTAL_SIZE == MM_FLASH_SIZE, "hardware.h: flash");
_Static_assert(FLASH_PAGESIZE == MM_FLASH_PAGE, "hardware.h: page size");
_Static_assert(SAVE_PROP_CONFIG_ADDR == MM_CAL_SLOT_BASE, "hardware.h: calibration slots");
_Static_assert(SAVE_PROP_CONFIG_SIZE == MM_CAL_SLOT_SIZE && SAVEAREA_MAX == MM_CAL_SLOT_COUNT, "hardware.h: slot size and count");
_Static_assert(DT_RESULTS_ADDR == MM_RESULTS_BASE && DT_RESULTS_SIZE == MM_RESULTS_SIZE, "hardware.h: saved results");
_Static_assert(SAVE_CONFIG_ADDR == MM_SETTINGS_BASE && SAVE_CONFIG_SIZE == MM_SETTINGS_SIZE, "hardware.h: settings");
_Static_assert(DT_MOD_BASE == MM_MODULE_RAM_BASE && DT_MOD_SIZE == MM_MODULE_RAM_SIZE, "dt_mod_api.h: module RAM");

/* ---- the map for the linker --------------------------------------------------------------- */
#define MM_STR_(x) #x
#define MM_STR(x)  MM_STR_(x)
#define MM_SYMBOL(name, value) __asm__(".global " #name "\n\t.equ " #name ", " MM_STR(value))

MM_SYMBOL(__mm_part_a_base,     MM_PART_A_BASE);
MM_SYMBOL(__mm_part_a_size,     MM_PART_A_SIZE);
MM_SYMBOL(__mm_stock_cal_base,  MM_STOCK_CAL_BASE);
MM_SYMBOL(__mm_stock_cal_size,  MM_STOCK_CAL_SIZE);
MM_SYMBOL(__mm_part_b_base,     MM_PART_B_BASE);
MM_SYMBOL(__mm_part_b_size,     MM_PART_B_SIZE);
MM_SYMBOL(__mm_storage_base,    MM_STORAGE_BASE);
MM_SYMBOL(__mm_storage_size,    MM_STORAGE_SIZE);
MM_SYMBOL(__mm_ram_base,        MM_RAM_BASE);
MM_SYMBOL(__mm_ram_size,        MM_RAM_SIZE);
MM_SYMBOL(__mm_ram_guaranteed,  MM_RAM_GUARANTEED);
MM_SYMBOL(__mm_fixed_ram_end,   MM_FIXED_RAM_END);
MM_SYMBOL(__mm_ccm_base,        MM_CCM_BASE);
MM_SYMBOL(__mm_ccm_size,        MM_CCM_SIZE);
