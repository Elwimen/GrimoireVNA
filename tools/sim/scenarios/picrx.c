/* GrimoireVNA: simulator scenario, Pictures (owner, 2027-01-02). GPL v3 or later. */
// What the SSTV module sends, its test picture as Robot 36, is heard by Pictures: on the screen row by row, and it stays
// there when the text under it is drawn again. The decoders: tools/host_tests/test_picrx.c.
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

void scenario_picrx(void) {
  printf("pictures\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  memset(settings.station, 0, sizeof settings.station);
  screen_reset(&screen_menu);
  strcpy(settings.station[0], "SP9ABC-9");
  modules_open_id("SSTV"); loops(2);
  for (int k = 0; k < 4 && !sim_text_shown("Robot 36"); k++) { sim_tap(160, 48); loops(2); }
  sim_tap(270, 455); loops(3);
  SIM_CHECK(sim_text_contains("Sent 1 time."), "a picture sent");
  sim_back(); loops(2);
  modules_open_id("PICS"); loops(2);
  SIM_CHECK(sim_text_shown("SSTV, dial + tone") && sim_text_shown("14.2300 MHz"), "opened");
  shot("picrx_start");
  sim_radio(0, 1); sim_radio_echo(14230000, 300);
  sim_tap(270, 455); loops(2);
  SIM_CHECK(receiver_on() && sim_text_contains("Waiting for a picture"), "LISTEN");
  for (int i = 0; i < 2500 && !sim_text_contains("line 224"); i++) loops(1);
  SIM_CHECK(sim_text_contains("Robot 36, line 224") && sim_text_contains("PIC00001.BMP"), "a picture comes");
  sim_shot("picrx");                           // as it is on the screen, not drawn anew
  for (int i = 0; i < 300 && !sim_text_contains("Waiting"); i++) loops(1);
  SIM_CHECK(sim_text_contains("Waiting for a picture"), "all of it; the next one");
  sim_tap(270, 455); loops(2); SIM_CHECK(!receiver_on(), "STOP");
  sim_radio(0, 0); sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL, "BACK");
  memset(settings.station, 0, sizeof settings.station);
  sim_card_modules = false;
}
