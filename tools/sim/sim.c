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
#include "screens/screens.h"
#include "input_hw.h"
#include "buttons.h"
#include "hw_quirks.h"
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
int sim_brightness = -1;
// The RTC (drivers/rtc.c's calls): BCD registers as the chip keeps them; DR 0 is a clock never set
uint32_t sim_rtc_dr, sim_rtc_tr;
void rtc_set_time(uint32_t dr, uint32_t tr) { sim_rtc_dr = dr; sim_rtc_tr = tr; }
uint32_t rtc_get_tr_bin(void) { uint32_t t = sim_rtc_tr; return (t & 0x0F0F0F) + ((t & 0x707070) >> 1) + ((t & 0x707070) >> 3); }
uint32_t rtc_get_dr_bin(void) { uint32_t d = sim_rtc_dr; return (d & 0x000F0F0F) + ((d & 0x00F01030) >> 1) + ((d & 0x00F01030) >> 3); }
void lcd_setBrightness(uint16_t b) { sim_brightness = b; }
void lcd_set_flip(bool flip) { sim_rotation = flip ? 2 : 0; }
int plot_printf(char *str, int size, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  int n = vsnprintf(str, size, fmt, ap);
  va_end(ap);
  return n;
}

void sim_world_reset(void) {
  sim_modfiles_clear();
  memset(&config, 0, sizeof config);
  memset(&current_props, 0, sizeof current_props);
  frequency0 = 50000; frequency1 = 900000000; sweep_points = 201;   // a unit as it starts
  sim_cal = -1; sim_vbat = 4120; sim_fresh = false;
  sim_bands = 0; sim_spool_fail = -1;
  sim_port2 = SIM_P2_NONE; sim_p2_db = 6; sim_p2_f = 14e6; sim_p2_bw = 1e6; sim_p2_z = 3000; sim_cal_thru = false;
  sim_card = true; sim_n_cals = 0; sim_saves = 0; sim_holds = 0; sim_part = -1; sim_config_saves = 0; sim_dfu = 0;
  sim_rtc_dr = 0; sim_rtc_tr = 0;           // a clock never set
  gfx_set_orientation(GFX_PORTRAIT); input_set_landscape(false);   // the chart's landscape view left behind
  config._brightness = DEFAULT_BRIGHTNESS;    // as settings_defaults() gives a unit
  // A touch panel calibrated as a unit's typically is: raw 380..3700 across, 560..3450 down
  config._touch_cal[0] = 380; config._touch_cal[1] = 560; config._touch_cal[2] = 3700; config._touch_cal[3] = 3450;
  hwq_set_chip(1);                         // the MS5351 of the H4 4.3_MS
  hwq_reset();
  check_forget();
  sim_mod_reset();
  sim_drive_reset();
  sim_settings_reset();
  { extern double sim_load_r; sim_load_r = 0; }
  sim_component = NULL; sim_noise = 0;
  { extern double sim_cable_m, sim_cable_vf, sim_cable_db100, sim_cable_z0; extern int sim_cable_end;
    sim_cable_m = 0; sim_cable_vf = 0.66; sim_cable_db100 = 4.6; sim_cable_z0 = 0; sim_cable_end = 1; }
  { extern int sim_n_results; sim_n_results = 0; }
}

//------------------------------------------------------------------------------
// The LCD: lcd_bulk copies the band out of spi_buffer
//------------------------------------------------------------------------------
uint16_t sim_frame[SIM_FRAME_MAX];
static int frame_w = 320, frame_h = 480;
int sim_frame_w(void) { return frame_w; }
int sim_frame_h(void) { return frame_h; }

// The DMA reads the band while the CPU goes on: here at the last moment, when the next one starts or the
// end is waited for, so a band written over too early shows as a wrong picture
static struct { const pixel_t *buf; int y, w, h; } sending;
void lcd_bulk_finish(void) {
  if (!sending.buf) return;
  for (int i = 0; i < sending.w * sending.h; i++) {
    uint16_t v = ((const uint16_t *)sending.buf)[i];
    sim_frame[sending.y * sending.w + i] = (uint16_t)((v >> 8) | (v << 8));     // the band is byte-swapped for the LCD
  }
  sending.buf = NULL;
}
void lcd_bulk_start(int x, int y, int w, int h, const pixel_t *buffer) {
  (void)x;
  lcd_bulk_finish();
  hwq_lcd_transfer();                       // SPI1, shared with the SD card
  hwq_dma(buffer, (size_t)w * h * sizeof(pixel_t), "lcd_bulk");
  frame_w = w;
  frame_h = gfx_height();
  sending.buf = buffer; sending.y = y; sending.w = w; sending.h = h;
}
void lcd_bulk(int x, int y, int w, int h) { lcd_bulk_start(x, y, w, h, spi_buffer); lcd_bulk_finish(); }

void sim_render(void) { gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush); }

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
// The clock, the jog and the touch panel: physical input on the hardware models (hw_quirks.c),
// read by the real drivers and the unit's input glue (ui/input_hw.c), as in main.c's loop
//------------------------------------------------------------------------------
uint32_t sim_now(void) { return hwq_now(); }
void sim_advance(uint32_t ms) { hwq_advance(ms); }

bool sim_draw_each = true;

// One pass of main.c's loop: a sweep (up to 20 ms here) that stops when an interrupt asks for
// input and completes (sim_measure.c), or a held jog's repeat is due, then ui_process(), then drawing with REDRAW_PLOT
static void pass(bool draw, uint16_t redraw) {
  int i = 0;
  for (; i < 20 && !(operation_requested & (OP_LEVER | OP_TOUCH)) && !ui_hold_due(); i++) hwq_advance(1);
  if (!i && ui_hold_due()) hwq_advance(3);   // a finger still down: the sweep measures one point, then makes room
  if (screen_measures()) sim_fresh = true;   // the sweep completed; only for a screen that measures, as main.c (the settings may change below)
  ui_process();
  if (draw && !input_waiting()) screen_draw(redraw | REDRAW_PLOT);
}
void sim_loop(uint16_t redraw) { pass(true, redraw); }
// Run passes until the hand is off the unit and every request is handled
static void settle(void) {
  for (int n = 0; n < 1000 && (hwq_busy() || (operation_requested & (OP_LEVER | OP_TOUCH))); n++) pass(sim_draw_each, 0);
  pass(sim_draw_each, 0);
}

void sim_turn(int dir) { hwq_button(dir > 0 ? BUTTON_UP : BUTTON_DOWN, 1, 50); settle(); }
void sim_hold(int dir, int ms) { hwq_button(dir > 0 ? BUTTON_UP : BUTTON_DOWN, 1, (uint32_t)ms); settle(); }
void sim_push(void) { hwq_button(BUTTON_PUSH, 1, 100); settle(); }
void sim_back(void) { hwq_button(BUTTON_PUSH, 1, 800); settle(); }

static uint32_t finger_ms = 120;
static bool finger_settle = true;
void sim_tap(int x, int y) {
  // Portrait to the landscape panel's pixels: input_to_portrait() the other way
  int lx, ly;
  if (gfx_orientation() == GFX_LANDSCAPE) { lx = x; ly = y; }   // the chart's landscape view: as drawn
  else if (UI_FLAGS & UI_FLAG_ROT_ALT) { lx = 480 - 1 - y; ly = x; }
  else                                 { lx = y;           ly = 320 - 1 - x; }
  hwq_finger(lx, ly, 1, finger_ms);
  if (finger_settle) settle();
}
void sim_finger_down(int x, int y, uint32_t ms) { finger_ms = ms; finger_settle = false; sim_tap(x, y); finger_ms = 120; finger_settle = true; }
void sim_finger_hold(int x, int y) { finger_ms = 800; sim_tap(x, y); finger_ms = 120; }

//------------------------------------------------------------------------------
int sim_fails;

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IOLBF, 0);         // line by line, so a run cut short still shows where it was
  sim_world_reset();
  scenario_about();
  scenario_layouts();
  scenario_input();
  scenario_calibrate();
  scenario_calbulk();
  scenario_first_start();
  scenario_settings();
  scenario_keypad();
  scenario_check();
  scenario_tune();
  scenario_multi();
  scenario_saved();
  scenario_menu();
  scenario_coverage();
  scenario_chart();
  scenario_cable();
  scenario_modules();
  scenario_usbdrive();
  scenario_tools();
  scenario_lcmatch();
  scenario_flyout();
  scenario_crystal();
  scenario_counter();
  scenario_modmeter();
  scenario_siggen();
  scenario_packet();
  scenario_digital();
  scenario_sstv();
  scenario_textrx();
  scenario_dcf77();
  scenario_picrx();
  scenario_nav();
  scenario_mesh();
  scenario_meshtas();
  scenario_datetime();
  scenario_touchcal();
  scenario_help();
  scenario_hw_quirks();
  scenario_look();
  SIM_CHECK(!hwq_faults.adc_while_armed && !hwq_faults.bus_clash && !hwq_faults.dma_ccm,
            "hardware faults outside the quirk tests: ADC read while the touch watchdog ran %d, drawing while a file was open %d, a CCM buffer to DMA %d",
            hwq_faults.adc_while_armed, hwq_faults.bus_clash, hwq_faults.dma_ccm);
  sim_fails += golden_finish(argc, argv);
  printf("%s: %d failure(s)\n", sim_fails ? "FAILED" : "ALL PASSED", sim_fails);
  return sim_fails != 0;
}
