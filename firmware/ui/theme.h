/* GrimoireVNA: the theme (T029). GPL v3 or later. */
// The constitution's colour tokens (principle V, 1.2.0) and the roles screens use. This header and
// theme.c are the only places in the firmware where a colour value is written; screens use
// theme->role, never a hex value. A second theme would be another theme_t (research R7).
#ifndef THEME_H
#define THEME_H

#include <stdbool.h>
#include "gfx.h"

// The tokens, from the constitution's table (sRGB hex -> RGB565)
#define TOKEN_INK        GFX_RGB(0x0B, 0x0B, 0x0D)
#define TOKEN_INK_2      GFX_RGB(0x15, 0x15, 0x1A)
#define TOKEN_GOLD       GFX_RGB(0xF8, 0xD0, 0x60)
#define TOKEN_GOLD_DEEP  GFX_RGB(0xC9, 0x91, 0x2B)
#define TOKEN_PAPER      GFX_RGB(0xF6, 0xF3, 0xEA)
#define TOKEN_PAPER_2    GFX_RGB(0xEF, 0xEB, 0xDE)
#define TOKEN_MUTED      GFX_RGB(0x8C, 0x88, 0x84)
#define TOKEN_LINE       GFX_RGB(0x2A, 0x2A, 0x30)
#define TOKEN_LINE_2     GFX_RGB(0x3A, 0x3A, 0x40)

typedef struct {
  gfx_color_t bg;          // the screen
  gfx_color_t surface;     // status bar, keys, chart areas, selected rows
  gfx_color_t text;        // body text and values
  gfx_color_t text_dim;    // labels, units, secondary values
  gfx_color_t accent;      // what to act on: the main key, the selection, the live trace, ratings
  gfx_color_t accent_deep; // section headings, the outside part of a trace, a second accent
  gfx_color_t on_accent;   // text on accent
  gfx_color_t line;        // hairlines, dividers, chart grids
  gfx_color_t line_2;      // key borders, inactive outlines
} theme_t;

extern const theme_t theme_dark;
extern const theme_t *theme;              // the one in use

// True when c is one of the tokens (the simulator asserts this for every colour drawn, T066)
bool theme_is_token(gfx_color_t c);

#endif
