/* GrimoireVNA: entering update mode (DFU), from Settings and from `reset dfu` (T050). GPL v3 or later. */
// constitution VII: recovery is always possible. This only jumps into the STM32's own ROM DFU
// bootloader (platform/board.c boardDFUEnter), as holding the jog at power-on does; it never writes
// the option bytes and never disables the bootloader. The unit stays in update mode until it is
// switched off and on, or a flashing tool asks it to leave.
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "touch.h"
#include "dfu.h"

void dfu_enter(void) {
  touch_stop_watchdog();                    // no touch interrupt into the bootloader
  dfu_notice();                             // the screen says what the unit is doing (ui/screens/screens.c)
  boardDFUEnter();
}
