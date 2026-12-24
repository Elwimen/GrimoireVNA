/* GrimoireVNA: simulator scenario, Tune Mode (T054 for T061). GPL v3 or later. */
// FR-013, Story 2 scenario 4, on the simulated antenna (sim_measure.c: Z = 59 + j140 (f - 14.074 MHz)):
//   - it opens on 14.2 MHz before Antenna Check has swept, on Antenna Check's best point after;
//   - SWR, BEST SEEN, impedance, |Z|, phase, return loss, series L, Q at the frequency;
//   - a turn moves by the step, and a new frequency starts a new best; the push steps 100 Hz to
//     1 MHz, then KEYS with the frame on FREQ, which types a frequency (the step then fits it);
//   - touch: the STEP tag, -, +, a tap on the frequency; uncalibrated: NO CAL, marked.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "text.h"
#include "calsel.h"
#include "measure.h"
#include "placeholder.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"
#include "../hw_quirks.h"
#include "buttons.h"
#include "input.h"

static font_t full[F_COUNT];
static void fonts_full(bool on) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(on ? full : NULL, F_COUNT);
}
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void settle(void) { sim_loop(0); sim_loop(0); }
static void type(const char *s) {          // keys on the keypad (keypad.c's layout)
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
}

static double complex open_port(double f) { (void)f; return -3e5 + I * 2e5; }   // S11 a little over 1, as noise makes it
static double complex cap_100p(double f) { return -I / (2 * 3.14159265358979 * f * 100e-12); }

void scenario_tune(void) {
  printf("tune\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);

  screen_reset(&screen_menu);
  screen_open(&screen_tune);
  settle();
  SIM_CHECK(frequency0 == 14200000 && frequency1 == 14200000 && sweep_points == 21, "before Antenna Check: 14.2 MHz, a 21-point CW sweep");
  SIM_CHECK(sim_text_shown("14.200 000") && sim_text_shown("STEP 10 kHz") && sim_text_shown("1.44") && sim_text_shown("CAL"),
            "the frequency, 10 kHz steps, SWR 1.44, calibrated");
  SIM_CHECK(sim_text_shown("59.0 + j17.6") && sim_text_shown("61.6") && sim_text_shown("16.6") && sim_text_shown("14.9") &&
            sim_text_shown("0.198") && sim_text_shown("0.30"),
            "impedance 59.0 + j17.6, |Z| 61.6, phase 16.6, return loss 14.9 dB, series L 0.198 uH, Q 0.30");
  shot("tune");

  // A turn: the next frequency, and a new best; the push through the steps, then KEYS
  sim_turn(-1); settle();
  SIM_CHECK(sim_text_shown("14.190 000") && sim_text_shown("1.41"), "a turn down 10 kHz: SWR 1.41, and the best seen with it");
  sim_turn(+1); settle();
  SIM_CHECK(sim_text_shown("14.200 000") && sim_text_shown("1.44"), "back up: 1.44 (the best starts again at a new frequency)");
  // Held (owner, 2026-12-23): the frequency and its reading follow while the jog is still held
  hwq_button(BUTTON_UP, 1, 1500);
  uint32_t seen = 0, end = sim_now() + 1500;
  int moves = 0, blank = 0;
  while (sim_now() < end - 50) {
    sim_loop(0);
    if (input_waiting()) continue;
    char s[24];
    snprintf(s, sizeof s, "%u.%03u %03u", (unsigned)(frequency0 / 1000000u), (unsigned)(frequency0 / 1000u % 1000u), (unsigned)(frequency0 % 1000u));
    SIM_CHECK(sim_text_shown(s), "held: %s on the screen", s);
    if (frequency0 != seen) { moves++; seen = frequency0; blank += moves > 2 && !measure_fresh(); }
  }
  SIM_CHECK(moves > 5 && !blank, "held 1.5 s: %d frequencies shown while it is held, each repeat with its reading", moves);
  sim_loop(0); sim_loop(0); sim_loop(0); sim_loop(0); sim_loop(0);
  uint32_t stop = frequency0;
  settle();
  SIM_CHECK(frequency0 == stop, "let go: it stays (%u)", (unsigned)stop);
  while (frequency0 > 14200000) sim_turn(-1);
  settle();
  sim_push(); sim_push();
  SIM_CHECK(sim_text_shown("STEP 1 MHz"), "two pushes: 100 kHz, then 1 MHz");
  sim_push();
  shot("tune_keys");
  sim_push();
  SIM_CHECK(screen_current() == &screen_keypad, "the next push: KEYS with the frame on FREQ; a push there opens the keypad");
  type("7.1M"); settle();
  SIM_CHECK(screen_current() == &screen_tune && frequency0 == 7100000 && sim_text_shown("7.100 000") && sim_text_shown("STEP 100 kHz"),
            "7.1 MHz typed: Tune on it, the step brought down to fit (100 kHz)");

  // Touch: the STEP tag, -, +; a tap on the frequency types one
  sim_tap(270, 50);
  SIM_CHECK(sim_text_shown("STEP 1 MHz"), "a tap on the STEP tag: the next step");
  sim_tap(100, 455); settle();
  SIM_CHECK(frequency0 == 6100000, "- moves down by the step (%u)", (unsigned)frequency0);
  sim_tap(290, 455); settle();
  SIM_CHECK(frequency0 == 7100000, "+ moves up by the step (%u)", (unsigned)frequency0);
  sim_tap(60, 50);
  SIM_CHECK(screen_current() == &screen_keypad, "a tap on the frequency: the keypad");
  sim_tap(80, 455); settle();
  SIM_CHECK(screen_current() == &screen_tune && frequency0 == 7100000, "BACK from the keypad: Tune as it was");

  // Nothing on the port (the owner's unit, 2026-12-24, showed "-99999.0 + j99999.0", cut off): dashes, not noise
  sim_component = open_port; sim_tap(290, 455); settle();
  SIM_CHECK(sim_text_shown(">99") && sim_text_shown(">9999") && !sim_text_shown("99999.0"), "an open port: SWR >99, |Z| >9999, no impedance");
  shot("tune_open");
  // A capacitor reads SWR >99 too, but its reactance is a good reading
  sim_component = cap_100p; sim_tap(100, 455); settle();
  SIM_CHECK(sim_text_shown(">99") && sim_text_shown("0.0 \xE2\x88\x92 j224.2") && sim_text_shown("100.0"), "100 pF at 7.1 MHz: SWR >99, 0.0 - j224.2, 100.0 pF");
  sim_component = NULL;

  // From Antenna Check: on its best point
  sim_back();
  screen_open(&screen_check); settle();
  screen_back(); screen_open(&screen_tune); settle();
  SIM_CHECK(frequency0 == 14070000, "after Antenna Check on 20m: Tune on its best point, 14.074 to the 10 kHz step (%u)", (unsigned)frequency0);

  // Uncalibrated
  sim_n_cals = 0; settle();
  SIM_CHECK(sim_text_shown("NO CAL") && sim_text_shown("UNCALIBRATED"), "no calibration: NO CAL, and the reading marked");
  shot("tune_uncal");
  fonts_full(false);
  shot("tune_uncal_unit");                  // as the owner's unit showed it (no font file): nothing overlaps
}
