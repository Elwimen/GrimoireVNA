/* GrimoireVNA: simulator scenario, touch calibration and test (T071). GPL v3 or later. */
// On the simulator's panel (hw_quirks.c: its true calibration fixed at the world's reset, so a
// wrong firmware calibration does not move where a finger lands):
//   - a calibration knocked 300 counts off: a tap on a test cross lands far from it;
//   - CALIBRATE, the two crosses tapped: the readings are the panel's own (within a count or two),
//     the test cross is hit, SAVE writes the record;
//   - BACK without SAVE puts the old calibration back; the jog gives up half way;
//   - the same point tapped twice is refused;
//   - flipped, the crosses are in the other corners, and the calibration comes out the same.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "placeholder.h"
#include "uiflags.h"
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
static void key_tap(int k) { sim_tap(k == 0 ? 50 : k == 1 ? 155 : 265, 455); settle(); }   // BACK, CALIBRATE, SAVE
uint32_t touchcal_cov_state(void);

// The calibration crosses in portrait, as touchcal.c puts them
static void cross_at(int i, int *x, int *y) {
  int lx = i ? 480 - 1 - 16 : 16, ly = i ? 320 - 1 - 16 : 16;
  if (UI_FLAGS & UI_FLAG_ROT_ALT) { *x = ly; *y = 480 - 1 - lx; }
  else                            { *x = 320 - 1 - ly; *y = lx; }
}
static void calibrate_by_taps(void) {
  int x, y;
  key_tap(1);
  cross_at(0, &x, &y); sim_tap(x, y); settle();
  cross_at(1, &x, &y); sim_tap(x, y); settle();
}
// Within about a pixel and a half: a pixel spans about 7 raw counts across and 10 down, and a
// finger on a cross's pixel gives any reading in that span (the model gives the span's top)
static bool near_truth(const int16_t *truth) {
  for (int i = 0; i < 4; i++) if (config._touch_cal[i] < truth[i] - 12 || config._touch_cal[i] > truth[i] + 12) return false;
  return true;
}

void scenario_touchcal(void) {
  printf("touch calibration\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);
  int16_t truth[4];
  memcpy(truth, config._touch_cal, sizeof truth);

  // A calibration knocked off: taps land wrong
  config._touch_cal[0] += 300; config._touch_cal[1] += 300;
  int16_t wrong[4];
  memcpy(wrong, config._touch_cal, sizeof wrong);
  screen_reset(&screen_touchcal); settle();
  shot("touchcal_test");
  sim_tap(160, 150); settle();               // the first test cross
  SIM_CHECK(!sim_text_shown("0 px from the cross") && !sim_text_shown("1 px from the cross"), "with the calibration off, the tap lands away from the cross");
  shot("touchcal_off");

  // CALIBRATE: the two crosses
  key_tap(1);
  shot("touchcal_first");
  int x, y;
  cross_at(0, &x, &y); sim_tap(x, y); settle();
  shot("touchcal_second");
  cross_at(1, &x, &y); sim_tap(x, y); settle();
  SIM_CHECK(near_truth(truth), "the crosses give the panel's calibration (%d %d %d %d, true %d %d %d %d)",
            config._touch_cal[0], config._touch_cal[1], config._touch_cal[2], config._touch_cal[3], truth[0], truth[1], truth[2], truth[3]);
  sim_tap(160, 150); settle();
  SIM_CHECK(sim_text_shown("0 px from the cross") || sim_text_shown("1 px from the cross") || sim_text_shown("2 px from the cross"),
            "the new calibration in use: the test cross is hit");
  SIM_CHECK(sim_text_contains("SAVE keeps it"), "it says SAVE keeps it");
  shot("touchcal_new");
  {                                           // the note ends above the key bar, in both font sets
    for (int f = 1; f >= 0; f--) {
      fonts_full(f);
      memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0);
      int w = sim_frame_w(), bg = sim_frame[(SCR_KEYS_Y - 1) * w], ok = 1;
      for (int yy = SCR_KEYS_Y - 6; yy < SCR_KEYS_Y; yy++) for (int xx = 0; xx < w; xx++) ok &= sim_frame[yy * w + xx] == bg;
      SIM_CHECK(ok, "the note ends above the key bar (%s fonts)", f ? "full" : "fallback");
    }
    fonts_full(true);
  }

  // BACK without SAVE: the old one again
  int saves = sim_config_saves;
  key_tap(0);
  SIM_CHECK(!memcmp(config._touch_cal, wrong, sizeof wrong) && sim_config_saves == saves, "BACK without SAVE: the old calibration, nothing saved");

  // Again, and SAVE
  screen_reset(&screen_touchcal); settle();
  calibrate_by_taps();
  key_tap(2);
  SIM_CHECK(near_truth(truth) && sim_config_saves == saves + 1 && sim_text_shown("Saved."), "SAVE: kept and written");
  key_tap(0);
  SIM_CHECK(near_truth(truth), "BACK after SAVE keeps it");

  // The same point twice: refused, the first cross again
  screen_reset(&screen_touchcal); settle();
  key_tap(1);
  cross_at(0, &x, &y); sim_tap(x, y); settle(); sim_tap(x, y); settle();
  SIM_CHECK(sim_text_contains("too close together") && (touchcal_cov_state() & 3) == 1 && near_truth(truth),
            "the same point twice: refused, the first cross again, the calibration unchanged");
  shot("touchcal_too_close");

  // The jog gives up half way
  sim_back(); settle();
  SIM_CHECK((touchcal_cov_state() & 3) == 0 && near_truth(truth) && screen_current() == &screen_touchcal, "a long push gives up: the test page, unchanged");

  // Flipped: the crosses in the other corners, the same calibration
  UI_FLAGS |= UI_FLAG_ROT_ALT;
  placeholder_landscape(false);
  config._touch_cal[2] -= 200;
  screen_reset(&screen_touchcal); settle();
  calibrate_by_taps();
  SIM_CHECK(near_truth(truth), "flipped: the same calibration from the other corners (%d %d %d %d)",
            config._touch_cal[0], config._touch_cal[1], config._touch_cal[2], config._touch_cal[3]);
  key_tap(0);
  sim_world_reset();
  placeholder_landscape(false);
}
