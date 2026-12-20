/* GrimoireVNA: Settings, minimal for M0: the clock chip and update mode (T048, T050). GPL v3 or later. */
// contracts/ui-screens.md "Settings", the design canvas's Settings board; the other settings of
// data-model.md join it in US3. (Named settings_screen.c: storage/settings.c holds the record, and
// the build names objects by file name.)
//   - Clock chip: Si5351, MS5351 or SWC5351 (FR-001, FR-002). CHANGE takes the next one at once:
//     its band table and harmonic threshold (measure_set_chip), saved in the settings record;
//     calibrations made with another chip read rough until redone.
//   - Update mode (DFU): CHANGE asks again, then the unit enters the ROM bootloader (platform/dfu.c).
// Jog: turn to move (past the last row: the help mark), push to CHANGE, a long push back to the menu. Touch: a tap selects a row, a tap
// on the selected row changes it; MENU, ▲, ▼, CHANGE.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "dfu.h"
#include "screen.h"
#include "screens.h"

#define ROWS     2
#define ROW_CHIP 0
#define ROW_DFU  1
#define LIST_Y0  (SCR_STATUS_H + 5)

static const uint8_t chip_name[3] = { T_SETTINGS_CHIP_SI5351, T_SETTINGS_CHIP_MS5351, T_SETTINGS_CHIP_SWC5351 };
static uint8_t sel;
static bool armed, not_saved;

static const scr_keys_t *keys(void) {
  static scr_keys_t k;
  k = (scr_keys_t){ { { text(T_KEY_MENU), NULL, 10, 0, KEY_NORMAL }, { text(T_KEY_UP), NULL, 10, 0, KEY_NORMAL },
                      { text(T_KEY_DOWN), NULL, 10, 0, KEY_NORMAL },
                      { text(armed ? T_KEY_AGAIN : T_KEY_CHANGE), NULL, 13, 0, KEY_MAIN } }, 4 };
  return &k;
}

static const scr_list_t *list(void) {
  static scr_row_t rows[ROWS];
  static scr_list_t l;
  uint8_t c = config._band_mode < 3 ? config._band_mode : 1;
  rows[ROW_CHIP] = (scr_row_t){ text(T_SETTINGS_CLOCK_CHIP), text((text_id_t)chip_name[c]), NULL, NULL, NULL, 0 };
  rows[ROW_DFU] = (scr_row_t){ text(T_SETTINGS_DFU), "\xE2\x80\xBA", NULL, NULL, NULL, 0 };
  l = (scr_list_t){ rows, ROWS, sel < ROWS ? sel : 255, 0, 30, false };
  return &l;
}

static void enter(void) { sel = 0; armed = false; not_saved = false; }

static void draw(bool fresh, uint16_t redraw) {
  (void)fresh; (void)redraw;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_SETTINGS_TITLE), true, NULL, -1, NULL, (int16_t)screens_vbat() };
  scr_status(&st);
  scr_list(LIST_Y0, SCR_KEYS_Y, list());
  int y = LIST_Y0 + ROWS * 30 + 10;
  const char *hint = armed ? text(T_SETTINGS_DFU_AGAIN) : sel == ROW_CHIP ? text(T_SETTINGS_CHIP_HINT) : NULL;
  if (hint) y += screens_wrap(11, y, SCR_W - 22, font(F_TEXT_13), armed ? theme->accent : theme->text_dim, hint) + 6;
  if (not_saved) screens_wrap(11, y, SCR_W - 22, font(F_TEXT_13B), theme->accent, text(T_SETTINGS_NOT_SAVED));
  scr_keys(keys());
  if (sel == ROWS) scr_jog_frame(keys(), keys()->n);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void move(int d) {
  int s = sel + d;                          // past the last row: the help mark (sel == ROWS)
  sel = (uint8_t)(s < 0 ? 0 : s > ROWS ? ROWS : s);
  armed = false;
  UI_DID("move");
}

static void change(void) {
  if (sel == ROWS) { screens_help(); return; }
  if (sel == ROW_CHIP) {
    UI_DID("chip");
    measure_set_chip((uint8_t)((config._band_mode + 1) % 3));
    not_saved = config_save() != 0;         // refused when the battery is too low (T049)
    return;
  }
  if (!armed) { armed = true; return; }     // update mode only on the second push
  UI_DID("dfu");
  armed = false;
  dfu_enter();
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: move(ev->dir); break;
    case INPUT_PUSH: change(); break;
    case INPUT_BACK: UI_DID("menu"); screen_back(); break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      int r = scr_row_at(list(), LIST_Y0, SCR_KEYS_Y, ev->x, ev->y);
      if (k == 0) { UI_DID("menu"); screen_back(); }
      else if (k == 1) move(-1);
      else if (k == 2) move(+1);
      else if (k == 3) change();
      else if (r >= 0 && r == sel) change();
      else if (r >= 0) { sel = (uint8_t)r; armed = false; UI_DID("move"); }
      break;
    }
  }
}

const screen_t screen_settings = { "settings", enter, draw, event, T_HELP_SETTINGS };
