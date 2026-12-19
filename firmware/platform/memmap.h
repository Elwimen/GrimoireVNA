/*
 * GrimoireVNA - the NanoVNA-H4 memory map (research R3, contracts/storage-format.md).
 * Copyright (C) 2026 GrimoireVNA contributors. GPLv3 or later, see LICENSE.
 *
 * The one place the map is written down. platform/memmap.c checks the C code's own addresses
 * against it when it compiles and exports every value to the linker; platform/h4.ld checks its
 * memory regions against those values when it links. Changing a number here and nowhere else
 * fails the build, on one side or the other.
 *
 *   Flash, STM32F303CC, 256 KB in 2 KB pages
 *     0x08000000  part A      142 KB  start-up, code and most constants; written only by DFU
 *     0x08023800  stock cal    18 KB  the stock firmware's factory calibration: NEVER written,
 *                                     erased or covered by an image (FR-006)
 *     0x08028000  part B       22 KB  fonts and large tables, a build mark at each end
 *     0x0802D800  storage      74 KB  7 calibration slots of 10 KB, saved results 2 KB,
 *                                     settings 2 KB, ending at the end of flash
 *   RAM
 *     0x20000000  fixed RAM    26 KB  data, bss and stacks, up to the module RAM
 *     0x20006800  module RAM    6 KB  the module running; the top of the 32 KB every H4 has
 *     0x10000000  CCM           8 KB  CPU only, no DMA: the display list
 */
#ifndef MEMMAP_H
#define MEMMAP_H

#define MM_FLASH_BASE           0x08000000u
#define MM_FLASH_SIZE           0x00040000u     /* 256 KB */
#define MM_FLASH_PAGE           0x00000800u     /* erase unit */

#define MM_PART_A_BASE          0x08000000u
#define MM_PART_A_SIZE          0x00023800u     /* 142 KB */

#define MM_STOCK_CAL_BASE       0x08023800u
#define MM_STOCK_CAL_SIZE       0x00004800u     /* 18 KB, up to 0x08028000 in both stock layouts */

#define MM_PART_B_BASE          0x08028000u
#define MM_PART_B_SIZE          0x00005800u     /* 22 KB */

#define MM_STORAGE_BASE         0x0802D800u
#define MM_STORAGE_SIZE         0x00012800u     /* 74 KB */
#define MM_CAL_SLOT_BASE        0x0802D800u
#define MM_CAL_SLOT_SIZE        0x00002800u     /* 10 KB */
#define MM_CAL_SLOT_COUNT       7u
#define MM_RESULTS_BASE         0x0803F000u
#define MM_RESULTS_SIZE         0x00000800u     /* 2 KB */
#define MM_SETTINGS_BASE        0x0803F800u
#define MM_SETTINGS_SIZE        0x00000800u     /* 2 KB */

#define MM_RAM_BASE             0x20000000u
#define MM_RAM_SIZE             0x0000A000u     /* 40 KB on the chip */
#define MM_RAM_GUARANTEED       0x00008000u     /* 32 KB: what 128 KB-reporting H4s are tested for */
#define MM_FIXED_RAM_END        0x20006800u
#define MM_MODULE_RAM_BASE      0x20006800u
#define MM_MODULE_RAM_SIZE      0x00001800u     /* 6 KB */

#define MM_CCM_BASE             0x10000000u
#define MM_CCM_SIZE             0x00002000u     /* 8 KB */

#endif /* MEMMAP_H */
