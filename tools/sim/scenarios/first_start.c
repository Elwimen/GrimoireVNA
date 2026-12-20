/* GrimoireVNA: simulator scenario, the first start (T040). GPL v3 or later. */
// tasks.md T040, FR-007, FR-009: with no calibration readings are uncalibrated, there is no verdict
// and the menu points to Calibrate; with no SD card Calibrate says a card is needed; a card whose
// calibration was made on another unit leaves readings uncalibrated; and one made with another
// clock chip setting is used, marked rough. The state comes from calsel over the card's list, as on
// the unit (sim_measure.c).
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "calsel.h"
#include "placeholder.h"
#include "screens/screens.h"
#include "../sim.h"

// Antenna Check on 20m (the band a fresh unit opens on, inside the HF calibrations below)
static bool readout_uncalibrated(void) {
  return sim_text_shown("UNCALIBRATED") && sim_text_shown("NO CAL") && sim_text_contains("No verdict without a calibration");
}

static void open_readout(void) {
  screen_reset(&screen_menu);
  screen_open(&screen_check);
  sim_loop(0); sim_loop(0);
}

void scenario_first_start(void) {
  printf("first start\n");
  sim_world_reset();
  placeholder_init();

  // Nothing on the card
  screen_reset(&screen_menu);
  sim_loop(0);
  sim_push();
  SIM_CHECK(screen_current() == &screen_calibrate, "no calibration: the menu points to Calibrate");
  open_readout();
  SIM_CHECK(readout_uncalibrated(), "no calibration: the reading is uncalibrated, marked, no verdict");

  // No card at all
  sim_card = false;
  screen_reset(&screen_menu);
  screen_open(&screen_calibrate);
  sim_loop(0);
  SIM_CHECK(sim_text_shown("Insert an SD card"), "no card: Calibrate says a card is needed");
  open_readout();
  SIM_CHECK(readout_uncalibrated(), "no card: uncalibrated");

  // Only another unit's calibration (HF, covering 20m)
  sim_card = true;
  sim_add_cal("CAL00007.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, true);
  open_readout();
  SIM_CHECK(readout_uncalibrated(), "another unit's calibration: uncalibrated");
  screen_reset(&screen_menu);
  sim_loop(0);
  sim_push();
  SIM_CHECK(screen_current() == &screen_calibrate && sim_text_shown("OTHER UNIT"), "the menu still points to Calibrate, which lists it, not used");

  // This unit's, made with another clock chip setting: used, rough
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode == 0 ? 1 : 0, false);
  open_readout();
  SIM_CHECK(!sim_text_shown("UNCALIBRATED") && sim_text_shown("ROUGH"), "another chip setting: used, rough (ROUGH in the status bar)");
  sim_world_reset();
}
