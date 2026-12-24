/* GrimoireVNA: the simulator's build of firmware/ui/gfx.c, with a display-list hash for the coverage walk (T034) and the look check (T066). GPL v3 or later. */
// gfx.c is built here unchanged, with its gfx_render() renamed, so the simulator can stand in
// front of it: normally it renders as on the unit; with sim_list_only set it only hashes the
// display list (every primitive, its colour, points and text) into sim_list_hash. The coverage
// walk draws thousands of states and needs only to tell them apart; rasterizing each would take
// minutes. Two frames with the same list draw the same pixels, so the hash tells states apart
// as well as the pixels would.
//
// Every frame, rendered or hashed, also goes through the look check (FR-020, T066): each colour
// drawn must be one of the theme's tokens, and each text must have at least 4.5:1 contrast with
// what is under it: the last filled rectangle drawn before it that holds the text's centre, or
// the frame's background. Each finding is kept once (its two colours) with the screen and the
// text where it was first seen; scenarios/look.c reports them.
#define gfx_render gfx_render_real
#include "gfx.c"
#undef gfx_render
#include <math.h>
#include <stdio.h>
#include "theme.h"
#include "screens/registry.h"
#include "sim.h"

//------------------------------------------------------------------------------
// The look check
//------------------------------------------------------------------------------
// The tokens' exact sRGB values (the constitution's table, as theme.h writes them), for the
// contrast: RGB565 drops bits that would move a ratio near 4.5 by a few hundredths
static const struct { gfx_color_t c; uint32_t rgb; } token_rgb[] = {
  { TOKEN_INK, 0x0B0B0D }, { TOKEN_INK_2, 0x15151A }, { TOKEN_GOLD, 0xF8D060 }, { TOKEN_GOLD_DEEP, 0xC9912B },
  { TOKEN_PAPER, 0xF6F3EA }, { TOKEN_PAPER_2, 0xEFEBDE }, { TOKEN_MUTED, 0x8C8884 }, { TOKEN_LINE, 0x2A2A30 },
  { TOKEN_LINE_2, 0x3A3A40 },
};

static double channel(int v) {
  double c = v / 255.0;
  return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static double luminance(gfx_color_t c) {
  uint32_t rgb = 0;
  int known = 0;
  for (unsigned i = 0; i < sizeof token_rgb / sizeof token_rgb[0]; i++)
    if (token_rgb[i].c == c) { rgb = token_rgb[i].rgb; known = 1; break; }
  if (!known) rgb = (uint32_t)((c >> 11) << 3) << 16 | (uint32_t)(((c >> 5) & 0x3F) << 2) << 8 | (uint32_t)((c & 0x1F) << 3);
  return 0.2126 * channel(rgb >> 16 & 0xFF) + 0.7152 * channel(rgb >> 8 & 0xFF) + 0.0722 * channel(rgb & 0xFF);
}

double sim_contrast(gfx_color_t a, gfx_color_t b) {
  double la = luminance(a), lb = luminance(b);
  return la > lb ? (la + 0.05) / (lb + 0.05) : (lb + 0.05) / (la + 0.05);
}

sim_look_t sim_look;

static void look_add(int kind, gfx_color_t fg, gfx_color_t bg, const char *s) {
  for (int i = 0; i < sim_look.n; i++)
    if (sim_look.f[i].kind == kind && (kind == SIM_LOOK_OVERLAP ? !strncmp(sim_look.f[i].text, s, sizeof sim_look.f[i].text - 1)
                                                               : sim_look.f[i].fg == fg && sim_look.f[i].bg == bg)) return;
  if (sim_look.n >= SIM_LOOK_MAX) { sim_look.more = 1; return; }
  sim_look_finding_t *f = &sim_look.f[sim_look.n++];
  f->kind = kind; f->fg = fg; f->bg = bg;
  const screen_t *cur = screen_current();
  snprintf(f->screen, sizeof f->screen, "%s", cur && cur->name ? cur->name : "-");
  snprintf(f->text, sizeof f->text, "%s", s ? s : "");
}

// A text's ink: from its glyphs, not its line box (the fallback fonts' boxes have room above)
static void ink_box(const prim_t *p, int *x0, int *y0, int *x1, int *y1) {
  int top = 999, bot = -999;
  const char *t = p->u.t.s;
  while (*t) {
    const font_glyph_t *g = glyph(p->u.t.f, gfx_utf8_next(&t));
    if (!g || !g->h) continue;
    if (g->yo < top) top = g->yo;
    if (g->yo + g->h > bot) bot = g->yo + g->h;
  }
  if (top > bot) { top = 0; bot = 0; }
  *x0 = p->x; *x1 = p->x + p->w; *y0 = p->y + top; *y1 = p->y + bot;
}

// Texts whose ink overlaps another's (owner, 2026-12-21: overlapping strings are a problem)
// Not where a rectangle drawn between the two covers all they share (a menu over the screen, flyout.c)
static bool covered(int i, int j, int x0, int y0, int x1, int y1) {
  for (int k = i + 1; k < j; k++) {
    const prim_t *r = &prims[k];
    if (r->type == P_RECT && r->x <= x0 && r->y <= y0 && r->x + r->w >= x1 && r->y + r->h >= y1) return true;
  }
  return false;
}
static void overlap_check(void) {
  for (int i = 0; i < n_prims; i++) {
    if (prims[i].type != P_TEXT) continue;
    int a0, b0, a1, b1;
    ink_box(&prims[i], &a0, &b0, &a1, &b1);
    for (int j = i + 1; j < n_prims; j++) {
      if (prims[j].type != P_TEXT) continue;
      int c0, d0, c1, d1;
      ink_box(&prims[j], &c0, &d0, &c1, &d1);
      if (a0 < c1 && c0 < a1 && b0 < d1 && d0 < b1 &&      // any ink in common
          !covered(i, j, a0 > c0 ? a0 : c0, b0 > d0 ? b0 : d0, a1 < c1 ? a1 : c1, b1 < d1 ? b1 : d1)) {
        char s[64];
        snprintf(s, sizeof s, "\"%.24s\" / \"%.24s\"", prims[i].u.t.s, prims[j].u.t.s);
        look_add(SIM_LOOK_OVERLAP, 0, 0, s);
      }
    }
  }
}

static void look_check(void) {
  sim_look.frames++;
  overlap_check();
  if (!theme_is_token(bg_color)) look_add(SIM_LOOK_COLOUR, bg_color, bg_color, "(background)");
  for (int i = 0; i < n_prims; i++) {
    const prim_t *p = &prims[i];
    if (!theme_is_token(p->c)) look_add(SIM_LOOK_COLOUR, p->c, p->c, p->type == P_TEXT ? p->u.t.s : "(shape)");
    if (p->type != P_TEXT) continue;
    sim_look.texts++;
    int cx = p->x + p->w / 2, cy = p->y + p->h / 2;
    gfx_color_t under = bg_color;
    for (int j = i - 1; j >= 0; j--) {
      const prim_t *r = &prims[j];
      if (r->type == P_RECT && cx >= r->x && cx < r->x + r->w && cy >= r->y && cy < r->y + r->h) { under = r->c; break; }
    }
    double k = sim_contrast(p->c, under);
    if (k < sim_look.min || sim_look.min == 0) sim_look.min = k;
    if (k < 4.5) look_add(SIM_LOOK_CONTRAST, p->c, under, p->u.t.s);
  }
}

bool sim_list_only;
uint32_t sim_list_hash;

static uint32_t mix(uint32_t h, const void *p, size_t n) {
  const uint8_t *b = p;
  while (n--) { h ^= *b++; h *= 16777619u; }
  return h;
}

void gfx_render(int y0, int y1, uint16_t *buf, int buf_pixels, gfx_flush_t flush) {
  look_check();
  if (!sim_list_only) { gfx_render_real(y0, y1, buf, buf_pixels, flush); return; }
  uint32_t h = 2166136261u;
  int16_t head[4] = { (int16_t)orient, (int16_t)bg_color, (int16_t)y0, (int16_t)y1 };
  h = mix(h, head, sizeof head);
  for (int i = 0; i < n_prims; i++) {
    const prim_t *p = &prims[i];
    int16_t f[8] = { p->type, p->a, p->b, (int16_t)p->c, p->x, p->y, p->w, p->h };
    h = mix(h, f, sizeof f);
    switch (p->type) {
      case P_TEXT: h = mix(h, &p->u.t.f, sizeof p->u.t.f); h = mix(h, p->u.t.s, strlen(p->u.t.s)); break;
      case P_POLY: case P_LINE: h = mix(h, &points[p->u.p.first], sizeof(int16_t) * 2 * p->u.p.n); break;
      case P_BITS: h = mix(h, &p->u.m.b, sizeof p->u.m.b); h = mix(h, &p->u.m.n, 2); break;
      default: break;
    }
  }
  sim_list_hash = h ? h : 1;               // 0 means "nothing drawn"
}

bool sim_text_shown(const char *s) {
  for (int i = 0; i < n_prims; i++)
    if (prims[i].type == P_TEXT && strcmp(prims[i].u.t.s, s) == 0) return true;
  return false;
}

bool sim_text_contains(const char *s) {
  for (int i = 0; i < n_prims; i++)
    if (prims[i].type == P_TEXT && strstr(prims[i].u.t.s, s)) return true;
  return false;
}
