/* GrimoireVNA: host test of the theme firmware/ui/theme.c (T029). GPL v3 or later. */
// Checks each token's RGB565 value against the constitution's hex, that every role is a token,
// and that each text role meets 4.5:1 contrast (WCAG, from the sRGB hex values) on the
// backgrounds it is drawn on in the approved designs.
#include <stdio.h>
#include <math.h>
#include "theme.c"

static int fails = 0;
#define CHECK(cond, ...) do { int ok_ = (cond); printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

typedef struct { const char *name; unsigned hex; gfx_color_t token; } tok_t;
static const tok_t table[] = {      // the constitution, principle V (1.2.0)
  { "ink", 0x0B0B0D, TOKEN_INK }, { "ink-2", 0x15151A, TOKEN_INK_2 }, { "gold", 0xF8D060, TOKEN_GOLD },
  { "gold-deep", 0xC9912B, TOKEN_GOLD_DEEP }, { "paper", 0xF6F3EA, TOKEN_PAPER },
  { "paper-2", 0xEFEBDE, TOKEN_PAPER_2 }, { "muted", 0x8C8884, TOKEN_MUTED },
  { "line", 0x2A2A30, TOKEN_LINE }, { "line-2", 0x3A3A40, TOKEN_LINE_2 },
};

static unsigned hex_of(gfx_color_t c) {     // the token's hex, found through the table
  for (unsigned i = 0; i < sizeof table / sizeof table[0]; i++) if (table[i].token == c) return table[i].hex;
  return 0xFFFFFFFF;
}
static double lin(unsigned v) { double s = v / 255.0; return s <= 0.04045 ? s / 12.92 : pow((s + 0.055) / 1.055, 2.4); }
static double lum(unsigned hex) { return 0.2126 * lin(hex >> 16) + 0.7152 * lin((hex >> 8) & 255) + 0.0722 * lin(hex & 255); }
static double contrast(gfx_color_t a, gfx_color_t b) {
  double la = lum(hex_of(a)), lb = lum(hex_of(b));
  return (fmax(la, lb) + 0.05) / (fmin(la, lb) + 0.05);
}

int main(void) {
  printf("tokens\n");
  for (unsigned i = 0; i < sizeof table / sizeof table[0]; i++) {
    unsigned h = table[i].hex;
    gfx_color_t want = (gfx_color_t)((((h >> 16) & 0xF8) << 8) | (((h >> 8) & 0xFC) << 3) | ((h & 0xFF) >> 3));
    CHECK(table[i].token == want && theme_is_token(want), "%-9s #%06X -> 0x%04X", table[i].name, h, want);
  }
  CHECK(!theme_is_token(GFX_RGB(0x1E, 0x1E, 0x24)), "a grey that is not a token is refused");

  printf("roles are tokens\n");
  const gfx_color_t *r = (const gfx_color_t *)theme;
  for (unsigned i = 0; i < sizeof(theme_t) / sizeof(gfx_color_t); i++)
    CHECK(theme_is_token(r[i]), "role %u is a token", i);

  printf("text contrast (at least 4.5:1)\n");
  struct { const char *what; gfx_color_t fg, bg; } pairs[] = {
    { "text on bg", theme->text, theme->bg },               { "text on surface", theme->text, theme->surface },
    { "text_dim on bg", theme->text_dim, theme->bg },       { "text_dim on surface", theme->text_dim, theme->surface },
    { "accent on bg", theme->accent, theme->bg },           { "accent on surface", theme->accent, theme->surface },
    { "accent_deep on bg", theme->accent_deep, theme->bg }, { "accent_deep on surface", theme->accent_deep, theme->surface },
    { "on_accent on accent", theme->on_accent, theme->accent },
  };
  for (unsigned i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
    double c = contrast(pairs[i].fg, pairs[i].bg);
    CHECK(c >= 4.5, "%-24s %.2f:1", pairs[i].what, c);
  }
  printf("lines are visible on the screen\n");
  CHECK(contrast(theme->line, theme->bg) > 1.2 && contrast(theme->line_2, theme->bg) > contrast(theme->line, theme->bg),
        "line %.2f:1, line-2 %.2f:1 on bg", contrast(theme->line, theme->bg), contrast(theme->line_2, theme->bg));

  printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
