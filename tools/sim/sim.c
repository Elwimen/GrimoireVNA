/* GrimoireVNA: the PC simulator's harness (T034), from DipStick's tools/sim/dt_sim.c (DT-2.0 test 7 + overlay-poc ae8c9b8): stand-ins, LCD capture, scripted jog and touch, golden hashes. GPL v3 or later. See CREDITS.md. */
// See sim.h.
//
//   sim --check golden.txt     run every scenario, compare the screens (prints ALL PASSED)
//   sim --update golden.txt    rewrite golden.txt (only when a screen is meant to change)
//   sim                        run every scenario; pictures in out/ (PPM)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "input.h"
#include "uiflags.h"
#include "buttons_events.h"
#include "touch.h"
#include "measure.h"
#include "screens/registry.h"
#include "sim.h"
#include "golden.h"

//------------------------------------------------------------------------------
// Stand-ins for the firmware around the screens
//------------------------------------------------------------------------------
RTC_TypeDef fake_rtc;
config_t config;
properties_t current_props;
pixel_t spi_buffer[SPI_BUFFER_SIZE];
int sim_cal, sim_vbat, sim_rotation = -1;
int16_t adc_vbat_read(void) { return sim_vbat; }
void lcd_set_rotation(uint8_t r) { sim_rotation = r; }
void lcd_set_flip(bool flip) { sim_rotation = flip ? 2 : 0; }
measure_cal_t measure_cal_state(void) { return (measure_cal_t)sim_cal; }
int plot_printf(char *str, int size, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  int n = vsnprintf(str, size, fmt, ap);
  va_end(ap);
  return n;
}

void sim_world_reset(void) {
  memset(&config, 0, sizeof config);
  memset(&current_props, 0, sizeof current_props);
  frequency0 = 50000; frequency1 = 900000000; sweep_points = 201;   // a unit as it starts
  sim_cal = 0; sim_vbat = 4120;
}

//------------------------------------------------------------------------------
// The LCD: lcd_bulk copies the band out of spi_buffer
//------------------------------------------------------------------------------
uint16_t sim_frame[SIM_FRAME_MAX];
static int frame_w = 320, frame_h = 480;
int sim_frame_w(void) { return frame_w; }
int sim_frame_h(void) { return frame_h; }

void lcd_bulk(int x, int y, int w, int h) {
  (void)x;
  frame_w = w;
  frame_h = gfx_height();
  for (int i = 0; i < w * h; i++) {
    uint16_t v = ((uint16_t *)spi_buffer)[i];
    sim_frame[y * w + i] = (uint16_t)((v >> 8) | (v << 8));     // the band is byte-swapped for the LCD
  }
}

static void flush(int y, int h, const uint16_t *buf) { (void)buf; lcd_bulk(0, y, gfx_width(), h); }
void sim_render(void) { gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, flush); }

uint32_t sim_frame_hash(void) { return golden_hash(sim_frame, (size_t)frame_w * frame_h * 2); }

static void save_ppm(const char *name) {
  char path[128];
  snprintf(path, sizeof path, "out/%s.ppm", name);
  FILE *f = fopen(path, "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", frame_w, frame_h);
  for (int i = 0; i < frame_w * frame_h; i++) {
    uint16_t c = sim_frame[i];
    unsigned char rgb[3] = { (unsigned char)((c >> 11) << 3), (unsigned char)(((c >> 5) & 63) << 2), (unsigned char)((c & 31) << 3) };
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

void sim_shot(const char *name) {
  golden_add(name, sim_frame_hash());
  save_ppm(name);
}

//------------------------------------------------------------------------------
// The clock, the jog and the touch panel, as input.c reaches them (input_hw_t). The hardware's
// quirks are modelled in T035 (hw_quirks.c); here they behave.
//------------------------------------------------------------------------------
static uint32_t now_ms = 1000;
uint32_t sim_now(void) { return now_ms; }
void sim_advance(uint32_t ms) { now_ms += ms; }

static uint16_t q_btn, q_release;          // what btn_check() and btn_wait_release() give next
static uint32_t hold_until;                // the jog is held until then
static int q_touch_phase, q_touch_down, q_lx, q_ly;

static uint32_t f_now(void) { return now_ms; }
static void f_sleep(uint32_t ms) { now_ms += ms; }
static uint16_t f_btn_check(void) { uint16_t v = q_btn; q_btn = 0; return v; }
static uint16_t f_btn_release(void) { return q_release; }
static bool f_turn_held(void) { return now_ms < hold_until; }
static void f_settle(void) {}
// A tap as the panel gives it: PRESSED once, DOWN while the finger rests, RELEASED, then NONE
static int f_touch_check(void) {
  if (q_touch_phase == 1) { q_touch_phase = 2; q_touch_down = 3; return EVT_TOUCH_PRESSED; }
  if (q_touch_phase == 2) { if (q_touch_down-- > 0) return EVT_TOUCH_DOWN; q_touch_phase = 0; return EVT_TOUCH_RELEASED; }
  return EVT_TOUCH_NONE;
}
static void f_touch_point(int *lx, int *ly) { *lx = q_lx; *ly = q_ly; }
static bool f_console(void) { return false; }
static uint8_t f_flags(void) { return UI_FLAGS; }
static const input_hw_t sim_hw = {
  f_now, f_sleep, f_btn_check, f_btn_release, f_turn_held, f_settle, f_touch_check, f_touch_point, f_console, f_flags,
};

bool sim_draw_each = true;
void sim_loop(uint16_t redraw) { screen_draw(redraw); now_ms += 300; }

static void lever(uint16_t status, uint16_t release) {
  q_btn = status; q_release = release;
  input_poll(&sim_hw, INPUT_OP_LEVER, screen_event);
  if (sim_draw_each) sim_loop(0);
}
void sim_turn(int dir) { lever(dir > 0 ? EVT_UP : EVT_DOWN, 0); }
void sim_hold(int dir, int ms) { hold_until = now_ms + ms; sim_turn(dir); hold_until = 0; }
void sim_push(void) { lever(EVT_BUTTON_SINGLE_CLICK, EVT_BUTTON_SINGLE_CLICK); }
void sim_back(void) { lever(EVT_BUTTON_SINGLE_CLICK, EVT_BUTTON_DOWN_LONG); }

void sim_tap(int x, int y) {
  // Portrait to the landscape panel's pixels: input_to_portrait() the other way
  if (UI_FLAGS & UI_FLAG_ROT_ALT) { q_lx = 480 - 1 - y; q_ly = x; }
  else                            { q_lx = y;           q_ly = 320 - 1 - x; }
  q_touch_phase = 1;
  input_poll(&sim_hw, INPUT_OP_TOUCH, screen_event);
  if (sim_draw_each) sim_loop(0);
}

//------------------------------------------------------------------------------
int sim_fails;

int main(int argc, char **argv) {
  sim_world_reset();
  scenario_placeholder();
  scenario_layouts();
  scenario_input();
  scenario_coverage();
  sim_fails += golden_finish(argc, argv);
  printf("%s: %d failure(s)\n", sim_fails ? "FAILED" : "ALL PASSED", sim_fails);
  return sim_fails != 0;
}
