/* GrimoireVNA: the menu that holding a key opens (owner, 2026-12-24). GPL v3 or later. */
// A tap on a key that steps through values takes the next one; held for half a second it opens this
// menu of all of them beside it, the one in use marked. A tap on an option takes it, a tap anywhere
// else closes the menu; with the jog a turn moves, a push takes, a long push closes. Every option can
// also be reached by stepping, so the jog alone needs no menu (SC-006). The screen gives the options
// (screen_t.options, asked again for every drawing) and acts on the choice (screen_t.pick).
// The larger functions are in part C with the modules (platform/h4.ld), part A being nearly full:
// without a good part C there are no menus, and the keys step as ever.
#include <string.h>
#include "gfx.h"
#include "theme.h"
#include "fontset.h"
#include "screen.h"
#include "modrun.h"
#include "flyout.h"

#define ROW_H   36
#define PAD     16

static uint8_t open_id, cur;                  // the open menu (0: none), and the marked option
static int16_t at_x, at_y;                    // where the finger was

bool flyout_shown(void) { return open_id; }
void flyout_close(void) { open_id = 0; }

static void fill(flyout_t *m, int id, int x, int y) {
  const screen_t *s = screen_current();
  memset(m, 0, sizeof *m);
  m->id = (uint8_t)id;
  if (s && s->options) s->options(m, x, y);
}

bool flyout_at(int x, int y) {
  flyout_t m;
  if (open_id || !partc_ok()) return false;   // an open menu takes its taps as the finger lands
  fill(&m, 0, x, y);
  return m.id && m.n > 1;
}

// The menu's box: beside the finger, inside the screen, never over the status bar or the keys
FLYOUT_CODE static void box(const flyout_t *m, int *x, int *y, int *w) {
  int h = m->n * ROW_H, top = SCR_STATUS_H + 2, bottom = gfx_height() - SCR_KEYS_H - 2;
  *w = 90;
  for (int i = 0; i < m->n; i++) {
    int tw = gfx_text_width(font(F_TEXT_13B), m->opt[i]) + 2 * PAD;
    if (tw > *w) *w = tw;
  }
  *x = at_x - *w / 2;
  if (*x > gfx_width() - 4 - *w) *x = gfx_width() - 4 - *w;
  if (*x < 4) *x = 4;
  *y = at_y > gfx_height() / 2 ? at_y - 18 - h : at_y + 18;
  if (*y > bottom - h) *y = bottom - h;
  if (*y < top) *y = top;
}

FLYOUT_CODE static void draw(void) {
  flyout_t m;
  int x, y, w;
  const font_t *f = font(F_TEXT_13B);
  fill(&m, open_id, -1, -1);
  box(&m, &x, &y, &w);
  gfx_rect(x - 3, y - 3, w + 6, m.n * ROW_H + 6, theme->bg);
  gfx_frame(x - 2, y - 2, w + 4, m.n * ROW_H + 4, 2, theme->accent);
  for (int i = 0; i < m.n; i++) {
    int ry = y + i * ROW_H;
    if (i == cur) { gfx_rect(x, ry, w, ROW_H, theme->surface); gfx_rect(x, ry, 3, ROW_H, theme->accent); }
    if (i) gfx_hline(x, ry, w, 1, theme->line);
    gfx_text(x + PAD, gfx_text_mid(f, ry, ROW_H), f, i == cur ? theme->accent : theme->text, GFX_LEFT, m.opt[i]);
  }
}
void flyout_draw(void) { if (open_id) draw(); }

FLYOUT_CODE static bool event(const input_event_t *ev) {
  flyout_t m;
  int x, y, w, i = -1;
  if (!open_id) {
    fill(&m, 0, ev->x, ev->y);
    if (!m.id || m.n < 2) return false;
    open_id = m.id; cur = m.sel < m.n ? m.sel : 0;
    at_x = ev->x; at_y = ev->y;
    return true;
  }
  fill(&m, open_id, -1, -1);
  switch (ev->kind) {
    case INPUT_TURN: if (cur + ev->dir >= 0 && cur + ev->dir < m.n) cur = (uint8_t)(cur + ev->dir); return true;
    case INPUT_PUSH: i = cur; break;
    case INPUT_TAP:
      box(&m, &x, &y, &w);
      if (ev->x >= x && ev->x < x + w && ev->y >= y && ev->y < y + m.n * ROW_H) i = (ev->y - y) / ROW_H;
      break;
    default: break;
  }
  open_id = 0;
  if (i >= 0) screen_current()->pick(m.id, i);
  return true;
}
bool flyout_event(const input_event_t *ev) { return (open_id || ev->kind == INPUT_HOLD) && event(ev); }
