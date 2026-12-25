/* GrimoireVNA: simulator scenario, Settings for M0: the clock chip and update mode (T048, T050). GPL v3 or later. */
// FR-001, FR-002: CHANGE takes the next clock chip at once (band table and harmonic threshold) and
// saves it; a calibration made with the old chip then reads rough, and the readout marks readings
// above the new chip's threshold as harmonic. Update mode only on the second push. A battery too
// low to save says so.
#include <math.h>
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "calsel.h"
#include "measure.h"
#include "dfu.h"
#include "placeholder.h"
#include "settings.h"
#include "uiflags.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"
#include "screens/flyout.h"

static font_t full[F_COUNT];
static void type(const char *s) {          // keys on the keypad (keypad.c's layout)
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
}
static void fonts_full(bool on) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(on ? full : NULL, F_COUNT);
}
uint32_t settings_cov_state(void);
void check_cov_reading(float *swr, float *r, float *x);
// The jog sets a value row: a push starts, a turn steps, a push finishes (and saves once)
static void jog_set(int d) { sim_push(); sim_turn(d); sim_push(); }
static void key_tap(int k) { sim_tap(k == 0 ? 35 : k == 1 ? 110 : k == 2 ? 185 : 285, 455); sim_loop(0); }   // MENU, up, down, CHANGE
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }

void scenario_settings(void) {
  printf("settings\n");
  sim_world_reset();
  settings.keys_hide = SETTINGS_KEYS_LANDSCAPE;
  placeholder_init();
  fonts_full(true);
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, 1, false);   // made with the MS5351 setting

  screen_reset(&screen_menu);
  sim_loop(0);
  for (int i = 0; i < 12; i++) sim_turn(+1);      // Antenna first (calibrated); Settings is the 13th tile
  sim_push();
  SIM_CHECK(screen_current() == &screen_settings && sim_text_shown("Clock chip") && sim_text_shown("MS5351"),
            "Settings from the menu: the clock chip, MS5351");
  shot("settings");
  sim_push();
  SIM_CHECK(sim_text_contains("Turn the jog to change it") && config._band_mode == 1 && sim_config_saves == 0,
            "a push on the clock chip: setting it, nothing changed yet");
  shot("settings_editing");
  sim_turn(+1);
  SIM_CHECK(config._band_mode == 2 && config._harmonic_freq_threshold == 300000110u && sim_text_contains("SWC5351") && sim_config_saves == 0,
            "a turn: SWC5351 at once, with its 300 MHz threshold, not saved yet");
  sim_push();
  SIM_CHECK(sim_config_saves == 1 && !sim_text_contains("Turn the jog to change it"), "the push after: done, saved once");
  jog_set(+1); jog_set(+1);
  SIM_CHECK(config._band_mode == 1 && config._harmonic_freq_threshold == 290000110u && sim_config_saves == 3, "and round: Si5351, MS5351");
  sim_push(); sim_turn(-1); sim_turn(+1); sim_turn(+1); sim_back();   // turned back and forth, a long push to finish
  SIM_CHECK(config._band_mode == 2 && sim_config_saves == 4 && screen_current() == &screen_settings,
            "turns either way, a long push finishes (SWC5351 again, saved), the screen stays");
  screen_open(&screen_tune);
  sim_loop(0); sim_loop(0);
  SIM_CHECK(sim_text_shown("ROUGH") && !sim_text_shown("UNCALIBRATED"), "Tune: the MS5351 calibration now reads rough (ROUGH)");
  sim_tap(60, 50); type("295M"); sim_loop(0);
  SIM_CHECK(frequency0 == 295000000 && !sim_text_shown("Harmonic: lower accuracy"), "295 MHz: the fundamental on the SWC5351");
  measure_set_chip(1);
  screen_reset(&screen_menu); screen_open(&screen_tune);
  sim_tap(60, 50); type("295M"); sim_loop(0);
  SIM_CHECK(sim_text_shown("Harmonic: lower accuracy"), "295 MHz: a harmonic on the MS5351");

  // Update mode: only on the second push
  screen_reset(&screen_menu);
  screen_open(&screen_settings);
  sim_loop(0);
  for (int i = 0; i < 13; i++) sim_turn(+1);     // the chip, then brightness ... touch calibration: update mode is the 14th row
  sim_push();
  SIM_CHECK(sim_dfu == 0 && sim_text_shown("AGAIN?") && sim_text_contains("Push again"), "one push asks again");
  shot("settings_dfu_again");
  sim_push();
  SIM_CHECK(sim_dfu == 1, "the second enters update mode");
  sim_turn(-1);
  SIM_CHECK(!sim_text_shown("AGAIN?"), "moving away forgets the first push");

  // A battery too low to save
  for (int i = 0; i < 12; i++) sim_turn(-1);     // back up to the clock chip
  sim_vbat = 3200;
  jog_set(+1);
  SIM_CHECK(sim_text_contains("battery is too low") && sim_config_saves == 4, "a chip change with the battery too low: in use, not saved, said (saves %d)", sim_config_saves);
  sim_vbat = 4120;

  // T069: the other rows, each changed at once and saved
  screen_reset(&screen_menu);
  screen_open(&screen_settings);
  sim_loop(0);
  int saves = sim_config_saves;
  sim_turn(+1);
  uint8_t b0 = config._brightness;            // 70
  jog_set(+1);
  SIM_CHECK(config._brightness == 80 && sim_brightness == 80 && sim_config_saves == saves + 1,
            "Brightness: %u -> %u at once (backlight %d), saved", b0, config._brightness, sim_brightness);
  sim_push();
  for (int i = 0; i < 5; i++) sim_turn(+1);
  SIM_CHECK(config._brightness == 100 && sim_config_saves == saves + 1, "turning up: it stops at 100 %%, saved only when done");
  shot("settings_all");
  for (int i = 0; i < 12; i++) sim_turn(-1);
  sim_push();
  SIM_CHECK(config._brightness == 10 && sim_config_saves == saves + 2, "turning down: it stops at 10 %%; one save for the lot");
  config._brightness = 75;
  jog_set(-1);
  SIM_CHECK(config._brightness == 70, "from 75 down: 70, the step of 10 below");
  config._brightness = b0;
  saves = sim_config_saves;
  key_tap(3);                                     // touch's CHANGE on a number: the keypad
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_shown("NOW 70 %") && sim_text_contains("From 10 to 100"),
            "touch's CHANGE on Brightness: the number keypad, NOW 70 %%, its range");
  shot("settings_keypad");
  type("150E"); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_contains("Only 10 to 100"), "150: refused, the range said");
  type("<<<75E"); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_settings && config._brightness == 75 && sim_brightness == 75 && sim_config_saves == saves + 1,
            "75 typed: in use and saved, Settings again on the same row (%u)", config._brightness);
  SIM_CHECK((settings_cov_state() & 0x1F) == 1, "the same row after the keypad");
  config._brightness = b0;
  sim_turn(+1); jog_set(+1);
  SIM_CHECK((UI_FLAGS & UI_FLAG_ROT_ALT) && sim_rotation == 1 && sim_text_shown("Flipped"),
            "Orientation: flipped, the panel turned at once (rotation %d)", sim_rotation);
  jog_set(+1);
  SIM_CHECK(!(UI_FLAGS & UI_FLAG_ROT_ALT) && sim_rotation == 3 && sim_text_shown("Ports on top"), "and back: ports on top");
  sim_turn(+1); jog_set(+1);
  SIM_CHECK((UI_FLAGS & UI_FLAG_JOG_REV) && sim_text_shown("Reversed"), "Jog direction: reversed");
  sim_turn(+1);                                   // reversed: this turn goes up a row, to Orientation
  SIM_CHECK((settings_cov_state() & 0x1F) == 2, "with the jog reversed a turn goes the other way (row %u)", (unsigned)(settings_cov_state() & 0x1F));
  sim_turn(-1);                                   // and this one down again
  jog_set(+1);
  SIM_CHECK(!(UI_FLAGS & UI_FLAG_JOG_REV), "and back: normal");
  sim_turn(+1); jog_set(+1);
  SIM_CHECK(settings.menu_style == 1 && sim_text_shown("Labels only"), "Menu style: labels only");
  jog_set(+1);
  sim_turn(+1);
  uint8_t r0 = settings.itu_region;
  jog_set(+1);
  SIM_CHECK(settings.itu_region == r0 % 3 + 1, "ITU region: the next, %u -> %u", r0, settings.itu_region);
  jog_set(-1);
  SIM_CHECK(settings.itu_region == r0, "a turn back: %u again", r0);
  key_tap(3); type("3E"); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_settings && settings.itu_region == 3, "the region typed on the keypad: 3");
  { char t[4] = { '<', (char)('0' + r0), 'E', 0 }; key_tap(3); type(t); sim_loop(0); }
  SIM_CHECK(settings.itu_region == r0, "and back to %u", r0);
  sim_turn(+1); jog_set(+1);
  SIM_CHECK(settings.units == 1 && sim_text_shown("Feet"), "Units: feet");
  jog_set(+1);
  sim_turn(+1);
  SIM_CHECK(sim_text_shown("50\xC2\xA0\xCE\xA9") && sim_text_contains("Calibrate with the"), "Reference: 50 ohm, and its hint");
  jog_set(+1);
  SIM_CHECK((UI_FLAGS & UI_FLAG_Z75) && sim_text_shown("75\xC2\xA0\xCE\xA9"), "Reference: 75 ohm");
  shot("settings_reference");
  jog_set(+1);
  SIM_CHECK(!(UI_FLAGS & UI_FLAG_Z75), "and back to 50 ohm");
  // The chart's keys (owner, 2026-12-22): where they hide, and after how long
  sim_turn(+1);
  SIM_CHECK(sim_text_shown("Chart keys hide") && sim_text_shown("Landscape"), "Chart keys hide: Landscape, as it starts");
  jog_set(+1);
  SIM_CHECK(settings.keys_hide == SETTINGS_KEYS_PORTRAIT && sim_text_shown("Portrait"), "then Portrait");
  jog_set(+1);
  SIM_CHECK(settings.keys_hide == SETTINGS_KEYS_BOTH && sim_text_shown("Both"), "then Both");
  jog_set(+1);
  SIM_CHECK(settings.keys_hide == SETTINGS_KEYS_OFF && sim_text_shown("Never"), "then Never");
  jog_set(+1);
  sim_turn(+1);
  SIM_CHECK(settings.keys_hide == SETTINGS_KEYS_LANDSCAPE && sim_text_shown("1.0 s"), "Landscape again; the delay 1.0 s");
  jog_set(+1);
  SIM_CHECK(settings.keys_delay == 15 && sim_text_shown("1.5 s"), "the delay a step up: 1.5 s");
  key_tap(3); type("2500E"); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_settings && settings.keys_delay == 25 && sim_text_shown("2.5 s"), "2500 ms typed on the keypad: 2.5 s");
  shot("settings_keys");
  key_tap(3); type("<<<<1000E"); sim_loop(0);
  SIM_CHECK(settings.keys_delay == 10, "and 1000 ms: 1.0 s again");
  // How long a hold is (owner, 2026-12-25), and that a hold goes by it
  sim_turn(+1);
  SIM_CHECK(sim_text_shown("Hold for a menu") && sim_text_shown("0.5 s"), "Hold for a menu: 0.5 s, as it starts");
  jog_set(+1);
  SIM_CHECK(settings.hold_time == 6 && sim_text_shown("0.6 s") && settings.keys_delay == 10, "a step up: 0.6 s, the other delay as it was");
  sim_push(); for (int i = 0; i < 20; i++) sim_turn(+1); sim_push();
  SIM_CHECK(settings.hold_time == 20, "up to 2.0 s");
  shot("settings_hold");
  sim_finger_hold(160, 31 + 23 * 8 + 11);         // 0.8 s on Chart keys hide
  SIM_CHECK(!flyout_shown() && (settings_cov_state() & 0x1F) == 8, "0.8 s is a tap now");
  sim_turn(+1); sim_turn(+1);
  key_tap(3); type("100E"); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_keypad, "100 ms typed: refused");
  type("<<<<200E"); sim_loop(0);
  SIM_CHECK(settings.hold_time == 2 && sim_text_shown("0.2 s"), "200 ms: 0.2 s");
  sim_finger_down(160, 31 + 23 * 8 + 11, 1000);
  for (uint32_t t0 = sim_now(); sim_now() < t0 + 260;) sim_loop(0);
  SIM_CHECK(flyout_shown(), "a menu after 0.2 s");
  sim_advance(1100); sim_loop(0); sim_loop(0); sim_back();
  SIM_CHECK(!flyout_shown() && screen_current() == &screen_settings, "closed");
  settings.hold_time = 5;
  while ((settings_cov_state() & 0x1F) < 10) sim_turn(+1);
  sim_turn(+1); sim_push(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_datetime, "Date and time opens its screen");
  sim_back(); sim_loop(0);
  sim_turn(+1); sim_push(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_touchcal, "Touch calibration opens its screen");
  sim_back(); sim_loop(0);
  sim_turn(+1); sim_turn(+1); sim_push(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_about, "About opens About");
  sim_back(); sim_loop(0);
  SIM_CHECK(screen_current() == &screen_settings, "BACK: Settings");

  // The reference in the readings: Antenna Check's SWR at the target follows it, the impedance not
  {
    float s50, r50, x50, s75, r75, x75;
    screen_reset(&screen_check); sim_loop(0); sim_loop(0);
    check_cov_reading(&s50, &r50, &x50);
    UI_FLAGS |= UI_FLAG_Z75;
    screen_reset(&screen_check); sim_loop(0); sim_loop(0);
    check_cov_reading(&s75, &r75, &x75);
    UI_FLAGS &= (uint8_t)~UI_FLAG_Z75;
    float z50 = 0, z75 = 0;                  // the SWR the impedance gives against each, worked out here
    { double nr = r50 - 50, mr = r50 + 50, g = sqrt((nr * nr + x50 * x50) / (mr * mr + x50 * x50)); z50 = (float)((1 + g) / (1 - g)); }
    { double nr = r75 - 75, mr = r75 + 75, g = sqrt((nr * nr + x75 * x75) / (mr * mr + x75 * x75)); z75 = (float)((1 + g) / (1 - g)); }
    SIM_CHECK(s50 > 0 && s75 > 0 && fabsf(s50 - z50) < 0.01f && fabsf(s75 - z75) < 0.01f && fabsf(s50 - s75) > 0.005f,
              "Antenna Check's SWR at the target against 50 ohm %.3f (from Z: %.3f), against 75 ohm %.3f (from Z: %.3f)", s50, z50, s75, z75);
    SIM_CHECK(fabsf(r50 - r75) < 0.01f && fabsf(x50 - x75) < 0.01f, "the impedance is the same either way (%.2f%+.2fj)", r75, x75);
  }

  // The notice before the jump
  dfu_notice();
  sim_shot("dfu_notice");
  SIM_CHECK(sim_text_shown("Update mode") && sim_text_contains("Flash the firmware"), "update mode's notice");
  sim_world_reset();
}
