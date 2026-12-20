/* GrimoireVNA: simulator scenario, About and the portrait panel (T034, T074; was placeholder.c). GPL v3 or later. */
// The panel turned to portrait either way up (ui/placeholder.c), and About (screens/about.c) with
// each clock chip's name, with and without a battery reading, in the full fonts and in the
// fallback fonts a unit uses without the font file (all of it must fit above the key bar). The
// menu scenario opens it and BACK.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "placeholder.h"
#include "gfx.h"
#include "fontset.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "uiflags.h"
#include "../sim.h"

static font_t full[F_COUNT];
static void fonts_full(bool on) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(on ? full : NULL, F_COUNT);
}

static void shoot(const char *name) {
  memset(sim_frame, 0, sizeof sim_frame);
  screen_draw(REDRAW_CLRSCR);
  sim_shot(name);
  // Nothing drawn in the 6 rows above the key bar: the text ends clear of the keys
  int w = sim_frame_w(), bg = sim_frame[(SCR_KEYS_Y - 1) * w], clear = 1;
  for (int y = SCR_KEYS_Y - 6; y < SCR_KEYS_Y; y++)
    for (int x = 0; x < w; x++) clear &= sim_frame[y * w + x] == bg;
  SIM_CHECK(clear, "%s: the text must end above the key bar", name);
}

void scenario_about(void) {
  printf("about\n");
  sim_world_reset();
  placeholder_init();
  SIM_CHECK(sim_rotation == 3, "the screens must turn the panel to portrait, ports on top (rotation %d)", sim_rotation);

  uint8_t chip = config._band_mode;
  config._band_mode = 0;
  fonts_full(true);
  screen_reset(&screen_about);
  shoot("about_si5351");
  config._band_mode = 2; sim_vbat = -1;     // SWC5351, no battery reading
  shoot("about_swc5351");
  fonts_full(false);
  shoot("about_unit");
  config._band_mode = chip;

  // The other portrait way up, as Settings stores it
  config._reserved[1] |= UI_FLAG_ROT_ALT;
  placeholder_landscape(false);
  SIM_CHECK(sim_rotation == 1, "the flipped setting must turn the panel the other portrait way (rotation %d)", sim_rotation);
  sim_world_reset();
  placeholder_landscape(false);
}
