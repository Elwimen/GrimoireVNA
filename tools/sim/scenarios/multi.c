/* GrimoireVNA: simulator scenario, Multi-band Scan (T054 for T062). GPL v3 or later. */
// FR-014, Story 2 scenario 5, on the simulated antenna (sim_measure.c: Z = 59 + j140 (f - 14.074 MHz))
// with an HF calibration:
//   - it scans the group of the band in use, one band per sweep (51 points over its edges), and
//     each band shows its best SWR, where, and the rating; 20m's best is 1.18 at 14.074 MHz;
//   - a band no calibration covers is not swept: NO CAL (VHF / UHF here);
//   - GROUP takes the next group and scans it; the jog passes the last band onto the key bar;
//   - a push on a band opens Antenna Check on it.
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
static void scan_all(void) { for (int i = 0; i < 14; i++) sim_loop(0); }

void scenario_multi(void) {
  printf("multi-band scan\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);

  screen_reset(&screen_menu);
  screen_open(&screen_multi);
  SIM_CHECK(sweep_points == 51 && frequency0 == 1810000 && frequency1 == 2000000,
            "no band yet: HF, 160m swept first, 51 points over Region 1's edges (%u..%u)", (unsigned)frequency0, (unsigned)frequency1);
  sim_loop(0);
  SIM_CHECK(sim_text_shown("scanning") && sim_text_shown("waiting"), "160m done, the next scanning, the rest waiting");
  scan_all();
  SIM_CHECK(!sim_text_shown("scanning") && !sim_text_shown("waiting") && sim_text_shown("SCAN"), "every HF band scanned, SCAN usable again");
  SIM_CHECK(sim_text_shown("best at 14.074 MHz") && sim_text_shown("1.18") && sim_text_shown("EXCELLENT"),
            "20m: best 1.18 at 14.074 MHz, EXCELLENT");
  shot("multi_hf");

  // The jog: down the bands to 20m, push: Antenna Check on it; MENU there: back to the scan
  for (int i = 0; i < 5; i++) sim_turn(+1);
  sim_push(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_check && settings.last_band == 5 && sim_text_shown("20m"), "a push on 20m: Antenna Check on 20m");
  sim_tap(33, 455); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_multi && sim_text_shown("best at 14.074 MHz"), "MENU there: back to the scan, as it was");

  // GROUP: VHF / UHF, which no calibration covers
  sim_tap(160, 455); scan_all();
  SIM_CHECK(sim_text_shown("VHF / UHF") && sim_text_shown("NO CAL") && sim_text_shown("no calibration: not scanned") && !sim_text_shown("scanning"),
            "GROUP: VHF / UHF, every band NO CAL, not swept");
  shot("multi_vhf");

  // Past the last band, the key bar: GROUP by the jog
  for (int i = 0; i < 6; i++) sim_turn(+1);
  sim_turn(+1); sim_push(); scan_all();
  SIM_CHECK(sim_text_shown("LoRa / ISM"), "the jog past the last band onto the keys, GROUP pushed: LoRa / ISM");
  fonts_full(false);
}
