/* GrimoireVNA: the placeholder screen while the new screens are built. GPL v3 or later. */
// The DipStick screens are retired; until the first GrimoireVNA screens (T047 on) this one screen
// shows what the unit is doing, drawn with the new framework (gfx, theme, text, fallback fonts).
#ifndef PLACEHOLDER_H
#define PLACEHOLDER_H

#include <stdbool.h>
#include <stdint.h>
#include "screens/registry.h"

void placeholder_init(void);                 // portrait, display list memory; draws on the next call
extern const screen_t screen_placeholder;     // the screen; draws only when something shown changed
void placeholder_landscape(bool on);         // around the stock landscape screens (touch calibration, DFU)

#endif
