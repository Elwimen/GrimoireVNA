/* GrimoireVNA: About, the version, hardware, clock chip and credits (T074). GPL v3 or later. */
// spec.md Story 3, scenario 4; contracts/ui-screens.md "About": BACK alone. The clock chip is the
// one chosen in Settings (whether the firmware could detect it is open). The credits name the projects
// GrimoireVNA is built from; CREDITS.md in the source has the full list.
// Jog: a turn puts the frame on the help mark and off it again; a push goes back (or opens help
// from the mark), a long push goes back. Touch: BACK; the title for help.
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "screen.h"
#include "screens.h"
#include "chip.h"

#define X0      12
#define XV      118                         // the values' column
#define W       (SCR_W - 2 * X0)

static const uint16_t chip_name[3] = { T_SETTINGS_CHIP_SI5351, T_SETTINGS_CHIP_MS5351, T_SETTINGS_CHIP_SWC5351 };
static const uint16_t credit[] = { T_ABOUT_CREDIT_EDY555, T_ABOUT_CREDIT_HUGEN79, T_ABOUT_CREDIT_DISLORD,
                                   T_ABOUT_CREDIT_DIPSTICK, T_ABOUT_CREDIT_EU1KY };
static int shown_vbat;
static bool help_on;                        // the jog on the help mark

static const scr_keys_t *keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 1, 0, KEY_NORMAL } }, 1 };
  return &screens_keys;
}

static int row(int y, text_id_t label, const char *value) {
  const font_t *f = font(F_TEXT_13);
  gfx_text(X0, y, f, theme->text_dim, GFX_LEFT, text(label));
  gfx_text(XV, y, f, theme->text, GFX_LEFT, value);
  return y + f->height + 3;
}

static int rule(int y) {
  gfx_hline(X0, y + 5, W, 1, theme->line);
  return y + 14;
}

static void enter(void) { shown_vbat = -2; help_on = false; }

static void draw(bool fresh, uint16_t redraw) {
  int vbat = screens_vbat();
  if (!fresh && !(redraw & (REDRAW_CLRSCR | REDRAW_AREA)) && vbat == shown_vbat) return;
  shown_vbat = vbat;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_ABOUT_TITLE), true, NULL, -1, NULL, (int16_t)vbat };
  scr_status(&st);

  int y = SCR_STATUS_H + 14;
  gfx_text(X0, y, font(F_TITLE_20), theme->accent, GFX_LEFT, text(T_ABOUT_NAME));
  y += font(F_TITLE_20)->height + 6;
  y = row(y, T_ABOUT_FIRMWARE, VERSION);
  y = row(y, T_ABOUT_BUILT, BUILD_DAY);
  y = rule(y);
  y = row(y, T_ABOUT_HARDWARE, text(T_ABOUT_BOARD));
  char s[32];
  plot_printf(s, sizeof s, text(T_ABOUT_MCU), (unsigned)chip_flash_kb());
  y = row(y, T_ABOUT_PROCESSOR, gfx_strdup(s));
  chip_ram_text(s, sizeof s);
  y = row(y, T_ABOUT_RAM, gfx_strdup(s));
  uint8_t c = config._band_mode < 3 ? config._band_mode : 1;
  y = row(y, T_SETTINGS_CLOCK_CHIP, text((text_id_t)chip_name[c]));
  y = rule(y);

  gfx_text(X0, y, font(F_TEXT_13B), theme->text, GFX_LEFT, text(T_ABOUT_CREDITS));
  y += font(F_TEXT_13B)->height + 4;
  for (unsigned i = 0; i < sizeof credit / sizeof credit[0]; i++)
    y += screens_wrap(X0, y, W, font(F_TEXT_13), theme->text, text((text_id_t)credit[i])) + 2;
  y += 8;
  y += screens_wrap(X0, y, W, font(F_TEXT_13), theme->text_dim, text(T_ABOUT_FONTS)) + 2;
  screens_wrap(X0, y, W, font(F_TEXT_13), theme->text_dim, text(T_ABOUT_LICENSE));

  scr_keys(keys());
  if (help_on) scr_jog_frame(keys(), keys()->n);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void back(void) { UI_DID("back"); screen_back(); }

static void event(const input_event_t *ev) {
  if (ev->kind == INPUT_TURN) { help_on = ev->dir > 0; shown_vbat = -2; }   // drawn again
  else if (ev->kind == INPUT_PUSH && help_on) screens_help();
  else if (ev->kind == INPUT_PUSH || ev->kind == INPUT_BACK) back();
  else if (ev->kind == INPUT_TAP && scr_key_at(keys(), ev->x, ev->y) == 0) back();
}

const screen_t screen_about = { "about", enter, draw, event, "about" };
