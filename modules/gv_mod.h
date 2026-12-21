/* GrimoireVNA: for writing a module (T100), from DipStick's overlay-poc modules/dt_mod.h (ae8c9b8). GPL v3 or later. See CREDITS.md. */
// Include this, fill in GV_MODULE_HEADER, build with modules/Makefile (a card file, build/<NAME>.GVM).
// The same source builds for the PC (GV_MOD_HOST): the simulator compiles it in and runs it through
// the firmware's own module code (firmware/modules/modrun.c); and into the firmware (GV_MOD_BUILTIN),
// its code in part C and its data in the module RAM (modules/README.md says which are built in).
#ifndef GV_MOD_H
#define GV_MOD_H

#include <stddef.h>
#include "grimoire_module.h"

#if defined(GV_MOD_HOST) || defined(GV_MOD_BUILTIN)
// The simulator, and a module built into the firmware (part C, T136): the header without addresses,
// and var_init(), the entry point beside it (firmware/modules/builtin.c lists them)
#define GV_MODULE_HEADER(var, name, info, id, version, init_fn) \
  const gv_hdr_t var = { GV_MOD_MAGIC, GV_MOD_API, sizeof(gv_hdr_t), GV_MOD_BASE, 0, 0, 0, 0, name, info, id, version, 0 }; \
  const gv_mod_t *var##_init(const gv_api_t *a) { return init_fn(a); }
#else
extern char __gvm_load_end[], __gvm_mem_end[];   // modules/mod.ld
// First in the file (section .gvm_hdr): the firmware checks it before it runs anything
#define GV_MODULE_HEADER(var, name, info, id, version, init_fn) \
  __attribute__((section(".gvm_hdr"), used)) const gv_hdr_t var = { \
    GV_MOD_MAGIC, GV_MOD_API, sizeof(gv_hdr_t), GV_MOD_BASE, \
    (uint32_t)__gvm_load_end - GV_MOD_BASE, (uint32_t)__gvm_mem_end - GV_MOD_BASE, \
    0, (uint32_t)init_fn, name, info, id, version, 0 }
#endif

#define GV_OHM "\xCE\xA9"                         // the ohm sign (UTF-8), in every GrimoireVNA font

#endif
