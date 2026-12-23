/* GrimoireVNA: simulator scenario, the main menu: tiles (T129, T130, T064). GPL v3 or later. */
// contracts/ui-screens.md "Main menu", FR-026, the design canvas's Main board:
//   - the tiles (5, up to 6 TOOLS, 5) and 3 headings fit 320 x 480 below the status bar without scrolling;
//   - before a calibration the Calibrate tile is highlighted (FR-007), after it Antenna;
//   - the menu style "labels only" keeps every tile in its place;
//   - the jog walks the tiles in reading order, a push opens one; a tap opens one; a tile whose
//     screen is not written yet is dimmed and does nothing, nor does a tap on a heading.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "text.h"
#include "calsel.h"
#include "measure.h"
#include "settings.h"
#include "placeholder.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

static font_t full[F_COUNT];
static void fonts_full(bool on) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(on ? full : NULL, F_COUNT);
}
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }

void scenario_menu(void) {
  printf("main menu\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);

  screen_reset(&screen_menu);
  sim_loop(0);
  SIM_CHECK(menu_bottom() <= SCR_H, "16 tiles and 3 headings fit without scrolling (the last tile ends at y %d of %d)", menu_bottom(), SCR_H);
  SIM_CHECK(sim_text_shown("MEASURE") && sim_text_shown("TOOLS") && sim_text_shown("SETUP") && sim_text_shown("Calibrate") && sim_text_shown("NO CAL"),
            "the three headings, the tiles' labels, NO CAL");
  shot("menu_nocal");

  // The jog: from Calibrate, back to Saved (the last MEASURE tile) and on; push opens
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);
  screen_reset(&screen_menu); sim_loop(0);
  shot("menu");
  sim_push(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_check, "calibrated: Antenna highlighted; a push opens Antenna Check");
  sim_back(); sim_loop(0);
  sim_turn(+1); sim_push(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_tune, "back on the menu with Antenna still highlighted; a turn and a push: Tune");
  sim_back(); sim_loop(0);

  // Touch: a tile opens; an empty place and a heading do nothing
  sim_tap(160, 32 + 18 + 65 + 30); sim_loop(0);               // the second MEASURE row's middle: Saved
  SIM_CHECK(screen_current() == &screen_saved, "a tap on Saved opens it");
  sim_back(); sim_loop(0);
  sim_tap(53, 32 + 18 + 30); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_check, "a tap on Antenna opens Antenna Check");
  sim_back(); sim_loop(0);
  sim_tap(266, 32 + 18 + 65 + 30); sim_loop(0);               // Charts' place... is the 5th tile's neighbour: empty
  sim_tap(160, 32 + 7); sim_loop(0);                          // the MEASURE heading
  SIM_CHECK(screen_current() == &screen_menu, "a tap on an empty place or a heading: nothing");
  sim_tap(160, 32 + 2 * 65 + 18 + 18 + 30); sim_loop(0);      // Coax test: a built-in module
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Coax Test"), "a tap on Coax test opens the Coax Test module");
  sim_back(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_menu, "BACK from it: the menu");

  // About, the last tile; BACK there returns
  for (int i = 0; i < 9; i++) sim_turn(+1);  // from Coax test, the tile tapped last
  sim_push(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_about, "the last tile, by the jog: About");
  shot("about");
  sim_back(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_menu, "BACK: the menu again");

  // TOOLS is what the user chose in Modules (owner, 2026-12-23)
  SIM_CHECK(sim_text_shown("Coax Test") && sim_text_shown("RLC Meter") && !sim_text_shown("Dip Finder"), "TOOLS at first: the five there were, and RLC Meter");
  screen_open(&screen_modules); sim_loop(0);
  SIM_CHECK(sim_text_shown("CHOOSE") && sim_text_shown("\xE2\x9C\x93 v1"), "Modules: those in TOOLS have a tick");
  shot("modules_ticks");
  int saved = sim_config_saves;
  sim_tap(130, 455); sim_loop(0);
  SIM_CHECK(sim_text_shown("DONE") && !sim_text_shown("OPEN") && sim_text_contains("Tick what you want"), "CHOOSE: the list picks TOOLS");
  sim_push(); sim_loop(0);
  SIM_CHECK(settings_tools() == 6 && sim_text_contains("TOOLS holds 6"), "a seventh: said so, nothing changes");
  shot("modules_choose_full");
  for (int i = 0; i < 4; i++) sim_turn(+1);                  // Filter Check (after the test module, Coax Test and Loss/Gain)
  sim_push(); sim_loop(0);
  SIM_CHECK(settings_tools() == 5 && settings_tool_at("FILT") < 0, "a push on Filter Check takes it out");
  sim_tap(160, SCR_STATUS_H + 5 + 25);  sim_loop(0);         // scrolled: the row at the top
  for (int i = 0; i < 8; i++) sim_turn(-1);
  sim_loop(0);
  while (settings_tools() > 5) { settings_tool_toggle(settings.tools[5]); }
  if (settings_tool_at("DIPS") < 0) sim_push();
  sim_loop(0);
  SIM_CHECK(settings_tool_at("DIPS") == settings_tools() - 1, "a push on Dip Finder puts it in, last");
  shot("modules_choose");
  SIM_CHECK(sim_config_saves == saved, "nothing is saved while choosing");
  sim_tap(160, 455); sim_loop(0);
  SIM_CHECK(sim_config_saves == saved + 1 && sim_text_shown("OPEN"), "DONE saves, and the list opens modules again");
  memcpy(settings.tools, "CABLCOAXLOSSCHOKRLCMDIPS", 24);
  sim_back(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_menu && sim_text_shown("Dip Finder") && !sim_text_shown("Filter Check"), "the menu shows them so");
  shot("menu_tools");
  sim_tap(266, 32 + 3 * 65 + 18 + 18 + 30); sim_loop(0);     // the sixth
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Dip Finder"), "its tile opens it");
  sim_back(); sim_loop(0);
  while (settings_tools()) settings_tool_toggle(settings.tools[0]);
  sim_loop(0);
  SIM_CHECK(!sim_text_shown("TOOLS") && sim_text_shown("SETUP") && sim_text_shown("Modules"), "none chosen: no TOOLS heading, SETUP moves up");
  shot("menu_notools");
  settings_tool_toggle("ZZZZ"); sim_loop(0);
  SIM_CHECK(sim_text_shown("ZZZZ"), "a card module that is not there now: its id, dimmed");
  memcpy(settings.tools, TOOLS_DEFAULT, sizeof settings.tools);

  // As a unit shows it without the font file: the fallback fonts
  fonts_full(false);
  screen_reset(&screen_menu); sim_loop(0);
  shot("menu_unit");
  fonts_full(true);

  settings.menu_style = 1;
  screen_reset(&screen_menu); sim_loop(0);
  shot("menu_labels");
  SIM_CHECK(sim_text_shown("Antenna") && sim_text_shown("USB drive"), "labels only: every tile in its place");
  settings.menu_style = 0;
  fonts_full(false);
}
