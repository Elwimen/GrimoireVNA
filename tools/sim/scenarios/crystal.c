/* GrimoireVNA: simulator scenario, Crystal (T106). GPL v3 or later. */
// Story 7 scenario 3 in the module view, on sim_measure.c's crystal (SIM_P2_CRYSTAL: fs 9.998 MHz, 10 ohm,
// 20 mH, 4 pF); its numbers over many crystals: tools/host_tests/test_crystal.c. What to do; FREQ; the
// frequencies, Q and the drawn circuit; no THRU, and no crystal, said as such.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "calsel.h"
#include "settings.h"
#include "placeholder.h"
#include "modrun.h"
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
static void type(const char *s) {
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
  settle();
}

void scenario_crystal(void) {
  printf("crystal\n");
  sim_world_reset(); placeholder_init(); fonts_full();
  sim_card_modules = true;
  sim_add_cal("CAL00001.GVC", 1000000, 60000000, CAL_KIND_HF, config._band_mode, false);
  screen_reset(&screen_menu);
  modules_open_id("XTAL"); settle();
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Crystal") && sim_text_shown("10.000 MHz") && sim_text_contains("Connect the crystal"), "opened: what to do, 10 MHz to begin with");
  shot("crystal_start");
  sim_port2 = SIM_P2_CRYSTAL;
  sim_tap(270, 455); settle();
  SIM_CHECK(sim_text_contains("THRU"), "without the THRU step: says so");
  sim_cal_thru = true;
  sim_tap(270, 455); settle();
  SIM_CHECK(sim_text_contains("9.99800") && sim_text_shown("10.0 \xCE\xA9") && sim_text_shown("20.0 mH") && sim_text_shown("12.7 fF") && sim_text_shown("4.00 pF") && sim_text_shown("PORT 2"),
            "MEASURE: fs 9.998 MHz, and the circuit: 10 ohm, 20 mH, 12.7 fF, 4 pF across");
  shot("crystal");
  sim_tap(160, 455); type("7030E");
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("7.030 MHz") && !sim_text_contains("9.998"), "FREQ: 7030 kHz typed, the old answer gone");
  sim_tap(270, 455); settle();
  SIM_CHECK(sim_text_contains("No crystal found"), "another frequency than the crystal's: not found");
  shot("crystal_none");
  sim_tap(50, 455); settle();
  SIM_CHECK(modrun_current() == NULL, "BACK stops it");
  sim_card_modules = false; sim_port2 = SIM_P2_NONE; sim_cal_thru = false;
}
