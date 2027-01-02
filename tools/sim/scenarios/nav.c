/* GrimoireVNA: simulator scenario, Nav (owner, 2027-01-02). GPL v3 or later. */
// In the module view: a VOR gives its bearing, a localizer its side. The sums: tools/host_tests/test_nav.c.
#include <math.h>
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

static float size[600000];
void scenario_nav(void) {
  printf("nav\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  memset(settings.station, 0, sizeof settings.station);
  screen_reset(&screen_menu);
  modules_open_id("NAVI"); loops(2);
  SIM_CHECK(sim_text_shown("VOR") && sim_text_shown("113.000 MHz"), "opened");
  for (int i = 0; i < 600000; i++) { double t = i / 96000., w = 2 * M_PI * 30 * t; size[i] = (1 + 0.3 * cos(w - 217 * M_PI / 180) + 0.3 * cos(2 * M_PI * 9960 * t + 16 * sin(w))) / 1.7; }
  sim_radio(0, 1); sim_radio_add(113000000, 100); sim_radio_size(size, 600000, 96000);
  sim_tap(270, 455); loops(90);
  SIM_CHECK(receiver_on() && (sim_text_contains("217.") || sim_text_contains("216.9")) && sim_text_contains("Not for navigation"), "the bearing");
  shot("nav_vor");
  sim_tap(270, 455); loops(2); SIM_CHECK(!receiver_on(), "STOP");
  for (int k = 0; k < 3 && !sim_text_shown("ILS localizer"); k++) { sim_tap(160, 48); loops(2); }
  for (int i = 0; i < 600000; i++) { double t = i / 96000.; size[i] = (1 + 0.24 * sin(2 * M_PI * 90 * t) + 0.16 * sin(2 * M_PI * 150 * t)) / 1.5; }
  sim_radio(0, 1); sim_radio_add(110300000, 100); sim_radio_size(size, 600000, 96000);
  sim_tap(270, 455); loops(90);
  SIM_CHECK(sim_text_contains("% left of it"), "the localizer: left of the line");
  shot("nav_ils");
  sim_radio(0, 0); sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL && !receiver_on(), "BACK");
  sim_card_modules = false;
}
