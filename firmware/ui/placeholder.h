/* GrimoireVNA: the portrait panel and the display list memory the screens share. GPL v3 or later. */
// Named for the M0 placeholder screen that once lived here; that screen gave way to About (T074).
#ifndef PLACEHOLDER_H
#define PLACEHOLDER_H

#include <stdbool.h>
#include <stdint.h>

void placeholder_init(void);                 // portrait, display list memory
void placeholder_landscape(bool on);         // around the stock landscape screens (touch calibration, DFU)

#endif
