/* GrimoireVNA: the module list (T097), on DipStick's overlay-poc module list (dt_mods.c). GPL v3 or later. See CREDITS.md. */
// FR-050..FR-055, contracts/module-api.md "Which one runs": one row per module id, built in or on
// the card (GRIMOIRE/MODULES), with its name, what it does or why it was refused, its version and
// where it comes from. OPEN reads it and starts it (nothing loads before, FR-052); a refusal stays
// on its row. CHOOSE turns the list into
// the choice of the main menu's TOOLS (owner, 2026-12-23): a push or a tap on a row ticks it or takes the
// tick off, six at most, in the order ticked; DONE saves. The rows go by name (owner, 2026-12-26), Cable Check, a screen that can be in TOOLS
// too, among them; last comes USB drive (FR-053), to copy modules from a PC. Card reads happen in enter() and the event handlers, never while drawing.
// Jog: a turn moves through the modules and on to the key bar and the help mark, a push opens
// (or presses the framed key), a long push goes back. Touch: a tap selects, a tap on the selected
// one opens, and neither moves the list: up and down scroll it; BACK, CHOOSE, OPEN.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "screen.h"
#include "screens.h"
#include "modrun.h"
#include "settings.h"

#define LIST_Y0  (SCR_STATUS_H + 5)
#define ROW_H    50
#define NOTE_H   60

static int n;                                // rows, or < 0: no card and nothing built in
static int card;                             // the card was read
static uint8_t sel, first;
static int8_t key;                           // the jog's frame on the key bar, or -1
static bool choosing, full;                  // ticking TOOLS; a seventh was tried
static bool usb_done;                        // back from USB drive: its row says so

// The menu's TOOLS (settings.h)
int settings_tools(void) {
  int n = 0;
  while (n < SETTINGS_TOOLS && settings.tools[n][0]) n++;
  return n;
}
int settings_tool_at(const char *id) {
  for (int i = settings_tools() - 1; i >= 0; i--) if (!memcmp(settings.tools[i], id, 4)) return i;
  return -1;
}
void settings_tool_toggle(const char *id) {
  int i = settings_tool_at(id), n = settings_tools();
  if (i < 0) { if (n < SETTINGS_TOOLS) memcpy(settings.tools[n], id, 4); return; }
  memmove(settings.tools[i], settings.tools[i + 1], (size_t)(SETTINGS_TOOLS - 1 - i) * 4);
  memset(settings.tools[SETTINGS_TOOLS - 1], 0, 4);
}

static int mods(void) { return n > 0 ? n : 0; }   // the modules; Cable Check's row is among theirs, USB drive's after them
static uint8_t cable_row;
static void scan(void) {
  n = modrun_scan(&card);
  for (cable_row = 0; cable_row < mods() && modrun_name_cmp(modrun_row(cable_row)->name, text(T_CABLE_TITLE)) < 0;) cable_row++;
}
static int mod_at(int row) { return row < cable_row ? row : row - 1; }   // a row's module (not Cable Check's or USB drive's)
static int last(void) { return mods() + 1; }
static bool on_cable(void) { return sel == cable_row; }   // Cable Check: a screen, listed so TOOLS can have it
static bool on_usb(void) { return sel == last(); }
static const modrun_mod_t *sel_mod(void) { return on_cable() || on_usb() ? NULL : modrun_row(mod_at(sel)); }
// The selected row's place in the menu's TOOLS (settings.h): its id, or NULL for USB drive
static const char *tool_id(void) { return on_usb() ? NULL : on_cable() ? TOOL_CABLE : sel_mod()->e.id; }
static int list_y1(void) { return SCR_KEYS_Y - NOTE_H; }
#define VIS ((list_y1() - LIST_Y0) / ROW_H)
// For the jog: scrolled so that the selected row shows, and the one before and after it where there is one
static void show_sel(void) {
  int vis = VIS, lo = sel > 0 ? sel - 1 : 0, hi = sel < last() ? sel + 1 : sel;
  if (lo < first) first = (uint8_t)lo;
  if (hi >= first + vis) first = (uint8_t)(hi - vis + 1);
}
// For touch: nearly a page up or down; the selected row stays one that shows
static bool can_scroll(int d) { return d < 0 ? first > 0 : first + VIS <= last(); }
static void scroll(int d) {
  if (!can_scroll(d)) return;
  int f = first + d * (VIS - 1), end = last() + 1 - VIS;
  first = (uint8_t)(f < 0 ? 0 : f > end ? end : f);
  if (sel < first) sel = first;
  if (sel >= first + VIS) sel = (uint8_t)(first + VIS - 1);
  usb_done = full = false;
  UI_DID("scroll");
}

static void enter(void) {
  if (screen_returning() && modrun_valid()) return;   // back from help: as it was
  choosing = full = false;
  bool from_usb = screen_returning() && on_usb();
  if (!screen_returning()) { sel = first = 0; key = -1; }
  scan();                                    // the list again (a module ran in its RAM, or the PC had the card)
  usb_done = from_usb && card;
  if (from_usb) { sel = (uint8_t)last(); show_sel(); }
  else if (sel > last()) sel = first = 0;
}

static uint16_t err_text(int st) {
  switch (st) {
    case GV_ERR_NOT_MODULE: return T_MOD_ERR_NOT_MODULE;
    case GV_ERR_API:        return T_MOD_ERR_API;
    case GV_ERR_CRC:        return T_MOD_ERR_CRC;
    case GV_ERR_TOO_BIG:    return T_MOD_ERR_TOO_BIG;
    case GV_ERR_RAM:        return T_MOD_ERR_RAM;
    case GV_ERR_NO_START:   return T_MOD_ERR_NO_START;
    default:                return T_MOD_ERR_DAMAGED;
  }
}

//------------------------------------------------------------------------------
// Drawing
//------------------------------------------------------------------------------
static const scr_list_t *list(void) {
  static scr_list_t l;
  int m = mods();
  for (int i = 0; i <= m; i++) {
    if (i == cable_row) {
      screens_rows[i] = (scr_row_t){ text(T_CABLE_TITLE), NULL, text(T_MOD_CABLE_SUB), NULL, text(T_MOD_BUILTIN), TONE_ACCENT };
      continue;
    }
    const modrun_mod_t *r = modrun_row(mod_at(i));
    char s[12];
    plot_printf(s, sizeof s, "v%u", (unsigned)r->e.version);
    bool bad = r->e.status != GV_OK;
    screens_rows[i] = (scr_row_t){ r->name, NULL, bad ? text((text_id_t)err_text(r->e.status)) : r->info,
                                   bad ? text(T_MOD_REFUSED) : gfx_strdup(s),
                                   text(r->e.builtin ? T_MOD_BUILTIN : T_MOD_CARD), (uint8_t)(bad ? TONE_DIM : TONE_ACCENT) };
  }
  _Static_assert(MODRUN_MAX + 2 <= SCREENS_ROWS, "the rows fit");
  screens_rows[m + 1] = (scr_row_t){ text(T_MENU_USBDRIVE), NULL, text(T_MOD_USB_SUB), NULL, NULL, TONE_DIM };
  for (int i = 0; i <= m; i++) {             // a tick on those in TOOLS
    char s[16];
    const modrun_mod_t *r = i == cable_row ? NULL : modrun_row(mod_at(i));
    if (settings_tool_at(r ? r->e.id : TOOL_CABLE) < 0) continue;
    plot_printf(s, sizeof s, "\xE2\x9C\x93 %s", r && r->e.status == GV_OK ? screens_rows[i].state : "");
    screens_rows[i].state = gfx_strdup(s);
  }
  l = (scr_list_t){ screens_rows, (uint8_t)(m + 2), key < 0 ? sel : 255, first, ROW_H, false };
  return &l;
}

enum { K_BACK, K_UP, K_DOWN, K_CHOOSE, K_OPEN, K_N };   // choosing: DONE in K_BACK's place, up and down
static const scr_keys_t *keys(void) {
  bool ok = !sel_mod() || sel_mod()->e.status == GV_OK;
  key_kind_t up = can_scroll(-1) ? KEY_NORMAL : KEY_OFF, down = can_scroll(+1) ? KEY_NORMAL : KEY_OFF;
  if (choosing) {
    screens_keys = (scr_keys_t){ { { text(T_KEY_DONE), NULL, 1, 0, KEY_MAIN }, { text(T_KEY_UP), NULL, 0, 36, up }, { text(T_KEY_DOWN), NULL, 0, 36, down } }, 3 };
    return &screens_keys;
  }
  screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 10, 0, KEY_NORMAL }, { text(T_KEY_UP), NULL, 0, 36, up }, { text(T_KEY_DOWN), NULL, 0, 36, down },
                      { text(T_KEY_CHOOSE), text(T_MENU_GROUP_TOOLS), 12, 0, KEY_NORMAL },
                      { text(T_KEY_OPEN), NULL, 14, 0, ok ? KEY_MAIN : KEY_OFF } }, K_N };
  return &screens_keys;
}

typedef struct { int n; uint8_t sel, first, status, card_status, usb_done, choosing, full; int8_t key; char tools[SETTINGS_TOOLS][4]; int16_t vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  shown_t v;
  memset(&v, 0, sizeof v);
  v.n = n; v.sel = sel; v.first = first; v.key = key; v.vbat = (int16_t)screens_vbat();
  v.usb_done = usb_done;
  v.choosing = choosing; v.full = full; memcpy(v.tools, settings.tools, sizeof v.tools);
  const modrun_mod_t *m = sel_mod();
  if (m) { v.status = m->e.status; v.card_status = m->e.card_status; }
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  gfx_begin(theme->bg);
  scr_status_t st = { text(choosing ? T_MENU_GROUP_TOOLS : T_MOD_TITLE), true, NULL, -1, NULL, v.vbat };
  scr_status(&st);
  scr_list(LIST_Y0, list_y1(), list());
  // The note: why the card's copy was refused, what is missing, or the warning to trust the source
  char s[96];
  const char *note;
  bool hot = false;
  if (choosing) { note = text(full ? T_MOD_TOOLS_FULL : T_MOD_CHOOSE); hot = full; }
  else if (on_usb()) note = text(usb_done ? T_MOD_USB_DONE : !card ? T_MOD_NO_CARD : n <= 0 ? T_MOD_EMPTY : T_MOD_USB_NOTE);
  else if (m && v.card_status != GV_OK) {
    plot_printf(s, sizeof s, text(T_MOD_CARD_REFUSED), text((text_id_t)err_text(v.card_status)));
    note = gfx_strdup(s); hot = true;
  } else if (m && m->e.from_card) note = text(T_MOD_FROM_CARD);
  else if (!card) note = text(T_MOD_NO_CARD);
  else note = text(T_MOD_TRUST);
  screens_wrap(11, list_y1() + 6, SCR_W - 22, font(hot ? F_TEXT_13B : F_TEXT_11), hot ? theme->accent : theme->text_dim, note);
  scr_keys(keys());
  if (key >= 0) scr_jog_frame(keys(), key);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

//------------------------------------------------------------------------------
// Input
//------------------------------------------------------------------------------
static void open(void) {
  if (on_usb()) { UI_DID("usbdrive"); key = -1; screen_open(&screen_usbdrive); return; }
  if (on_cable()) { UI_DID("open"); key = -1; screen_open(&screen_cable); return; }
  if (sel_mod()->e.status != GV_OK) return;
  if (modrun_start(mod_at(sel)) != GV_OK) { scan(); return; }   // refused: the row says why
  UI_DID("open");
  key = -1;
  screen_open(&screen_module);
}

static void done(void) { UI_DID("done"); choosing = false; key = -1; config_save(); }

// Choosing: the selected row in or out of TOOLS. A refused module can only go out
static void tick(void) {
  const char *id = tool_id();
  if (!id) return;
  bool in = settings_tool_at(id) >= 0;
  if (!in && sel_mod() && sel_mod()->e.status != GV_OK) return;
  full = !in && settings_tools() == SETTINGS_TOOLS;
  if (!full) { UI_DID("tick"); settings_tool_toggle(id); }
}

static void press(int k) {
  if (k == K_UP || k == K_DOWN) { scroll(k == K_UP ? -1 : +1); return; }
  if (choosing) { if (k == 0) done(); else screens_help(); return; }
  if (k == K_BACK) { UI_DID("back"); screen_back(); }
  else if (k == K_CHOOSE) {
    UI_DID("choose");
    choosing = true; full = false; key = -1;
    if (on_usb()) { sel = 0; show_sel(); }   // from the key bar the jog comes past the last row: to the first again
  }
  else if (k == K_OPEN) open();
  else if (k == K_N) screens_help();
}

static void move(int d) {
  if (key >= 0) {                            // the key bar, then the help mark; up from the first key, back to the list
    int k = key + d;
    if (k < 0) { key = -1; return; }
    if (k <= keys()->n) key = (int8_t)k;
    return;
  }
  int s = sel + d;
  if (s > last()) { key = K_BACK; return; }  // past the last row: the key bar
  if (s < 0) s = 0;
  sel = (uint8_t)s;
  usb_done = full = false;
  show_sel();
  UI_DID("move");
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: move(ev->dir); break;
    case INPUT_PUSH: if (key >= 0) press(key); else if (choosing) tick(); else open(); break;
    case INPUT_BACK: if (key >= 0) key = -1; else press(K_BACK); break;   // choosing: DONE
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      int r = scr_row_at(list(), LIST_Y0, list_y1(), ev->x, ev->y);
      if (k >= 0) { key = -1; press(k); }
      else if (r >= 0 && choosing) { key = -1; sel = (uint8_t)r; tick(); }
      else if (r >= 0 && r == sel) { key = -1; open(); }
      else if (r >= 0) { key = -1; sel = (uint8_t)r; usb_done = false; UI_DID("move"); }
      break;
    }
  }
}

// A module by its id, straight from a menu tile: listed (its own refusal shown on the list when it
// cannot start), started, and its screen opened
void modules_open_id(const char *id) {
  int c;
  int rows = modrun_scan(&c);
  for (int r = 0; r < rows; r++)
    if (!memcmp(modrun_row(r)->e.id, id, 4) && modrun_start(r) == GV_OK) { screen_open(&screen_module); return; }
  screen_open(&screen_modules);             // not there, or refused: the list says why
}

const screen_t screen_modules = { "modules", enter, draw, event, "modules" };

#ifdef UI_COVERAGE
const char *modules_cov_name(void) { return on_usb() ? text(T_MENU_USBDRIVE) : on_cable() ? text(T_CABLE_TITLE) : sel_mod()->name; }   // the selected row
int modules_cov_first(void) { return first; }
uint32_t modules_cov_state(void) { return (uint32_t)(n + 2) | (uint32_t)sel << 8 | (uint32_t)(key + 1) << 16 | (uint32_t)choosing << 24 | (uint32_t)settings_tools() << 25 | (uint32_t)first << 28; }
#endif
