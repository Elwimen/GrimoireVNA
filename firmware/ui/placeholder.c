/* GrimoireVNA: the placeholder screen while the new screens are built; About from the M0 menu (T047). GPL v3 or later. */
// See placeholder.h. Portrait 320 x 480 with the ports on top (LCD rotation 3), or the other
// portrait way up when Settings chose it (rotation 1, the same stored bit DipStick used, so the
// setting survives). The stock touch-calibration and update-mode screens are laid out for
// landscape: placeholder_landscape() turns the panel for them and back.
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fonts/fallback.h"
#include "measure.h"
#include "placeholder.h"
#include "screens/screen.h"
#include "uiflags.h"

#define ROT_PORTRAIT      3                 // MADCTL MX: ports on top
#define ROT_PORTRAIT_ALT  1                 // the other portrait way up

static uint32_t GFX_CCM gfx_mem[(GFX_MEMORY + (sizeof(void *) - 4) * 2 * GFX_MAX_PRIMS) / 4];

// What the screen shows; it is drawn again only when one of these changes
typedef struct { freq_t lo, hi; uint16_t points; int8_t cal; int16_t vbat; } shown_t;
static shown_t shown;
static bool dirty = true;

static void rotate_portrait(void) {
  lcd_set_rotation((UI_FLAGS & UI_FLAG_ROT_ALT) ? ROT_PORTRAIT_ALT : ROT_PORTRAIT);
}

void placeholder_init(void) {
  gfx_set_memory(gfx_mem, sizeof gfx_mem);
  gfx_set_orientation(GFX_PORTRAIT);
  rotate_portrait();
  dirty = true;
}

void placeholder_landscape(bool on) {
  if (on) {
#ifdef __FLIP_DISPLAY__
    lcd_set_flip(VNA_MODE(VNA_MODE_FLIP_DISPLAY));
#else
    lcd_set_rotation(0);
#endif
    return;
  }
  rotate_portrait();
  dirty = true;
}

static void flush(int y, int h, const uint16_t *buf) {
  (void)buf;                                // buf is spi_buffer, which lcd_bulk sends
  lcd_bulk(0, y, gfx_width(), h);
}

static const char *mhz(freq_t f) {
  char s[24];
  plot_printf(s, sizeof s, "%u.%03u", (unsigned)(f / 1000000u), (unsigned)(f / 1000u % 1000u));
  return gfx_strdup(s);
}

static void line(int y, const char *label, const char *value) {
  gfx_text(12, y, &font_fallback_text, theme->text_dim, GFX_LEFT, label);
  gfx_text(110, y, &font_fallback_text, theme->text, GFX_LEFT, value);
}

// Opened as About from the menu: BACK alone, the full width
static const scr_keys_t *back_key(void) {
  static scr_keys_t k;
  k = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 1, 0, KEY_NORMAL } }, 1 };
  return &k;
}

static void draw(const shown_t *v) {
  const font_t *title = &font_fallback_title, *body = &font_fallback_text;
  char s[48];
  gfx_begin(theme->bg);

  // Status bar
  gfx_rect(0, 0, GFX_SHORT, 26, theme->surface);
  gfx_hline(0, 26, GFX_SHORT, 1, theme->line);
  gfx_text(8, gfx_text_mid(title, 0, 26), title, theme->text, GFX_LEFT, text(T_PLACEHOLDER_NAME));
  if (v->vbat > 0) {
    plot_printf(s, sizeof s, "%d.%02dV", v->vbat / 1000, v->vbat % 1000 / 10);
    gfx_text(312, gfx_text_mid(body, 0, 26), body, theme->text, GFX_RIGHT, gfx_strdup(s));
  }
  int vw = v->vbat > 0 ? gfx_text_width(body, "4.00V") + 10 : 0;
  gfx_text(312 - vw, gfx_text_mid(body, 0, 26), body, v->cal == MEASURE_CAL_NONE ? theme->text_dim : theme->accent,
           GFX_RIGHT, text(v->cal == MEASURE_CAL_NONE ? T_STATUS_NO_CAL : T_STATUS_CAL));

  // What this unit is
  gfx_text(12, 52, title, theme->accent, GFX_LEFT, text(T_PLACEHOLDER_NAME));
  line(78, text(T_PLACEHOLDER_FIRMWARE), VERSION);
  line(98, text(T_PLACEHOLDER_BUILT), DT_BUILD_DAY);
  gfx_hline(12, 126, GFX_SHORT - 24, 1, theme->line);

  // What it measures
  plot_printf(s, sizeof s, "%s - %s MHz", mhz(v->lo), mhz(v->hi));
  line(142, text(T_PLACEHOLDER_SWEEP), gfx_strdup(s));
  plot_printf(s, sizeof s, "%u %s", v->points, text(T_PLACEHOLDER_POINTS));
  line(162, "", gfx_strdup(s));
  line(182, text(T_PLACEHOLDER_CAL), text(v->cal == MEASURE_CAL_OK ? T_PLACEHOLDER_CALIBRATED :
                                          v->cal == MEASURE_CAL_ROUGH ? T_PLACEHOLDER_ROUGH : T_PLACEHOLDER_UNCALIBRATED));
  gfx_hline(12, 210, GFX_SHORT - 24, 1, theme->line);

  // Where the screens are
  gfx_text(12, 226, body, theme->text, GFX_LEFT, text(T_PLACEHOLDER_LINE1));
  gfx_text(12, 246, body, theme->text_dim, GFX_LEFT, text(T_PLACEHOLDER_LINE2));
  gfx_text(12, 266, body, theme->text_dim, GFX_LEFT, text(T_PLACEHOLDER_LINE3));

  scr_keys(back_key());
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, flush);
}

static void placeholder_draw(bool fresh, uint16_t redraw) {
  shown_t v;
  memset(&v, 0, sizeof v);                  // padding too, for the comparison below
  v.lo = get_sweep_frequency(ST_START);
  v.hi = get_sweep_frequency(ST_STOP);
  v.points = sweep_points;
  v.cal = (int8_t)measure_cal_state();
  v.vbat = (int16_t)(adc_vbat_read() / 10 * 10);
  // A whole-screen request; REDRAW_BATTERY (each sweep) and the rest are covered by comparing v
  if (fresh || (redraw & (REDRAW_CLRSCR | REDRAW_AREA))) dirty = true;
  if (!dirty && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  dirty = false;
  draw(&v);
}

static void back(void) { UI_DID("back"); screen_back(); }
static void placeholder_event(const input_event_t *ev) {
  if (ev->kind == INPUT_PUSH || ev->kind == INPUT_BACK) back();
  else if (ev->kind == INPUT_TAP && scr_key_at(back_key(), ev->x, ev->y) == 0) back();
}

const screen_t screen_placeholder = { "about", NULL, placeholder_draw, placeholder_event };
