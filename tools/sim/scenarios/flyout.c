/* GrimoireVNA: simulator scenario, the menu a held key opens (owner, 2026-12-24). GPL v3 or later. */
// On every screen that has one: held it opens with the value in use marked, a tap takes an option, a
// tap elsewhere only closes it, a short tap still steps, the jog moves, takes and closes. Nothing of
// the display list may overflow with the fullest chart under the longest menu.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "text.h"
#include "calsel.h"
#include "cable.h"
#include "bands.h"
#include "settings.h"
#include "placeholder.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "screens/flyout.h"
#include "../fonts.h"
#include "../sim.h"
#include "touch.h"
#include "input_hw.h"

static font_t full[F_COUNT];
static void fonts_full(void) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
}
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); SIM_CHECK(!gfx_overflow(), "%s: all of it drawn", name); }
static void settle(void) { sim_loop(0); sim_loop(0); }
static void start(const screen_t *s) {
  sim_world_reset(); placeholder_init(); fonts_full();
  sim_add_cal("CAL00001.GVC", 1000000, 60000000, CAL_KIND_HF, config._band_mode, false);
  sim_add_cal("FULL.GVC", 100000, 900000000, CAL_KIND_FULL, config._band_mode, false);
  settings.last_band = 5;
  screen_reset(&screen_menu); screen_open(s); settle();
}
// The middle of option i of n in a menu opened over the keys
static int over_keys(int i, int n) { return gfx_height() - SCR_KEYS_H - 2 - (n - i) * 36 + 18; }

void scenario_flyout(void) {
  printf("flyout\n");
  // The menu comes while the finger is still down, and stays however long that is (owner, 2026-12-25)
  start(&screen_chart);
  sim_finger_down(100, 455, 6000);
  uint32_t t0 = sim_now();
  while (!sim_text_shown("Smith") && sim_now() < t0 + 5000) sim_loop(0);
  SIM_CHECK(sim_now() - t0 >= 500 && sim_now() - t0 < 600, "CHART held: the menu drawn after 0.5 s, the finger still down (%u ms)", (unsigned)(sim_now() - t0));
  while (sim_now() < t0 + 5900) sim_loop(0);
  SIM_CHECK(flyout_shown() && sim_text_shown("Smith"), "5.9 s on: still open");
  sim_advance(300); settle();
  SIM_CHECK(flyout_shown() && sim_text_shown("Smith"), "the finger lifted: still open");
  sim_tap(100, over_keys(1, 7)); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown("Return loss"), "and the next tap takes an option");
  // The same held over USB (`touch`, `release`); and by a program that never lets go
  for (int gone = 0; gone < 2; gone++) {
    start(&screen_chart);
    remote_touch_set(REMOTE_PRESS, 455, 319 - 100);
    for (t0 = sim_now(); sim_now() < t0 + 450;) sim_loop(0);
    SIM_CHECK(!flyout_shown() && sim_text_shown("SWR"), "held over USB, 0.45 s: nothing yet");
    while (sim_now() < t0 + 5000) sim_loop(0);
    SIM_CHECK(flyout_shown() && sim_text_shown("Smith"), "5 s: the menu, open since 0.5 s");
    if (!gone) remote_touch_set(REMOTE_RELEASE, 455, 319 - 100);
    else while (sim_now() < t0 + 10500) sim_loop(0);
    settle();
    SIM_CHECK(flyout_shown() && !ui_hold_due(), gone ? "no `release` for 10 s: let go by itself, sweeps go on" : "`release`: still open, sweeps go on");
    sim_tap(100, over_keys(1, 7)); settle();
    SIM_CHECK(!flyout_shown() && sim_text_shown("Return loss"), "a finger then takes an option");
  }
  // A key without a menu: what it did is drawn with the finger still down
  start(&screen_chart);
  sim_finger_down(30, 455, 3000);
  t0 = sim_now();
  while (screen_current() == &screen_chart && sim_now() < t0 + 2500) sim_loop(0);
  SIM_CHECK(screen_current() == &screen_menu && sim_now() - t0 < 100 && sim_text_shown("Antenna"), "BACK: the menu drawn as the finger lands (%u ms)", (unsigned)(sim_now() - t0));
  sim_advance(3200); settle();
  SIM_CHECK(screen_current() == &screen_menu, "the finger left there presses nothing on the new screen");

  // Charts: CHART
  start(&screen_chart);
  sim_finger_hold(100, 455); settle();
  SIM_CHECK(flyout_shown() && sim_text_shown("Smith") && sim_text_shown("S21 phase"), "CHART held: every chart listed");
  shot("flyout_chart");
  sim_tap(100, over_keys(4, 7)); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown("PHASE") && !sim_text_shown("Smith"), "a tap on S21 phase: that chart at once");
  sim_tap(100, 455); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown("TRACES"), "a short tap on CHART: the next one, as before");
  sim_finger_hold(100, 455); settle();
  sim_tap(300, 60); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown("TRACES"), "a tap outside: the menu gone, nothing changed");
  sim_finger_hold(100, 455); settle();
  sim_turn(-1); sim_turn(-1); sim_turn(-1); sim_push(); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown("R+jX"), "the jog in the menu: three up from Traces and a push, R and X");
  sim_finger_hold(100, 455); settle(); sim_back(); settle();
  SIM_CHECK(!flyout_shown() && screen_current() == &screen_chart, "a long push closes the menu, not the screen");
  sim_finger_hold(165, 455); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown("M2"), "MARKER has no menu: held, it is a tap");
  settings.chart_traces = 3 | 6 << 4 | 2 << 8 | 7 << 12;
  sim_finger_hold(100, 455); settle(); sim_tap(100, over_keys(5, 7)); settle();
  sim_port2 = SIM_P2_BANDPASS; settle();
  sim_finger_hold(100, 455); settle();
  shot("flyout_traces");                    // four traces under the menu: the fullest display list
  sim_tap(300, 60); settle();
  sim_tap(300, 455); settle();              // WIDE
  sim_finger_hold(160, 296); settle();
  SIM_CHECK(flyout_shown() && !sim_text_shown("Smith") && sim_text_shown("Traces"), "in landscape: the charts it has there");
  shot("flyout_landscape");
  sim_tap(160, over_keys(0, 6)); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown("SWR"), "landscape: SWR taken");

  // The keys that hide: held while hidden, a touch only brings them back
  start(&screen_chart);
  settings.keys_hide = SETTINGS_KEYS_BOTH; settings.keys_delay = 30;
  sim_advance(4000); settle();
  sim_finger_hold(100, 455); settle();
  SIM_CHECK(!flyout_shown(), "hidden keys: no menu from a key that is not seen");
  sim_finger_hold(100, 455); settle();
  sim_advance(5000); settle();
  SIM_CHECK(flyout_shown() && sim_text_shown("CHART"), "shown and held: the menu, and the keys stay under it");

  // The Range list: around the band, bandwidth, a trace
  start(&screen_chart);
  sim_tap(250, 455); settle();
  SIM_CHECK(screen_current() == &screen_chart_range, "SPAN: the Range list");
  sim_finger_hold(160, 31 + 5 * 33 + 16); settle();
  SIM_CHECK(flyout_shown() && sim_text_shown("4000 Hz") && sim_text_shown("30 Hz"), "BANDWIDTH held: the five widths");
  shot("flyout_bandwidth");
  sim_turn(+1); sim_push(); settle();
  SIM_CHECK(!flyout_shown() && config._bandwidth == BANDWIDTH_1000, "one down: 1000 Hz (%d)", config._bandwidth);
  sim_finger_hold(160, 31 + 9 * 33 + 16); settle();
  SIM_CHECK(flyout_shown() && sim_text_shown("PHASE") == false && sim_text_shown("S21 phase"), "a trace's row held: what it can show");
  shot("flyout_trace");
  sim_tap(300, 455); settle();
  sim_finger_hold(160, 31 + 16); settle();
  SIM_CHECK(screen_current() == &screen_keypad && !flyout_shown(), "START has a number to type: held, it is a tap");

  // Cable Check: ten coax types
  start(&screen_cable);
  sim_finger_hold(220, 455); settle();
  SIM_CHECK(flyout_shown() && sim_text_shown("LMR-400") && sim_text_shown("RG-59"), "COAX held: every type");
  shot("flyout_coax");
  sim_tap(220, over_keys(4, 10)); settle();
  SIM_CHECK(settings.coax_type == 4 && sim_text_shown("LMR-400"), "LMR-400 at once (%d)", settings.coax_type);
  sim_finger_hold(160, 40); settle();
  SIM_CHECK(flyout_shown(), "its row held: the same menu");
  sim_tap(5, 455); settle();
  SIM_CHECK(!flyout_shown() && screen_current() == &screen_cable, "a tap on MENU under an open menu only closes it");

  // Multi-band: GROUP. Tune: STEP. Antenna Check: MODE. Settings: the clock chip
  start(&screen_multi);
  sim_finger_hold(140, 455); settle();
  SIM_CHECK(flyout_shown(), "GROUP held");
  shot("flyout_group");
  sim_tap(140, over_keys(BAND_GROUP_LORA, BAND_GROUPS)); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown(text((text_id_t)band_group_name(BAND_GROUP_LORA))), "the third group taken");
  start(&screen_tune);
  sim_finger_hold(270, 50); settle();
  SIM_CHECK(flyout_shown() && sim_text_shown("100 Hz") && sim_text_shown("1 MHz"), "Tune's STEP held: five steps");
  shot("flyout_step");
  sim_tap(270, 50 + 18 + 4 * 36 + 18); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown("STEP 1 MHz"), "1 MHz at once");
  start(&screen_check);
  sim_finger_hold(290, 40); settle();
  SIM_CHECK(flyout_shown() && sim_text_shown("CW") && sim_text_shown("SSB"), "MODE held: the band's modes");
  shot("flyout_mode");
  sim_tap(290, 40 + 18 + 36 + 18); settle();
  SIM_CHECK(!flyout_shown() && sim_text_shown("CW"), "CW at once");
  start(&screen_settings);
  int chip = config._band_mode;
  sim_finger_hold(160, 31 + 11); settle();
  SIM_CHECK(flyout_shown() && sim_text_shown("SWC5351") && sim_text_shown("Si5351"), "the clock chip held: three chips");
  shot("flyout_chip");
  sim_tap(160, 31 + 11 + 18 + 18); settle();
  SIM_CHECK(config._band_mode == 0 && chip != 0 && sim_config_saves > 0, "Si5351 taken and saved");
  sim_finger_hold(160, 31 + 23 + 11); settle();
  SIM_CHECK(!flyout_shown(), "brightness has a number to type: no menu");

  // Another screen over an open menu: it is gone
  start(&screen_tune);
  sim_finger_hold(270, 50); settle();
  screen_back(); settle();
  SIM_CHECK(!flyout_shown(), "the screen left: its menu gone");
}
