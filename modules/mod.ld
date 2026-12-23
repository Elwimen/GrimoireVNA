/* GrimoireVNA: how a card module is linked (T100), from DipStick's overlay-poc modules/mod.ld.
   Everything runs where the firmware copies it, GV_MOD_BASE (grimoire_module.h). The header comes
   first; code, constants and data follow; zeroed data last, which is not in the file (the firmware
   clears it). The whole of it must fit GV_MOD_SIZE_MAX;
   over GV_MOD_SIZE it runs only on units with 40 KB of RAM. GPL v3 or later. */
MEMORY
{
    mod (rwx) : ORIGIN = 0x20006800, LENGTH = 14K
}

SECTIONS
{
    .image : ALIGN(4)
    {
        KEEP(*(.gvm_hdr))
        *(.text .text.*)
        *(.rodata .rodata.*)
        *(.data .data.*)
        . = ALIGN(4);
        __gvm_load_end = .;
    } > mod

    .bss (NOLOAD) : ALIGN(4)
    {
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4);
        __gvm_mem_end = .;
    } > mod

    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.init_array*) *(.fini_array*) }
}
