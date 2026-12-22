/* GrimoireVNA: simulator scenario, the frequency keypad, from Tune Mode (T060, owner 2026-12-20). GPL v3 or later. */
// The design canvas's Frequency keypad board: digits and one point, then MHz, kHz or Hz; ENTER is
// MHz. A frequency outside the unit's range is refused and the note says so; ⌫ and CLEAR; BACK
// keeps the frequency. From the readout: a tap on the frequency, or with the jog the push cycle's
// TYPE (after 10 MHz) and a push; on the keypad the jog walks the keys and a push presses one.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "text.h"
#include "calsel.h"
#include "measure.h"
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
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }

// A tap on keypad key i (reading order: 7 8 9 MHz / 4 5 6 kHz / 1 2 3 Hz / . 0 ⌫ ENTER), at its middle
// as the board lays them out: 74 x 67 px cells, 3 px apart, from x 6 and y 146
uint32_t keypad_cov_state(void);
static void key(int i) { sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
static void type(const char *s) {
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) key((int)(strchr(order, *s) - order));
}

static void values(void) {
  freq_t f = 0;
  SIM_CHECK(keypad_value("14.074", 1000000, &f) && f == 14074000, "14.074 MHz is 14074000 Hz (%u)", (unsigned)f);
  SIM_CHECK(keypad_value("145000", 1000, &f) && f == 145000000, "145000 kHz is 145 MHz");
  SIM_CHECK(keypad_value("7.0745", 1000000, &f) && f == 7074500, "a fourth decimal of MHz: 7074500 Hz");
  SIM_CHECK(keypad_value("0.0000005", 1000000, &f) == false, "below the unit's range: refused");
  SIM_CHECK(keypad_value("2700", 1000000, &f) && f == 2700000000u, "2700 MHz, the top of the range");
  SIM_CHECK(!keypad_value("2700.001", 1000000, &f) && !keypad_value("3000", 1000000, &f), "above it: refused");
  SIM_CHECK(!keypad_value("", 1000000, &f) && !keypad_value(".", 1000000, &f), "nothing typed, or a point alone: no frequency");
  SIM_CHECK(keypad_value("9999999999", 1, &f) == false, "ten digits of Hz: refused, no overflow");
}

void scenario_keypad(void) {
  printf("keypad\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);
  values();

  // By touch: a tap on Tune Mode's frequency
  screen_reset(&screen_menu);
  screen_open(&screen_tune);
  sim_loop(0);
  sim_tap(60, 50);
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_shown("Frequency") && sim_text_shown("NOW 14.200 MHz"),
            "a tap on Tune's frequency opens the keypad, with the frequency now");
  shot("keypad_empty");
  type("14.07");
  SIM_CHECK(sim_text_shown("14.07"), "the number typed shows");
  shot("keypad_typed");
  type("4M");
  sim_loop(0);
  SIM_CHECK(screen_current() == &screen_tune && frequency0 == 14074000 && frequency1 == 14074000 &&
            sim_text_shown("14.074 000"), "MHz enters it: Tune at 14.074 MHz (%u)", (unsigned)frequency0);

  // kHz, ENTER
  sim_tap(60, 50); type("145000k"); sim_loop(0);
  SIM_CHECK(frequency0 == 145000000, "145000 kHz (%u)", (unsigned)frequency0);
  sim_tap(60, 50); type("432E"); sim_loop(0);
  SIM_CHECK(frequency0 == 432000000, "ENTER is MHz: 432 MHz (%u)", (unsigned)frequency0);

  // Refused, delete, CLEAR, BACK
  sim_tap(60, 50);
  type("3000E");
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_contains("Outside what the unit measures"),
            "3000 MHz is refused, and the note says so");
  shot("keypad_refused");
  type("<<<");
  SIM_CHECK(!sim_text_contains("Outside"), "\xE2\x8C\xAB takes the last digits away (3 left), the note is back");
  sim_tap(240, 455);                         // CLEAR
  type("8E"); sim_loop(0);
  SIM_CHECK(frequency0 == 8000000, "CLEAR emptied it: 8 typed after it is 8 MHz, not 38 (%u)", (unsigned)frequency0);
  sim_tap(60, 50);
  type("..1");
  SIM_CHECK(sim_text_shown(".1"), "one point only");
  sim_tap(80, 455);                          // BACK
  sim_loop(0);
  SIM_CHECK(screen_current() == &screen_tune && frequency0 == 8000000, "BACK keeps the frequency");

  // With the jog alone: Tune's push cycle to KEYS (the frame on FREQ), push; walk to 7, push; to MHz, push
  for (int i = 0; i < 8 && screen_current() != &screen_keypad; i++) sim_push();
  SIM_CHECK(screen_current() == &screen_keypad, "Tune's pushes reach KEYS, and a push on FREQ opens the keypad");
  SIM_CHECK((keypad_cov_state() & 0xFF) == 0xFF, "the keypad opens with no key framed (owner, 2026-12-22)");
  sim_turn(-1);                              // the first turn: the frame on 5
  for (int i = 0; i < 5; i++) sim_turn(-1);  // from 5 back to 7 (the first key)
  sim_push();
  sim_turn(+1); sim_turn(+1); sim_turn(+1);  // to MHz
  shot("keypad_jog");
  sim_push();
  sim_loop(0);
  SIM_CHECK(screen_current() == &screen_tune && frequency0 == 7000000, "7, then MHz, by the jog: 7 MHz (%u)", (unsigned)frequency0);
  for (int i = 0; i < 8 && screen_current() != &screen_keypad; i++) sim_push();
  sim_push();                                // a push with no frame: the frame on 5, nothing pressed
  for (int i = 0; i < 6; i++) sim_turn(-1);  // from 5 back past 7 onto the help mark, then CLEAR, then BACK
  sim_turn(-1); sim_turn(-1);
  sim_push();
  sim_loop(0);
  SIM_CHECK(screen_current() == &screen_tune && frequency0 == 7000000 && screen_depth() == 2, "the jog reaches BACK in the key bar");
  fonts_full(false);
}
