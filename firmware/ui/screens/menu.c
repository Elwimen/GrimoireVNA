/* GrimoireVNA: the main menu, tiles (T130, T064; the M0 list before it, T047), on the design canvas's Main board. GPL v3 or later. */
// FR-026, contracts/ui-screens.md "Main menu": every top-level screen as a tile, 3 across, under
// MEASURE, TOOLS and SETUP; a tile holds its icon (ui/icons, part B) above its label, or with the
// menu style "labels only" the label alone. A screen not written yet has its tile shown dimmed and
// not usable. Before the unit has a calibration on the card, Calibrate is highlighted (FR-007).
// Jog: turn through the tiles in reading order and on to the help mark, push to open, a long push back. Touch: a tap on a
// tile opens it; a tap on a heading does nothing.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "settings.h"
#include "calstore.h"
#include "icons.h"
#include "screen.h"
#include "screens.h"

#define PAD       4
#define TOP       (SCR_STATUS_H + 6)
#define HEAD_H    14
#define GAP       4
#define TILE_H    61
#define COLS      3
#define TILE_W    ((SCR_W - 2 * PAD - (COLS - 1) * GAP) / COLS)

typedef struct { uint8_t icon; uint16_t label; const screen_t *screen; const char *did; const char *mod; } tile_t;   // mod: a built-in module's id, opened directly
static const tile_t tiles[ICON_COUNT] = {
  { ICON_ANTENNA,   T_MENU_ANTENNA,   &screen_check,       "open.check", NULL },
  { ICON_TUNE,      T_MENU_TUNE,      &screen_tune,        "open.tune", NULL },
  { ICON_MULTI,     T_MENU_MULTI,     &screen_multi,       "open.multi", NULL },
  { ICON_CHARTS,    T_MENU_CHARTS,    &screen_chart,       "open.charts", NULL },  // Story 4 (T078, T082)
  { ICON_SAVED,     T_MENU_SAVED,     &screen_saved,       "open.saved", NULL },
  { ICON_CABLE,     T_MENU_CABLE,     &screen_cable,       "open.cable", NULL },   // Story 5 (T087)
  { ICON_COAX,      T_MENU_COAX,      NULL,                "open.coax",   "COAX" },   // Story 5, built-in modules (part C)
  { ICON_LOSSGAIN,  T_MENU_LOSSGAIN,  NULL,                "open.loss",   "LOSS" },
  { ICON_FILTER,    T_MENU_FILTER,    NULL,                "open.filter", "FILT" },
  { ICON_CHOKE,     T_MENU_CHOKE,     NULL,                "open.choke",  "CHOK" },
  { ICON_MODULES,   T_MENU_MODULES,   &screen_modules,     "open.modules", NULL }, // Story 6 (T097)
  { ICON_CALIBRATE, T_MENU_CALIBRATE, &screen_calibrate,   "open.calibrate", NULL },
  { ICON_SETTINGS,  T_MENU_SETTINGS,  &screen_settings,    "open.settings", NULL },
  { ICON_USBDRIVE,  T_MENU_USBDRIVE,  &screen_usbdrive,    "open.usbdrive", NULL }, // Story 6 (T099)
  { ICON_ABOUT,     T_MENU_ABOUT,     &screen_about,       "open.about", NULL },
};
#define T_CALIBRATE 11
static const struct { uint8_t first, count; uint16_t name; } groups[3] = {
  { 0, 5, T_MENU_GROUP_MEASURE }, { 5, 6, T_MENU_GROUP_TOOLS }, { 11, 4, T_MENU_GROUP_SETUP },
};

static uint8_t sel;

// Where tile i is (and where each heading is): the board's layout, top to bottom
static int group_y(int g) {
  int y = TOP;
  for (int k = 0; k < g; k++) y += HEAD_H + GAP + ((groups[k].count + COLS - 1) / COLS) * (TILE_H + GAP);
  return y;
}
static void tile_box(int i, int *x, int *y) {
  int g = i < 5 ? 0 : i < 11 ? 1 : 2, k = i - groups[g].first;
  *x = PAD + (k % COLS) * (TILE_W + GAP);
  *y = group_y(g) + HEAD_H + GAP + (k / COLS) * (TILE_H + GAP);
}
int menu_bottom(void) { int x, y; tile_box(ICON_COUNT - 1, &x, &y); return y + TILE_H; }

static bool calibrated(void) {
  const calfile_entry_t *l;
  uint8_t id[12];
  int n = calstore_list(&l);
  calfiles_unit_id(id);
  for (int i = 0; i < n; i++) if (l[i].readable && !memcmp(l[i].head.unit_id, id, 12)) return true;
  return calstore_bands() != 0;             // band calibrations (bulk)
}

static void enter(void) {
  if (screen_returning()) return;            // back from a tile: the highlight stays on it
  sel = calibrated() ? 0 : T_CALIBRATE;      // FR-007: Calibrate first until there is a calibration
}

typedef struct { uint8_t sel, style, cal; int16_t vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  shown_t v;
  memset(&v, 0, sizeof v);
  v.sel = sel; v.style = settings.menu_style; v.cal = calibrated(); v.vbat = (int16_t)screens_vbat();
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_MENU_TITLE), true, NULL, (int8_t)(v.cal ? 2 : 0), screens_cal_text(v.cal ? 2 : 0), v.vbat };
  scr_status(&st);
  const font_t *hf = font(F_MONO_11B), *lf = font(v.style ? F_TEXT_13 : F_TEXT_11);
  for (int g = 0; g < 3; g++) {
    int y = group_y(g);
    const char *name = text((text_id_t)groups[g].name);
    gfx_text(PAD + 2, gfx_text_mid(hf, y, HEAD_H), hf, theme->accent_deep, GFX_LEFT, name);
    int x0 = PAD + 2 + gfx_text_width(hf, name) + 6;
    gfx_hline(x0, y + HEAD_H / 2, SCR_W - PAD - 2 - x0, 1, theme->line);
  }
  for (int i = 0; i < ICON_COUNT; i++) {
    int x, y;
    tile_box(i, &x, &y);
    bool on = i == sel, usable = tiles[i].screen != NULL || tiles[i].mod != NULL;
    gfx_rect(x, y, TILE_W, TILE_H, on ? theme->accent : theme->surface);
    gfx_frame(x, y, TILE_W, TILE_H, 1, on ? theme->accent : theme->line);
    gfx_color_t ink = on ? theme->on_accent : usable ? theme->accent : theme->line_2;
    gfx_color_t lab = on ? theme->on_accent : usable ? theme->text : theme->text_dim;
    if (!v.style) gfx_bits(x + (TILE_W - ICON_SIZE) / 2, y + 6, icons[tiles[i].icon], ICON_SIZE, ICON_STRIDE, 1, ink);
    // labels only: the label in the middle; else in the space under the icon
    int ly = v.style ? gfx_text_mid(lf, y, TILE_H) : gfx_text_mid(lf, y + 6 + ICON_SIZE, TILE_H - 6 - ICON_SIZE);
    gfx_text(x + TILE_W / 2, ly, lf, lab, GFX_CENTER, text((text_id_t)tiles[i].label));
  }
  if (sel == ICON_COUNT) { static const scr_keys_t none = { .n = 0 }; scr_jog_frame(&none, 0); }   // the help mark
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void open(int i) {
  if (i == ICON_COUNT) { screens_help(); return; }
  if (tiles[i].mod) { UI_DID(tiles[i].did); modules_open_id(tiles[i].mod); return; }
  if (!tiles[i].screen) return;              // not written yet
  UI_DID(tiles[i].did);
  screen_open(tiles[i].screen);
}

static int tile_at(int x, int y) {
  for (int i = 0; i < ICON_COUNT; i++) {
    int tx, ty;
    tile_box(i, &tx, &ty);
    if (x >= tx && x < tx + TILE_W && y >= ty && y < ty + TILE_H) return i;
  }
  return -1;
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: {
      int s = sel + ev->dir;
      sel = (uint8_t)(s < 0 ? 0 : s > ICON_COUNT ? ICON_COUNT : s);   // the jog's way to a tile (a tap opens it); after the last, the help mark
      break;
    }
    case INPUT_PUSH: open(sel); break;
    case INPUT_BACK: screen_back(); break;   // the first screen: nothing below it
    case INPUT_TAP: {
      int i = tile_at(ev->x, ev->y);
      if (i >= 0 && (tiles[i].screen || tiles[i].mod)) { sel = (uint8_t)i; open(i); }
      break;
    }
  }
}

const screen_t screen_menu = { "menu", enter, draw, event, T_HELP_MENU };
