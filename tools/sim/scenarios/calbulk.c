/* GrimoireVNA: simulator scenario, bulk calibration (owner, 2026-12-21). GPL v3 or later. */
// Calibrate's Bands row, the band list, and the steps run on every ticked band:
//   - the list ticks HF the first time; a band and a whole group tick and clear; START keeps the choice;
//   - each step measures every ticked band, saying which; a wrong part is refused at the first band,
//     and the band is named; the card failing to keep a reading keeps the step;
//   - THRU measured or skipped, every band saved; the Bands row then says how many;
//   - a band calibration is used where it covers the sweep: Antenna Check on 20m reads CAL from it,
//     not ROUGH from Wide; BACK part way saves nothing; CLEAR twice deletes the band calibrations.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "calwizard.h"
#include "calbulk.h"
#include "calstore.h"
#include "calsel.h"
#include "settings.h"
#include "bands.h"
#include "measure.h"
#include "placeholder.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

static font_t full[F_COUNT];
static void fonts_full(void) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
}
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void tap_key(int x) { sim_tap(x, 455); }
#define BANDS_ROW_Y (31 + 7 + 4 * 50 + 25)   // Calibrate's fifth row
static int frames;                           // progress redraws seen during a run
static char seen_progress[64];
static void count_frames(void) {
  frames++;
  if (sim_text_contains("Measuring 20m, 2 of 2")) strcpy(seen_progress, "Measuring 20m, 2 of 2");
}

void scenario_calbulk(void) {
  printf("bulk calibration\n");
  sim_world_reset();
  placeholder_init();
  fonts_full();
  sim_add_cal("CAL00001.GVC", 1500000, 1000000000, CAL_KIND_WIDE, config._band_mode, false);   // Wide only, for now

  // Calibrate: the Bands row
  screen_reset(&screen_menu);
  screen_open(&screen_calibrate); sim_loop(0);
  SIM_CHECK(sim_text_shown("Bands") && sim_text_contains("Many bands at once"), "Calibrate has the Bands row, none yet");
  sim_tap(160, BANDS_ROW_Y); sim_tap(160, BANDS_ROW_Y);
  SIM_CHECK(screen_current() == &screen_cal_bands, "START on Bands: the band list");
  SIM_CHECK(sim_text_shown("HF") && sim_text_shown("10 of 10") && sim_text_shown("10 bands ticked"), "the first time, the HF group is ticked");
  shot("cal_bands");

  // Tick: the HF group off (all), then 40m and 20m
  sim_push();                                // the HF group's row: all off
  SIM_CHECK(sim_text_shown("0 of 10") && sim_text_shown("0 bands ticked") && sim_text_shown("BACK"), "the group's row clears its bands");
  for (int i = 0; i < 4; i++) sim_turn(+1);
  sim_push();                                // 40m (the fourth HF band)
  sim_turn(+1); sim_turn(+1); sim_push();    // 20m
  SIM_CHECK(sim_text_shown("2 bands ticked"), "40m and 20m ticked");
  shot("cal_bands_two");
  tap_key(270);                              // START
  SIM_CHECK(screen_current() == &screen_cal_step && calb_step() == CALW_OPEN && calb_bands() == 2 && sim_holds == 1,
            "START: the OPEN step on both bands, the store held");
  SIM_CHECK(settings.bulk_bands == ((1u << 3) | (1u << 5)), "the choice kept in Settings");
  SIM_CHECK(sim_text_shown("Calibrate bands") && sim_text_shown("2 bands ticked") && sim_text_shown("STEP 1 OF 4"), "the step screen says bands");
  shot("cal_bulk_open");

  // OPEN: both bands swept, the screen saying which
  frames = 0; seen_progress[0] = 0;
  void (*keep)(void) = calb_unit_progress;
  calb_unit_progress = count_frames;         // as the screen's own, counting
  sim_push();
  calb_unit_progress = keep;
  SIM_CHECK(calb_step() == CALW_SHORT && frames >= 2, "OPEN measured on both bands (%d redraws)", frames);

  // A LOAD at SHORT: refused at the first band, named
  sim_part = CALW_LOAD;
  sim_push();
  SIM_CHECK(calb_step() == CALW_SHORT && sim_text_contains("40m:") && sim_text_contains("That reads like a 50"),
            "a LOAD at SHORT: refused, the band named");
  shot("cal_bulk_wrong");
  sim_part = -1;

  // The card failing to keep a reading
  sim_spool_fail = 1;                        // the second band's
  sim_push();
  SIM_CHECK(calb_step() == CALW_SHORT && sim_text_contains("The card did not keep a reading"), "a reading not kept: the step stays");
  sim_push();
  SIM_CHECK(calb_step() == CALW_LOAD, "SHORT measured");
  sim_push();
  SIM_CHECK(calb_step() == CALW_THRU && sim_text_shown("SKIP"), "LOAD measured; THRU with SKIP");
  sim_turn(+1); sim_push();                  // SKIP
  SIM_CHECK(calb_step() == CALW_FINISHED && sim_bands == ((1u << 3) | (1u << 5)) && sim_holds == 0, "SKIP: both bands saved, the store free");
  SIM_CHECK(sim_text_contains("2 bands saved"), "it says so");
  shot("cal_bulk_done");
  sim_push();
  SIM_CHECK(screen_current() == &screen_calibrate, "OK: back on Calibrate");
  sim_loop(0);
  SIM_CHECK(sim_text_contains("2 bands, each over") && sim_text_shown("CALIBRATED"), "the Bands row: 2 bands, calibrated");
  shot("cal_list_bands");

  // Used where it covers the sweep: 20m from its band file, not Wide
  uint8_t kind = 0;
  freq_t lo, hi;
  band_sweep_edges(band_lo(5, settings.itu_region), band_hi(5, settings.itu_region), FREQUENCY_MIN, FREQUENCY_MAX, &lo, &hi);
  SIM_CHECK(measure_cal_for(lo, hi, &kind) == MEASURE_CAL_OK && kind == CAL_KIND_BAND, "Antenna Check's 20m sweep: calibrated by its band file");
  band_sweep_edges(band_lo(7, settings.itu_region), band_hi(7, settings.itu_region), FREQUENCY_MIN, FREQUENCY_MAX, &lo, &hi);
  SIM_CHECK(measure_cal_for(lo, hi, &kind) == MEASURE_CAL_ROUGH && kind == CAL_KIND_WIDE, "15m, not in the run: Wide, rough");

  // BACK part way: nothing new saved
  int saves = sim_saves;
  cal_step_open_bulk(1u << 7);
  sim_push();
  sim_back();
  SIM_CHECK(screen_current() == &screen_calibrate && sim_saves == saves && !(sim_bands & (1u << 7)) && sim_holds == 0,
            "BACK after OPEN: nothing saved, the store free");

  // CLEAR twice on the Bands row: the band calibrations deleted
  sim_tap(160, BANDS_ROW_Y);
  tap_key(160); tap_key(160);
  SIM_CHECK(sim_bands == 0 && sim_text_contains("Many bands at once"), "CLEAR twice: the band calibrations gone");
  (void)seen_progress;
}
