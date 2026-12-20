/* GrimoireVNA: simulator scenario, the M0 screens: the minimal menu, the readout, About (T047). GPL v3 or later. */
// Screenshots with the full font set (as the font area will give it) and with the fallback fonts
// (what a unit shows until the font store, T141), the way between the screens, the readout's
// values on the simulated antenna, its calibration states, and its frequency and step.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "measure.h"
#include "placeholder.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "calsel.h"
#include "../sim.h"

static void hf_calibrated(void) { sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false); }

static font_t full[F_COUNT];
static void fonts_full(bool on) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(on ? full : NULL, F_COUNT);
}

static void shot(const char *name) {
  memset(sim_frame, 0, sizeof sim_frame);
  screen_draw(REDRAW_CLRSCR);               // as the screen stands: draws only if something changed
  sim_list_only = false;
  // Draw it whole for the picture: the screen again, fresh
  const screen_t *s = screen_current();
  s->draw(true, 0);
  sim_shot(name);
}

static void readout_checks(void) {
  // Calibrated on HF, at the default 14.200 MHz
  SIM_CHECK(screen_current() == &screen_readout, "push on the menu's first row opens the readout");
  SIM_CHECK(frequency0 == 14200000 && frequency1 == 14200000 && sweep_points == 21,
            "the readout sweeps 14.200 MHz alone, 21 points (%u..%u, %d)", (unsigned)frequency0, (unsigned)frequency1, sweep_points);
  SIM_CHECK(sim_text_shown("14.200.000") && sim_text_shown("1.44") && sim_text_shown("59.0 \xCE\xA9") && sim_text_shown("+17.6 \xCE\xA9"),
            "the simulated antenna reads SWR 1.44, R 59.0, X +17.6 at 14.200 MHz");
  SIM_CHECK(sim_text_shown("applied") && sim_text_shown("CAL") && !sim_text_shown("UNCALIBRATED"), "calibrated: no uncalibrated mark");
  shot("m0_readout");

  // The jog: next, then a bigger step
  sim_turn(+1);
  SIM_CHECK(frequency0 == 14210000 && sim_text_shown("14.210.000"), "a turn moves 10 kHz (%u)", (unsigned)frequency0);
  sim_push();
  SIM_CHECK(sim_text_shown("100 kHz"), "a push gives the next step");
  sim_turn(-1);
  SIM_CHECK(frequency0 == 14110000, "a turn back moves 100 kHz down (%u)", (unsigned)frequency0);

  // Until a sweep of the new frequency completes, no reading is shown for it
  input_event_t ev = { INPUT_TURN, +1, 0, 0, 0 };
  screen_event(&ev);
  screen_draw(0);
  SIM_CHECK(sim_text_shown("\xE2\x80\x93") && !sim_text_shown("1.44"), "a new frequency shows a dash until its sweep");
  sim_loop(0);
  SIM_CHECK(!sim_text_shown("\xE2\x80\x93"), "the sweep brings the reading");

  // Touch: + and - keys, STEP, MENU
  sim_tap(290, 455);
  SIM_CHECK(frequency0 == 14310000, "+ moves up by the step (%u)", (unsigned)frequency0);
  sim_tap(100, 455);
  SIM_CHECK(frequency0 == 14210000, "- moves down by the step (%u)", (unsigned)frequency0);
  sim_tap(190, 455);
  SIM_CHECK(sim_text_shown("1 MHz"), "STEP gives the next step");

  // No calibration: the SWR is marked, never rated
  sim_n_cals = 0;
  sim_loop(0);
  SIM_CHECK(sim_text_shown("UNCALIBRATED") && sim_text_shown("NO CAL") && sim_text_shown("none"), "uncalibrated: marked");
  shot("m0_readout_uncal");

  // Calibrated, but not here: 432 MHz is outside HF, and on a harmonic
  hf_calibrated();
  measure_set_range(432000000, 0, 21);
  screen_reset(&screen_menu);
  screen_open(&screen_readout);              // takes up the frequency being swept
  sim_loop(0);
  SIM_CHECK(frequency0 == 432000000 && sim_text_shown("none") && sim_text_shown("UNCALIBRATED") &&
            sim_text_shown("Harmonic: lower accuracy"), "outside the calibration's range: uncalibrated; above 290 MHz: harmonic");
  shot("m0_readout_harmonic");

  // Something else sweeps a range (Calibrate does): the readout comes back at its last frequency
  sim_back();
  measure_set_range(1500000, 31000000, 201);
  sim_loop(0);
  screen_open(&screen_readout);
  sim_loop(0);
  SIM_CHECK(screen_current() == &screen_readout && frequency0 == 432000000 && frequency1 == 432000000 && sweep_points == 21 &&
            sim_text_shown("432.000.000"), "after a sweep of a range, the readout opens at its last frequency (%u)", (unsigned)frequency0);
}

void scenario_m0(void) {
  printf("m0\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);
  hf_calibrated();

  screen_reset(&screen_menu);
  sim_loop(0);
  SIM_CHECK(sim_text_shown("Readout") && sim_text_shown("About"), "the menu lists the readout and About");
  shot("m0_menu");
  sim_turn(+1); sim_turn(+1); sim_turn(+1); sim_push();   // calibrated: the menu opens on Readout; About is three down
  SIM_CHECK(screen_current() == &screen_placeholder && screen_depth() == 2, "turn and push open About");
  shot("m0_about");
  sim_back();
  SIM_CHECK(screen_current() == &screen_menu, "a long push goes back to the menu");
  sim_turn(-1); sim_push();
  readout_checks();
  sim_back();
  SIM_CHECK(screen_current() == &screen_menu, "BACK on the readout returns to the menu");
  sim_tap(160, 31 + 15 + 90);                // the About row (the fourth): selects it
  sim_tap(160, 31 + 15 + 90);                // and again: opens it
  SIM_CHECK(screen_current() == &screen_placeholder, "two taps on About open it");
  sim_tap(160, 455);
  SIM_CHECK(screen_current() == &screen_menu, "BACK, the full-width key, returns");

  // What a unit shows today, with the fallback fonts
  fonts_full(false);
  sim_world_reset();
  hf_calibrated();
  screen_reset(&screen_menu);
  sim_loop(0);
  shot("m0_menu_unit");
  sim_push();
  shot("m0_readout_unit");
  sim_world_reset();
}
