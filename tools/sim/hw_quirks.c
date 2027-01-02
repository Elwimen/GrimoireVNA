/* GrimoireVNA: the simulator's models of the H4 hardware behaviours that cause bugs (T035, constitution III). GPL v3 or later. */
// See hw_quirks.h. Everything here answers a HAL call of the real drivers (tools/sim/stub/hal.h,
// platform/hardware.h), as the H4's peripherals do.
#include <stdio.h>
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "buttons.h"
#include "touch.h"
#include "input_hw.h"
#include "hw_quirks.h"

hwq_faults_t hwq_faults;

//------------------------------------------------------------------------------
// Time
//------------------------------------------------------------------------------
static uint32_t now = 1000;
uint32_t hwq_now(void) { return now; }
systime_t chVTGetSystemTimeX(void) { return now; }
void chThdSleepMilliseconds(uint32_t ms) { hwq_advance(ms); }

//------------------------------------------------------------------------------
// What the user does: button presses and the finger, as spans of time
//------------------------------------------------------------------------------
#define PULSES 8
static struct { uint16_t mask; uint32_t t0, t1; } btn[PULSES];
static struct { int rx, ry; uint32_t t0, t1; bool on; } finger;

static uint16_t buttons_at(uint32_t t) {
  uint16_t m = 0;
  for (int i = 0; i < PULSES; i++) if (btn[i].mask && t >= btn[i].t0 && t < btn[i].t1) m |= btn[i].mask;
  return m;
}
static bool finger_at(uint32_t t) { return finger.on && t >= finger.t0 && t < finger.t1; }

void hwq_button(uint16_t mask, uint32_t after, uint32_t hold) {
  for (int i = 0; i < PULSES; i++)
    if (!btn[i].mask || btn[i].t1 <= now) { btn[i].mask = mask; btn[i].t0 = now + after; btn[i].t1 = now + after + hold; return; }
  printf("  FAIL hw_quirks: more than %d button presses at once\n", PULSES);
}

// The panel itself: the calibration that is true for it (the world's, taken at hwq_reset()). A
// firmware calibration that differs (wrong, or being made) does not move where a finger lands.
static int16_t panel_cal[4];

// The raw ADC readings whose touch_position() (ui/input_hw.c), with the panel's true calibration,
// is the pixel: the real function searched, so the model never disagrees with it
static void raw_for(int lx, int ly, int *rx, int *ry) {
  int16_t sx = last_touch_x, sy = last_touch_y, cal[4];
  memcpy(cal, config._touch_cal, sizeof cal);
  memcpy(config._touch_cal, panel_cal, sizeof cal);
  int x, y;
  *rx = *ry = 4095;
  for (int r = 4095; r >= 0; r--) { last_touch_x = (int16_t)r; last_touch_y = sy; touch_position(&x, &y); if (x == lx) { *rx = r; break; } }
  for (int r = 4095; r >= 0; r--) { last_touch_x = sx; last_touch_y = (int16_t)r; touch_position(&x, &y); if (y == ly) { *ry = r; break; } }
  last_touch_x = sx; last_touch_y = sy;
  memcpy(config._touch_cal, cal, sizeof cal);
}
void hwq_finger(int lx, int ly, uint32_t after, uint32_t hold) {
  raw_for(lx, ly, &finger.rx, &finger.ry);
  finger.t0 = now + after; finger.t1 = now + after + hold; finger.on = true;
}

bool hwq_busy(void) {
  for (int i = 0; i < PULSES; i++) if (btn[i].mask && btn[i].t1 > now) return true;
  return finger.on && finger.t1 > now;
}

//------------------------------------------------------------------------------
// GPIO: the jog's lines on port A (IDR); the touch panel's X and Y lines (GPIOA XP, YP; GPIOB XN,
// YN), whose levels hardware.h's palSetPad/palClearPad write through BSRR. A write takes effect
// when the model next looks (palSetPadMode, an ADC read), as all the drivers' sequences allow.
//------------------------------------------------------------------------------
GPIO_TypeDef hwq_gpioa, hwq_gpiob;
TIM_TypeDef hwq_tim3;
static uint8_t mode_a[16], mode_b[16];
static uint16_t ext_rising;                // EXTI lines enabled on the rising edge

static void apply_bsrr(GPIO_TypeDef *g) {
  uint32_t b = g->BSRR;
  g->ODR = (g->ODR | (b & 0xFFFF)) & ~(b >> 16);
  g->BSRR = 0;
}
static void apply_pins(void) { apply_bsrr(&hwq_gpioa); apply_bsrr(&hwq_gpiob); }
static int level(GPIO_TypeDef *g, int pad) { return (g->ODR >> pad) & 1; }

void palSetPadMode(GPIO_TypeDef *port, int pad, uint32_t mode) {
  apply_pins();
  (port == GPIOA ? mode_a : mode_b)[pad & 15] = (uint8_t)mode;
}

void extStart(void) {}
void ext_channel_enable(uint16_t channel, uint16_t mode) { if (mode & EXT_CH_MODE_RISING_EDGE) ext_rising |= 1u << channel; }
void initTimers(void) {}
void startTimer(TIM_TypeDef *timer, uint32_t period) { (void)timer; (void)period; }   // the watchdog samples each ms

//------------------------------------------------------------------------------
// The ADC on the touch panel, and its watchdog
//------------------------------------------------------------------------------
static bool armed;
void adc_start_analog_watchdog(void) { armed = true; }
void adc_stop_analog_watchdog(void) { armed = false; }
bool hwq_watchdog_armed(void) { return armed; }

uint16_t adc_single_read(uint32_t ch) {
  if (armed) hwq_faults.adc_while_armed++;     // the watchdog owns the ADC while it runs
  apply_pins();
  bool f = finger_at(now);
  if (ch == ADC_TOUCH_Y) {
    if (mode_a[GPIOA_YP] == PAL_MODE_OUTPUT_PUSHPULL) return level(GPIOA, GPIOA_YP) ? 4095 : 0;   // Y driven
    if (!f) return 0;                          // pulled down, or open
    return level(GPIOB, GPIOB_XN) ? 3500 : (uint16_t)finger.ry;   // X all high: a touch; X a gradient: the position
  }
  if (ch == ADC_TOUCH_X) return f && mode_a[GPIOA_YP] == PAL_MODE_OUTPUT_PUSHPULL ? (uint16_t)finger.rx : 0;
  return 0;
}

//------------------------------------------------------------------------------
// Running the hardware: at each ms, the jog's new presses interrupt (not its releases), and an
// armed watchdog samples the Y line (the touch timer, about 1 kHz) and interrupts on a touch
//------------------------------------------------------------------------------
static uint16_t pins_before;
void (*hwq_each_ms)(void);
void hwq_advance(uint32_t ms) {
  while (ms--) {
    now++;
    if (hwq_each_ms) hwq_each_ms();
    uint16_t pins = buttons_at(now), rising = pins & ~pins_before;
    pins_before = pins;
    hwq_gpioa.IDR = pins;
    for (int line = 1; line <= 3; line++)
      if ((rising & (1u << line)) && (ext_rising & (1u << line))) handle_button_interrupt((uint16_t)line);
    apply_pins();
    if (armed && finger_at(now) && level(GPIOB, GPIOB_XN) && mode_a[GPIOA_YP] != PAL_MODE_OUTPUT_PUSHPULL)
      handle_touch_interrupt();
  }
}

void hwq_reset(void) {
  static bool started;
  memcpy(panel_cal, config._touch_cal, sizeof panel_cal);   // the world's calibration is the panel's truth
  memset(btn, 0, sizeof btn);
  finger.on = false;
  hwq_advance(1);
  if (!started) { buttons_init(); touch_init(); started = true; }
  // The drivers as after a quiet while: nothing held, the touch released and the watchdog armed
  last_button = 0;
  touch_check();
  touch_start_watchdog();
  operation_requested = OP_NONE;
}

//------------------------------------------------------------------------------
// The shared SPI bus
//------------------------------------------------------------------------------
static int files_open;
void hwq_file_open(void) { files_open++; }
void hwq_file_close(void) { if (files_open) files_open--; }
void hwq_lcd_transfer(void) { if (files_open) hwq_faults.bus_clash++; }

//------------------------------------------------------------------------------
// The CCM: GFX_CCM puts the firmware's CCM buffers into the section sim_ccm (tools/sim/Makefile)
//------------------------------------------------------------------------------
extern char __start_sim_ccm[] __attribute__((weak)), __stop_sim_ccm[] __attribute__((weak));
size_t hwq_ccm_size(void) { return __start_sim_ccm ? (size_t)(__stop_sim_ccm - __start_sim_ccm) : 0; }
bool hwq_in_ccm(const void *p, size_t n) {
  const char *a = p, *b = a + n;
  return __start_sim_ccm && a < __stop_sim_ccm && b > __start_sim_ccm;
}
void hwq_dma(const void *p, size_t n, const char *what) {
  if (!hwq_in_ccm(p, n)) return;
  hwq_faults.dma_ccm++;
  printf("  (hw_quirks: %s hands a CCM buffer to DMA)\n", what);
}
