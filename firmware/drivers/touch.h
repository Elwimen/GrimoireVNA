/* Modified for GrimoireVNA: moved from DipStick ui.c (DT-2.0 test 7 + overlay-poc ae8c9b8), the touch part split into its own file (T020). See CREDITS.md. */
/*
 * Copyright (c) 2019-2023, Dmitry (DiSlord) dislordlive@gmail.com
 * Based on TAKAHASHI Tomohiro (TTRFTECH) edy555@gmail.com
 * All rights reserved.
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3, or (at your option)
 * any later version.
 *
 * The software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */
// The resistive touch panel, read with the ADC. See touch.c for how it behaves.
#ifndef TOUCH_H
#define TOUCH_H

#include <stdint.h>

// Events from touch_check()
#define EVT_TOUCH_NONE              0
#define EVT_TOUCH_DOWN              1
#define EVT_TOUCH_PRESSED           2
#define EVT_TOUCH_RELEASED          3

// Raw ADC position of the last touch (touch_position() in ui/input_hw.c turns it into pixels)
extern int16_t last_touch_x;
extern int16_t last_touch_y;
#ifdef __REMOTE_DESKTOP__
extern uint8_t touch_remote;      // REMOTE_*: a touch sent from the PC, in pixels
#endif

void touch_init(void);            // TIM3 paces the ADC watchdog; arms it
int  touch_check(void);           // disarms the watchdog, reads the panel: EVT_TOUCH_*
void touch_start_watchdog(void);  // re-arm the touch interrupt after touch_check()
void touch_stop_watchdog(void);
void touch_wait_release(void);

#endif
