/* GrimoireVNA: simulator scenario, Modulation (owner, 2026-12-30). GPL v3 or later. */
// In the module view, on the made-up radio (tools/sim/radio.h; many deviations, depths and rates:
// tools/host_tests/test_modmeter.c): FIND gets to an FM signal, its picture; then AM instead; then nothing there.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "settings.h"
#include "placeholder.h"
#include "modrun.h"
#include "receiver.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void loops(int n) { for (int i = 0; i < n; i++) { sim_advance(20); sim_loop(0); } }

void scenario_modmeter(void) {
  printf("modmeter\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  settings.range_lo = 1000000; settings.range_hi = 60000000;
  screen_reset(&screen_menu);
  modules_open_id("MODU"); loops(2);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Modulation") && sim_text_contains("FM or AM on a signal"), "opened: what to do");
  shot("modmeter_start");
  sim_radio(0, 2); sim_radio_add(18000000, 700); sim_radio_mod(10000, 1000, 0, 0);
  sim_tap(270, 455); loops(1);
  SIM_CHECK(receiver_on() && sim_text_contains("Looking for the strongest"), "FIND: looks through the range");
  loops(40);
  SIM_CHECK(sim_text_shown("FM DEVIATION, kHz") && sim_text_contains("10.00") + sim_text_contains("9.99") && sim_text_contains("18.000 000 MHz") && sim_text_contains("sine, "), "18 MHz, FM of 10 kHz at 1 kHz");
  shot("modmeter_fm");
  sim_radio_mod(0, 0, 0.5, 400); loops(40);
  SIM_CHECK(sim_text_shown("AM DEPTH, %") && (sim_text_shown("50.0") || sim_text_shown("49.9") || sim_text_shown("50.1")) && sim_text_shown("400.0 Hz"), "AM of 50 % at 400 Hz instead: changes over by itself");
  shot("modmeter_am");
  sim_radio_mod(0, 0, 0, 0); loops(40);
  SIM_CHECK(sim_text_shown("NO MODULATION FOUND YET") && sim_text_contains("18.000 000 MHz"), "a plain carrier");
  sim_radio(0, 2); loops(4);
  SIM_CHECK(sim_text_contains("Too weak at 18.000 MHz"), "nothing there: says so");
  sim_tap(40, 455); loops(1);
  SIM_CHECK(modrun_current() == NULL && !receiver_on(), "BACK: the receiver off");
  sim_card_modules = false;
}
