/* GrimoireVNA: simulator scenario, Counter (owner, 2026-12-29). GPL v3 or later. */
// In the module view, on a made-up radio (tools/sim/radio.h; the numbers over many signals:
// tools/host_tests/test_counter.c): the scan's list, strongest first; one chosen and measured; the 10 MHz
// reference; a frequency typed; nothing there; leaving puts the receiver back.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "calsel.h"
#include "settings.h"
#include "placeholder.h"
#include "modrun.h"
#include "receiver.h"
#include "screens/screen.h"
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
static void settle(void) { sim_loop(0); sim_loop(0); }
static void second(void) { sim_advance(1100); settle(); }
static void whole(void) { for (int i = 0; i < 400 && receiver_on(); i++) { sim_advance(20); sim_loop(0); } sim_advance(1200); settle(); }
static void wake(void) { sim_advance(1200); settle(); sim_tap(160, 400); }   // the chart's keys float and hide: a tap brings them back, and only that
static void type(const char *s) {
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
  settle();
}

void scenario_counter(void) {
  printf("counter\n");
  sim_world_reset(); placeholder_init(); fonts_full();
  sim_card_modules = true;
  settings.range_lo = 1000000; settings.range_hi = 60000000;
  sim_radio(1.37e-6, 2);
  screen_reset(&screen_menu);
  modules_open_id("CNTR"); settle();
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Counter") && sim_text_contains("AUTO looks everywhere") && sim_text_shown("Find the strongest"), "opened: what to do");
  shot("counter_start");
  sim_radio_add(14074123.456, 3000); sim_radio_add(27185000, 300); sim_radio_add(7030200, 60); sim_radio_add(42222370.4, 200);
  sim_tap(270, 455); settle(); settle();
  SIM_CHECK(receiver_on() && sim_text_contains("Scanning ") && sim_text_contains(" %"), "SCAN: goes on after the tap that started it, a slice at a time");
  shot("counter_scanning");
  sim_turn(1); settle(); sim_advance(1200); settle();
  SIM_CHECK(receiver_on() && sim_text_contains("Scanning "), "the jog meanwhile: the scan goes on");
  whole();
  SIM_CHECK(!receiver_on() && sim_text_contains("4 signals. A push") && sim_text_contains("14.074 MHz  \xE2\x88\x92"), "the chart: its marker on the strongest");
  shot("counter_chart");
  sim_turn(1); settle();
  SIM_CHECK(sim_text_contains("27.185 MHz  "), "the jog: from peak to peak");
  sim_tap(46, 200); settle();
  SIM_CHECK(sim_text_contains("7.030 MHz  "), "a tap near a peak: on it, though the keys were hidden");
  sim_turn(1); settle(); sim_push(); settle(); whole();
  SIM_CHECK(sim_text_contains("14.074 MHz  ") && sim_text_contains("11.124") && sim_text_contains("17.024"), "a push: a tenth of the span around it");
  shot("counter_closer");
  sim_push(); settle(); whole(); sim_push(); settle(); whole();
  SIM_CHECK(sim_text_contains("A push measures") && sim_text_contains("14.074 MHz  "), "closer still: the next push measures");
  shot("counter_closest");
  sim_push(); second(); second();
  SIM_CHECK(sim_text_contains("14.074 104.") && sim_text_shown("CHART"), "and it does");
  sim_tap(270, 455); settle(); wake(); sim_tap(200, 455); settle(); sim_advance(1200); settle();
  SIM_CHECK(sim_text_contains("4 signals. A push") && sim_text_shown("60.000"), "CHART, OUT: the whole range again");
  wake(); sim_tap(200, 455); settle();
  SIM_CHECK(sim_text_shown("One frequency") && sim_text_shown("14.074 MHz") && sim_text_shown("27.185 MHz") && sim_text_shown("7.030 MHz") && sim_text_shown("42.222 MHz  H3") && sim_text_contains("20 dBc"), "LIST: four, the strongest's 3rd harmonic marked, dBc under it");
  shot("counter_list");
  sim_push(); second(); second();
  SIM_CHECK(receiver_on() && sim_text_contains("14.074 104.") && sim_text_contains("Clock not checked") && sim_text_contains(" %  ") && sim_text_shown("RESET"), "a push: measured, wrong by the crystal's 1.37 ppm, and says it is not checked");
  for (int i = 0; i < 20; i++) { sim_radio_move(i < 12 ? 0.11 : -0.17); second(); }
  SIM_CHECK(sim_text_contains("Hz from the mean, 1:"), "how long");
  shot("counter_one");
  sim_finger_hold(160, 200); settle(); second(); second();
  SIM_CHECK(sim_text_contains("Hz from the mean, 0:0") && screen_current() == &screen_module && receiver_on(), "a finger held: the statistics from the start");
  sim_radio_move(0.04);
  sim_tap(270, 455); settle();
  SIM_CHECK(!receiver_on() && sim_text_shown("27.185 MHz"), "LIST: back, the receiver off");

  sim_tap(200, 455); settle(); sim_advance(1200); settle();
  SIM_CHECK(sim_text_contains("4 signals. A push"), "CHART: the chart again");
  wake(); sim_tap(270, 455); settle(); sim_tap(160, 400); sim_tap(270, 455); settle(); whole();
  SIM_CHECK(!receiver_on() && sim_text_contains("Stopped before the end."), "STOP");
  sim_back(); sim_back();

  // The reference
  modules_open_id("CNTR"); settle();
  sim_radio(1.37e-6, 2); sim_radio_add(10e6, 6000);
  sim_tap(160, 82); sim_tap(160, 82); settle(); type("10000E"); second(); second();
  SIM_CHECK(sim_text_contains("9.999 986.") && sim_text_shown("REF 10M"), "FREQ, 10000 kHz: the reference reads 14 Hz low; REF 10M offered");
  int saves = sim_config_saves;
  sim_tap(140, 455); settle();
  SIM_CHECK(settings.clock_ppb >= 1369 && settings.clock_ppb <= 1371 && sim_config_saves == saves + 1 && sim_text_contains("10.000 000.0") && sim_text_contains("Clock put right by 1.370 ppm"), "REF 10M: 1.37 ppm, saved; it reads 10 MHz (%d ppb)", (int)settings.clock_ppb);
  shot("counter_ref");
  sim_tap(270, 455); settle();
  sim_radio(1.37e-6, 2); sim_radio_add(14074123.456, 3000);
  sim_tap(160, 82); sim_tap(160, 82); settle(); type("<<<<<14074E"); second(); second();
  SIM_CHECK(sim_text_shown("14.074 123.46") || sim_text_shown("14.074 123.45"), "the first one again: 14.074 123.46 MHz");
  shot("counter_right");
  sim_radio(1.37e-6, 2); second(); second();
  SIM_CHECK(sim_text_contains("Nothing steady at 14.074 MHz"), "taken off: says so");
  // AUTO: the strongest wherever it is; another one later: found again
  sim_radio(1.37e-6, 2); sim_radio_add(145500000, 300);
  sim_tap(270, 455); settle(); sim_tap(160, 48); sim_tap(160, 48); settle();
  for (int i = 0; i < 40; i++) { sim_advance(20); sim_loop(0); }
  SIM_CHECK(sim_text_contains("Scanning ") && sim_text_contains(" MHz, "), "AUTO: where it is");
  sim_advance(1200); settle(); shot("counter_auto");
  int n = 0;
  for (; n < 900 && !sim_text_contains("145.50"); n++) { sim_advance(20); sim_loop(0); }
  second(); second();
  SIM_CHECK(sim_text_contains("145.500 000") && sim_text_shown("CHART"), "AUTO: 145.5 MHz found and measured");
  sim_radio(1.37e-6, 2); sim_radio_add(3500000, 300);
  for (n = 0; n < 1200 && !sim_text_contains("3.500 00"); n++) { sim_advance(n < 100 ? 200 : 20); sim_loop(0); }
  second();
  SIM_CHECK(sim_text_contains("3.500 000"), "the generator set to 3.5 MHz: found again, without a key");
  sim_tap(50, 455); settle();
  SIM_CHECK(modrun_current() == NULL && !receiver_on(), "BACK: the receiver off");
  sim_card_modules = false;
}
