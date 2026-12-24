/* Modified for GrimoireVNA: moved from DipStick vna_modules/dt_gfx.h (DT-2.0 test 7 + overlay-poc ae8c9b8), renamed dt_ -> gfx_; size and orientation at run time; the panel scaling removed; UTF-8 text (T027). See CREDITS.md. */
/*
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3, or (at your option)
 * any later version.
 */
// The drawing layer: a small display list rendered in horizontal bands into one pixel buffer,
// then sent to the LCD. Everything in a band is composed before it is sent, so anti-aliased text
// blends into the real background and nothing flickers.
//
// Pure C with no firmware dependencies: the simulator and the host tests build this same file.
//
// Size and orientation are run-time values (research R6): portrait is 320 x 480, landscape
// 480 x 320. The LCD turns its own scan direction (MADCTL), so this layer only draws bands of
// the current width; the caller sets the LCD's rotation to match.
#ifndef GFX_H
#define GFX_H

#include <stdint.h>
#include <stdbool.h>
#include "font.h"

typedef uint16_t gfx_color_t;                // RGB565
#define GFX_RGB(r, g, b) ((gfx_color_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

enum { GFX_LEFT = 0, GFX_CENTER = 1, GFX_RIGHT = 2 };

enum { GFX_PORTRAIT = 0, GFX_LANDSCAPE = 1 };
#define GFX_SHORT 320                         // the panel's sides
#define GFX_LONG  480

// The display list's memory: the caller's, in CCM on the H4 (the CPU only uses it, no DMA).
// GFX_MEMORY bytes are enough for any screen on the H4; a 64-bit host (the simulator) has
// bigger primitives, so it needs GFX_MEMORY_HOST.
#define GFX_MAX_PRIMS   150
#define GFX_MAX_POINTS  1200                  // Smith chart: grid circles plus a trace
#define GFX_TEXT_POOL   2048
#define GFX_MEMORY      8020
#if defined(__arm__)
#define GFX_CCM __attribute__((section(".ram4_clear")))
#elif !defined(GFX_CCM)
#define GFX_CCM                               // the simulator gives its own, to check no DMA reaches it
#endif
void gfx_set_memory(void *mem, uint32_t size);

// Orientation for the next frames; width and height follow it
void gfx_set_orientation(int orientation);
int  gfx_orientation(void);
int  gfx_width(void);
int  gfx_height(void);

// Start a new frame (clears the display list)
void gfx_begin(gfx_color_t background);

// Primitives, in pixels of the current orientation
void gfx_rect(int x, int y, int w, int h, gfx_color_t c);
void gfx_frame(int x, int y, int w, int h, int t, gfx_color_t c);
void gfx_hline(int x, int y, int w, int t, gfx_color_t c);
void gfx_vline(int x, int y, int h, int t, gfx_color_t c);
void gfx_hdash(int x, int y, int w, int t, int on, int off, gfx_color_t c);
void gfx_vdash(int x, int y, int h, int t, int on, int off, gfx_color_t c);
void gfx_poly(const int16_t *xy, int n, gfx_color_t c);                 // filled polygon, n points
void gfx_polyline(const int16_t *xy, int n, int thick, gfx_color_t c);  // open line, n points
// 1-bit image (n x n modules, rows of `stride` bytes, MSB first, 1 = drawn), each module scale x scale px
void gfx_bits(int x, int y, const uint8_t *bits, int n, int stride, int scale, gfx_color_t c);
// Text, UTF-8: y is the top of the font's line box; x is the anchor for the alignment.
// A character the font lacks is drawn as '?'.
void gfx_text(int x, int y, const font_t *f, gfx_color_t c, int align, const char *s);
bool gfx_has(const font_t *f, const char *s);   // f has every character of s (some fonts hold numbers and a few units only)
int  gfx_text_width(const font_t *f, const char *s);
// The y for text in font f whose capitals sit centred in a box (box_y, box_h high): by the
// letters' ink, not the line box, so a font with more room above its letters (the fallback
// fonts) is centred too
int  gfx_text_mid(const font_t *f, int box_y, int box_h);
// Two lines, f1 over f2 with gap pixels between their capitals, centred together in a box
void gfx_text_mid2(const font_t *f1, const font_t *f2, int gap, int box_y, int box_h, int *y1, int *y2);
// The y for text in font g on the same baseline as text in font f drawn at y (a unit beside a value)
int  gfx_text_baseline(const font_t *f, int y, const font_t *g);
// Copy a string into the frame's text pool (for strings built on the stack)
const char *gfx_strdup(const char *s);

// Render rows [y0, y1) through a pixel buffer of buf_pixels pixels, used as two halves in turn: flush()
// may return while a band is still being sent, if it first waits for the one before. A last call with
// h 0 asks it to wait for the last band: the buffer is the caller's again then. flush() receives each
// finished band, gfx_width() pixels wide: byte-swapped RGB565, ready for the LCD.
typedef void (*gfx_flush_t)(int y, int h, const uint16_t *buf);
void gfx_render(int y0, int y1, uint16_t *buf, int buf_pixels, gfx_flush_t flush);

// Frame statistics (for tests)
int gfx_prim_count(void);
int gfx_overflow(void);

// UTF-8: the code point at *s, moving *s past it (a bad byte gives U+FFFD and moves one byte)
uint32_t gfx_utf8_next(const char **s);

#endif
