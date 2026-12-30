/* Modified for GrimoireVNA: moved from ui.c (itself from DipStick ui.c, DT-2.0 test 7 + overlay-poc ae8c9b8): the input glue between the drivers and ui/input.c, in its own file so the simulator builds it as the unit does (T035). See CREDITS.md. */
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
 *
 * You should have received a copy of the GNU General Public License
 * along with GNU Radio; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 */

// See input_hw.h.
#include "nanovna.h"
#include "hal.h"
#include "buttons.h"
#include "touch.h"
#include "input.h"
#include "input_hw.h"
#include "measure.h"
#include "uiflags.h"
#include "screens/registry.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "screens/flyout.h"
#include "settings.h"

// Use size optimization (UI not need fast speed, better have smallest size)
#pragma GCC optimize ("Os")

// Buttons and touch: drivers/buttons.c, drivers/touch.c
uint8_t operation_requested = OP_NONE;

void touch_position(int *x, int *y) {
#ifdef __REMOTE_DESKTOP__
  if (touch_remote != REMOTE_NONE) {
    *x = last_touch_x;
    *y = last_touch_y;
    return;
  }
#endif
  int tx, ty;
  tx = (LCD_WIDTH - 1 - 2 * CALIBRATION_OFFSET)*(last_touch_x - config._touch_cal[0]) / (config._touch_cal[2] - config._touch_cal[0]) + CALIBRATION_OFFSET;
  if (tx<0) tx = 0; else if (tx>=LCD_WIDTH ) tx = LCD_WIDTH -1;
  ty = (LCD_HEIGHT- 1 - 2 * CALIBRATION_OFFSET)*(last_touch_y - config._touch_cal[1]) / (config._touch_cal[3] - config._touch_cal[1]) + CALIBRATION_OFFSET;
  if (ty<0) ty = 0; else if (ty>=LCD_HEIGHT) ty = LCD_HEIGHT-1;
#ifdef __FLIP_DISPLAY__
  if (VNA_MODE(VNA_MODE_FLIP_DISPLAY)) {
    tx = LCD_WIDTH - 1 - tx;
    ty = LCD_HEIGHT - 1 - ty;
  }
#endif
  *x = tx;
  *y = ty;
}

// Input (ui/input.c) on the unit's own hardware
_Static_assert(INPUT_OP_LEVER == OP_LEVER && INPUT_OP_TOUCH == OP_TOUCH, "input.h: request bits");
// Milliseconds that go on evenly: ST2MS() of the clock itself runs over every 43 seconds
uint32_t ui_now_ms(void) {
  static uint32_t ms;
  static systime_t at;
  uint32_t d = (chVTGetSystemTimeX() - at) / MS2ST(1);
  ms += d; at += d * MS2ST(1);
  return ms;
}
static void     hw_sleep_ms(uint32_t ms)    { chThdSleepMilliseconds(ms); }
static uint16_t hw_turn_held(void)          { uint16_t b = get_buttons(); return b & BUTTON_UP ? EVT_UP : b & BUTTON_DOWN ? EVT_DOWN : 0; }
// The buttons as they are now, a held push counted as released: a long push is BACK while it is
// still held, and its release raises no interrupt (buttons.c), so recording it held would hide the
// next push (found in Renode, T046)
static void     hw_buttons_settle(void)     { last_button = get_buttons() & ~BUTTON_PUSH; last_button_down_ticks = chVTGetSystemTimeX(); }
static int      hw_touch_check(void)        { return touch_check(); }
static uint8_t  hw_flags(void)              { return UI_FLAGS; }
static uint32_t hw_holds(int x, int y)      { return flyout_at(x, y) || modview_holds(x, y) ? settings.hold_time * 100u : 0; }
static const input_hw_t input_hw = {
  ui_now_ms, hw_sleep_ms, btn_check, btn_wait_release, hw_turn_held, hw_buttons_settle,
  hw_touch_check, touch_position, hw_flags, measure_fresh, hw_holds,
};

// The events go to the current screen (ui/screens/registry.c)
void ui_process(void) {
  input_poll(&input_hw, operation_requested, screen_event);
  touch_start_watchdog();                          // touch_check() disarmed it
  operation_requested = OP_NONE;
}

bool ui_hold_due(void) { return input_hold_due(&input_hw); }

void handle_button_interrupt(uint16_t channel) {
  (void)channel;
  operation_requested|= OP_LEVER;
  //cur_button = READ_PORT() & BUTTON_MASK;
}

//static systime_t t_time = 0;
// Triggered touch interrupt call
void handle_touch_interrupt(void) {
  operation_requested|= OP_TOUCH;
//  systime_t n_time = chVTGetSystemTimeX();
//  shell_printf("%d\r\n", n_time - t_time);
//  t_time = n_time;
}
