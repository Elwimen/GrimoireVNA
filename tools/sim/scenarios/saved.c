/* GrimoireVNA: simulator scenario, saved results (T054 for T063). GPL v3 or later. */
// FR-015, on the simulated antenna with an HF calibration and the simulator's card (sim_measure.c):
//   - Antenna Check's SAVE keeps the result and opens Saved Results on it, saying so;
//   - the row: its number and band, when, its best SWR and where;
//   - COMPARE: Antenna Check on its band, the saved curve under the live one, BAND reading CLEAR;
//     CLEAR takes it away; another band takes it away;
//   - without a card SAVE says one is needed; DELETE asks again; the list keeps the newest 16.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "text.h"
#include "calsel.h"
#include "measure.h"
#include "settings.h"
#include "results.h"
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
static void settle(void) { sim_loop(0); sim_loop(0); }
static void key_tap(int x) { sim_tap(x, 455); settle(); }

void scenario_saved(void) {
  printf("saved results\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);

  // SAVE on 20m: kept, and Saved Results on it
  screen_reset(&screen_menu);
  screen_open(&screen_check); settle();
  key_tap(288);
  SIM_CHECK(screen_current() == &screen_saved && sim_text_contains("Saved as #1.") && sim_text_shown("#1  20m"),
            "SAVE: kept as #1, and Saved Results on it");
  SIM_CHECK(sim_text_shown("1.18") && sim_text_shown("at 14.074") && sim_text_shown("2025-12-20 13:20"), "its best SWR, where, and when");
  shot("saved_one");

  // COMPARE: back on Antenna Check with the saved curve; CLEAR takes it away
  key_tap(260);
  SIM_CHECK(screen_current() == &screen_check && sim_text_shown("CLEAR") && sim_text_shown("SAVED") && screen_depth() == 2,
            "COMPARE: the Antenna Check SAVE came from, BAND reading CLEAR (SAVED)");
  shot("check_compare");
  key_tap(160);
  SIM_CHECK(sim_text_shown("BAND") && sim_text_shown("20m") && !sim_text_shown("CLEAR"), "CLEAR: the saved curve gone, BAND again");

  // From the menu: COMPARE opens Antenna Check; another band takes the curve away
  key_tap(33);
  screen_open(&screen_saved); settle();
  key_tap(260);
  SIM_CHECK(screen_current() == &screen_check && screen_depth() == 3 && sim_text_shown("CLEAR"), "from the menu: COMPARE opens Antenna Check on it");
  // T081: the chart shows the same saved curve under its live one, on SWR and return loss
  settings.range_lo = 13500000; settings.range_hi = 15000000;   // a chart wider than the saved sweep: the curve on its own part of it
  screen_open(&screen_chart); settle(); settle();
  shot("chart_compare_wider");
  sim_back(); settle();
  settings.range_lo = 13825000; settings.range_hi = 14525000;
  screen_open(&screen_chart); settle(); settle();
  SIM_CHECK(sim_text_shown("SAVED 12-20 13:20"), "the chart: SAVED and when, in the legend (SWR)");
  shot("chart_compare");
  sim_tap(95, 455); settle();                                  // CHART: return loss
  SIM_CHECK(sim_text_shown("SAVED 12-20 13:20"), "return loss: the saved curve too");
  sim_tap(95, 455); settle();                                  // R and X: the saved curve holds no R or X
  SIM_CHECK(!sim_text_contains("SAVED"), "R and X: no saved curve (it holds the SWR only)");
  sim_back(); settle();
  key_tap(236);
  SIM_CHECK(sim_text_shown("17m") && !sim_text_shown("CLEAR"), "\xE2\x96\xB6 to 17m: the saved curve goes");
  key_tap(33);
  SIM_CHECK(screen_current() == &screen_saved, "MENU there: back to Saved Results");

  // The card taken out after the calibration was read (it stays in use until the range changes):
  // SAVE is offered, and says a card is needed
  key_tap(40);
  screen_open(&screen_check); settle();
  sim_card = false; sim_cal = MEASURE_CAL_OK;
  key_tap(288);
  SIM_CHECK(screen_current() == &screen_saved && sim_text_contains("Not saved: no SD card."), "no card: SAVE says one is needed");
  shot("saved_no_card");
  sim_card = true; sim_cal = -1;

  // DELETE asks again; then the list is empty
  key_tap(40); key_tap(33);
  screen_open(&screen_saved); settle();
  key_tap(160);
  SIM_CHECK(sim_text_shown("DELETE?") && sim_text_shown("#1  20m"), "DELETE: asks again");
  key_tap(160);
  SIM_CHECK(!sim_text_shown("#1  20m") && sim_text_contains("Nothing saved yet."), "DELETE?: gone, and the list says how to save");

  // More than the list holds: the newest 16
  for (int i = 0; i < 18; i++) {
    result_t r;
    memset(&r, 0, sizeof r);
    r.band = (uint8_t)(i % 10); r.curve_n = 2; r.best_swr100 = 150; r.f_best = 7100000;
    results_save(&r);
  }
  key_tap(40);
  screen_open(&screen_saved); settle();
  SIM_CHECK(sim_text_shown("#18  15m") && sim_text_contains("The newest 16 are listed."), "18 on the card (numbered from 1 again: the card was empty): the newest first, 16 listed");
  shot("saved_many");
  fonts_full(false);
}
