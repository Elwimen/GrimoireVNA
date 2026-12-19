/* Modified for GrimoireVNA: moved from DipStick tools/sim/stub/hal.h (ae8c9b8); include paths flattened; with SIM_HW, what drivers/buttons.c and touch.c reach of the hardware, modelled by tools/sim/hw_quirks.c (T035). See CREDITS.md. */
#pragma once
#ifdef SIM_HW
#include <stdint.h>
#include <stdbool.h>
#include "board.h"                 // the H4's pins (GPIOA_PUSH, GPIOA_YP, GPIOB_XN, ...)
#ifndef TRUE
#define TRUE  1
#define FALSE 0
#endif
// The ports and the touch timer: register blocks the model keeps (platform/hardware.h reads and
// writes them with its pal macros: IDR, BSRR; palSetPadMode is the model's)
extern GPIO_TypeDef hwq_gpioa, hwq_gpiob;
extern TIM_TypeDef hwq_tim3;
#define GPIOA (&hwq_gpioa)
#define GPIOB (&hwq_gpiob)
#define TIM3  (&hwq_tim3)
#define PAL_MODE_INPUT           0
#define PAL_MODE_INPUT_PULLDOWN  1
#define PAL_MODE_INPUT_ANALOG    2
#define PAL_MODE_OUTPUT_PUSHPULL 3
// The clock: ticks are milliseconds; a sleep lets the modelled hardware run
systime_t chVTGetSystemTimeX(void);
void chThdSleepMilliseconds(uint32_t ms);
#define ST2MS(t) (t)
#endif
