/* GrimoireVNA: simulator scenario, Radio Clock (owner, 2027-01-02). GPL v3 or later. */
// In the module view: two minutes of DCF77 on PORT 2 give the time, SET CLOCK sets it. The bits, the noise and the
// calendar: tools/host_tests/test_dcf77.c.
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

// 12:34, 12:35 ... of Saturday, 2027-01-02, German time, from the 40th second of 12:32 on
static float size[400000];
static int bcd(uint8_t *b, int at, int n, int v) { int p = 0; v = v / 10 * 16 + v % 10; for (int i = 0; i < n; i++) p ^= b[at + i] = v >> i & 1; return p; }
static int air(void) {
  int n = 0;
  for (int s = 40; s < 40 + 260; s++) {
    uint8_t b[60] = { 0 }; int down;
    b[18] = b[20] = 1; b[28] = bcd(b, 21, 7, 33 + s / 60); b[35] = bcd(b, 29, 6, 12);
    b[58] = bcd(b, 36, 6, 2) ^ bcd(b, 42, 3, 6) ^ bcd(b, 45, 5, 1) ^ bcd(b, 50, 8, 27);
    down = s % 60 == 59 ? 0 : b[s % 60] ? 200 : 100;
    for (int k = 0; k < 1000; k++) size[n++] = k < down ? 0.15f : 1;
  }
  return n;
}
void scenario_dcf77(void) {
  printf("radio clock\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  memset(settings.station, 0, sizeof settings.station);
  screen_reset(&screen_menu);
  sim_radio(0, 1); sim_radio_add(77500, 300); sim_radio_size(size, air(), 1000);
  modules_open_id("DCFC"); loops(2);
  for (int i = 0; i < 600 && !sim_text_shown("found"); i++) loops(1);
  SIM_CHECK(receiver_on() && sim_text_shown("--:--:--") && sim_text_shown("found") && !sim_text_shown("SET CLOCK"), "the seconds first");
  shot("dcf77_looking");
  for (int i = 0; i < 6000 && !sim_text_shown("SET CLOCK"); i++) loops(1);
  SIM_CHECK(sim_text_contains("11:3") && sim_text_shown("Sat 2027-01-02"), "two minutes: the time, UTC");
  sim_tap(155, 455); loops(2); SIM_CHECK(sim_text_contains("12:3") && sim_text_shown("GERMAN TIME"), "German");
  sim_tap(155, 455); loops(2);
  sim_tap(270, 455); loops(60);
  SIM_CHECK(sim_text_contains("Set."), "SET CLOCK: set");
  shot("dcf77");
  sim_radio(0, 0); sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL && !receiver_on(), "BACK");
  sim_card_modules = false;
}
