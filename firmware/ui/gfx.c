/* Modified for GrimoireVNA: moved from DipStick vna_modules/dt_gfx.c (DT-2.0 test 7 + overlay-poc ae8c9b8), renamed dt_ -> gfx_; size and orientation at run time; the panel scaling removed; UTF-8 text through font ranges (T027). See CREDITS.md. */
/*
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3, or (at your option)
 * any later version.
 */
// The drawing layer, see gfx.h
#include <string.h>
#include "gfx.h"

enum { P_RECT, P_TEXT, P_POLY, P_LINE, P_HDASH, P_VDASH, P_BITS };

typedef struct {
  uint8_t  type;
  uint8_t  a, b;               // dash on/off, line thickness, bits scale
  gfx_color_t c;
  int16_t  x, y, w, h;         // bounding box (rect / dash) or text origin
  union {
    struct { const font_t *f; const char *s; } t;
    struct { uint16_t first, n; } p;
    struct { const uint8_t *b; uint8_t n, stride; } m;   // 1-bit image
  } u;
} prim_t;

static prim_t  *prims;
static int16_t *points;
static char    *text_pool;
static int      max_prims, max_points, max_text;
static int      n_prims, n_points, n_text, overflow;
static gfx_color_t bg_color;
static int      orient = GFX_PORTRAIT, scr_w = GFX_SHORT, scr_h = GFX_LONG;

void gfx_set_memory(void *mem, uint32_t size) {
  uint8_t *m = (uint8_t *)mem;
  uint32_t pr = GFX_MAX_PRIMS * sizeof(prim_t), pt = GFX_MAX_POINTS * sizeof(int16_t);
  if (size < pr + pt + 256) { prims = NULL; return; }
  prims  = (prim_t *)m;                     max_prims = GFX_MAX_PRIMS;
  points = (int16_t *)(m + pr);             max_points = GFX_MAX_POINTS;
  text_pool = (char *)(m + pr + pt);
  max_text = size - pr - pt;
  if (max_text > GFX_TEXT_POOL) max_text = GFX_TEXT_POOL;
}

void gfx_set_orientation(int o) {
  orient = o == GFX_LANDSCAPE ? GFX_LANDSCAPE : GFX_PORTRAIT;
  scr_w = orient == GFX_LANDSCAPE ? GFX_LONG : GFX_SHORT;
  scr_h = orient == GFX_LANDSCAPE ? GFX_SHORT : GFX_LONG;
}
int gfx_orientation(void) { return orient; }
int gfx_width(void)       { return scr_w; }
int gfx_height(void)      { return scr_h; }

static prim_t *add(uint8_t type, gfx_color_t c) {
  if (!prims || n_prims >= max_prims) { overflow = 1; return NULL; }
  prim_t *p = &prims[n_prims++];
  p->type = type;
  p->c = c;
  return p;
}

void gfx_begin(gfx_color_t background) {
  n_prims = n_points = n_text = overflow = 0;
  bg_color = background;
}

int gfx_prim_count(void) { return n_prims; }
int gfx_overflow(void)   { return overflow; }

const char *gfx_strdup(const char *s) {
  int len = strlen(s) + 1;
  if (!prims || n_text + len > max_text) { overflow = 1; return ""; }
  char *d = &text_pool[n_text];
  memcpy(d, s, len);
  n_text += len;
  return d;
}

void gfx_rect(int x, int y, int w, int h, gfx_color_t c) {
  if (w <= 0 || h <= 0) return;
  prim_t *p = add(P_RECT, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = w; p->h = h;
}

void gfx_frame(int x, int y, int w, int h, int t, gfx_color_t c) {
  gfx_rect(x, y, w, t, c);
  gfx_rect(x, y + h - t, w, t, c);
  gfx_rect(x, y + t, t, h - 2 * t, c);
  gfx_rect(x + w - t, y + t, t, h - 2 * t, c);
}

void gfx_hline(int x, int y, int w, int t, gfx_color_t c) { gfx_rect(x, y, w, t, c); }
void gfx_vline(int x, int y, int h, int t, gfx_color_t c) { gfx_rect(x, y, t, h, c); }

void gfx_hdash(int x, int y, int w, int t, int on, int off, gfx_color_t c) {
  prim_t *p = add(P_HDASH, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = w; p->h = t;
  p->a = on > 0 ? on : 1; p->b = off > 0 ? off : 1;
}

void gfx_vdash(int x, int y, int h, int t, int on, int off, gfx_color_t c) {
  prim_t *p = add(P_VDASH, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = t; p->h = h;
  p->a = on > 0 ? on : 1; p->b = off > 0 ? off : 1;
}

static prim_t *add_points(uint8_t type, const int16_t *xy, int n, gfx_color_t c) {
  if (n < 2 || n_points + 2 * n > max_points) { overflow = 1; return NULL; }
  prim_t *p = add(type, c);
  if (!p) return NULL;
  int minx = 32767, miny = 32767, maxx = -32768, maxy = -32768;
  for (int i = 0; i < n; i++) {
    int x = xy[2 * i], y = xy[2 * i + 1];
    points[n_points + 2 * i] = x; points[n_points + 2 * i + 1] = y;
    if (x < minx) minx = x;
    if (x > maxx) maxx = x;
    if (y < miny) miny = y;
    if (y > maxy) maxy = y;
  }
  p->u.p.first = n_points; p->u.p.n = n;
  n_points += 2 * n;
  p->x = minx; p->y = miny; p->w = maxx - minx + 1; p->h = maxy - miny + 1;
  return p;
}

void gfx_poly(const int16_t *xy, int n, gfx_color_t c) { add_points(P_POLY, xy, n, c); }

void gfx_polyline(const int16_t *xy, int n, int thick, gfx_color_t c) {
  prim_t *p = add_points(P_LINE, xy, n, c);
  if (!p) return;
  if (thick < 1) thick = 1;
  p->a = thick;
  p->x -= thick; p->y -= thick; p->w += 2 * thick; p->h += 2 * thick;
}

void gfx_bits(int x, int y, const uint8_t *bits, int n, int stride, int scale, gfx_color_t c) {
  if (n <= 0 || scale <= 0) return;
  prim_t *p = add(P_BITS, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = p->h = n * scale; p->a = scale;
  p->u.m.b = bits; p->u.m.n = n; p->u.m.stride = stride;
}

//------------------------------------------------------------------------------
// Text
//------------------------------------------------------------------------------
uint32_t gfx_utf8_next(const char **ps) {
  const uint8_t *s = (const uint8_t *)*ps;
  uint32_t c = s[0];
  int n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
  if (n < 0) { *ps += 1; return 0xFFFD; }
  if (n > 0) {
    c &= 0x3F >> n;
    for (int i = 1; i <= n; i++) {
      if ((s[i] & 0xC0) != 0x80) { *ps += 1; return 0xFFFD; }   // cut short: skip the lead byte only
      c = (c << 6) | (s[i] & 0x3F);
    }
  }
  *ps += n + 1;
  return c;
}

static const font_glyph_t *glyph_of(const font_t *f, uint32_t cp) {
  for (int i = 0; i < f->nranges; i++) {
    const font_range_t *r = &f->ranges[i];
    if (cp >= r->first && cp <= r->last) return &f->g[r->glyph + (cp - r->first)];
  }
  return NULL;
}

static const font_glyph_t *glyph(const font_t *f, uint32_t cp) {
  const font_glyph_t *g = glyph_of(f, cp);
  if (!g && cp == 0x00A0) g = glyph_of(f, ' ');   // a no-break space (50 Ω kept on one line) in a font without one
  return g ? g : glyph_of(f, '?');
}

// Where font f's capitals are: the top of 'H' below the line top, and its height (the ascent's
// lower part when the font has no 'H')
static void caps(const font_t *f, int *top, int *h) {
  const font_glyph_t *g = glyph_of(f, 'H');
  if (g && g->h) { *top = g->yo; *h = g->h; return; }
  *top = f->ascent * 3 / 10; *h = f->ascent - *top;
}

int gfx_text_mid(const font_t *f, int box_y, int box_h) {
  int t, h;
  caps(f, &t, &h);
  return box_y + (box_h - h + 1) / 2 - t;
}

void gfx_text_mid2(const font_t *f1, const font_t *f2, int gap, int box_y, int box_h, int *y1, int *y2) {
  int t1, h1, t2, h2;
  caps(f1, &t1, &h1);
  caps(f2, &t2, &h2);
  int top = box_y + (box_h - (h1 + gap + h2) + 1) / 2;
  *y1 = top - t1;
  *y2 = top + h1 + gap - t2;
}

int gfx_text_baseline(const font_t *f, int y, const font_t *g) { return y + f->ascent - g->ascent; }

bool gfx_has(const font_t *f, const char *s) {
  while (*s) if (!glyph_of(f, gfx_utf8_next(&s))) return false;
  return true;
}

int gfx_text_width(const font_t *f, const char *s) {
  int w = 0;
  while (*s) {
    const font_glyph_t *g = glyph(f, gfx_utf8_next(&s));
    if (g) w += g->adv;
  }
  return w;
}

void gfx_text(int x, int y, const font_t *f, gfx_color_t c, int align, const char *s) {
  if (!s || !*s) return;
  int w = gfx_text_width(f, s);
  if (align == GFX_CENTER) x -= w / 2;
  else if (align == GFX_RIGHT) x -= w;
  prim_t *p = add(P_TEXT, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = w; p->h = f->height;
  p->u.t.f = f; p->u.t.s = s;
}

//------------------------------------------------------------------------------
// Rendering
//------------------------------------------------------------------------------
static uint16_t *band;          // current band buffer
static int band_y, band_h;

#define SWAP16(v) ((uint16_t)(((v) >> 8) | ((v) << 8)))

static void fill(int x, int y, int w, int h, gfx_color_t c) {
  int x1 = x + w, y1 = y + h;
  if (x < 0) x = 0;
  if (x1 > scr_w) x1 = scr_w;
  if (y < band_y) y = band_y;
  if (y1 > band_y + band_h) y1 = band_y + band_h;
  uint16_t v = SWAP16(c);
  for (; y < y1; y++) {
    uint16_t *row = &band[(y - band_y) * scr_w];
    for (int i = x; i < x1; i++) row[i] = v;
  }
}

// Blend color c over the band pixel with alpha a (0..15)
static inline void blend(int x, int y, gfx_color_t c, int a) {
  if (a <= 0 || (unsigned)x >= (unsigned)scr_w) return;
  y -= band_y;
  if ((unsigned)y >= (unsigned)band_h) return;
  uint16_t *d = &band[y * scr_w + x];
  if (a >= 15) { *d = SWAP16(c); return; }
  uint16_t b = SWAP16(*d);
  int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  int fr = c >> 11, fg = (c >> 5) & 63, fb = c & 31;
  int r = (fr * a + br * (15 - a) + 7) / 15;
  int g = (fg * a + bg * (15 - a) + 7) / 15;
  int bl = (fb * a + bb * (15 - a) + 7) / 15;
  *d = SWAP16((uint16_t)((r << 11) | (g << 5) | bl));
}

static void draw_glyph(int gx, int gy, const font_t *f, const font_glyph_t *g, gfx_color_t c) {
  int w = g->w, h = g->h;
  if (w == 0 || h == 0) return;
  int r0 = band_y - gy, r1 = band_y + band_h - gy;    // rows inside this band
  if (r0 < 0) r0 = 0;
  if (r1 > h) r1 = h;
  if (r0 >= r1) return;
  const uint8_t *d = f->bits + g->off;
  // 2-bit coverage 0..3 becomes blend alpha 0, 5, 10, 15
  if (!f->rle) {
    for (int r = r0; r < r1; r++)
      for (int col = 0; col < w; col++) {
        int i = r * w + col;
        int a = (d[i >> 2] >> (6 - 2 * (i & 3))) & 3;
        if (a) blend(gx + col, gy + r, c, a * 5);
      }
    return;
  }
  // Run-length: byte = coverage << 6 | (run - 1); decode from the start, skip rows above the band
  int pos = 0, end = r1 * w, start = r0 * w;
  while (pos < end) {
    uint8_t v = *d++;
    int a = (v >> 6) * 5, n = (v & 63) + 1;
    if (a && pos + n > start) {
      for (int k = 0; k < n; k++) {
        int i = pos + k;
        if (i < start || i >= end) continue;
        blend(gx + i % w, gy + i / w, c, a);
      }
    }
    pos += n;
  }
}

static void draw_text(const prim_t *p) {
  int x = p->x;
  const char *s = p->u.t.s;
  while (*s) {
    const font_glyph_t *g = glyph(p->u.t.f, gfx_utf8_next(&s));
    if (!g) continue;
    draw_glyph(x + g->xo, p->y + g->yo, p->u.t.f, g, p->c);
    x += g->adv;
  }
}

// Even-odd scanline fill, sampling each row at its center
static void draw_poly(const prim_t *p) {
  const int16_t *xy = &points[p->u.p.first];
  int n = p->u.p.n;
  int ya = p->y > band_y ? p->y : band_y;
  int yb = p->y + p->h < band_y + band_h ? p->y + p->h : band_y + band_h;
  for (int y = ya; y < yb; y++) {
    float sy = y + 0.5f, xs[16];
    int k = 0;
    for (int i = 0; i < n && k < 16; i++) {
      float x0 = xy[2 * i], y0 = xy[2 * i + 1];
      float x1 = xy[2 * ((i + 1) % n)], y1 = xy[2 * ((i + 1) % n) + 1];
      if ((y0 <= sy && y1 > sy) || (y1 <= sy && y0 > sy))
        xs[k++] = x0 + (sy - y0) * (x1 - x0) / (y1 - y0);
    }
    for (int i = 1; i < k; i++)                         // sort (k is tiny)
      for (int j = i; j > 0 && xs[j] < xs[j - 1]; j--) { float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
    for (int i = 0; i + 1 < k; i += 2) {
      int xa = (int)(xs[i] + 0.5f), xb = (int)(xs[i + 1] + 0.5f);
      fill(xa, y, xb - xa, 1, p->c);
    }
  }
}

// Thick line: step along the major axis, square brush
static void draw_line(const prim_t *p) {
  const int16_t *xy = &points[p->u.p.first];
  int t = p->a, h0 = t / 2;
  for (int i = 0; i + 1 < p->u.p.n; i++) {
    int x0 = xy[2 * i], y0 = xy[2 * i + 1], x1 = xy[2 * i + 2], y1 = xy[2 * i + 3];
    int ymin = (y0 < y1 ? y0 : y1) - t, ymax = (y0 > y1 ? y0 : y1) + t;
    if (ymax < band_y || ymin >= band_y + band_h) continue;
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
    if (steps == 0) steps = 1;
    // Only the steps near this band: a noisy phase, up and down the whole chart at every point, walked in
    // full for each of the bands was seen to wipe down the screen (owner, 2026-12-24)
    int s0 = 0, s1 = steps;
    if (dy) {
      int a = (band_y - t - 2 - y0) * steps / dy, b = (band_y + band_h + t + 2 - y0) * steps / dy;
      if (a > b) { int k = a; a = b; b = k; }
      if (a - 1 > s0) s0 = a - 1;
      if (b + 1 < s1) s1 = b + 1;
    }
    for (int s = s0; s <= s1; s++) {
      int x = x0 + (dx * s + (dx >= 0 ? steps / 2 : -steps / 2)) / steps;
      int y = y0 + (dy * s + (dy >= 0 ? steps / 2 : -steps / 2)) / steps;
      fill(x - h0, y - h0, t, t, p->c);
    }
  }
}

static void draw_dash(const prim_t *p) {
  int period = p->a + p->b;
  if (p->type == P_HDASH) {
    for (int x = 0; x < p->w; x++)
      if (x % period < p->a) fill(p->x + x, p->y, 1, p->h, p->c);
  } else {
    int ya = p->y > band_y ? p->y : band_y;
    int yb = p->y + p->h < band_y + band_h ? p->y + p->h : band_y + band_h;
    for (int y = ya; y < yb; y++)
      if ((y - p->y) % period < p->a) fill(p->x, y, p->w, 1, p->c);
  }
}

// 1-bit image: runs of set modules in the rows that cross this band
static void draw_bits(const prim_t *p) {
  int s = p->a, n = p->u.m.n;
  for (int r = 0; r < n; r++) {
    int y = p->y + r * s;
    if (y >= band_y + band_h || y + s <= band_y) continue;
    const uint8_t *row = p->u.m.b + r * p->u.m.stride;
    for (int c = 0; c < n;) {
      if (!(row[c >> 3] & (0x80 >> (c & 7)))) { c++; continue; }
      int e = c;
      while (e < n && (row[e >> 3] & (0x80 >> (e & 7)))) e++;
      fill(p->x + c * s, y, (e - c) * s, s, p->c);
      c = e;
    }
  }
}

void gfx_render(int y0, int y1, uint16_t *buf, int buf_pixels, gfx_flush_t flush) {
  int bh = buf_pixels / scr_w;
  if (bh < 1 || !prims) return;
  if (y0 < 0) y0 = 0;
  if (y1 > scr_h) y1 = scr_h;
  int half = 0;                              // pixels from one half of the buffer to the other
  if (bh > 1) { bh /= 2; half = bh * scr_w; }
  band = buf;
  for (band_y = y0; band_y < y1; band_y += bh, band = band == buf ? buf + half : buf) {
    band_h = (band_y + bh <= y1) ? bh : y1 - band_y;
    fill(0, band_y, scr_w, band_h, bg_color);
    for (int i = 0; i < n_prims; i++) {
      const prim_t *p = &prims[i];
      if (p->y >= band_y + band_h || p->y + p->h <= band_y) continue;   // not in this band
      switch (p->type) {
        case P_RECT:  fill(p->x, p->y, p->w, p->h, p->c); break;
        case P_TEXT:  draw_text(p); break;
        case P_POLY:  draw_poly(p); break;
        case P_LINE:  draw_line(p); break;
        case P_HDASH:
        case P_VDASH: draw_dash(p); break;
        case P_BITS:  draw_bits(p); break;
      }
    }
    flush(band_y, band_h, band);
  }
  flush(y1, 0, buf);
}
