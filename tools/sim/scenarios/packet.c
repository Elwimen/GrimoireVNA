/* GrimoireVNA: simulator scenario, Packet (owner, 2027-01-02). GPL v3 or later. */
// In the module view: what is missing is said and nothing goes out; the callsign and the locator typed stay in the
// settings; sent once, silent again. The frames themselves: tools/host_tests/test_packet.c.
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
static void open_row(int r) { for (int k = 0; k < 2 && screen_current() == &screen_module; k++) { sim_tap(160, 48 + 34 * r); loops(2); } }
static void type(const char *s) {
  static const char pad[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?.- <";
  for (; *s; s++) { int c = (int)(strchr(pad, *s) - pad); sim_tap(6 + c % 6 * 51 + 24, 88 + c / 6 * 48 + 22); }
  sim_tap(270, 455); loops(2);
}

void scenario_packet(void) {
  printf("packet\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  memset(settings.station, 0, sizeof settings.station);
  screen_reset(&screen_menu);
  modules_open_id("PACK"); loops(2);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Packet: APRS") && sim_text_shown("144.8000 MHz") && !sim_source_f, "opened: silent");
  sim_tap(270, 455); loops(3);
  SIM_CHECK(!sim_source_f && sim_text_contains("Your callsign first"), "SEND without a callsign: says so");
  int saves = sim_config_saves;
  open_row(2); SIM_CHECK(screen_current() == &screen_textpad, "the callsign's pad"); type("SP9ABC-9");
  open_row(3); type("JO90XB");
  SIM_CHECK(!strcmp(settings.station[0], "SP9ABC-9") && !strcmp(settings.station[1], "JO90XB") && sim_config_saves == saves + 2, "the callsign and the locator: saved");
  shot("packet");
  sim_tap(270, 455); sim_loop(0); sim_advance(20); sim_loop(0);
  SIM_CHECK(sim_source_hi > 2900000 && sim_source_lo < -2900000, "SEND: 3 kHz of FM on 144.8 MHz (%d to %d)", (int)sim_source_lo, (int)sim_source_hi);
  loops(30);
  SIM_CHECK(!sim_source_f && receiver_on() && sim_text_contains("Sent 1 time."), "sent: silent again");
  open_row(1); SIM_CHECK(sim_text_shown("4 mA"), "the drive");
  sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL && !receiver_on(), "BACK");
  modules_open_id("PACK"); loops(3);
  SIM_CHECK(sim_text_shown("4 mA") && !sim_source_f, "opened again: set as it was left, and silent");
  // Its own packet heard, twice
  sim_radio(0, 1); sim_radio_echo(144800400, 300);
  sim_tap(160, 455); loops(60);
  SIM_CHECK(receiver_on() && !sim_source_f && sim_text_shown("Packet: 144.800") && sim_text_shown("SP9ABC-9") && sim_text_contains("1 heard, kept"), "LISTEN: heard");
  sim_radio_echo(144799500, 1000); loops(60);
  SIM_CHECK(sim_text_contains("2 heard, kept"), "and again");
  shot("packet_heard");
  sim_push(); loops(2);
  SIM_CHECK(sim_text_shown("Off the frequency") && sim_text_contains("!5003.75N/01957.50E-"), "a push: all of it");
  shot("packet_one");
  sim_tap(270, 455); loops(2); SIM_CHECK(sim_text_contains("2 heard, kept"), "LIST: the list again");
  sim_tap(270, 455); loops(2); SIM_CHECK(!sim_source_f && sim_text_shown("Packet: APRS"), "STOP");
  sim_radio(0, 0); sim_back(); loops(2);
  memset(settings.station, 0, sizeof settings.station);
  sim_card_modules = false;
}
