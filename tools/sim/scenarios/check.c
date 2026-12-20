/* GrimoireVNA: simulator scenario, Antenna Check (T054 for T058). GPL v3 or later. */
// FR-010, FR-012, Story 2 scenarios 1-3 and 6, on the simulated antenna (sim_measure.c: Z = 59 +
// j140 (f - 14.074 MHz), best SWR 1.18 at 14.074 MHz) with an HF calibration, Region 1:
//   - 20m opens on its centre: the SWR at the target rated, BEST and where, the 2:1 width, both
//     edges, and the hint (shorten, by how far in kHz);
//   - the jog moves the target, and past the band's top steps to the next band; a push steps the
//     MODE through the band plan (CW, digital, SSB, AM on 20m in Region 1), then KEYS: the frame
//     on the key bar, where ▶ steps the band and a long push leaves;
//   - touch: ◀ ▶, a tap on MODE, a tap on the target types it; a frequency in no band opens a
//     custom range around it;
//   - uncalibrated: marked, no rating and no hint, and CAL opens Calibrate;
//   - the band is kept for the next time, and saved when it changed.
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
static void settle(void) { sim_loop(0); sim_loop(0); }
static void key_tap(int k) {                // MENU ◀ BAND ▶ SAVE/CAL, as the board lays them out
  static const int x[5] = { 33, 85, 160, 236, 288 };
  sim_tap(x[k], 455);
  settle();
}

#define TARGET_TAP_Y (SCR_STATUS_H + 12)    // the TARGET line
// Keys on the keypad (keypad.c's board layout): 7 8 9 MHz / 4 5 6 kHz / 1 2 3 Hz / . 0 DEL ENTER
static void type(const char *s) {
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
}

static void open_check(void) {
  screen_reset(&screen_menu);
  screen_open(&screen_check);
  settle();
}

void scenario_check(void) {
  printf("antenna check\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);

  // 20m on its centre (no band yet: 20m), Region 1: 14.000-14.350 MHz, swept 13.825-14.525
  open_check();
  SIM_CHECK(frequency0 == 13825000 && frequency1 == 14525000 && sweep_points == 201,
            "20m swept with half a band each side, 201 points (%u..%u, %d)", (unsigned)frequency0, (unsigned)frequency1, sweep_points);
  SIM_CHECK(sim_text_shown("20m") && sim_text_shown("CAL") && sim_text_shown("14.175 MHz") && sim_text_shown("BAND"),
            "the band, CAL, the target on the band's centre, MODE BAND");
  SIM_CHECK(sim_text_shown("1.36") && sim_text_shown("GOOD") && sim_text_shown("59.0 + j14.1 \xCE\xA9"),
            "SWR 1.36 at the target, rated GOOD, the impedance");
  SIM_CHECK(sim_text_shown("1.18") && sim_text_shown("at 14.074") && sim_text_contains("Shorten: best is 101 kHz low"),
            "BEST 1.18 at 14.074, and shorten: best is 101 kHz low");
  shot("check_cal");

  // The jog: the target, then the MODE through the band plan
  sim_turn(+1);
  SIM_CHECK(sim_text_shown("14.182 MHz"), "a turn moves the target by 1/50 of the band (7 kHz)");
  sim_push(); settle();
  SIM_CHECK(sim_text_shown("CW") && sim_text_shown("14.035 MHz") && sim_text_contains("Resonant at the target"),
            "a push: CW, 14.035 MHz in Region 1; the best point 39 kHz away is within 0.3 %%: resonant");
  sim_push(); sim_push(); sim_push(); settle();
  SIM_CHECK(sim_text_shown("AM") && sim_text_shown("14.286 MHz"), "DIGITAL, SSB, then AM (14.286 MHz)");
  sim_push(); settle();
  shot("check_keys");
  // KEYS: the frame starts on the main key, SAVE; a turn walks the usable keys and the help mark
  sim_turn(+1); sim_turn(+1); sim_turn(+1); sim_turn(+1); sim_turn(+1); sim_push(); settle();   // from SAVE: the help mark, MENU, ◀, BAND, ▶
  SIM_CHECK(sim_text_shown("17m") && frequency0 == 18018000, "KEYS: walked to \xE2\x96\xB6 and pushed: 17m (%u)", (unsigned)frequency0);
  sim_back(); settle();
  SIM_CHECK(screen_current() == &screen_check, "a long push leaves the key bar, the screen stays");
  sim_push(); settle();
  SIM_CHECK(sim_text_shown("BAND") && sim_text_shown("18.118 MHz"), "the push after KEYS: BAND again, the centre of 17m");

  // Past the top of the band: the next one
  for (int i = 0; i < 26; i++) sim_turn(+1);
  settle();
  SIM_CHECK(sim_text_shown("15m") && sim_text_shown("21.000 MHz"), "turning past 17m's top: 15m, from its bottom");

  // Touch: ◀, a tap on MODE, a tap on the target types it
  key_tap(1);
  SIM_CHECK(sim_text_shown("17m"), "\xE2\x97\x80: back to 17m");
  sim_tap(290, TARGET_TAP_Y); settle();
  SIM_CHECK(sim_text_shown("CW") && sim_text_shown("18.084 MHz"), "a tap on MODE: CW on 17m");
  sim_tap(100, TARGET_TAP_Y); settle();
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_shown("Target frequency"), "a tap on the target: the keypad");
  type("41M"); settle();
  SIM_CHECK(screen_current() == &screen_check && sim_text_shown("Custom") && sim_text_shown("41.000 MHz") && frequency0 < 41000000 && frequency1 > 41000000,
            "41 MHz is in no band: a custom range around it (%u..%u)", (unsigned)frequency0, (unsigned)frequency1);
  shot("check_custom");
  sim_tap(100, TARGET_TAP_Y); settle();
  type("14.074M"); settle();
  SIM_CHECK(sim_text_shown("20m") && sim_text_shown("14.074 MHz") && sim_text_contains("Resonant at the target"),
            "14.074 MHz typed: 20m, resonant at the target");

  // Uncalibrated: marked, no verdict, and CAL
  sim_n_cals = 0;
  settle();
  SIM_CHECK(sim_text_shown("NO CAL") && sim_text_shown("UNCALIBRATED") && sim_text_contains("No verdict without a calibration") &&
            !sim_text_shown("EXCELLENT") && sim_text_shown("CAL"), "uncalibrated: marked, no rating, no hint, CAL");
  shot("check_uncal");
  key_tap(4);
  SIM_CHECK(screen_current() == &screen_calibrate, "CAL opens Calibrate");

  // The band is kept, and saved once when leaving
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);
  open_check();
  int saves = sim_config_saves;
  SIM_CHECK(sim_text_shown("20m"), "opened again: the band used last (20m)");
  key_tap(3);
  key_tap(0);
  SIM_CHECK(screen_current() == &screen_menu && settings.last_band == 6 && sim_config_saves == saves + 1,
            "MENU after \xE2\x96\xB6: back to the menu, 17m kept and saved once");
  open_check();
  SIM_CHECK(sim_text_shown("17m"), "and Antenna Check opens on it");

  // The band plan of each ITU region (FR-012): 40m's edges and 20m's MODE targets follow Settings
  sim_back(); settings.itu_region = 2; settings.last_band = 3;
  open_check();
  SIM_CHECK(sim_text_shown("40m") && frequency0 == 6850000 && frequency1 == 7450000, "Region 2: 40m 7.0-7.3 MHz (swept %u..%u)", (unsigned)frequency0, (unsigned)frequency1);
  settings.last_band = 5; open_check(); sim_push(); sim_push(); settle();
  SIM_CHECK(sim_text_shown("DIGITAL") && sim_text_shown("14.083 MHz"), "Region 2: 20m DIGITAL at 14.0825 MHz (shown to the kHz)");
  settings.itu_region = 3; settings.last_band = 5; open_check(); sim_push(); sim_push(); settle();
  SIM_CHECK(sim_text_shown("DIGITAL") && sim_text_shown("14.090 MHz"), "Region 3: 20m DIGITAL at 14.090 MHz");
  settings.last_band = 3; open_check();
  SIM_CHECK(frequency1 == 7300000, "Region 3: 40m 7.0-7.2 MHz (swept to %u)", (unsigned)frequency1);
  settings.itu_region = 1; settings.last_band = 6; open_check();

  // BAND: the list (T059) on 17m's group, each band with the calibration that covers it
  key_tap(2);
  SIM_CHECK(screen_current() == &screen_bands && sim_text_shown("17m") && sim_text_shown("18.068 \xE2\x80\x93 18.168 MHz") && sim_text_shown("HF"),
            "BAND: the HF bands, 17m with its edges, covered by the HF calibration");
  shot("bands_hf");
  sim_back();
  SIM_CHECK(sim_text_shown("Bands") && sim_text_shown("VHF / UHF") && sim_text_shown("Custom range") && sim_text_shown("39.975 \xE2\x80\x93 42.025 MHz"),
            "BACK: the groups and the custom range (the one 41 MHz made)");
  sim_turn(+1); sim_push();
  SIM_CHECK(sim_text_shown("2m") && sim_text_shown("NO CAL"), "VHF / UHF: 2m and the others, no calibration for them");
  shot("bands_vhf");
  sim_turn(+1); sim_push(); settle();
  SIM_CHECK(screen_current() == &screen_check && sim_text_shown("2m") && sim_text_shown("NO CAL") && frequency0 == 143000000,
            "OPEN on 2m: Antenna Check on it, uncalibrated (%u)", (unsigned)frequency0);
  // The custom range: low, then high, on the keypad; a high edge below the low one is refused
  key_tap(2); sim_back();
  for (int i = 0; i < 3; i++) sim_turn(+1);  // from VHF / UHF down to the custom range (one more: the help mark)
  sim_push();
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_shown("Custom range: low edge"), "the custom range: the keypad for its low edge");
  type("7.1M");
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_shown("Custom range: high edge"), "then for its high edge");
  type("7M");
  SIM_CHECK(screen_current() == &screen_bands && sim_text_contains("The high edge must be above"), "a high edge below the low one: refused, said");
  sim_push(); type("7.1M"); type("7.3M"); settle();
  SIM_CHECK(screen_current() == &screen_check && sim_text_shown("Custom") && frequency0 == 7000000 && frequency1 == 7400000,
            "7.1 to 7.3 MHz: Antenna Check on it, swept 7.0-7.4 (%u..%u)", (unsigned)frequency0, (unsigned)frequency1);

  // A dummy load on 33cm, in the fallback fonts as a unit without the font file shows it: no dip,
  // so no rating; the 2:1 width in MHz; on the MS5351's harmonic, marked; the impedance clear of
  // its label (owner, on the unit)
  { extern double sim_load_r; sim_load_r = 50.5; }
  sim_add_cal("CAL00003.GVC", 800000000, 1000000000, CAL_KIND_LORA, config._band_mode, false);
  fonts_full(false);
  settings.last_band = 14; open_check();
  SIM_CHECK(sim_text_shown("33cm") && !sim_text_shown("EXCELLENT") && sim_text_contains("No dip"), "a dummy load: flat, no rating");
  SIM_CHECK(sim_text_shown("52.0+") && sim_text_shown("MHz") && sim_text_shown("Harmonic: lower accuracy"), "the width in MHz (52.0+), the harmonic marked");
  shot("check_flat_unit");
  { extern double sim_load_r; sim_load_r = 0; }
}
