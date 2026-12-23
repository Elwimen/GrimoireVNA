/* GrimoireVNA: simulator scenario, calibrating (T039, T046). GPL v3 or later. */
// tasks.md T039: the wizard refuses a wrong part, BACK keeps the old calibration, THRU is optional,
// done saves; with the Calibrate list around it: the menu points to Calibrate before there is a
// calibration (FR-007), a calibration shows CALIBRATED with its date, CLEAR pressed twice deletes it,
// without a card nothing starts, another unit's calibration and a changed clock chip are shown.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "calwizard.h"
#include "calbulk.h"
#include "measure.h"
#include "calsel.h"
#include "placeholder.h"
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
static void shot(const char *name) {
  memset(sim_frame, 0, sizeof sim_frame);
  screen_current()->draw(true, 0);
  sim_shot(name);
}
// The keys along the bottom, by position: MENU | CLEAR | START on the list, BACK | ... | MEASURE on a step
static void tap_key(int x) { sim_tap(x, 455); }

void scenario_calibrate(void) {
  printf("calibrate\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);

  // Before any calibration the menu's highlight is on Calibrate
  screen_reset(&screen_menu);
  sim_loop(0);
  sim_push();
  SIM_CHECK(screen_current() == &screen_calibrate, "with no calibration, a push on the menu opens Calibrate (FR-007)");
  SIM_CHECK(sim_text_shown("HF") && sim_text_shown("VHF / UHF") && sim_text_shown("LoRa / 33cm") && sim_text_shown("Full range") &&
            sim_text_shown("0.1 \xE2\x80\x93 900 MHz") && sim_text_shown("NONE") && sim_text_shown("SD OK"), "the four ranges, none calibrated, the card in");
  shot("cal_list_empty");

  // HF: OPEN, a LOAD at the SHORT step (refused), SHORT, LOAD, THRU skipped
  sim_push();
  SIM_CHECK(screen_current() == &screen_cal_step && calw_step() == CALW_OPEN && sim_holds == 1, "START on HF: the OPEN step, the store held");
  SIM_CHECK(sim_text_shown("STEP 1 OF 4") && sim_text_shown("1.5 \xE2\x80\x93 31 MHz"), "step 1 of 4, on 1.5-31 MHz");
  shot("cal_step_open");
  sim_push();
  sim_part = CALW_LOAD;
  sim_push();
  SIM_CHECK(calw_step() == CALW_SHORT && sim_text_contains("That reads like a 50") && sim_text_contains("LOAD"),
            "a LOAD on at the SHORT step is refused, and named");
  shot("cal_step_wrong");
  sim_part = -1;
  sim_push(); sim_push();
  SIM_CHECK(calw_step() == CALW_THRU && sim_text_shown("SKIP") && sim_text_shown("Attach the THRU to PORT 2"), "THRU: optional, with SKIP");
  shot("cal_step_thru");
  sim_turn(+1); sim_push();                  // the jog: onto SKIP, push
  SIM_CHECK(calw_step() == CALW_FINISHED && sim_saves == 1 && sim_text_shown("Calibrated") &&
            sim_text_contains("Saved to the card."), "SKIP: saved, and it says so");
  shot("cal_done");
  sim_push();
  SIM_CHECK(screen_current() == &screen_calibrate && sim_text_shown("CALIBRATED") && sim_text_shown("2025-12-19 20:40"),
            "OK: back on the list, HF calibrated with its date");
  shot("cal_list_hf");

  // BACK part way keeps the old calibration
  sim_push(); sim_push();                    // START HF, OPEN measured
  sim_back();
  SIM_CHECK(screen_current() == &screen_calibrate && sim_saves == 1 && sim_n_cals == 1 && sim_holds == 0,
            "BACK at the SHORT step: nothing saved, the old one stays, the store released");

  // VHF/UHF with THRU measured, by touch
  sim_tap(160, 31 + 7 + 75);                 // the VHF/UHF row: select
  sim_tap(160, 31 + 7 + 75);                 // again: START
  SIM_CHECK(screen_current() == &screen_cal_step && calw_range() == CALW_VHF_UHF, "two taps on VHF/UHF start it");
  for (int i = 0; i < 3; i++) tap_key(250);  // MEASURE: OPEN, SHORT, LOAD
  tap_key(250);                              // MEASURE on THRU
  SIM_CHECK(calw_step() == CALW_FINISHED && calw_done_mask() == 15 && sim_n_cals == 2, "THRU measured: saved with all four steps");
  tap_key(160);                              // OK

  // CLEAR twice deletes the selected row's calibration
  sim_world_reset();
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, 1, false);
  sim_add_cal("CAL00002.GVC", 45000000, 475000000, CAL_KIND_VHF_UHF, 0, false);   // made with the Si5351 setting
  sim_add_cal("CAL00007.GVC", 1500000, 31000000, CAL_KIND_HF, 1, true);           // another unit's
  config._band_mode = 1;
  screen_reset(&screen_menu);
  screen_open(&screen_calibrate);
  sim_loop(0);
  SIM_CHECK(sim_text_shown("CHIP CHANGED") && sim_text_shown("readings rough") && sim_text_shown("OTHER UNIT") &&
            sim_text_shown("CAL00007.GVC") && sim_text_shown("not used"), "a changed chip and another unit's calibration are shown");
  shot("cal_list_states");
  tap_key(130);
  SIM_CHECK(sim_n_cals == 3 && sim_text_shown("CLEAR?") && sim_text_shown("CLEAR again to delete it."), "CLEAR once: asks again");
  tap_key(130);
  SIM_CHECK(sim_n_cals == 2 && !sim_text_shown("2025-12-19 20:40"), "CLEAR twice: HF's calibration deleted");

  // No card: nothing starts
  sim_card = false;
  screen_reset(&screen_menu);
  screen_open(&screen_calibrate);
  sim_loop(0);
  SIM_CHECK(sim_text_shown("Insert an SD card") && sim_text_shown("NO CARD") && sim_text_shown("NO SD"), "without a card it says so");
  sim_push(); tap_key(270);
  SIM_CHECK(screen_current() == &screen_calibrate, "and START does nothing");
  shot("cal_list_no_card");

  // A save the card does not take
  sim_card = true;
  screen_reset(&screen_menu);
  screen_open(&screen_calibrate);
  sim_loop(0);
  sim_push(); sim_push(); sim_push(); sim_push();
  sim_card = false;
  sim_turn(+1); sim_push();
  SIM_CHECK(calw_step() == CALW_FINISHED && calw_saved() != 0 && sim_text_contains("Not saved"),
            "a save that fails says so");

  // A battery too low to finish the save (T049)
  sim_card = true;
  screen_reset(&screen_menu);
  screen_open(&screen_calibrate);
  sim_loop(0);
  sim_push(); sim_push(); sim_push(); sim_push();
  sim_vbat = 3200;
  sim_turn(+1); sim_push();
  SIM_CHECK(calw_step() == CALW_FINISHED && calw_saved() == CALFILES_LOW_BATTERY && sim_text_contains("battery is too low"),
            "a battery too low: not saved, and it says why");
  sim_vbat = 4120;

  // What a unit shows today, with the fallback fonts
  fonts_full(false);
  sim_world_reset();
  screen_reset(&screen_menu);
  screen_open(&screen_calibrate);
  sim_loop(0);
  sim_push();
  sim_loop(0);
  shot("cal_step_open_unit");
  calw_abort();
  sim_world_reset();

  // The full range (owner, 2026-12-23): 100 kHz to 900 MHz in 1,001 points, five sweeps for each part put on once
  sim_world_reset(); fonts_full(true);
  screen_reset(&screen_menu); screen_open(&screen_calibrate); sim_loop(0);
  for (int k = 0; k < 3; k++) sim_turn(+1);
  sim_push();
  SIM_CHECK(screen_current() == &screen_cal_step && calb_step() == CALW_OPEN && calb_bands() == 5 && sim_text_shown("Calibrate Full range") &&
            sim_text_shown("0.1 \xE2\x80\x93 900 MHz") && sim_text_shown("1001 points"), "START on Full range: the steps, 1001 points");
  shot("cal_full_open");
  sim_push(); sim_part = CALW_LOAD; sim_push();
  SIM_CHECK(calb_step() == CALW_SHORT && sim_text_contains("That reads like a 50") && !sim_text_contains(": That"), "a LOAD at the SHORT step: refused, no band named");
  sim_part = -1;
  sim_push(); sim_push();
  SIM_CHECK(calb_step() == CALW_THRU, "OPEN, SHORT and LOAD on every part");
  int saves0 = sim_saves;
  sim_push();
  SIM_CHECK(calb_step() == CALW_FINISHED && sim_full_parts == 5 && sim_saves == saves0 + 1 && sim_text_contains("Saved to the card."), "THRU: five parts that join up, one calibration saved (%d)", sim_full_parts);
  sim_push();
  SIM_CHECK(screen_current() == &screen_calibrate && sim_text_shown("CALIBRATED"), "OK: the list, the full range calibrated");
  shot("cal_list_full");
  uint8_t kind;
  SIM_CHECK(measure_cal_for(100000, 900000000, &kind) == MEASURE_CAL_OK && kind == CAL_KIND_FULL, "a sweep of all of it: calibrated, not rough");
  sim_world_reset();
}
