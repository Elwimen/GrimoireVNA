/*
    ChibiOS - Copyright (C) 2006..2016 Giovanni Di Sirio

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/*
 * STM32F303xC memory setup.
 */
MEMORY
{
    flash0  : org = 0x08000000, len = 142k   /* DipStick part A: ends where the stock firmware's calibration slot 0 begins */
    flash1  : org = 0x08028000, len = 54k    /* part B: above stock slot 0, up to the font area; part C is its second section */
    flash2  : org = 0x00000000, len = 0
    flash3  : org = 0x08035800, len = 40k    /* the font area: written by the firmware, never by an image */
    flash4  : org = 0x0803F800, len = 2k     /* the settings record */
    flash5  : org = 0x00000000, len = 0
    flash6  : org = 0x00000000, len = 0
    flash7  : org = 0x00000000, len = 0
    ram0    : org = 0x20000000, len = 40k
    ram1    : org = 0x00000000, len = 0
    ram2    : org = 0x00000000, len = 0
    ram3    : org = 0x00000000, len = 0
    ram4    : org = 0x10000000, len = 8k
    ram5    : org = 0x00000000, len = 0
    ram6    : org = 0x00000000, len = 0
    ram7    : org = 0x00000000, len = 0
}

/* For each data/text section two region are defined, a virtual region
   and a load region (_LMA suffix).*/

/* Flash region to be used for exception vectors.*/
/* DipStick: keep fixed RAM inside the 32 KB that H4s with a 128 KB-reporting
   chip (STM32F303CB) are guaranteed. The rest of the 40 KB is there on those
   chips too, but untested; raise this only on purpose. */
RAM_GUARANTEED = 32k;

REGION_ALIAS("VECTORS_FLASH", flash0);
REGION_ALIAS("VECTORS_FLASH_LMA", flash0);

/* Flash region to be used for constructors and destructors.*/
REGION_ALIAS("XTORS_FLASH", flash0);
REGION_ALIAS("XTORS_FLASH_LMA", flash0);

/* Flash region to be used for code text.*/
REGION_ALIAS("TEXT_FLASH", flash0);
REGION_ALIAS("TEXT_FLASH_LMA", flash0);

/* Flash region to be used for read only data.*/
REGION_ALIAS("RODATA_FLASH", flash0);
REGION_ALIAS("RODATA_FLASH_LMA", flash0);

/* Flash region to be used for various.*/
REGION_ALIAS("VARIOUS_FLASH", flash0);
REGION_ALIAS("VARIOUS_FLASH_LMA", flash0);

/* Flash region to be used for RAM(n) initialization data.*/
REGION_ALIAS("RAM_INIT_FLASH_LMA", flash0);

/* Flash region to be saved calibration data */

/* RAM region to be used for Main stack. This stack accommodates the processing
   of all exceptions and interrupts.*/
REGION_ALIAS("MAIN_STACK_RAM", ram0);

/* RAM region to be used for the process stack. This is the stack used by
   the main() function.*/
REGION_ALIAS("PROCESS_STACK_RAM", ram0);

/* RAM region to be used for data segment.*/
REGION_ALIAS("DATA_RAM", ram0);
REGION_ALIAS("DATA_RAM_LMA", flash0);

/* RAM region to be used for BSS segment.*/
REGION_ALIAS("BSS_RAM", ram0);

/* RAM region to be used for the default heap.*/
REGION_ALIAS("HEAP_RAM", ram0);
/* ChibiOS's heap (unused: CH_CFG_USE_MEMCORE FALSE) ends below the module RAM, where part C's overlay is (T136) */
__heap_reserve__ = ORIGIN(ram0) + LENGTH(ram0) - 0x20006800;   /* rules_data.ld: the heap stops below it */

/* DipStick 2.0: the firmware is in two parts.

     0x08000000  part A (flash0, 142 KB)  start-up, code and most constant data
     0x08023800  18 KB, NEVER WRITTEN     the stock firmware's calibration slot 0, the factory
                                          calibration: at 0x08023800 on NanoVNA-D and nanovna.com
                                          1.2.50, at 0x08024000 on nanovna.com 1.2.27
     0x08028000  part B (flash1, 54 KB)   constant data only: the fallback fonts
                                          (ui/fonts/fallback.c, research R18)
                                          and texts; straight after it part C, the
                                          built-in modules
     0x08035800  the font area (flash3)   written by the firmware from a font file, never by an image
     0x0803F800  settings (flash4, 2 KB)  the GVC1 settings record

   The layout and the linker rule below are KJ5HST's (issue #147), tried on his H4.

   Part B starts and ends with a mark that carries this build's number (ui.c). Part A checks
   both before anything is drawn from it, so a part B that is missing, cut short or from another
   build is reported on the screen and never used. The end mark is the last thing written.

   A raw .bin of both parts would run from 0x08000000 to the end of part B, with zeros over
   the stock slot in between: flashing that erases the factory calibration. So the build makes
   a .hex and a DfuSe .dfu, which hold the two parts only, and its .bin is part A alone.

   This rule has to come before rules.ld, or the generic .rodata rule takes the fonts first. */
SECTIONS
{
    .partb : ALIGN(4)
    {
        __partb_start = .;
        KEEP(*(.partb_head))
        *fallback.o(.rodata .rodata.*)
        *icons.o(.rodata .rodata.*)
        *text_table.o(.rodata .rodata.*)         /* the English texts (part A was full, 2026-12-21) */
        */bands.o(.rodata .rodata.*)             /* the band plans, and the trace names: used only by screens and commands, */
        */plot.o(.rodata .rodata.*)              /* after partb_check() (part A was full again, 2026-12-23) */
        /* Whole screens (part A was full, 2026-12-25): only the sweep thread runs them, and it calls
           partb_check() before anything else, which does not come back without this part */
        *cable_screen.o(.text .text.* .rodata .rodata.*)
        *datetime.o(.text .text.* .rodata .rodata.*)
        *touchcal.o(.text .text.* .rodata .rodata.*)
        *receiver.o(.text .text.* .rodata .rodata.*)
        *textpad.o(.text .text.* .rodata .rodata.*)
        . = ALIGN(4);
        KEEP(*(.partb_tail))
        __partb_end = .;
    } > flash1
}

/* Part C (T136): the built-in modules (firmware/modules/builtin.c). Each one's code and constants
   go here; its data and zeroed data go in an overlay at the module RAM (GV_MOD_BASE), all the
   built-in modules on the same addresses, as only one runs at a time, with their images in part C
   after the code. modrun.c copies a module's image to the module RAM before its init. Part C starts
   and ends with a mark of this build (builtin.c), the end mark after the images. A new built-in
   module adds its object to .gv_partc and an overlay section .gvb_<name>.

   These rules come before rules.ld too, or the generic rules take the modules' sections first. */
SECTIONS
{
    .gv_partc : ALIGN(8)
    {
        __gv_partc_start = .;
        KEEP(*(.gv_partc_head))
        *dips.o(.text .text.* .rodata .rodata.*)
        *lossgain.o(.text .text.* .rodata .rodata.*)
        *filtercheck.o(.text .text.* .rodata .rodata.*)
        *chokecheck.o(.text .text.* .rodata .rodata.*)
        *coaxtest.o(.text .text.* .rodata .rodata.*)
        *rlc.o(.text .text.* .rodata .rodata.*)
        *port2.o(.text .text.* .rodata .rodata.*)     /* the PORT 2 analysis, used only by the modules */
        *(.partc_text.*)                                /* the menu a held key opens (ui/screens/flyout.h) */
        *circuit.o(.text .text.* .rodata .rodata.*)   /* the circuit a module's view shows */
        . = ALIGN(4);
    } > flash1
    OVERLAY 0x20006800 : NOCROSSREFS AT (LOADADDR(.gv_partc) + SIZEOF(.gv_partc))
    {
        .gvb_dips { *dips.o(.data .data.* .bss .bss.* COMMON) . = ALIGN(4); }
        .gvb_lossgain { *lossgain.o(.data .data.* .bss .bss.* COMMON) . = ALIGN(4); }
        .gvb_filtercheck { *filtercheck.o(.data .data.* .bss .bss.* COMMON) . = ALIGN(4); }
        .gvb_chokecheck { *chokecheck.o(.data .data.* .bss .bss.* COMMON) . = ALIGN(4); }
        .gvb_coaxtest { *coaxtest.o(.data .data.* .bss .bss.* COMMON) . = ALIGN(4); }
        .gvb_rlc { *rlc.o(.data .data.* .bss .bss.* COMMON) . = ALIGN(4); }
    }
    .gv_partc_end __load_stop_gvb_rlc : ALIGN(4)
    {
        KEEP(*(.gv_partc_tail))
        __gv_partc_end = .;
    } > flash1
}

/* Generic rules inclusion.*/
INCLUDE rules.ld

/* GrimoireVNA memory map (platform/memmap.h). platform/memmap.c exports it as the __mm_* symbols;
   every region and limit below is checked against them, so this script and the C code cannot drift
   apart (constitution II). */

ASSERT(ORIGIN(flash0) == __mm_part_a_base && LENGTH(flash0) == __mm_part_a_size,
       "GrimoireVNA: flash0 is not part A of memmap.h")
ASSERT(ORIGIN(flash1) == __mm_part_b_base && LENGTH(flash1) == __mm_part_b_size,
       "GrimoireVNA: flash1 is not part B of memmap.h")
ASSERT(ORIGIN(flash3) == __mm_fonts_base && LENGTH(flash3) == __mm_fonts_size,
       "GrimoireVNA: flash3 is not the font area of memmap.h")
ASSERT(ORIGIN(flash4) == __mm_settings_base && LENGTH(flash4) == __mm_settings_size,
       "GrimoireVNA: flash4 is not the settings of memmap.h")
ASSERT(ORIGIN(ram0) == __mm_ram_base && LENGTH(ram0) == __mm_ram_size,
       "GrimoireVNA: ram0 is not the RAM of memmap.h")
ASSERT(ORIGIN(ram4) == __mm_ccm_base && LENGTH(ram4) == __mm_ccm_size,
       "GrimoireVNA: ram4 is not the CCM of memmap.h")
/* The CCM's last word asks for update mode across a reset (board.c boardDFUEnter) */
ASSERT(__ram4_free__ <= __mm_ccm_base + __mm_ccm_size - 4,
       "GrimoireVNA: the CCM's last word is taken")
ASSERT(RAM_GUARANTEED == __mm_ram_guaranteed,
       "GrimoireVNA: RAM_GUARANTEED is not the guaranteed RAM of memmap.h")

/* Part A must end before the stock calibration (0x08023800). dfu-util and CubeProgrammer erase
   every page an image touches, so a longer part A erases a factory calibration before it can be
   imported. .data is the last thing part A holds. */
ASSERT(LOADADDR(.data) + SIZEOF(.data) <= __mm_stock_cal_base,
       "GrimoireVNA: part A runs into the stock calibration (0x08023800)")

/* Part B starts above the stock calibration; part C follows it (at most 8 bytes to align) */
ASSERT(__partb_start == __mm_part_b_base && __gv_partc_start >= __partb_end && __gv_partc_start - __partb_end < 8,
       "GrimoireVNA: part B does not start above the stock calibration, or part C does not follow it")
ASSERT(__heap_end__ == __mm_fixed_ram_end,
       "GrimoireVNA: the heap does not end at the module RAM of memmap.h")
/* Both end below the font area, and each built-in module's data within the module RAM */
ASSERT(__gv_partc_end <= __mm_part_b_base + __mm_part_b_size,
       "GrimoireVNA: parts B and C do not fit between the stock calibration and the font area")
ASSERT(__load_stop_gvb_dips - __load_start_gvb_dips <= 0x1800,
       "GrimoireVNA: a built-in module's data is over the 6 KB module RAM (dips)")
ASSERT(__load_stop_gvb_lossgain - __load_start_gvb_lossgain <= 0x1800,
       "GrimoireVNA: a built-in module's data is over the 6 KB module RAM (lossgain)")
ASSERT(__load_stop_gvb_filtercheck - __load_start_gvb_filtercheck <= 0x1800,
       "GrimoireVNA: a built-in module's data is over the 6 KB module RAM (filtercheck)")
ASSERT(__load_stop_gvb_chokecheck - __load_start_gvb_chokecheck <= 0x1800,
       "GrimoireVNA: a built-in module's data is over the 6 KB module RAM (chokecheck)")
ASSERT(__load_stop_gvb_coaxtest - __load_start_gvb_coaxtest <= 0x1800,
       "GrimoireVNA: a built-in module's data is over the 6 KB module RAM (coaxtest)")
ASSERT(__load_stop_gvb_rlc - __load_start_gvb_rlc <= 0x1800,
       "GrimoireVNA: a built-in module's data is over the 6 KB module RAM (rlc)")
ASSERT(__partb_end - __partb_start >= 16,
       "GrimoireVNA: part B has lost its marks (.partb_head, .partb_tail in ui.c)")

/* Fixed RAM (data, bss, stacks) ends below the module RAM, inside the 32 KB every H4 has */
ASSERT(__heap_base__ <= __mm_fixed_ram_end,
       "GrimoireVNA: fixed RAM runs into the module RAM (0x20006800)")
ASSERT(__heap_base__ - __mm_ram_base <= __mm_ram_guaranteed,
       "GrimoireVNA: fixed RAM is over the guaranteed 32 KB")
