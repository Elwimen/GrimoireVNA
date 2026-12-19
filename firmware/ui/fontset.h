/* GrimoireVNA: the fonts screens use, by role (T033). GPL v3 or later. */
// Screens ask for a font by its role (research R7's ten sizes). The installed set (a font file in
// the font area, T141) answers when there is one; until then every role falls back to the image's
// two fallback fonts, so a screen always has something to draw with.
#ifndef FONTSET_H
#define FONTSET_H

#include "font.h"

typedef enum {                 // the order of tools/fontgen's FONTS: the role number in a font file
  F_TITLE_14, F_TITLE_20, F_TEXT_11, F_TEXT_13, F_TEXT_13B,
  F_MONO_10, F_MONO_11B, F_MONO_13, F_MONO_26, F_MONO_72,
  F_COUNT
} font_role_t;

const font_t *font(font_role_t role);

// The full set to use from now on (count fonts in role order), or NULL for the fallback fonts
void fontset_use(const font_t *fonts, int count);

#endif
