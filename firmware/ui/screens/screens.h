/* GrimoireVNA: the screens (T047 on). GPL v3 or later. */
// Every screen the firmware has, as the registry knows them (ui/screens/registry.h), and what
// the screens share. The simulator's coverage walk lists each one with its functions
// (tools/sim/scenarios/coverage.c).
#ifndef SCREENS_H
#define SCREENS_H

#include <stdint.h>
#include "registry.h"

extern const screen_t screen_menu;           // menu.c: the main menu (minimal for M0, T047)
extern const screen_t screen_readout;        // m0_readout.c: SWR, R and X at one frequency (M0 only)
extern const screen_t screen_placeholder;    // ../placeholder.c: About for now (version, sweep, calibration)

// The battery for the status bar, rounded so its last digit does not redraw the screen (mV, or <= 0)
int screens_vbat(void);
// gfx_render()'s flush to the LCD: the band is spi_buffer, which lcd_bulk sends
void screens_flush(int y, int h, const uint16_t *buf);

#endif
