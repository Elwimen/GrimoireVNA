/* GrimoireVNA: simulator scenario, SSTV out (owner, 2027-01-02). GPL v3 or later. */
// In the module view: what is missing is said; the test picture sent, silent again; a name without a file. The picture
// itself: tools/host_tests/test_sstv.c.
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

void scenario_sstv(void) {
  printf("sstv\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  memset(settings.station, 0, sizeof settings.station);
  screen_reset(&screen_menu);
  modules_open_id("SSTV"); loops(2);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Martin M1") && sim_text_shown("14.2300 MHz") && !sim_source_f, "opened: silent");
  sim_tap(270, 455); loops(2);
  SIM_CHECK(sim_text_contains("Your callsign first") && !sim_source_f, "SEND without a callsign: says so");
  strcpy(settings.station[0], "SP9ABC-9");
  for (int k = 0; k < 4 && !sim_text_shown("Robot 36"); k++) { sim_tap(160, 48); loops(2); }
  SIM_CHECK(sim_text_shown("Robot 36") && sim_text_shown("test picture"), "its rows");
  shot("sstv");
  sim_tap(270, 455); loops(3);
  SIM_CHECK(sim_text_contains("Sent 1 time.") && !sim_source_f && sim_source_lo >= 1100000 && sim_source_hi <= 2300000, "sent: tones of 1100 to 2300 Hz; silent (%d to %d)", (int)sim_source_lo, (int)sim_source_hi);
  sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL && !receiver_on(), "BACK");
  memset(settings.station, 0, sizeof settings.station);
  sim_card_modules = false;
}
