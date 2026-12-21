/* GrimoireVNA: bulk calibration's band list (owner, 2026-12-21). GPL v3 or later. */
// The bands to calibrate at once (measure/calbulk.h), ticked in a list grouped as Multi-band Scan
// groups them: a group's row ticks or clears all its bands. The choice is kept in Settings
// (settings.bulk_bands); the first time, the HF group is ticked. START begins the run on the step
// screen (calibrate.c), with the bands ticked.
// Jog: a turn moves through the rows and on to the keys and the help mark, a push ticks (or presses
// the framed key), a long push goes back. Touch: a tap ticks; BACK, the page keys, START.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "settings.h"
#include "bands.h"
#include "calstore.h"
#include "screen.h"
#include "screens.h"

#define LIST_Y0  (SCR_STATUS_H + 5)
#define ROW_H    30
#define NOTE_H   58
#define ITEMS    (BAND_GROUPS + BAND_COUNT)

static uint32_t mask;
static uint8_t sel, first;
static int8_t key;                           // the jog on the key bar (K_N: the help mark), or -1

// Item i: a group's row (band -1), or a band's
static void item(int i, int *group, int *band) {
  for (int g = 0; g < BAND_GROUPS; g++) {
    if (i == 0) { *group = g; *band = -1; return; }
    i--;
    if (i < band_group_count(g)) { *group = g; *band = band_group_first(g) + i; return; }
    i -= band_group_count(g);
  }
  *group = -1; *band = -1;
}
static uint32_t group_mask(int g) {
  uint32_t m = 0;
  for (int k = 0; k < band_group_count(g); k++) m |= 1u << (band_group_first(g) + k);
  return m;
}
static int count(uint32_t m) { int n = 0; for (; m; m &= m - 1) n++; return n; }

static int list_y1(void) { return SCR_KEYS_Y - NOTE_H; }
static int visible(void) { return (list_y1() - LIST_Y0) / ROW_H; }

static void enter(void) {
  if (screen_returning()) return;            // back from the steps or help: as it was
  mask = settings.bulk_bands ? settings.bulk_bands : group_mask(BAND_GROUP_HF);
  sel = first = 0; key = -1;
}

//------------------------------------------------------------------------------
// Drawing
//------------------------------------------------------------------------------
// The rows on the screen: a group's as a heading with its count, a band's with a box filled when
// ticked (the shape tells them apart, not colour alone: FR-020)
static int rows_on(void) { int n = ITEMS - first, vis = visible(); return n < vis ? n : vis; }
static void draw_rows(void) {
  const font_t *nf = font(F_TEXT_13), *hf = font(F_MONO_11B), *cf = font(F_MONO_10);
  for (int v = 0; v < rows_on(); v++) {
    int i = first + v, y = LIST_Y0 + v * ROW_H, g, b;
    item(i, &g, &b);
    bool on = key < 0 && i == sel;
    if (on) { gfx_rect(0, y, SCR_W, ROW_H - 1, theme->surface); gfx_rect(0, y, 3, ROW_H - 1, theme->accent); }
    gfx_hline(0, y + ROW_H - 1, SCR_W, 1, theme->line);
    char s[24];
    if (b < 0) {
      uint32_t m = group_mask(g);
      gfx_text(11, gfx_text_mid(hf, y, ROW_H), hf, on ? theme->accent : theme->accent_deep, GFX_LEFT, text((text_id_t)band_group_name(g)));
      plot_printf(s, sizeof s, text(T_CAL_BANDS_PICKED), (unsigned)count(mask & m), (unsigned)count(m));
      gfx_text(SCR_W - 10, gfx_text_mid(cf, y, ROW_H), cf, theme->text_dim, GFX_RIGHT, gfx_strdup(s));
      continue;
    }
    gfx_text(27, gfx_text_mid(nf, y, ROW_H), nf, on ? theme->accent : theme->text, GFX_LEFT, text((text_id_t)band_name(b)));
    int bx = SCR_W - 10 - 14, by = y + (ROW_H - 14) / 2;
    if (mask & (1u << b)) gfx_rect(bx, by, 14, 14, theme->accent);
    else gfx_frame(bx, by, 14, 14, 1, theme->line_2);
  }
}
static int row_at(int x, int y) {
  (void)x;
  if (y < LIST_Y0 || y >= list_y1()) return -1;
  int v = (y - LIST_Y0) / ROW_H;
  return v < rows_on() ? v : -1;
}

// The page keys move the list a screen at a time (touch has no other way down it)
enum { K_BACK, K_UP, K_DOWN, K_START, K_N };
static const scr_keys_t *keys(void) {
  static scr_keys_t k;
  k = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 10, 0, KEY_NORMAL },
                      { text(T_KEY_UP), NULL, 0, 36, first > 0 ? KEY_NORMAL : KEY_OFF },
                      { text(T_KEY_DOWN), NULL, 0, 36, first + visible() < ITEMS ? KEY_NORMAL : KEY_OFF },
                      { text(T_KEY_START), NULL, 14, 0, mask ? KEY_MAIN : KEY_OFF } }, K_N };
  return &k;
}

typedef struct { uint32_t mask; uint8_t sel, first; int8_t key; int16_t vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  shown_t v;
  memset(&v, 0, sizeof v);
  v.mask = mask; v.sel = sel; v.first = first; v.key = key; v.vbat = (int16_t)screens_vbat();
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_CAL_BANDS_TITLE), true, NULL, -1, NULL, v.vbat };
  scr_status(&st);
  draw_rows();
  char s[40];
  plot_printf(s, sizeof s, text(T_CAL_BANDS_TICKED), (unsigned)count(mask));
  int y = list_y1() + 5;
  gfx_text(11, y, font(F_MONO_11B), theme->accent, GFX_LEFT, gfx_strdup(s));
  screens_wrap(11, y + font(F_MONO_11B)->height + 3, SCR_W - 22, font(F_TEXT_11), theme->text_dim, text(T_CAL_BANDS_PICK));
  scr_keys(keys());
  if (key >= 0) scr_jog_frame(keys(), key);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

//------------------------------------------------------------------------------
// Input
//------------------------------------------------------------------------------
static void tick(int i) {
  int g, b;
  item(i, &g, &b);
  if (g < 0) return;
  if (b < 0) {                               // a group: all on, or (all on already) all off
    uint32_t m = group_mask(g);
    UI_DID("group");
    mask = (mask & m) == m ? mask & ~m : mask | m;
  } else {
    UI_DID("tick");
    mask ^= 1u << b;
  }
}

static void start(void) {
  if (!mask) return;
  UI_DID("start");
  if (settings.bulk_bands != mask) { settings.bulk_bands = mask; config_save(); }   // kept for the next time
  cal_step_open_bulk(mask);
}

static void page(int d) {
  int vis = visible(), f = first + d * vis;
  if (f > ITEMS - vis) f = ITEMS - vis;
  if (f < 0) f = 0;
  if (f == first) return;
  UI_DID(d > 0 ? "page.down" : "page.up");
  first = (uint8_t)f;
  sel = first;
}

static void press(int k) {
  if (k == K_BACK) { UI_DID("back"); screen_back(); }
  else if (k == K_UP) page(-1);
  else if (k == K_DOWN) page(1);
  else if (k == K_START) start();
  else if (k == K_N) screens_help();
}

static void scroll_to_sel(void) {
  int vis = visible();
  if (sel < first) first = sel;
  if (sel >= first + vis) first = (uint8_t)(sel - vis + 1);
}

static void move(int d) {
  if (key >= 0) {                            // the key bar, then the help mark; up from the first key, back to the list
    int k = key + d;
    if (k < 0) { key = -1; return; }
    if (k <= K_N) key = (int8_t)k;
    return;
  }
  int s = sel + d;
  if (s >= ITEMS) { key = mask ? K_START : K_BACK; return; }   // past the last band: the key bar
  if (s < 0) return;
  sel = (uint8_t)s;
  scroll_to_sel();
  UI_DID("move");
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: move(ev->dir); break;
    case INPUT_PUSH: if (key >= 0) press(key); else tick(sel); break;
    case INPUT_BACK: if (key >= 0) key = -1; else press(K_BACK); break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      int r = row_at(ev->x, ev->y);
      key = -1;
      if (k >= 0) press(k);
      else if (r >= 0) { if (first + r != sel) UI_DID("move"); sel = (uint8_t)(first + r); tick(sel); }
      break;
    }
  }
}

const screen_t screen_cal_bands = { "cal_bands", enter, draw, event, T_HELP_CAL_BANDS };

#ifdef UI_COVERAGE
uint32_t cal_bands_cov_state(void) { return sel | (uint32_t)(key + 1) << 16 | (uint32_t)(mask != 0) << 24; }   // the place, not the ticks
#endif
