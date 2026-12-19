/* GrimoireVNA: simulator scenario, the placeholder screen (T034; was tools/sim/screens.c). GPL v3 or later. */
// The placeholder in its three calibration states, and its turn to portrait either way up.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "placeholder.h"
#include "uiflags.h"
#include "../sim.h"

static void shoot(const char *name) {
  memset(sim_frame, 0, sizeof sim_frame);
  screen_draw(REDRAW_CLRSCR);
  sim_shot(name);
}

void scenario_placeholder(void) {
  printf("placeholder\n");
  sim_world_reset();                       // the default sweep, no calibration
  placeholder_init();
  screen_reset(&screen_placeholder);
  SIM_CHECK(sim_rotation == 3, "the placeholder must turn the panel to portrait, ports on top (rotation %d)", sim_rotation);
  shoot("placeholder_uncalibrated");
  // Calibrated on HF, 21 points, a lower battery
  frequency0 = 1000000; frequency1 = 30000000; sweep_points = 21; sim_cal = 2; sim_vbat = 3870;
  shoot("placeholder_calibrated");
  // Rough calibration (Wide, or a chip changed), no battery reading
  sim_cal = 1; sim_vbat = -1;
  shoot("placeholder_rough");
  // The other portrait way up, as Settings stores it
  config._reserved[1] |= UI_FLAG_ROT_ALT;
  placeholder_landscape(false);
  SIM_CHECK(sim_rotation == 1, "the flipped setting must turn the panel the other portrait way (rotation %d)", sim_rotation);
  sim_world_reset();
  placeholder_landscape(false);
}
