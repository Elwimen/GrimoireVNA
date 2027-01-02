/* GrimoireVNA: simulator scenario, Generator (owner, 2027-01-01). GPL v3 or later. */
// In the module view: nothing goes out before ON; a frequency typed; the modulation's rows; a key stops it; BACK
// turns it off. What it asks for slot by slot: tools/host_tests/test_siggen.c.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "settings.h"
#include "placeholder.h"
#include "modrun.h"
#include "receiver.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void loops(int n) { for (int i = 0; i < n; i++) { sim_advance(20); sim_loop(0); } }
static void row(int r) { sim_tap(160, 48 + 34 * r); loops(1); sim_tap(160, 48 + 34 * r); loops(2); }   // selected, then pushed
// On the unit playing goes on until the next key, and nothing is drawn meanwhile: what it plays must show by then
static const char *now = "none";
static void played(void) { SIM_CHECK(sim_text_shown("CANCEL") || (sim_text_shown(now) && sim_text_shown("OFF") && sim_text_contains("ON: PORT 1")), "playing %s: it is on the screen", now); }
static void type(const char *s) {
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
  loops(2);
}

void scenario_siggen(void) {
  printf("siggen\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  settings.clock_ppb = 0;
  screen_reset(&screen_menu);
  modules_open_id("GENR"); loops(2);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Generator") && sim_text_shown("10.000 000 MHz") && !sim_source_f && receiver_on(), "opened: nothing goes out, no sweep either");
  sim_source_played = played;
  shot("siggen_off");
  sim_tap(160, 48); loops(2); type("14.074M");
  SIM_CHECK(sim_text_shown("14.074 000 MHz") && !sim_source_f, "a frequency typed: still nothing");
  sim_tap(270, 455); loops(3);
  SIM_CHECK(sim_source_f == 14074000 && sim_text_shown("OFF") && sim_text_contains("ON: PORT 1"), "ON");
  row(1); SIM_CHECK(sim_source_drive == 1 && sim_text_contains("4 mA"), "the drive, while it is on");
  static const char *const m[] = { "on and off", "FSK", "FM" };
  for (int i = 0; i < 3; i++) {
    for (int k = 0; k < 2 && !sim_text_shown("CANCEL"); k++) { sim_tap(160, 116); loops(2); }   // selected, then opened
    SIM_CHECK(sim_text_shown("Morse, FM tone") && sim_text_shown("now"), "the list of them");
    if (i == 0) shot("siggen_mods");
    now = m[i];
    if (i == 1) { sim_push(); loops(2); }      // the jog: the third row still has the frame, and that is FSK
    else row(i + 1);
  }
  SIM_CHECK(sim_text_shown("FM") && sim_text_shown("Deviation") && sim_source_hi > 990000 && sim_source_lo < -990000, "FM of 1 kHz: %d to %d mHz", (int)sim_source_lo, (int)sim_source_hi);
  shot("siggen_fm");
  // Morse: the text typed on its pad, sent once, then silent
  for (int k = 0; k < 2 && !sim_text_shown("CANCEL"); k++) { sim_tap(160, 116); loops(2); }
  now = "Morse, CW"; row(4);
  SIM_CHECK(sim_text_shown("Text") && sim_text_shown("15 WPM") && sim_text_shown("once"), "Morse: its rows");
  for (int k = 0; k < 2 && screen_current() != &screen_textpad; k++) { sim_tap(160, 150); loops(2); }
  SIM_CHECK(screen_current() == &screen_textpad && sim_text_shown("Morse text"), "the text pad");
  static const char pad[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?.- <";
  for (const char *p = "SP9ABCX<"; *p; p++) { int c = (int)(strchr(pad, *p) - pad); sim_tap(6 + c % 6 * 51 + 24, 88 + c / 6 * 48 + 22); }
  loops(1); SIM_CHECK(sim_text_shown("SP9ABC") && sim_text_shown("-") && sim_text_shown("9") && sim_text_shown("ENTER"), "typed, the last one deleted; every key is there");
  shot("siggen_text");
  sim_tap(270, 455); loops(2);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("SP9ABC"), "ENTER: back with it");
  shot("siggen_morse");
  for (int i = 0; i < 1500 && sim_source_f; i++) loops(1);
  SIM_CHECK(!sim_source_f && sim_text_shown("ON"), "sent once: silent, by itself");
  sim_tap(270, 455); loops(2); SIM_CHECK(sim_source_f, "ON: again");
  sim_tap(270, 455); loops(2);
  SIM_CHECK(!sim_source_f && receiver_on() && sim_text_shown("ON"), "OFF: silent, no sweep");
  sim_source_played = NULL;
  for (int k = 0; k < 2 && !sim_text_shown("CANCEL"); k++) { sim_tap(160, 116); loops(2); }
  for (int k = 0; k < 2 && sim_text_shown("CANCEL"); k++) { sim_tap(160, 48 + 34 * 7); loops(2); }
  SIM_CHECK(sim_text_shown("RTTY") && sim_text_shown("45.45 baud") && sim_text_shown("170 Hz"), "RTTY: its rows");
  shot("siggen_rtty");
  sim_tap(270, 455); int space = 0; for (int i = 0; i < 20; i++) { loops(1); space |= sim_source_lo == -85000; } SIM_CHECK(sim_source_f && space && sim_source_hi == 85000, "RTTY: mark and space"); sim_tap(270, 455); loops(2);
  for (int k = 0; k < 2 && !sim_text_shown("CANCEL"); k++) { sim_tap(160, 116); loops(2); }
  for (int k = 0; k < 2 && sim_text_shown("CANCEL"); k++) { sim_tap(160, 48 + 34 * 8); loops(2); }
  SIM_CHECK(sim_text_shown("Address") && sim_text_shown("1200 baud"), "the pager's rows");
  shot("siggen_pager");
  sim_tap(270, 455); loops(200); SIM_CHECK(!sim_source_f && sim_source_hi == 4500000, "the pager's: sent, silent");
  sim_tap(270, 455); loops(2); sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL && !sim_source_f && !receiver_on(), "BACK while on: off");
  sim_source_played = NULL;
  sim_card_modules = false;
}
