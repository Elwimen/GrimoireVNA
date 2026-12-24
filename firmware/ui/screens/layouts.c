/* GrimoireVNA: the shared screen layouts (T033). GPL v3 or later. */
// See screen.h. Sizes, colours and fonts as on the approved design canvas: status bar 26 px on
// the surface colour with a hairline under it; keys 42 px high in a 48 px bar, square, line-2
// borders, the main key gold; list rows with a 3 px gold edge when selected; the big number in
// JetBrains Mono 72 px; charts on ink with a hairline grid.
#include "screen.h"
#include "flyout.h"
#include "theme.h"
#include "fontset.h"

// The shared parts follow the drawing layer's orientation: portrait for every screen, landscape for
// the chart's landscape view (T080). Only here and in chart.c is the size read at run time; the
// other screens keep screen.h's constants (cheaper: they fold).
#undef SCR_W
#undef SCR_H
#undef SCR_KEYS_Y
#define SCR_W      gfx_width()
#define SCR_H      gfx_height()
#define SCR_KEYS_Y (SCR_H - SCR_KEYS_H)

static gfx_color_t tone(uint8_t t) {
  switch (t) {
  case TONE_ACCENT: return theme->accent;
  case TONE_DEEP:   return theme->accent_deep;
  case TONE_TEXT:   return theme->text;
  default:          return theme->text_dim;
  }
}

static int mid(int top, int h, const font_t *f) { return gfx_text_mid(f, top, h); }   // by the letters (gfx.h)

// "4.1V" from millivolts, without printf
static const char *volts(int mv) {
  char v[8];
  int i = 0, whole = mv / 1000, tenth = mv % 1000 / 100;
  if (whole >= 10) v[i++] = (char)('0' + whole / 10 % 10);
  v[i++] = (char)('0' + whole % 10);
  v[i++] = '.'; v[i++] = (char)('0' + tenth); v[i++] = 'V'; v[i] = 0;
  return gfx_strdup(v);
}

//------------------------------------------------------------------------------
// Status bar
//------------------------------------------------------------------------------
static const char *last_title;
static int16_t mark_x, mark_w;              // where the help mark was drawn (0 wide: none)
const char *scr_status_title(void) { return last_title; }

void scr_status(const scr_status_t *s) {
  last_title = s->title;
  mark_w = 0;
  const font_t *title = font(F_TITLE_14), *mono = font(F_MONO_10);
  gfx_rect(0, 0, SCR_W, SCR_STATUS_H, theme->surface);
  gfx_hline(0, SCR_STATUS_H, SCR_W, 1, theme->line);
  int x = 8;
  if (s->title) {
    gfx_text(x, mid(0, SCR_STATUS_H, title), title, theme->text, GFX_LEFT, s->title);
    x += gfx_text_width(title, s->title) + 8;
  }
  if (s->help) {
    int w = gfx_text_width(mono, "?") + 6;
    gfx_frame(x, 6, w, 14, 1, theme->line_2);
    mark_x = (int16_t)x; mark_w = (int16_t)w;
    gfx_text(x + 3, mid(6, 14, mono), mono, theme->text_dim, GFX_LEFT, "?");
  }
  // Right to left: battery, calibration, band
  int r = SCR_W - 8;
  if (s->vbat_mv > 0) {
    const char *t = volts(s->vbat_mv);
    gfx_text(r, mid(0, SCR_STATUS_H, mono), mono, theme->text, GFX_RIGHT, t);
    r -= gfx_text_width(mono, t) + 8;
  }
  if (s->cal >= 0 && s->cal_text) {
    gfx_text(r, mid(0, SCR_STATUS_H, mono), mono, s->cal == 0 ? theme->text_dim : theme->accent, GFX_RIGHT, s->cal_text);
    r -= gfx_text_width(mono, s->cal_text) + 8;
  }
  if (s->band)
    gfx_text(r, mid(0, SCR_STATUS_H, mono), mono, theme->text, GFX_RIGHT, s->band);
}

bool scr_title_at(int x, int y) { return y >= 0 && y < SCR_STATUS_H && x < SCR_W / 2; }

//------------------------------------------------------------------------------
// Key bar
//------------------------------------------------------------------------------
#define KEY_PAD_L 3
#define KEY_GAP   3
#define KEY_TOP   (SCR_KEYS_Y + 3)              // under the hairline and 2 px
#define KEY_H     (SCR_KEYS_H - 1 - 2 - 3)

void scr_key_box(const scr_keys_t *k, int i, int *x, int *w) {
  int fixed = 0, weights = 0;
  for (int j = 0; j < k->n; j++) { if (k->key[j].weight) weights += k->key[j].weight; else fixed += k->key[j].width; }
  int free = SCR_W - 2 * KEY_PAD_L - KEY_GAP * (k->n - 1) - fixed, pos = KEY_PAD_L, used = 0, wsum = 0;
  for (int j = 0; j <= i; j++) {
    int kw;
    if (k->key[j].weight) {                        // shares of the free width, rounding kept exact
      wsum += k->key[j].weight;
      int end = weights ? free * wsum / weights : 0;
      kw = end - used; used = end;
    } else kw = k->key[j].width;
    if (j == i) { *x = pos; *w = kw; return; }
    pos += kw + KEY_GAP;
  }
}

void scr_keys(const scr_keys_t *k) {
  gfx_hline(0, SCR_KEYS_Y, SCR_W, 1, theme->line);
  for (int i = 0; i < k->n; i++) {
    const scr_key_t *key = &k->key[i];
    int x, w;
    scr_key_box(k, i, &x, &w);
    bool main = key->kind == KEY_MAIN;
    gfx_rect(x, KEY_TOP, w, KEY_H, main ? theme->accent : theme->surface);
    gfx_frame(x, KEY_TOP, w, KEY_H, 1, main ? theme->accent : theme->line_2);
    gfx_color_t ink = main ? theme->on_accent : key->kind == KEY_OFF ? theme->text_dim : theme->text;
    const font_t *lf = font(F_MONO_11B);
    if (key->small) {
      const font_t *sf = font(F_MONO_10), *vf = font(F_MONO_13);
      int y1, y2;
      gfx_text_mid2(sf, vf, 5, KEY_TOP, KEY_H, &y1, &y2);
      gfx_text(x + w / 2, y1, sf, main ? theme->on_accent : theme->text_dim, GFX_CENTER, key->small);
      gfx_text(x + w / 2, y2, vf, ink, GFX_CENTER, key->label);
    } else if (key->label) {
      gfx_text(x + w / 2, mid(KEY_TOP, KEY_H, lf), lf, ink, GFX_CENTER, key->label);
    }
    if (key->menu) for (int r = 0; r < 4; r++) gfx_hline(x + w - 11 + r, KEY_TOP + 4 + r, 7 - 2 * r, 1, main ? theme->on_accent : theme->text_dim);
  }
  flyout_draw();                              // the last thing drawn on every screen: a menu over all of it
}

int scr_key_at(const scr_keys_t *k, int x, int y) {
  if (y < SCR_KEYS_Y || y >= SCR_H) return -1;
  for (int i = 0; i < k->n; i++) {
    int kx, kw;
    scr_key_box(k, i, &kx, &kw);
    // the gaps belong to the key on their left, so no tap on the bar is lost
    if (x >= kx && x < kx + kw + KEY_GAP) return k->key[i].kind == KEY_OFF ? -1 : i;
  }
  return -1;
}

void scr_jog_frame(const scr_keys_t *k, int sel) {
  if (sel == k->n) {                          // the help mark: one place past the last key
    if (mark_w) gfx_frame(mark_x - 3, 3, mark_w + 6, 20, 2, theme->text);
    return;
  }
  int x, w;
  scr_key_box(k, sel, &x, &w);
  gfx_frame(x, SCR_KEYS_Y + 2, w, SCR_KEYS_H - 5, 2, theme->text);
}

//------------------------------------------------------------------------------
// List
//------------------------------------------------------------------------------
int scr_list_visible(const scr_list_t *l, int y0, int y1) {
  int n = (y1 - y0) / (l->row_h ? l->row_h : 30);
  return n < l->n - l->first ? n : l->n - l->first;
}

void scr_list(int y0, int y1, const scr_list_t *l) {
  int h = l->row_h ? l->row_h : 30, vis = scr_list_visible(l, y0, y1);
  bool two = h >= 44;
  const font_t *name_f = font(two ? F_TEXT_13B : F_TEXT_13), *mono = font(F_MONO_10), *state_f = font(F_MONO_11B);
  for (int v = 0; v < vis; v++) {
    int i = l->first + v, y = y0 + v * h;
    const scr_row_t *r = &l->rows[i];
    bool sel = i == l->sel && !l->dim;
    if (sel) { gfx_rect(0, y, SCR_W, h - 1, theme->surface); gfx_rect(0, y, 3, h - 1, theme->accent); }
    gfx_hline(0, y + h - 1, SCR_W, 1, theme->line);
    gfx_color_t name_c = l->dim ? theme->text_dim : sel ? theme->accent : theme->text;
    if (!two) {
      gfx_text(11, mid(y, h, name_f), name_f, name_c, GFX_LEFT, r->name);
      if (r->value) gfx_text(SCR_W - 8, mid(y, h, mono), mono, sel ? theme->text : theme->text_dim, GFX_RIGHT, r->value);
      continue;
    }
    int y1, y2;
    gfx_text_mid2(name_f, mono, 8, y, h - 1, &y1, &y2);
    gfx_text(11, y1, name_f, name_c, GFX_LEFT, r->name);
    if (r->sub) gfx_text(11, y2, mono, theme->text_dim, GFX_LEFT, r->sub);
    if (r->state) gfx_text(SCR_W - 8, gfx_text_baseline(name_f, y1, state_f), state_f, l->dim ? theme->text_dim : tone(r->state_tone), GFX_RIGHT, r->state);
    if (r->note) gfx_text(SCR_W - 8, y2, mono, theme->text_dim, GFX_RIGHT, r->note);
  }
}

int scr_row_at(const scr_list_t *l, int y0, int y1, int x, int y) {
  (void)x;
  int h = l->row_h ? l->row_h : 30;
  if (y < y0 || y >= y1) return -1;
  int v = (y - y0) / h;
  return v < scr_list_visible(l, y0, y1) ? l->first + v : -1;
}

//------------------------------------------------------------------------------
// The big number
//------------------------------------------------------------------------------
int scr_big(int y, const scr_big_t *b) {
  const font_t *label = font(F_MONO_10), *big = font(F_MONO_72), *word = font(F_MONO_11B);
  gfx_hline(8, y, SCR_W - 16, 1, theme->line);
  gfx_text(8, y + 4, label, theme->text_dim, GFX_LEFT, b->label);
  int vy = y + 4 + label->height;
  gfx_text(4, vy, big, theme->text, GFX_LEFT, b->value);
  int bottom = vy + big->height, ry = bottom - 40;   // the rating sits low, beside the digits
  if (ry < y + 4) ry = y + 4;                        // (small digits: the fallback fonts)
  if (b->uncal && b->word) {
    const char *u = b->word;
    int w = gfx_text_width(word, u) + 10;
    gfx_rect(SCR_W - 8 - w, ry, w, word->height + 4, theme->text_dim);
    gfx_text(SCR_W - 8 - w / 2, gfx_text_mid(word, ry, word->height + 4), word, theme->on_accent, GFX_CENTER, u);
  } else if (b->rating > 0) {
    for (int i = 0; i < 5; i++) {
      int sx = SCR_W - 8 - (5 - i) * 15;
      if (i < b->rating) gfx_rect(sx, ry, 12, 12, theme->accent);
      else gfx_frame(sx, ry, 12, 12, 1, theme->accent);
    }
    if (b->word) gfx_text(SCR_W - 8, ry + 16, word, theme->accent, GFX_RIGHT, b->word);
  }
  return bottom - y;
}

//------------------------------------------------------------------------------
// Chart
//------------------------------------------------------------------------------
// The trace goes to the display list in runs of TRACE_RUN points, each starting on the last one of
// the run before: gfx_polyline() copies the points, so a small buffer does (a whole landscape
// chart's points would take 1.9 KB of fixed RAM)
#define TRACE_RUN 32
static int16_t xy[2 * TRACE_RUN];

static int value_y(const scr_chart_t *c, float v) {
  if (v < c->ymin) v = c->ymin;
  if (v > c->ymax) v = c->ymax;
  float span = c->ymax - c->ymin;
  return c->y + c->h - 1 - (int)((v - c->ymin) / (span > 0 ? span : 1) * (c->h - 1) + 0.5f);
}

void scr_chart_frame(const scr_chart_t *c) {
  const font_t *mono = font(F_MONO_10);
  gfx_rect(c->x - 1, c->y - 1, c->w + 2, c->h + 2, theme->bg);
  gfx_frame(c->x - 1, c->y - 1, c->w + 2, c->h + 2, 1, theme->line);
  if (c->band_x1 > c->band_x0) gfx_rect(c->x + c->band_x0, c->y, c->band_x1 - c->band_x0, c->h, theme->surface);
  for (int g = 0; g <= c->grid; g++) {
    int y = c->y + c->h - 1 - g * (c->h - 1) / (c->grid ? c->grid : 1);
    if (g > 0 && g < c->grid) gfx_hline(c->x, y, c->w, 1, theme->line);
    int step = (c->h - 1) / (c->grid ? c->grid : 1);
    // Every grid line labelled where a label and a gap fit a step, else every other one
    if (c->grid_label && c->grid_label[g] && (step >= mono->height + 4 || g % 2 == 0)) {
      int ty = y - mono->height + 2;
      // The top label under the markers' tags, where the step leaves room for it below them
      int room = step >= 3 * mono->height + 2;
      if (ty < c->y + (room ? mono->height + 2 : 0)) ty = c->y + (room ? mono->height + 2 : 0);
      gfx_text(c->x + c->w - 3, ty, mono, theme->text_dim, GFX_RIGHT, c->grid_label[g]);
    }
  }
}

void scr_chart_trace(const scr_chart_t *c, const float *v, int n, gfx_color_t color, int thick) {
  if (n < 2) return;
  if (n > c->w) n = c->w;
  for (int start = 0; start < n - 1; start += TRACE_RUN - 1) {
    int k = n - start < TRACE_RUN ? n - start : TRACE_RUN;
    for (int j = 0; j < k; j++) {
      int i = start + j;
      xy[2 * j] = (int16_t)(c->x + i * (c->w - 1) / (n - 1));
      xy[2 * j + 1] = (int16_t)value_y(c, v[i]);
    }
    gfx_polyline(xy, k, thick, color);
  }
}

void scr_chart_marker(const scr_chart_t *c, int px, const char *name, bool primary) { scr_chart_marker_row(c, px, name, primary, 0); }

void scr_chart_marker_row(const scr_chart_t *c, int px, const char *name, bool primary, int row) {
  const font_t *mono = font(F_MONO_10);
  gfx_color_t col = primary ? theme->accent : theme->text;
  if (primary) gfx_vline(c->x + px, c->y, c->h, 1, col);
  else gfx_vdash(c->x + px, c->y, c->h, 1, 2, 2, col);
  int w = gfx_text_width(mono, name) + 6, bx = c->x + px - w / 2;
  if (bx < c->x) bx = c->x;
  if (bx + w > c->x + c->w) bx = c->x + c->w - w;
  int ty = c->y + row * (mono->height + 2);
  gfx_rect(bx, ty, w, mono->height + 1, col);
  gfx_text(bx + w / 2, ty, mono, theme->on_accent, GFX_CENTER, name);
}
