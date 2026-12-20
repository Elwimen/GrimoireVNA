/* GrimoireVNA: simulator scenario, the hardware quirk models (T035, constitution III). GPL v3 or later. */
// Each quirk twice: first the model reproduces the bug it is there for (driving the real drivers
// the wrong way), then the firmware's own input path gets it right through the model.
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "buttons.h"
#include "touch.h"
#include "gfx.h"
#include "theme.h"
#include "si5351.h"
#include "measure.h"
#include "screens/registry.h"
#include "../hw_quirks.h"
#include "../sim.h"

static input_event_t got[256];
static int n_got;
static void rec_draw(bool fresh, uint16_t redraw) { (void)fresh; (void)redraw; }
static void rec_event(const input_event_t *ev) { if (n_got < 256) got[n_got++] = *ev; }
static const screen_t rec = { "quirk_rec", NULL, rec_draw, rec_event };

static bool asked(uint8_t op) { return (operation_requested & op) != 0; }

static void buttons(void) {
  printf("  buttons interrupt on the press only\n");
  hwq_reset();
  hwq_button(BUTTON_PUSH, 1, 100);
  hwq_advance(30);
  SIM_CHECK(asked(OP_LEVER), "a press interrupts");
  operation_requested = OP_NONE;
  hwq_advance(200);
  SIM_CHECK(!asked(OP_LEVER), "a release does not interrupt");

  // The bug: code takes a press with btn_check() and does not wait for the release
  hwq_reset();
  hwq_button(BUTTON_PUSH, 1, 100);
  hwq_advance(30);
  uint16_t first = btn_check();
  hwq_advance(200);                          // let go: no interrupt, last_button still says PUSH
  operation_requested = OP_NONE;
  hwq_button(BUTTON_PUSH, 1, 100);
  hwq_advance(30);
  uint16_t second = btn_check();
  SIM_CHECK(first == EVT_BUTTON_SINGLE_CLICK && asked(OP_LEVER) && second == 0,
            "the model reproduces the stale last_button: the second press interrupts but is not new (%x, %x)", first, second);
  hwq_advance(200);

  // The input path waits for the release, and settles after a hold
  sim_world_reset();
  screen_reset(&rec);
  n_got = 0;
  sim_push(); sim_push();
  SIM_CHECK(n_got == 2 && got[0].kind == INPUT_PUSH && got[1].kind == INPUT_PUSH, "two pushes through input.c are two pushes (%d)", n_got);
  n_got = 0;
  sim_hold(+1, 1500);
  int held = n_got;
  sim_turn(+1);
  SIM_CHECK(held > 3 && n_got == held + 1 && got[n_got - 1].kind == INPUT_TURN && got[n_got - 1].repeat == 0,
            "after a hold the next turn arrives (%d held, %d after)", held, n_got - held);
  n_got = 0;
  sim_back();
  SIM_CHECK(n_got == 1 && got[0].kind == INPUT_BACK, "a long push is BACK");
  sim_push();
  SIM_CHECK(n_got == 2 && got[1].kind == INPUT_PUSH, "a push right after a long push arrives (BACK fires while the push is held)");
}

static void touch(void) {
  printf("  reading a touch disarms the touch interrupt\n");
  hwq_reset();
  SIM_CHECK(hwq_watchdog_armed(), "the watchdog is armed at rest");
  hwq_finger(200, 100, 1, 100);
  hwq_advance(5);
  SIM_CHECK(asked(OP_TOUCH), "a finger interrupts while the watchdog is armed");
  int ev = touch_check();
  SIM_CHECK(ev == EVT_TOUCH_PRESSED && !hwq_watchdog_armed(), "touch_check() reads the press and disarms the watchdog");
  while (touch_check() != EVT_TOUCH_NONE) hwq_advance(10);
  // The bug: nothing arms it again
  operation_requested = OP_NONE;
  hwq_finger(200, 100, 1, 100);
  hwq_advance(50);
  SIM_CHECK(!asked(OP_TOUCH), "the model reproduces it: without touch_start_watchdog() a new finger raises nothing");
  touch_start_watchdog();
  hwq_advance(2);
  SIM_CHECK(asked(OP_TOUCH), "armed again, the finger interrupts");
  hwq_advance(100);

  hwq_faults_t before = hwq_faults;
  hwq_reset();
  adc_single_read(ADC_TOUCH_Y);
  SIM_CHECK(hwq_faults.adc_while_armed == before.adc_while_armed + 1, "reading the ADC while the watchdog runs is a fault");
  hwq_faults = before;

  // The input path re-arms after every round
  sim_world_reset();
  screen_reset(&rec);
  n_got = 0;
  sim_tap(40, 300); sim_tap(250, 60);
  SIM_CHECK(n_got == 2 && got[0].kind == INPUT_TAP && got[0].x == 40 && got[0].y == 300 && got[1].x == 250 && got[1].y == 60,
            "two taps through input.c arrive, each where it was given (%d: %d,%d %d,%d)", n_got, got[0].x, got[0].y, got[1].x, got[1].y);
  SIM_CHECK(hwq_watchdog_armed(), "and the watchdog is armed after them");
}

static void spi_bus(void) {
  printf("  the LCD and the SD card share one SPI bus\n");
  hwq_faults_t before = hwq_faults;
  gfx_begin(theme->bg);
  hwq_file_open();
  sim_render();
  SIM_CHECK(hwq_faults.bus_clash > before.bus_clash, "drawing while a file is open is a fault");
  hwq_file_close();
  int clash = hwq_faults.bus_clash;
  sim_render();
  SIM_CHECK(hwq_faults.bus_clash == clash, "drawing after the file is closed is not");
  hwq_faults = before;
}

static uint8_t GFX_CCM ccm_probe[64];
static void ccm(void) {
  printf("  the CCM cannot be reached by DMA\n");
  SIM_CHECK(hwq_ccm_size() >= GFX_MEMORY, "the firmware's CCM buffers are in the simulator's CCM section (%zu bytes)", hwq_ccm_size());
  hwq_faults_t before = hwq_faults;
  hwq_dma(ccm_probe, sizeof ccm_probe, "the quirk test");
  SIM_CHECK(hwq_faults.dma_ccm == before.dma_ccm + 1, "a CCM buffer handed to DMA is a fault");
  hwq_dma(spi_buffer, sizeof spi_buffer, "the quirk test");
  SIM_CHECK(hwq_faults.dma_ccm == before.dma_ccm + 1 && !hwq_in_ccm(spi_buffer, sizeof spi_buffer), "spi_buffer is not in the CCM");
  hwq_faults = before;
}

static void band_tables(void) {
  printf("  each clock chip has its own band table\n");
  sim_world_reset();
  frequency0 = 250000000; frequency1 = 350000000; sweep_points = 101;   // 1 MHz a point
  int from[3];
  bool step290[3], step300[3];               // the band table moves to its next row there
  for (int chip = 0; chip < 3; chip++) {
    hwq_set_chip(chip);
    from[chip] = measure_harmonic_from();
    step290[chip] = si5351_get_harmonic_lvl(291000000) != si5351_get_harmonic_lvl(289000000);
    step300[chip] = si5351_get_harmonic_lvl(301000000) != si5351_get_harmonic_lvl(299000000);
  }
  SIM_CHECK(from[0] == 41 && from[1] == 41 && from[2] == 51,
            "harmonics start above 290 MHz on the Si5351 and MS5351, above 300 MHz on the SWC5351 (points %d, %d, %d)", from[0], from[1], from[2]);
  SIM_CHECK(step290[0] && step290[1] && !step290[2] && !step300[0] && !step300[1] && step300[2],
            "the real tables change row at 290 MHz on the Si5351 and MS5351, at 300 MHz on the SWC5351");
  sim_world_reset();
}

void scenario_hw_quirks(void) {
  printf("hw_quirks\n");
  buttons();
  touch();
  spi_bus();
  ccm();
  band_tables();
  sim_world_reset();
}
