/* GrimoireVNA: what the screens share (T047). GPL v3 or later. */
// See screens.h.
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include <string.h>
#include "theme.h"
#include "screens.h"
#include "uiflags.h"

float screens_trace[SCREENS_TRACE];

float screens_z0(void) { return (UI_FLAGS & UI_FLAG_Z75) ? 75.0f : 50.0f; }

int screens_vbat(void) {
  int v = adc_vbat_read();
  return v > 0 ? v / 10 * 10 : v;
}

// On the line under the status bar, which every screen has
void measure_progress(int done, int of) {
  int w = gfx_width(), x = of > 1 ? w * done / (of - 1) : w;
  // lcd_fill() takes a pixel as the LCD's palette has it, its bytes the other way round than gfx's
  if (x > 0) { background_color = (pixel_t)(theme->accent << 8 | theme->accent >> 8); lcd_fill(0, SCR_STATUS_H, x, 1); }
  if (x < w) { background_color = (pixel_t)(theme->line << 8 | theme->line >> 8); lcd_fill(x, SCR_STATUS_H, w - x, 1); }
}

void screens_flush(int y, int h, const uint16_t *buf) {
  if (h) lcd_bulk_start(0, y, gfx_width(), h, (const pixel_t *)buf);   // sent by DMA while the next band is drawn
  else lcd_bulk_finish();
}

static int wrap(int x, int y, int w, const font_t *f, gfx_color_t c, const char *s, bool draw) {
  char line[96];
  int top = y;
  while (*s) {
    int best = 0, i = 0;
    for (;;) {                                // add words while the line still fits
      int e = i;
      while (s[e] && s[e] != ' ') e++;
      if (e >= (int)sizeof line) break;
      memcpy(line, s, e); line[e] = 0;
      if (best && gfx_text_width(f, line) > w) break;
      best = e;
      if (!s[e]) break;
      i = e + 1;
    }
    if (!best) { best = (int)strlen(s); if (best > (int)sizeof line - 1) best = (int)sizeof line - 1; }
    memcpy(line, s, best); line[best] = 0;
    if (draw) gfx_text(x, y, f, c, GFX_LEFT, gfx_strdup(line));
    y += f->height;
    s += best;
    while (*s == ' ') s++;
  }
  return y - top;
}

int screens_wrap(int x, int y, int w, const font_t *f, gfx_color_t c, const char *s) { return wrap(x, y, w, f, c, s, true); }
int screens_wrap_height(int w, const font_t *f, const char *s) { return wrap(0, 0, w, f, 0, s, false); }

static int mhz(char *o, int size, uint32_t f) {
  unsigned whole = f / 1000000u, frac = f / 100000u % 10u;
  return frac ? plot_printf(o, size, "%u.%u", whole, frac) : plot_printf(o, size, "%u", whole);
}

const char *screens_range(uint32_t lo, uint32_t hi) {
  char s[40];
  int n = mhz(s, sizeof s, lo);
  n += plot_printf(s + n, sizeof s - n, " \xE2\x80\x93 ");
  n += mhz(s + n, sizeof s - n, hi);
  plot_printf(s + n, sizeof s - n, " MHz");
  return gfx_strdup(s);
}

const char *screens_fattime(uint32_t t) {
  if (!t) return "";
  char s[24];
  plot_printf(s, sizeof s, "%04u-%02u-%02u %02u:%02u", (unsigned)(1980 + (t >> 25)), (unsigned)(t >> 21 & 15), (unsigned)(t >> 16 & 31),
              (unsigned)(t >> 11 & 31), (unsigned)(t >> 5 & 63));
  return gfx_strdup(s);
}

// Update mode's notice (platform/dfu.c), drawn before the jump into the bootloader
#include "text.h"
#include "fontset.h"
#include "screen.h"
#include "dfu.h"
void dfu_notice(void) {
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_DFU_TITLE), false, NULL, -1, NULL, 0 };
  scr_status(&st);
  int y = SCR_STATUS_H + 30;
  gfx_text(12, y, font(F_TITLE_20), theme->accent, GFX_LEFT, text(T_DFU_TITLE));
  y += font(F_TITLE_20)->height + 10;
  screens_wrap(12, y, SCR_W - 24, font(F_TEXT_13), theme->text, text(T_DFU_TEXT));
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

scr_row_t screens_rows[SCREENS_ROWS];
scr_keys_t screens_keys;

const char *screens_cal_text(int cal) { return text(cal >= 2 ? T_STATUS_CAL : cal == 1 ? T_STATUS_ROUGH : T_STATUS_NO_CAL); }
