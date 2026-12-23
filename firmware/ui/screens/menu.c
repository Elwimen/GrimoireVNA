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
#include "modrun.h"

#define PAD       4
#define TOP       (SCR_STATUS_H + 6)
#define HEAD_H    14
#define GAP       4
#define TILE_H    61
#define COLS      3
#define TILE_W    ((SCR_W - 2 * PAD - (COLS - 1) * GAP) / COLS)

typedef struct { uint8_t icon; uint16_t label; const screen_t *screen; const char *did; } tile_t;
static const tile_t tiles[] = {              // MEASURE, then SETUP
  { ICON_ANTENNA,   T_MENU_ANTENNA,   &screen_check,       "open.check" },
  { ICON_TUNE,      T_MENU_TUNE,      &screen_tune,        "open.tune" },
  { ICON_MULTI,     T_MENU_MULTI,     &screen_multi,       "open.multi" },
  { ICON_CHARTS,    T_MENU_CHARTS,    &screen_chart,       "open.charts" },
  { ICON_SAVED,     T_MENU_SAVED,     &screen_saved,       "open.saved" },
  { ICON_CALIBRATE, T_MENU_CALIBRATE, &screen_calibrate,   "open.calibrate" },
  { ICON_SETTINGS,  T_MENU_SETTINGS,  &screen_settings,    "open.settings" },
  { ICON_USBDRIVE,  T_MENU_USBDRIVE,  &screen_usbdrive,    "open.usbdrive" },
  { ICON_MODULES,   T_MENU_MODULES,   &screen_modules,     "open.modules" },
  { ICON_ABOUT,     T_MENU_ABOUT,     &screen_about,       "open.about" },
};
#define MEASURES 5
#define SETUPS   5
// Between them TOOLS: what the user chose in the Modules list (settings.tools; owner, 2026-12-23), up to
// two rows, each a module by its id or Cable Check
static int tools(void) { return settings_tools(); }
static int count(void) { return MEASURES + tools() + SETUPS; }
static int calibrate_tile(void) { return MEASURES + tools(); }
static const char *tool(int i) { int t = i - MEASURES; return t >= 0 && t < tools() ? settings.tools[t] : NULL; }   // tile i's tool id, or NULL
static const tile_t *fixed(int i) { return &tiles[i < MEASURES ? i : i - tools()]; }
static const struct { char id[5]; uint8_t icon; } tool_icons[] = {
  { TOOL_CABLE, ICON_CABLE }, { "COAX", ICON_COAX }, { "LOSS", ICON_LOSSGAIN }, { "FILT", ICON_FILTER }, { "CHOK", ICON_CHOKE },
  { "DIPS", ICON_DIPS }, { "RLCM", ICON_RLC },
};
static uint8_t tool_icon(const char *id) {
  for (unsigned i = 0; i < sizeof tool_icons / sizeof tool_icons[0]; i++) if (!memcmp(tool_icons[i].id, id, 4)) return tool_icons[i].icon;
  return ICON_MODULES;                       // a module from the card
}
// A tool's name, from its header: a built-in module's in flash; a card module's in the module list,
// which enter() reads for it. NULL: not on the card now
static const char *tool_name(const char *id) {
  if (!memcmp(id, TOOL_CABLE, 4)) return text(T_MENU_CABLE);
  for (int i = modrun_builtin_count() - 1; i >= 0; i--) if (!memcmp(modrun_builtins[i].hdr->id, id, 4)) return modrun_builtins[i].hdr->name;
  if (modrun_valid()) for (int r = modrun_rows() - 1; r >= 0; r--) if (!memcmp(modrun_row(r)->e.id, id, 4)) return modrun_row(r)->name;
  return NULL;
}
static int group_count(int g) { return g == 0 ? MEASURES : g == 1 ? tools() : SETUPS; }
static const uint16_t group_name[3] = { T_MENU_GROUP_MEASURE, T_MENU_GROUP_TOOLS, T_MENU_GROUP_SETUP };

static uint8_t sel;

// Where tile i is (and where each heading is): the board's layout, top to bottom
static int group_y(int g) {
  int y = TOP;
  for (int k = 0; k < g; k++) y += HEAD_H + GAP + ((group_count(k) + COLS - 1) / COLS) * (TILE_H + GAP);
  return y;
}
static void tile_box(int i, int *x, int *y) {
  int g = i < MEASURES ? 0 : i < MEASURES + tools() ? 1 : 2, k = i - (g == 0 ? 0 : g == 1 ? MEASURES : MEASURES + tools());
  *x = PAD + (k % COLS) * (TILE_W + GAP);
  *y = group_y(g) + HEAD_H + GAP + (k / COLS) * (TILE_H + GAP);
}
int menu_bottom(void) { int x, y; tile_box(count() - 1, &x, &y); return y + TILE_H; }

static bool calibrated(void) {
  const calfile_entry_t *l;
  uint8_t id[12];
  int n = calstore_list(&l);
  calfiles_unit_id(id);
  for (int i = 0; i < n; i++) if (l[i].readable && !memcmp(l[i].head.unit_id, id, 12)) return true;
  return calstore_bands() != 0;             // band calibrations (bulk)
}

static void enter(void) {
  if (!modrun_valid())                       // a card module among the TOOLS: its name is on the card
    for (int i = 0; i < tools(); i++) if (!tool_name(settings.tools[i])) { int c; modrun_scan(&c); break; }
  if (screen_returning()) { if (sel > count()) sel = (uint8_t)count(); return; }   // back from a tile: the highlight stays on it (Modules may have changed TOOLS)
  sel = calibrated() ? 0 : (uint8_t)calibrate_tile();      // FR-007: Calibrate first until there is a calibration
}

typedef struct { uint8_t sel, style, cal; int16_t vbat; char tools[SETTINGS_TOOLS][4]; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  shown_t v;
  memset(&v, 0, sizeof v);
  v.sel = sel; v.style = settings.menu_style; v.cal = calibrated(); v.vbat = (int16_t)screens_vbat();
  memcpy(v.tools, settings.tools, sizeof v.tools);
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_MENU_TITLE), true, NULL, (int8_t)(v.cal ? 2 : 0), screens_cal_text(v.cal ? 2 : 0), v.vbat };
  scr_status(&st);
  const font_t *hf = font(F_MONO_11B), *lf = font(v.style ? F_TEXT_13 : F_TEXT_11);
  for (int g = 0; g < 3; g++) {
    if (!group_count(g)) continue;           // no TOOLS chosen: no heading
    int y = group_y(g);
    const char *name = text((text_id_t)group_name[g]);
    gfx_text(PAD + 2, gfx_text_mid(hf, y, HEAD_H), hf, theme->accent_deep, GFX_LEFT, name);
    int x0 = PAD + 2 + gfx_text_width(hf, name) + 6;
    gfx_hline(x0, y + HEAD_H / 2, SCR_W - PAD - 2 - x0, 1, theme->line);
  }
  for (int i = 0; i < count(); i++) {
    int x, y;
    tile_box(i, &x, &y);
    const char *id = tool(i), *name = id ? tool_name(id) : text((text_id_t)fixed(i)->label);
    bool on = i == sel, usable = name != NULL;
    char s[20];
    if (!name) { memcpy(s, id, 4); s[4] = 0; name = gfx_strdup(s); }
    else if (gfx_text_width(lf, name) > TILE_W - 6) {   // a card module's long name
      int k = 0;
      while (k < 17 && name[k]) { s[k] = name[k]; s[k + 1] = 0; if (gfx_text_width(lf, s) > TILE_W - 10) break; k++; }
      s[k] = '.'; s[k + 1] = 0;
      name = gfx_strdup(s);
    }
    gfx_rect(x, y, TILE_W, TILE_H, on ? theme->accent : theme->surface);
    gfx_frame(x, y, TILE_W, TILE_H, 1, on ? theme->accent : theme->line);
    gfx_color_t ink = on ? theme->on_accent : usable ? theme->accent : theme->line_2;
    gfx_color_t lab = on ? theme->on_accent : usable ? theme->text : theme->text_dim;
    if (!v.style) gfx_bits(x + (TILE_W - ICON_SIZE) / 2, y + 6, icons[id ? tool_icon(id) : fixed(i)->icon], ICON_SIZE, ICON_STRIDE, 1, ink);
    // labels only: the label in the middle; else in the space under the icon
    int ly = v.style ? gfx_text_mid(lf, y, TILE_H) : gfx_text_mid(lf, y + 6 + ICON_SIZE, TILE_H - 6 - ICON_SIZE);
    gfx_text(x + TILE_W / 2, ly, lf, lab, GFX_CENTER, name);
  }
  if (sel == count()) { static const scr_keys_t none = { .n = 0 }; scr_jog_frame(&none, 0); }   // the help mark
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void open(int i) {
  if (i == count()) { screens_help(); return; }
  const char *id = tool(i);
  if (id) {
    UI_DID("open.tool");
    if (!memcmp(id, TOOL_CABLE, 4)) screen_open(&screen_cable);
    else modules_open_id(id);
    return;
  }
  UI_DID(fixed(i)->did);
  screen_open(fixed(i)->screen);
}

static int tile_at(int x, int y) {
  for (int i = 0; i < count(); i++) {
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
      sel = (uint8_t)(s < 0 ? 0 : s > count() ? count() : s);   // the jog's way to a tile (a tap opens it); after the last, the help mark
      break;
    }
    case INPUT_PUSH: open(sel); break;
    case INPUT_BACK: screen_back(); break;   // the first screen: nothing below it
    case INPUT_TAP: {
      int i = tile_at(ev->x, ev->y);
      if (i >= 0) { sel = (uint8_t)i; open(i); }
      break;
    }
  }
}

const screen_t screen_menu = { "menu", enter, draw, event, "menu" };
