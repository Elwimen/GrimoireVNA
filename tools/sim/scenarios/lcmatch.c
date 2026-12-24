/* GrimoireVNA: simulator scenario, LC Match (T105). GPL v3 or later. */
// Story 7 scenario 2, in the module view, on loads with known answers (the maths over the whole chart:
// tools/host_tests/test_lcmatch.c):
//   - it says what to do, on the middle of the band in use; MEASURE lists the load and every network;
//   - the highlighted one: where its parts go, standard parts and their SWR;
//   - FREQ types the frequency, and the old answer goes; a match already there, an open port and a
//     frequency without a calibration are said as such.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "calsel.h"
#include "settings.h"
#include "placeholder.h"
#include "modrun.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

static font_t full[F_COUNT];
static void fonts_full(void) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
}
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void settle(void) { sim_loop(0); sim_loop(0); }
static void type(const char *s) {
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
  settle();
}
static double complex z;
static double complex the_load(double f) { (void)f; return z; }
static void measure(double complex to) { z = to; sim_component = the_load; sim_tap(270, 455); settle(); }

void scenario_lcmatch(void) {
  printf("lcmatch\n");
  sim_world_reset();
  placeholder_init();
  fonts_full();
  sim_card_modules = true;
  sim_add_cal("CAL00001.GVC", 1000000, 60000000, CAL_KIND_HF, config._band_mode, false);
  settings.last_band = 5;                    // 20 m in Antenna Check
  screen_reset(&screen_menu);
  modules_open_id("LCMA"); settle();
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("LC Match") && sim_text_contains("press MEASURE") && sim_text_shown("14.175 MHz"),
            "opened: what to do, on the middle of 20 m");
  shot("lcmatch_start");

  measure(25 - 30 * I);
  SIM_CHECK(sim_text_shown("25.0 -j30.0 \xCE\xA9") && sim_text_contains("SWR 2.8"), "the load, and its SWR");
  shot("lcmatch_load");
  sim_turn(+1); settle();
  SIM_CHECK(sim_text_contains("From the radio: ") && sim_text_contains("Standard parts: "), "a turn: the first network in full");
  shot("lcmatch_net");
  sim_turn(+1); sim_turn(+1); sim_turn(+1); settle();
  shot("lcmatch_last");

  // FREQ: a new frequency, and nothing of the old answer
  sim_tap(160, 455);
  SIM_CHECK(screen_current() == &screen_keypad, "FREQ: the keypad");
  shot("lcmatch_keypad");
  type("7100E");
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("7.100 MHz") && !sim_text_shown("25.0 -j30.0 \xCE\xA9") && sim_text_contains("press MEASURE"), "7100 kHz typed: ready to measure there");
  measure(100);                              // Q = 1: 1.12 uH in series, 224 pF at the antenna
  SIM_CHECK(sim_text_shown("L series, C ground") && sim_text_contains("1.12 \xC2\xB5H  224 pF"), "100 ohm on 7.1 MHz: 1.12 uH, 224 pF");
  measure(51);
  SIM_CHECK(sim_text_contains("already matched"), "51 ohm: already matched");
  measure(1e8);
  SIM_CHECK(sim_text_contains("Cannot be matched"), "an open port: cannot be matched");
  shot("lcmatch_open");
  sim_tap(160, 455); type("145000E"); measure(25);
  SIM_CHECK(sim_text_contains("No calibration covers"), "145 MHz: no calibration covers it");
  sim_tap(50, 455); settle();
  SIM_CHECK(modrun_current() == NULL, "BACK stops it");
  sim_card_modules = false;
  sim_component = NULL;
}
