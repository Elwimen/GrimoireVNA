/* GrimoireVNA: the input glue between the drivers and ui/input.c (T035), split from ui.c. GPL v3 or later. See CREDITS.md. */
// ui_process() runs input_poll() (ui/input.c) on the unit's jog and touch panel
// (drivers/buttons.c, drivers/touch.c) and hands the events to the current screen; the drivers'
// interrupts ask for it through operation_requested (nanovna.h). The simulator builds this file
// with the real drivers on modelled hardware (tools/sim/hw_quirks.c).
#ifndef INPUT_HW_H
#define INPUT_HW_H

#include <stdbool.h>

#define CALIBRATION_OFFSET 16             // the touch calibration marks' distance from the edges (ui.c)
void touch_position(int *x, int *y);     // the last touch in landscape panel pixels (touch calibration applied)
void ui_process(void);                   // main.c: what the interrupts asked for, to the current screen
uint32_t ui_now_ms(void);                // milliseconds since the start; asked for at least every 11 hours
bool ui_hold_due(void);                  // the sweep: a held jog's next repeat is due (input.h)

#endif
