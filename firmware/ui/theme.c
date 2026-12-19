/* GrimoireVNA: the theme (T029). GPL v3 or later. */
// The roles of the dark theme, as the approved screen designs use them (see theme.h)
#include "theme.h"

const theme_t theme_dark = {
  .bg          = TOKEN_INK,
  .surface     = TOKEN_INK_2,
  .text        = TOKEN_PAPER,
  .text_dim    = TOKEN_MUTED,
  .accent      = TOKEN_GOLD,
  .accent_deep = TOKEN_GOLD_DEEP,
  .on_accent   = TOKEN_INK,
  .line        = TOKEN_LINE,
  .line_2      = TOKEN_LINE_2,
};

const theme_t *theme = &theme_dark;

static const gfx_color_t tokens[] = {
  TOKEN_INK, TOKEN_INK_2, TOKEN_GOLD, TOKEN_GOLD_DEEP, TOKEN_PAPER, TOKEN_PAPER_2, TOKEN_MUTED,
  TOKEN_LINE, TOKEN_LINE_2,
};

bool theme_is_token(gfx_color_t c) {
  for (unsigned i = 0; i < sizeof tokens / sizeof tokens[0]; i++)
    if (tokens[i] == c) return true;
  return false;
}
