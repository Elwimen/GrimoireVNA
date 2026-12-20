/* GrimoireVNA: the main menu, minimal for M0 (T047). GPL v3 or later. */
// A list of what the firmware has so far: the readout, Calibrate, Settings, About, then Antenna
// Check (T058), Tune Mode (T061), Multi-band Scan (T062) and Saved Results (T063) last, so the
// rows before them keep their places. The tile menu of FR-026 replaces
// it in US2 (T064). Jog: turn to move, push to open. Touch: a tap selects a row, a tap on the
// selected row opens it; the keys move and open. It is the first screen, so BACK does nothing.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "screen.h"
#include "screens.h"
#include "calstore.h"

static uint8_t sel;
#define ROWS 8
#define ROW_CALIBRATE 1
static const screen_t *const opens[ROWS] = { &screen_readout, &screen_calibrate, &screen_settings, &screen_placeholder, &screen_check, &screen_tune, &screen_multi, &screen_saved };
static const char *const did[ROWS] = { "open.readout", "open.calibrate", "open.settings", "open.about", "open.check", "open.tune", "open.multi", "open.saved" };

static const scr_keys_t *keys(void) {
  static scr_keys_t k;
  k = (scr_keys_t){ { { text(T_KEY_UP), NULL, 10, 0, KEY_NORMAL }, { text(T_KEY_DOWN), NULL, 10, 0, KEY_NORMAL },
                      { text(T_KEY_OPEN), NULL, 14, 0, KEY_MAIN } }, 3 };
  return &k;
}

static const scr_list_t *list(void) {
  scr_row_t *rows = screens_rows;
  _Static_assert(ROWS <= SCREENS_ROWS, "the menu's rows fit");
  static scr_list_t l;
  rows[0] = (scr_row_t){ text(T_MENU_READOUT), NULL, NULL, NULL, NULL, 0 };
  rows[1] = (scr_row_t){ text(T_MENU_CALIBRATE), NULL, NULL, NULL, NULL, 0 };
  rows[2] = (scr_row_t){ text(T_MENU_SETTINGS), NULL, NULL, NULL, NULL, 0 };
  rows[3] = (scr_row_t){ text(T_MENU_ABOUT), NULL, NULL, NULL, NULL, 0 };
  rows[4] = (scr_row_t){ text(T_CHECK_TITLE), NULL, NULL, NULL, NULL, 0 };
  rows[5] = (scr_row_t){ text(T_TUNE_TITLE), NULL, NULL, NULL, NULL, 0 };
  rows[6] = (scr_row_t){ text(T_MULTI_TITLE), NULL, NULL, NULL, NULL, 0 };
  rows[7] = (scr_row_t){ text(T_SAVED_TITLE), NULL, NULL, NULL, NULL, 0 };
  l = (scr_list_t){ rows, ROWS, sel, 0, 30, false };
  return &l;
}
#define LIST_Y0 (SCR_STATUS_H + 5)

typedef struct { uint8_t sel; int16_t vbat; } shown_t;
static shown_t shown;

// Before the unit has a calibration on the card, Calibrate is highlighted (FR-007)
static void enter(void) {
  const calfile_entry_t *l;
  uint8_t id[12];
  int n = calstore_list(&l);
  calfiles_unit_id(id);
  sel = ROW_CALIBRATE;
  for (int i = 0; i < n; i++) if (l[i].readable && !memcmp(l[i].head.unit_id, id, 12)) sel = 0;
}

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  shown_t v;
  memset(&v, 0, sizeof v);
  v.sel = sel;
  v.vbat = (int16_t)screens_vbat();
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_MENU_TITLE), false, NULL, -1, NULL, v.vbat };
  scr_status(&st);
  scr_list(LIST_Y0, SCR_KEYS_Y, list());
  scr_keys(keys());
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void move(int d) {
  int s = sel + d;
  if (s < 0) s = 0;
  if (s >= ROWS) s = ROWS - 1;
  sel = (uint8_t)s;
  UI_DID("move");
}

static void open_sel(void) {
  UI_DID(did[sel]);
  screen_open(opens[sel]);
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: move(ev->dir); break;
    case INPUT_PUSH: open_sel(); break;
    case INPUT_BACK: break;                   // the first screen
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      int r = scr_row_at(list(), LIST_Y0, SCR_KEYS_Y, ev->x, ev->y);
      if (k == 0) move(-1);
      else if (k == 1) move(+1);
      else if (k == 2) open_sel();
      else if (r >= 0 && r == sel) open_sel();
      else if (r >= 0) { sel = (uint8_t)r; UI_DID("move"); }
      break;
    }
  }
}

const screen_t screen_menu = { "menu", enter, draw, event };
