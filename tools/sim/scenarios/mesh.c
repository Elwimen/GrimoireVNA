/* GrimoireVNA: simulator scenario, Mesh (owner, 2027-01-02). GPL v3 or later. */
// In the module view: a node's advert and a message on PORT 2 come into the list; the node's page. The decoder:
// tools/host_tests/test_mesh.c.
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

void scenario_mesh(void) {
  printf("mesh\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  memset(settings.station, 0, sizeof settings.station);
  screen_reset(&screen_menu);
  modules_open_id("MESH"); loops(2);
  SIM_CHECK(sim_text_shown("869.618 MHz") && sim_text_contains("messages are encrypted"), "opened");
  sim_radio(0, 1); sim_tap(270, 455); loops(5);
  SIM_CHECK(receiver_on() && sim_text_contains("Listening"), "LISTEN");
  uint8_t p[160]; int n = 0;
  p[n++] = 4 << 2 | 1; p[n++] = 2; p[n++] = 0xA1; p[n++] = 0xB2; for (int i = 0; i < 100; i++) p[n++] = (uint8_t)(i * 29 + 7);
  p[n++] = 0x92; int32_t at[2] = { 50062500, 19937500 }; memcpy(p + n, at, 8); n += 8; memcpy(p + n, "KRAKOW HILL", 11); n += 11;
  sim_radio_lora(869618000, 100, p, n, 4, 4); loops(120);
  SIM_CHECK(sim_text_shown("KRAKOW HILL") && sim_text_contains("2 hops") && sim_text_contains("1 heard, kept"), "a node's advert");
  uint8_t m[] = { 2 << 2 | 1, 0, 0x77, 0x33, 9, 9, 1, 2, 3, 4, 5, 6, 7, 8 };
  sim_radio_lora(869618000, 30, m, sizeof m, 1, -3); loops(60);
  SIM_CHECK(sim_text_shown("message") && sim_text_contains("0 hops"), "a message goes by");
  shot("mesh");
  for (int k = 0; k < 2 && !sim_text_shown("repeater"); k++) { sim_tap(160, 48 + 34); loops(2); }
  SIM_CHECK(sim_text_shown("repeater") && sim_text_shown("50.0625N") && sim_text_shown("19.9375E"), "the node's page");
  shot("mesh_node");
  sim_tap(270, 455); loops(2); sim_tap(270, 455); loops(2); SIM_CHECK(!receiver_on(), "LIST, STOP");
  sim_radio(0, 0); sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL, "BACK");
  sim_card_modules = false;
}
