/* A DipStick module: everything runs where the firmware copies it, DT_MOD_BASE (dt_mod_api.h).
   The header comes first; code, constants and data follow; zeroed data last, which is not
   in the file (the firmware clears it). The whole of it must fit DT_MOD_SIZE. */
MEMORY
{
    mod (rwx) : ORIGIN = 0x20006800, LENGTH = 6K
}

SECTIONS
{
    .image : ALIGN(4)
    {
        KEEP(*(.dsm_hdr))
        *(.text .text.*)
        *(.rodata .rodata.*)
        *(.data .data.*)
        . = ALIGN(4);
        __dsm_load_end = .;
    } > mod

    .bss (NOLOAD) : ALIGN(4)
    {
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4);
        __dsm_mem_end = .;
    } > mod

    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.init_array*) *(.fini_array*) }
}
