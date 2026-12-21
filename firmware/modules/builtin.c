/* GrimoireVNA: the built-in modules (T136). GPL v3 or later. */
// modrun.h: the modules built into the image. None yet on the unit: they come with part C (T136),
// each with its code in flash and its data in the module RAM. The simulator has its own table
// (tools/sim/sim_modules.c), of the modules built for the PC.
#include "modrun.h"

const modrun_builtin_t modrun_builtins[1];
const uint8_t modrun_builtin_n = 0;
