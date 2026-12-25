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
 *     0x08028000  part B       54 KB  written only by DFU, in two sections one after the other, each
 *                                     with a build mark at each end: first the fonts, icons,
 *                                     English texts and some screens (without them the unit goes to update mode), then
 *                                     "part C", the built-in modules (research R16;
 *                                     without them the unit runs, with the card's modules only)
 *     0x08035800  font area    40 KB  the installed fonts (research R18), written by the firmware
 *     0x0803F800  settings      2 KB  the GVC1 settings record, ending at the end of flash
 *   (DipStick DT-2.0 kept 7 calibration slots and a saved-results page from 0x0802D800;
 *   calibrations are files on the SD card now, T043.)
 *   RAM
 *     0x20000000  fixed RAM    26 KB  data, bss and stacks, up to the module RAM
 *     0x20006800  module RAM    6 KB  the module running; the top of the 32 KB every H4 has
 *     0x20008000  high RAM      8 KB  a big card module's, only after the test at start (chip.h); nothing else's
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
#define MM_PART_B_SIZE          0x0000D800u     /* 54 KB */

#define MM_FONTS_BASE           0x08035800u
#define MM_FONTS_SIZE           0x0000A000u     /* 40 KB */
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
