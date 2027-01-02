/* GrimoireVNA: simulator scenario, Digital (owner, 2027-01-02). GPL v3 or later. */
// In the module view: what is missing is said; SYNC, SEND, the slot waited for, sent, silent. The tones and the timing:
// tools/host_tests/test_digital.c; read by SDRangel: tools/sdr/check.py.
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

void scenario_digital(void) {
  printf("digital\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  memset(settings.station, 0, sizeof settings.station);
  screen_reset(&screen_menu);
  modules_open_id("DIGI"); loops(2);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Digital: FT8") && sim_text_shown("14.0740 MHz") && !sim_source_f, "opened: silent");
  sim_tap(270, 455); loops(2);
  SIM_CHECK(sim_text_contains("Your callsign first") && !sim_source_f, "SEND without a callsign: says so");
  strcpy(settings.station[0], "SP9ABC-9"); strcpy(settings.station[1], "JO90XB");
  sim_tap(155, 455); loops(60); sim_tap(270, 455); loops(2);
  SIM_CHECK(sim_text_shown("STOP") && sim_text_contains("CQ SP9ABC JO90, in "), "SYNC, SEND: the slot waited for");
  shot("digital");
  for (int n = 0; n < 2000 && !sim_text_contains("Sent 1"); n++) loops(1);
  SIM_CHECK(sim_text_contains("Sent 1") && !sim_source_f && receiver_on() && sim_source_hi == 43750, "sent: eight tones 6.25 Hz apart; silent again (%d)", (int)sim_source_hi);
  for (int m = 0; m < 3; m++) for (int k = 0; k < 2 && !sim_text_shown(m == 0 ? "Digital: FT4" : m == 1 ? "Digital: JT65A" : "Digital: WSPR"); k++) { sim_tap(160, 48); loops(2); }
  SIM_CHECK(sim_text_shown("Digital: WSPR") && sim_text_shown("14.0956 MHz") && sim_text_shown("Power told"), "WSPR: its rows");
  sim_tap(270, 455); loops(2); SIM_CHECK(sim_text_contains("SP9ABC JO90 0 dBm, in "), "the slot waited for");
  shot("digital_wspr");
  sim_tap(270, 455); loops(2);
  sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL && !receiver_on(), "BACK");
  memset(settings.station, 0, sizeof settings.station);
  sim_card_modules = false;
}
