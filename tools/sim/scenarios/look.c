/* GrimoireVNA: simulator scenario, the look check (T066). GPL v3 or later. */
// FR-020 and Story 3, scenario 1: every screen uses only the palette's colours, and all text has
// at least 4.5:1 contrast against its background. The check itself runs on every frame any
// scenario draws (sim_gfx.c), including the coverage walk's states; this scenario runs last and
// reports what it found. First it shows the check works, on a frame made to fail it. It also
// finds texts whose ink overlaps (owner, 2026-12-21), in both font sets, on every frame.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "fonts/fallback.h"
#include "../sim.h"

static void self_test(void) {
  sim_look_t saved = sim_look;
  memset(&sim_look, 0, sizeof sim_look);
  gfx_begin(theme->bg);
  gfx_rect(0, 0, 100, 40, GFX_RGB(0x12, 0x34, 0x56));                            // not a token
  gfx_rect(0, 50, 200, 40, TOKEN_LINE);
  gfx_text(10, 60, &font_fallback_text, TOKEN_MUTED, GFX_LEFT, "muted on line");  // about 4.0:1
  gfx_text(10, 100, &font_fallback_text, theme->text, GFX_LEFT, "paper on ink");
  gfx_text(12, 102, &font_fallback_text, theme->text, GFX_LEFT, "over it");             // overlaps the one above
  sim_list_only = true; gfx_render(0, gfx_height(), NULL, 0, NULL); sim_list_only = false;
  int colour = 0, contrast = 0, overlap = 0;
  for (int i = 0; i < sim_look.n; i++) {
    if (sim_look.f[i].kind == SIM_LOOK_OVERLAP) overlap++;
    if (sim_look.f[i].kind == SIM_LOOK_COLOUR) colour++;
    if (sim_look.f[i].kind == SIM_LOOK_CONTRAST && strcmp(sim_look.f[i].text, "muted on line") == 0) contrast++;
  }
  SIM_CHECK(colour == 1 && contrast == 1 && overlap == 1 && sim_look.n == 3,
            "the look check must find the made-up colour, the muted text on a line and the two texts overlapping (colour %d, contrast %d, overlap %d, all %d)",
            colour, contrast, overlap, sim_look.n);
  sim_look = saved;
}

void scenario_look(void) {
  printf("look\n");
  self_test();
  printf("  %ld frames, %ld texts checked; lowest contrast %.2f:1\n", sim_look.frames, sim_look.texts, sim_look.min);
  for (int i = 0; i < sim_look.n; i++) {
    const sim_look_finding_t *f = &sim_look.f[i];
    if (f->kind == SIM_LOOK_COLOUR)
      SIM_CHECK(0, "%s: colour %04X is not a token (\"%s\")", f->screen, f->fg, f->text);
    else if (f->kind == SIM_LOOK_OVERLAP)
      SIM_CHECK(0, "%s: texts overlap: %s", f->screen, f->text);
    else
      SIM_CHECK(0, "%s: text %04X on %04X has %.2f:1, under 4.5:1 (\"%s\")", f->screen, f->fg, f->bg,
                sim_contrast(f->fg, f->bg), f->text);
  }
  SIM_CHECK(!sim_look.more, "more than %d look findings", SIM_LOOK_MAX);
  SIM_CHECK(sim_look.texts > 0, "the look check saw no text");
}
