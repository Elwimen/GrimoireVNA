/* Modified for GrimoireVNA: moved from DipStick ui.c (DT-2.0 test 7 + overlay-poc ae8c9b8), the button part split into its own file (T020). See CREDITS.md. */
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
// The jog: push and the lever (up, down), on GPIOA. See buttons.c for how they behave.
#ifndef BUTTONS_H
#define BUTTONS_H

#include "ch.h"
#include "hal.h"

// Events from btn_check() and btn_wait_release()
#define NO_EVENT                    0
#define EVT_BUTTON_SINGLE_CLICK     0x01
#define EVT_BUTTON_DOUBLE_CLICK     0x02
#define EVT_BUTTON_DOWN_LONG        0x04
#define EVT_UP                      0x10
#define EVT_DOWN                    0x20
#define EVT_REPEAT                  0x40

#define BUTTON_DOWN_LONG_TICKS      MS2ST(500)   // 500ms
#define BUTTON_DOUBLE_TICKS         MS2ST(250)   // 250ms
#define BUTTON_REPEAT_TICKS         MS2ST( 30)   //  30ms
#define BUTTON_DEBOUNCE_TICKS       MS2ST( 20)   //  20ms

/* lever switch assignment */
#define BUTTON_DOWN                 (1<<GPIOA_LEVER1)
#define BUTTON_PUSH                 (1<<GPIOA_PUSH)
#define BUTTON_UP                   (1<<GPIOA_LEVER2)
#define READ_BUTTONS()              (palReadPort(GPIOA) & (BUTTON_DOWN | BUTTON_PUSH | BUTTON_UP))

// The buttons seen by the last btn_check() / btn_wait_release(). Set it to 0 to forget a
// press that was handled elsewhere (see buttons.c).
extern uint16_t  last_button;
extern systime_t last_button_down_ticks;

void     buttons_init(void);      // rising-edge interrupts on the three lines -> handle_button_interrupt()
uint16_t get_buttons(void);       // the buttons down now (lever swapped on a flipped screen)
uint16_t btn_check(void);         // the buttons newly pressed: EVT_BUTTON_SINGLE_CLICK, EVT_UP, EVT_DOWN
uint16_t btn_wait_release(void);  // wait for release, long press or lever repeat

void handle_button_interrupt(uint16_t channel);   // ui.c: asks ui_process() for OP_LEVER

#endif
