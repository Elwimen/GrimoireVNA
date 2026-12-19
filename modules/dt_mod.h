/* Modified for GrimoireVNA: moved from DipStick modules/dt_mod.h (ae8c9b8); include paths flattened. See CREDITS.md. */
/*
 * For writing a DipStick module: include this, fill in DT_MOD_HEADER, build with modules/Makefile.
 * The same source also builds for the PC simulator (DT_MOD_HOST), which runs it through the
 * firmware's own module code (vna_modules/dt_mods.c).
 * GPL v3 or later, same as NanoVNA-D.
 */
#pragma once
#include <stddef.h>
#include "dt_mod_api.h"

#ifdef DT_MOD_HOST
#define DT_MOD_HEADER(var, name, info, init) \
  const dt_mod_hdr_t var = { DT_MOD_MAGIC, DT_MOD_API, sizeof(dt_mod_hdr_t), 0, 0, 0, 0, init, name, info }
#else
extern char __dsm_load_end[], __dsm_mem_end[];   // modules/mod.ld
// First in the file (section .dsm_hdr): the firmware checks it before it runs anything
#define DT_MOD_HEADER(var, name, info, init) \
  __attribute__((section(".dsm_hdr"), used)) const dt_mod_hdr_t var = { \
    DT_MOD_MAGIC, DT_MOD_API, sizeof(dt_mod_hdr_t), DT_MOD_BASE, \
    (uint32_t)__dsm_load_end - DT_MOD_BASE, (uint32_t)__dsm_mem_end - DT_MOD_BASE, \
    0, init, name, info }
#endif

#define DT_MOD_OHM "\x7f"                       // the Ω glyph in the DipStick fonts
