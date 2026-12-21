/* GrimoireVNA: simulator scenario, the date and time screen (T070). GPL v3 or later. */
// research R12, contracts/ui-screens.md "Date and time":
//   - a clock never set: "Time unknown", the fields from the build day;
//   - the jog: turns change the field, pushes go through the fields and on to SET; SET writes
//     the RTC in BCD with the weekday, the seconds at 00, and says so;
//   - the day kept within its month (29 February in a leap year, 28 in the next);
//   - a clock that runs: NOW shows it, the fields start from it;
//   - touch: a field tapped, - and +, SET.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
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
static void type(const char *s) {            // keys on the keypad (keypad.c's layout)
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
  settle();
}
static void key_tap(int i) { sim_tap(i == 0 ? 40 : i == 1 ? 115 : i == 2 ? 185 : 270, 455); settle(); }   // BACK, -, +, SET

void scenario_datetime(void) {
  printf("date and time\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);

  // Never set: time unknown, the fields from the build day (the simulator's 2026-01-01)
  screen_reset(&screen_datetime); settle();
  SIM_CHECK(sim_text_shown("Time unknown") && sim_text_shown("2026") && sim_text_shown("01"),
            "a clock never set: Time unknown, the fields from the build day");
  shot("datetime_unknown");

  // The jog: 2028, February, 29; 09:05; SET
  sim_turn(+1); sim_turn(+1); settle();                       // 2028
  sim_push(); sim_turn(+1); settle();                         // February
  sim_push();
  for (int i = 0; i < 28; i++) sim_turn(+1);                  // the 29th
  settle();
  SIM_CHECK(sim_text_shown("2028") && sim_text_shown("02") && sim_text_shown("29"), "2028-02-29: a leap year's 29th");
  sim_push();
  for (int i = 0; i < 3; i++) sim_turn(-1);                   // 12 back to 09
  sim_push();
  for (int i = 0; i < 5; i++) sim_turn(+1);                   // 05
  sim_push(); settle();                                       // past the minutes: the key bar, on SET
  shot("datetime_keys");
  sim_push(); settle();                                       // SET
  // 2028-02-29 is a Tuesday: WDU 2
  SIM_CHECK(sim_rtc_dr == (0x28u << 16 | 2u << 13 | 0x02u << 8 | 0x29u) && sim_rtc_tr == (0x09u << 16 | 0x05u << 8),
            "SET: the RTC holds 28-02-29 (Tuesday) 09:05:00 in BCD (DR %06X, TR %06X)", (unsigned)sim_rtc_dr, (unsigned)sim_rtc_tr);
  SIM_CHECK(sim_text_shown("Set.") && sim_text_shown("2028-02-29") && sim_text_shown("09:05:00"), "it says Set., and NOW shows the clock");
  shot("datetime_set");

  // The day kept in its month: a year on, 2029 has no 29 February
  sim_back(); settle();                                       // off the key bar
  sim_turn(+1); settle();                                     // the year: 2029
  SIM_CHECK(sim_text_shown("2029") && sim_text_shown("28") && !sim_text_shown("29"), "2029: the 29th becomes the 28th");

  // A running clock: the fields start from it
  rtc_set_time(0x261231u | 4u << 13, 0x235959u);              // 2026-12-31 23:59:59
  screen_reset(&screen_datetime); settle();
  SIM_CHECK(sim_text_shown("2026-12-31") && sim_text_shown("23:59:59") && sim_text_shown("59"), "a clock set: NOW, and the fields from it");

  fonts_full(false);                                          // as a unit without the font file shows it
  shot("datetime_unit");
  fonts_full(true);

  // Touch: a tap on the selected field types it on the keypad (owner, 2026-12-21)
  sim_tap(60, SCR_STATUS_H + 120 + 30); settle();             // the year, already selected
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_contains("From 2001 to 2099"), "a tap on the selected year: the keypad, 2001 to 2099");
  shot("datetime_keypad");
  type("2028E");
  SIM_CHECK(screen_current() == &screen_datetime && sim_text_shown("2028"), "2028 typed: the year");
  sim_tap(155, SCR_STATUS_H + 120 + 30); settle();            // the month
  sim_tap(155, SCR_STATUS_H + 120 + 30); settle();            // again: typed
  type("2E");
  sim_tap(265, SCR_STATUS_H + 120 + 30); settle();
  sim_tap(265, SCR_STATUS_H + 120 + 30); settle();
  SIM_CHECK(sim_text_contains("From 1 to 29"), "the day in February 2028: 1 to 29");
  type("31E");
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_contains("Only 1 to 29"), "31: refused");
  type("<<29E");
  SIM_CHECK(screen_current() == &screen_datetime && sim_text_shown("29") && sim_text_shown("02"), "29 February typed");

  // Touch: the hour, +, SET
  sim_tap(80, SCR_STATUS_H + 120 + 64 + 4 + 30); settle();    // the hour's box
  key_tap(2);                                                 // + : 23 round to 00
  key_tap(3);
  SIM_CHECK(sim_rtc_tr == (0x00u << 16 | 0x59u << 8), "touch: the hour, + round to 00, SET (TR %06X)", (unsigned)sim_rtc_tr);
  key_tap(0); settle();
  sim_world_reset();
}
