/* GrimoireVNA: simulator scenario, Cable Check (T084, part; for T087). GPL v3 or later. */
// FR-040, Story 5 scenario 1, on the simulator's cable (sim_measure.c: a line of given length,
// velocity factor and loss, rising as sqrt f, open, shorted or matched) with an HF calibration:
//   - the Cable tile opens it, sweeping 1.5-31 MHz;
//   - 10 m of RG-58 open: 10.00 m, far end open, the loss on 20m and the HF table;
//   - shorted: the distance to the short; a load on the far end: no length, said;
//   - feet; the jog walks the coax types (RG-213, LMR-400: the length follows the velocity
//     factor); Custom: push, turn to set the velocity factor, push; by touch the keypad.
#include <string.h>
#include <math.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "calsel.h"
#include "measure.h"
#include "settings.h"
#include "cable.h"
#include "placeholder.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

extern double sim_cable_m, sim_cable_vf, sim_cable_db100;
extern int sim_cable_end;
uint32_t cable_cov_state(void);
void cable_cov_result(cable_result_t *r, float *len);

static font_t full[F_COUNT];
static void fonts_full(bool on) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(on ? full : NULL, F_COUNT);
}
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void settle(void) { sim_loop(0); sim_loop(0); sim_loop(0); }
static void type(const char *s) {
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
  settle();
}

void scenario_cable(void) {
  printf("cable check\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);
  settings.coax_type = 0;                                     // RG-58
  settings.last_band = 5;                                     // 20m, as Antenna Check left it
  sim_cable_m = 10; sim_cable_vf = 0.66; sim_cable_db100 = 4.6; sim_cable_end = 1;

  screen_reset(&screen_menu); settle();
  sim_tap(53, 32 + 2 * 65 + 18 + 18 + 30); settle();         // TOOLS' first tile: Cable
  SIM_CHECK(screen_current() == &screen_cable && frequency0 == 1500000 && frequency1 == 31000000,
            "the Cable tile: Cable Check, sweeping 1.5-31 MHz (%u..%u)", (unsigned)frequency0, (unsigned)frequency1);
  cable_result_t r; float len;
  cable_cov_result(&r, &len);
  SIM_CHECK(fabsf(len - 10.0f) < 0.1f && sim_text_shown("10.00") && sim_text_contains("Far end open"), "10 m of RG-58, open: %.2f m", len);
  float want = 0.46f * sqrtf(14.175f / 10.0f);
  SIM_CHECK(sim_text_shown("LOSS ON 20m") && fabsf(r.loss_lo - 0.46f) < 0.03f, "the loss on 20m shown; 0.46 dB at 10 MHz (%.3f); 20m about %.2f", r.loss_lo, want);
  SIM_CHECK(sim_text_shown("160m") && sim_text_shown("10m"), "the HF table: 160m to 10m");
  shot("cable_open");

  sim_cable_end = -1; settle();
  SIM_CHECK(sim_text_contains("Shorted") && sim_text_contains("10.00 m from here"), "shorted: the distance to the short");
  sim_cable_end = 0; settle();
  cable_cov_result(&r, &len);
  SIM_CHECK(sim_text_contains("Something is on the far end"), "a load on the far end: no length, said (flags %02X)", r.flags);
  shot("cable_loaded");
  sim_cable_end = 1;

  settings.units = 1; settle();
  SIM_CHECK(sim_text_shown("32.81") && sim_text_shown("ft"), "feet: 32.81 ft");
  settings.units = 0;

  sim_turn(+1); sim_turn(+1); settle();                       // RG-8X, RG-213
  SIM_CHECK(sim_text_shown("RG-213") && settings.coax_type == 2, "the jog: RG-213");
  sim_turn(+1); sim_turn(+1); settle();                       // LMR-240, LMR-400
  cable_cov_result(&r, &len);
  SIM_CHECK(settings.coax_type == 4 && fabsf(len - 10.0f * 0.85f / 0.66f) < 0.1f, "LMR-400 (vf 0.85): the same cable reads %.2f m", len);
  for (int i = 0; i < 5; i++) sim_turn(+1);                   // to Custom
  settle();
  SIM_CHECK(settings.coax_type == 0xFF && sim_text_shown("Custom"), "after the types: Custom");
  sim_push(); settle();
  SIM_CHECK((cable_cov_state() >> 7 & 1) && sim_text_contains("set the velocity factor"), "a push on Custom: setting its velocity factor");
  int vf0 = settings.coax_vf;
  sim_turn(+1); sim_turn(+1); sim_push(); settle();
  SIM_CHECK(settings.coax_vf == vf0 + 20 && !(cable_cov_state() >> 7 & 1), "two turns: +2 %%, a push: done (%d)", settings.coax_vf);
  shot("cable_custom");

  // By touch: COAX on Custom opens the keypad; 66 % typed
  sim_tap(210, 455); settle();
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_contains("From 30 to 99"), "COAX on Custom: the keypad, 30 to 99 %%");
  type("<<66E");
  cable_cov_result(&r, &len);
  SIM_CHECK(screen_current() == &screen_cable && settings.coax_vf == 660 && fabsf(len - 10.0f) < 0.1f, "66 typed: Custom at 0.66, 10 m again (%.2f)", len);
  sim_tap(210, 455); type("<<<E");                            // nothing typed, ENTER: refused quietly
  sim_back(); settle();
  fonts_full(false);
  shot("cable_unit");
  fonts_full(true);
  settings.coax_type = 0;
  sim_world_reset();
}
