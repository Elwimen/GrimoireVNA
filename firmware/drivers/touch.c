/* Modified for GrimoireVNA: moved from DipStick ui.c (DT-2.0 test 7 + overlay-poc ae8c9b8), the touch part split into its own file (T020); the unused ChibiOS GPT driver branch removed. See CREDITS.md. */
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
//
// Software touch: the resistive panel's X and Y lines are driven from GPIO and read with the ADC
// (ADC_TOUCH_X, ADC_TOUCH_Y). While nobody touches the panel, X is driven high and Y is pulled
// down (touch_prepare_sense()); TIM3 triggers an ADC conversion of Y, and the ADC analog
// watchdog (platform/adc_v3.c) interrupts when Y rises above the threshold: a touch.
// The interrupt calls handle_touch_interrupt(), which asks ui_process() for OP_TOUCH.
//
// QUIRK: reading the panel disarms the touch interrupt. touch_check() stops the watchdog, since
// measuring X and Y drives the lines differently and uses the ADC itself, and does not start it
// again. ui_process() re-arms it with touch_start_watchdog() after each round of input. Code
// that calls touch_check() and does not return to ui_process() (a loop of its own, a screen that
// runs inside the input handling) must call touch_start_watchdog() itself, or no later touch
// raises an interrupt.
//
// [Inference, from the code; not measured on a unit] TIM3 is set up by initTimers()
// (platform/hardware.c) with PSC = STM32_TIMCLK1 / 1000 - 1, which does not fit the 16-bit
// prescaler, so the touch is sampled faster than the "10 ms" below says (about 1.1 kHz). This
// is inherited from NanoVNA-D and left as it is.
//
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "touch.h"

static uint8_t touch_status_flag = 0;
#define TOUCH_INTERRUPT_ENABLED     1
static uint8_t last_touch_status = EVT_TOUCH_NONE;
int16_t last_touch_x;
int16_t last_touch_y;

static int touch_measure_y(void) {
  // drive low to high on X line (At this state after touch_prepare_sense)
//  palSetPadMode(GPIOB, GPIOB_XN, PAL_MODE_OUTPUT_PUSHPULL); //
//  palSetPadMode(GPIOA, GPIOA_XP, PAL_MODE_OUTPUT_PUSHPULL); //
  // drive low to high on X line (coordinates from top to bottom)
  palClearPad(GPIOB, GPIOB_XN);
//  palSetPad(GPIOA, GPIOA_XP);

  // open Y line (At this state after touch_prepare_sense)
//  palSetPadMode(GPIOB, GPIOB_YN, PAL_MODE_INPUT);        // Hi-z mode
  palSetPadMode(GPIOA, GPIOA_YP, PAL_MODE_INPUT_ANALOG);   // <- ADC_TOUCH_Y channel

//  chThdSleepMilliseconds(3);
  return adc_single_read(ADC_TOUCH_Y);
}

static int touch_measure_x(void) {
  // drive high to low on Y line (coordinates from left to right)
  palSetPad(GPIOB, GPIOB_YN);
  palClearPad(GPIOA, GPIOA_YP);
  // Set Y line as output
  palSetPadMode(GPIOB, GPIOB_YN, PAL_MODE_OUTPUT_PUSHPULL);
  palSetPadMode(GPIOA, GPIOA_YP, PAL_MODE_OUTPUT_PUSHPULL);
  // Set X line as input
  palSetPadMode(GPIOB, GPIOB_XN, PAL_MODE_INPUT);        // Hi-z mode
  palSetPadMode(GPIOA, GPIOA_XP, PAL_MODE_INPUT_ANALOG); // <- ADC_TOUCH_X channel
//  chThdSleepMilliseconds(3);
  return adc_single_read(ADC_TOUCH_X);
}
// Manually measure touch event
static inline int
touch_status(void)
{
  return adc_single_read(ADC_TOUCH_Y) > TOUCH_THRESHOLD;
}

static void touch_prepare_sense(void) {
  // Set Y line as input
  palSetPadMode(GPIOB, GPIOB_YN, PAL_MODE_INPUT);          // Hi-z mode
  palSetPadMode(GPIOA, GPIOA_YP, PAL_MODE_INPUT_PULLDOWN); // Use pull
  // drive high on X line (for touch sense on Y)
  palSetPad(GPIOB, GPIOB_XN);
  palSetPad(GPIOA, GPIOA_XP);
  // force high X line
  palSetPadMode(GPIOB, GPIOB_XN, PAL_MODE_OUTPUT_PUSHPULL);
  palSetPadMode(GPIOA, GPIOA_XP, PAL_MODE_OUTPUT_PUSHPULL);
//  chThdSleepMilliseconds(10); // Wait 10ms for denounce touch
}

#ifdef __REMOTE_DESKTOP__
uint8_t touch_remote = REMOTE_NONE;
static systime_t remote_at;
#define REMOTE_LIMIT  MS2ST(10000)   // a PC program gone without its `release` does not hold the screen for ever
void remote_touch_set(uint16_t state, int16_t x, int16_t y) {
  touch_remote = state;
  remote_at = chVTGetSystemTimeX();
  if (x!=-1) last_touch_x = x;
  if (y!=-1) last_touch_y = y;
  handle_touch_interrupt();
}
#endif

void touch_start_watchdog(void) {
  if (touch_status_flag&TOUCH_INTERRUPT_ENABLED) return;
  touch_status_flag^=TOUCH_INTERRUPT_ENABLED;
  adc_start_analog_watchdog();        // (a remote press stays: input.c looks at it from pass to pass, as at a finger)
}

void touch_stop_watchdog(void) {
  if (!(touch_status_flag&TOUCH_INTERRUPT_ENABLED)) return;
  touch_status_flag^=TOUCH_INTERRUPT_ENABLED;
  adc_stop_analog_watchdog();
}

// Touch panel timer check (check press frequency 20Hz)
static void init_Timers(void) {
  initTimers();
  startTimer(TIM3, 10);               // Start timer 10ms period (use 1kHz clock)
}

//
// Touch init function init timer 3 trigger adc for check touch interrupt, and run measure
//
void touch_init(void) {
  // Prepare pin for measure touch event
  touch_prepare_sense();
  // Start touch interrupt, used timer_3 ADC check threshold:
  init_Timers();
  touch_start_watchdog();             // Start ADC watchdog (measure by timer 3 interval and trigger interrupt if touch pressed)
}

// Main software touch function, should:
// set last_touch_x and last_touch_x
// return touch status
int touch_check(void) {
  touch_stop_watchdog();

  int stat = touch_status();
  if (stat) {
    int y = touch_measure_y();
    int x = touch_measure_x();
    touch_prepare_sense();
    if (touch_status())
    {
      last_touch_x = x;
      last_touch_y = y;
    }
#ifdef __REMOTE_DESKTOP__
    touch_remote = REMOTE_NONE;
  } else {
    stat = touch_remote == REMOTE_PRESS && chVTGetSystemTimeX() - remote_at <= REMOTE_LIMIT;
    if (!stat) touch_remote = REMOTE_NONE;   // released: the next finger is one on the panel again
#endif
  }

  if (stat != last_touch_status) {
    last_touch_status = stat;
    return stat ? EVT_TOUCH_PRESSED : EVT_TOUCH_RELEASED;
  }
  return stat ? EVT_TOUCH_DOWN : EVT_TOUCH_NONE;
}

void touch_wait_release(void) {
  while (touch_check() != EVT_TOUCH_RELEASED)
    ;
}
