/* GrimoireVNA: simulator scenario, Text (owner, 2027-01-02). GPL v3 or later. */
// In the module view: a Morse signal on PORT 2 becomes text, in lines, kept on the card. The decoders themselves:
// tools/host_tests/test_textrx.c.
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

void scenario_textrx(void) {
  printf("text from the air\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  memset(settings.station, 0, sizeof settings.station);
  screen_reset(&screen_menu);
  modules_open_id("TEXT"); loops(2);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Morse") && sim_text_shown("7.030 000 MHz") && !receiver_on(), "opened");
  sim_radio(0, 1); sim_radio_add(7030200, 300);
  sim_radio_key("CQ CQ DE SP9ABC SP9ABC PSE K = THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG = 73", 25);
  sim_tap(270, 455); loops(500);
  SIM_CHECK(receiver_on() && sim_text_contains("SP9ABC SP9ABC") && sim_text_contains("25 WPM"), "LISTEN: read while it comes");
  loops(1100);
  SIM_CHECK(sim_text_contains("DOG = 73") && sim_text_contains("Kept in"), "all of it");
  shot("textrx");
  sim_tap(270, 455); loops(2);
  SIM_CHECK(!receiver_on() && sim_text_shown("LISTEN"), "STOP");
  for (int k = 0; k < 2 && !sim_text_shown("45.45 baud"); k++) { sim_tap(160, 48); loops(2); }
  SIM_CHECK(sim_text_shown("RTTY") && sim_text_shown("the upper tone"), "RTTY: its rows");
  shot("textrx_rtty");
  sim_radio(0, 0); sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL && !receiver_on(), "BACK");
  sim_card_modules = false;
}
