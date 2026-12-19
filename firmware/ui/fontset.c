/* GrimoireVNA: the fonts screens use, by role (T033). GPL v3 or later. */
// See fontset.h
#include "fontset.h"
#include "fonts/fallback.h"

static const font_t *set;
static int set_count;

void fontset_use(const font_t *fonts, int count) {
  set = fonts;
  set_count = fonts ? count : 0;
}

const font_t *font(font_role_t role) {
  if ((unsigned)role < (unsigned)set_count) return &set[role];
  return role == F_TITLE_14 || role == F_TITLE_20 ? &font_fallback_title : &font_fallback_text;
}
