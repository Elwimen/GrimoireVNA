/* GrimoireVNA: the built-in modules, in part C (T136). GPL v3 or later. */
// contracts/module-api.md "Built-in modules", research R16. A module of modules/ listed in
// modules/README.md as built in is compiled into the firmware (GV_MOD_BUILTIN: its header without
// addresses, its entry point var_init). The linker script puts its code and constants in part C
// and its data and zeroed data in an overlay at the module RAM, whose image also sits in part C:
// modrun.c copies that image to the module RAM before init, so every built-in module has the whole
// module RAM to itself, as a card module has. Part C starts and ends with a mark of this build,
// as part B does; when they do not check (part C missing, cut short or another build's), no
// built-in module is offered, and card modules still are. The help pages are in part C too
// (ui/text_help.c): help.c asks partc_ok() before it reads one.
#include <stdint.h>
#include "modrun.h"

#define GV_PARTC_MAGIC 0x43505647u          // "GVPC"
typedef struct { uint32_t magic, build; } gv_partc_mark_t;
__attribute__((section(".gv_partc_head"), used)) static const gv_partc_mark_t partc_head = { GV_PARTC_MAGIC, DT_BUILD_ID };
__attribute__((section(".gv_partc_tail"), used)) static const gv_partc_mark_t partc_tail = { ~GV_PARTC_MAGIC, DT_BUILD_ID };

// Each built-in module: its header and entry point, and its data image's place (the linker's
// __load_start_/__load_stop_ symbols of its overlay section, h4.ld)
#define BUILTIN(obj, var) \
  extern const gv_hdr_t var##_header; \
  const gv_mod_t *var##_header_init(const gv_api_t *a); \
  extern const uint8_t __load_start_gvb_##obj[], __load_stop_gvb_##obj[];
BUILTIN(dips, dips)
BUILTIN(lossgain, lossgain)
BUILTIN(filtercheck, filter)
BUILTIN(chokecheck, choke)
BUILTIN(coaxtest, coax)
#define ENTRY(obj, var) { &var##_header, var##_header_init, __load_start_gvb_##obj, __load_stop_gvb_##obj }

// In the module list's order; the PORT 2 tools and Coax Test also have their own menu tiles
const modrun_builtin_t modrun_builtins[] = {
  ENTRY(dips, dips), ENTRY(coaxtest, coax), ENTRY(lossgain, lossgain), ENTRY(filtercheck, filter), ENTRY(chokecheck, choke),
};
#define BUILTINS (int)(sizeof modrun_builtins / sizeof modrun_builtins[0])

bool partc_ok(void) {
  extern const uint8_t __gv_partc_start[], __gv_partc_end[];       // from the linker script
  const gv_partc_mark_t *head = (const gv_partc_mark_t *)(uintptr_t)__gv_partc_start;
  const gv_partc_mark_t *tail = (const gv_partc_mark_t *)((uintptr_t)__gv_partc_end - sizeof *tail);
  return head->magic == GV_PARTC_MAGIC && head->build == DT_BUILD_ID && tail->magic == ~GV_PARTC_MAGIC && tail->build == DT_BUILD_ID;
}

int modrun_builtin_count(void) { return partc_ok() ? BUILTINS : 0; }
