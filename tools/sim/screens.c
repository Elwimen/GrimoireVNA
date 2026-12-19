/* GrimoireVNA: the PC simulator's screens (constitution III), the seed of T034. GPL v3 or later. */
// Builds the firmware's own screen code for the PC: ui/placeholder.c with the drawing layer, the
// theme, the text table and the fallback fonts, against stand-ins for the LCD, the sweep settings,
// the calibration state and the battery. Each state is drawn, written to out/<name>.ppm for
// people, and its pixels hashed (FNV-1a) against golden.txt.
//
//   screens --check golden.txt     compare (prints ALL PASSED or the screens that changed)
//   screens --update golden.txt    rewrite golden.txt (only when a screen is meant to change)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "ch.h"
#include "nanovna.h"

// Stand-ins for the firmware around the screen
RTC_TypeDef fake_rtc;
config_t config;
properties_t current_props;
pixel_t spi_buffer[SPI_BUFFER_SIZE];
static int sim_cal = 0, sim_vbat = 4120, sim_rotation = -1;
int16_t adc_vbat_read(void) { return sim_vbat; }
void lcd_set_rotation(uint8_t r) { sim_rotation = r; }
void lcd_set_flip(bool flip) { sim_rotation = flip ? 2 : 0; }
int plot_printf(char *str, int size, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  int n = vsnprintf(str, size, fmt, ap);
  va_end(ap);
  return n;
}

// The "LCD": lcd_bulk copies the band out of spi_buffer
static uint16_t frame[480 * 480];
static int frame_w;
void lcd_bulk(int x, int y, int w, int h) {
  (void)x;
  frame_w = w;
  for (int i = 0; i < w * h; i++) {
    uint16_t v = ((uint16_t *)spi_buffer)[i];
    frame[y * w + i] = (uint16_t)((v >> 8) | (v << 8));        // the band is byte-swapped for the LCD
  }
}

#include "placeholder.c"
#include "gfx.c"
#include "theme.c"
#include "text.c"
#include "text_table.c"
#include "fonts/fallback.c"
#include "fontset.c"
#include "screens/layouts.c"
#include "screens/registry.c"
#include "fonts.c"                 // the full set, a fixed copy (tools/fontgen --out tools/sim)

measure_cal_t measure_cal_state(void) { return (measure_cal_t)sim_cal; }

static uint32_t hash(int w, int h) {
  uint32_t v = 2166136261u;
  for (int i = 0; i < w * h; i++) { v = (v ^ (frame[i] & 0xFF)) * 16777619u; v = (v ^ (frame[i] >> 8)) * 16777619u; }
  return v;
}

static void save_ppm(const char *name, int w, int h) {
  char path[128];
  snprintf(path, sizeof path, "out/%s.ppm", name);
  FILE *f = fopen(path, "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", w, h);
  for (int i = 0; i < w * h; i++) {
    uint16_t c = frame[i];
    unsigned char rgb[3] = { (unsigned char)((c >> 11) << 3), (unsigned char)(((c >> 5) & 63) << 2), (unsigned char)((c & 31) << 3) };
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

// The full font set, in role order, as fontset_use() takes it from an installed font file
static font_t full_set[F_COUNT];
static void use_full_set(void) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full_set[i] = *f[i];
  fontset_use(full_set, F_COUNT);
}

typedef struct { const char *name; uint32_t hash; } shot_t;
static shot_t shots[16];
static int n_shots;

static void shot_done(const char *name) {
  shots[n_shots].name = name;
  shots[n_shots].hash = hash(frame_w, 480);
  save_ppm(name, frame_w, 480);
  n_shots++;
}
static void render_layout(const char *name) {
  gfx_render(0, SCR_H, (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, flush);
  shot_done(name);
}

//------------------------------------------------------------------------------
// The shared layouts (T033), as a few screens of the design canvas would use them
//------------------------------------------------------------------------------
static int checks_failed;
#define LCHECK(cond, ...) do { if (!(cond)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); checks_failed++; } } while (0)

static const scr_keys_t keys_check = { { { "MENU", NULL, 0, 62, KEY_NORMAL }, { "\xE2\x97\x80", NULL, 0, 36, KEY_NORMAL },
  { "20m", "BAND", 1, 0, KEY_NORMAL }, { "\xE2\x96\xB6", NULL, 0, 36, KEY_NORMAL }, { "SAVE", NULL, 0, 62, KEY_MAIN } }, 5 };

static void layout_check(bool cal) {
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_CHECK_TITLE), true, "20m", cal ? 2 : 0, cal ? "CAL HF" : text(T_STATUS_NO_CAL), 4120 };
  scr_status(&st);
  int y = 34;
  gfx_text(8, y, font(F_MONO_11B), theme->accent_deep, GFX_LEFT, text(T_CHECK_TARGET));
  gfx_text(80, y - 1, font(F_MONO_13), theme->text, GFX_LEFT, "14.200 MHz");
  scr_big_t big = { text(T_CHECK_SWR), "1.44", cal ? 4 : 0, cal ? text(T_RATING_4) : text(T_CHECK_UNCALIBRATED), !cal };
  y += 20 + scr_big(y + 20, &big);
  // An SWR curve over the band view: 59 + j140 (f - 14.074) ohms, as on the design canvas
  static float v[101];
  for (int i = 0; i <= 100; i++) {
    float f = 13.825f + 0.7f * i / 100, x = 140 * (f - 14.074f), g2 = (81 + x * x) / (11881 + x * x);
    float g = 0; for (float t = 0.5f, k = 0; k < 30; k++) t = (t + g2 / t) / 2, g = t;   // sqrt without libm
    v[i] = (1 + g) / (1 - g);
  }
  static const char *const lab[] = { "1.0", "1.5", "2.0", "2.5", "3.0" };
  scr_chart_t c = { 9, (int16_t)(y + 8), 302, 110, 1.0f, 3.0f, 4, lab, 75, 226 };
  scr_chart_frame(&c);
  scr_chart_trace(&c, v, 101, theme->accent, 2);
  scr_chart_marker(&c, 108, "M1", true);
  scr_chart_marker(&c, 162, "M2", false);
  scr_keys(&keys_check);
}

static const scr_row_t settings_rows[] = {
  { "Brightness", "80 %", 0, 0, 0, 0 }, { "Orientation", "Ports on top", 0, 0, 0, 0 }, { "Jog direction", "Normal", 0, 0, 0, 0 },
  { "Menu style", "Icons + labels", 0, 0, 0, 0 }, { "Language", "English", 0, 0, 0, 0 }, { "Clock chip", "MS5351", 0, 0, 0, 0 },
  { "ITU region", "1", 0, 0, 0, 0 }, { "Reference", "50 \xCE\xA9", 0, 0, 0, 0 }, { "Units", "Metres", 0, 0, 0, 0 },
  { "Date and time", "2026-12-19 21:07", 0, 0, 0, 0 }, { "Touch calibration", "\xE2\x80\xBA", 0, 0, 0, 0 },
  { "Update mode (DFU)", "\xE2\x80\xBA", 0, 0, 0, 0 }, { "About", "\xE2\x80\xBA", 0, 0, 0, 0 },
};
static const scr_keys_t keys_list = { { { "MENU", NULL, 10, 0, KEY_NORMAL }, { "\xE2\x96\xB2", NULL, 10, 0, KEY_NORMAL },
  { "\xE2\x96\xBC", NULL, 10, 0, KEY_NORMAL }, { "CHANGE", NULL, 13, 0, KEY_MAIN } }, 4 };

static void layout_settings(void) {
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_SETTINGS_TITLE), true, NULL, -1, NULL, 4120 };
  scr_status(&st);
  scr_list_t l = { settings_rows, 13, 3, 0, 30, false };
  scr_list(SCR_STATUS_H + 5, SCR_KEYS_Y, &l);
  scr_keys(&keys_list);
}

static const scr_row_t cal_rows[] = {
  { "HF", 0, "1.5 \xE2\x80\x93 31 MHz \xC2\xB7 1,001 points", "CALIBRATED", "2026-12-19 20:40", TONE_ACCENT },
  { "VHF / UHF", 0, "45 \xE2\x80\x93 475 MHz", "CHIP CHANGED", "readings rough", TONE_DEEP },
  { "LoRa / 33cm", 0, "800 \xE2\x80\x93 1000 MHz", "NONE", 0, TONE_DIM },
  { "Wide (rough)", 0, "1.5 \xE2\x80\x93 1000 MHz", "NONE", 0, TONE_DIM },
  { "This band only", 0, "20m \xC2\xB7 14.000 \xE2\x80\x93 14.350 MHz", "NONE", 0, TONE_DIM },
};
static void layout_calibrate(bool dim) {
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_CAL_TITLE), true, NULL, -1, NULL, 4120 };
  scr_status(&st);
  scr_list_t l = { cal_rows, 5, 2, 0, 50, dim };
  scr_list(SCR_STATUS_H + 7, SCR_KEYS_Y, &l);
  scr_keys_t k = { { { "MENU", NULL, 10, 0, KEY_NORMAL }, { "CLEAR", NULL, 10, 0, dim ? KEY_OFF : KEY_NORMAL },
                     { "START", NULL, 14, 0, dim ? KEY_OFF : KEY_MAIN } }, 3 };
  scr_keys(&k);
}

static void layout_hits(void) {
  // Every key's centre finds that key; the gaps belong to the key on their left
  for (int i = 0; i < keys_check.n; i++) {
    int x, w; key_box(&keys_check, i, &x, &w);
    LCHECK(scr_key_at(&keys_check, x + w / 2, SCR_KEYS_Y + 24) == i, "key %d's centre", i);
    LCHECK(scr_key_at(&keys_check, x + w, SCR_KEYS_Y + 24) == i, "the gap after key %d", i);
  }
  int x, w; key_box(&keys_check, keys_check.n - 1, &x, &w);
  LCHECK(x + w == SCR_W - KEY_PAD_L, "the keys fill the bar to its right edge (%d)", x + w);
  LCHECK(scr_key_at(&keys_check, 160, SCR_KEYS_Y - 1) == -1, "a tap above the bar is no key");
  LCHECK(scr_title_at(20, 10) && !scr_title_at(300, 10) && !scr_title_at(20, 30), "the title is the status bar's left half");
  scr_list_t l = { settings_rows, 13, 0, 0, 30, false };
  LCHECK(scr_list_visible(&l, SCR_STATUS_H + 5, SCR_KEYS_Y) == 13, "13 settings rows fit (%d)", scr_list_visible(&l, SCR_STATUS_H + 5, SCR_KEYS_Y));
  LCHECK(scr_row_at(&l, 31, SCR_KEYS_Y, 100, 31 + 30 * 4 + 10) == 4, "a tap finds its row");
  LCHECK(scr_row_at(&l, 31, SCR_KEYS_Y, 100, 20) == -1, "a tap above the list is no row");
  scr_keys_t off = { { { "A", NULL, 1, 0, KEY_OFF } }, 1 };
  LCHECK(scr_key_at(&off, 160, SCR_KEYS_Y + 20) == -1, "a key that is off takes no tap");
}

static void shoot(const char *name) {
  memset(frame, 0, sizeof frame);
  screen_draw(REDRAW_CLRSCR);
  shots[n_shots].name = name;
  shots[n_shots].hash = hash(frame_w, 480);
  save_ppm(name, frame_w, 480);
  n_shots++;
}

int main(int argc, char **argv) {
  int fails = 0;
  // A unit as it starts: the default sweep, no calibration
  frequency0 = 50000; frequency1 = 900000000; sweep_points = 201;
  placeholder_init();
  screen_reset(&screen_placeholder);
  if (sim_rotation != 3) { printf("FAIL the placeholder must turn the panel to portrait, ports on top (rotation %d)\n", sim_rotation); fails++; }
  shoot("placeholder_uncalibrated");
  // Calibrated on HF, 21 points, a lower battery
  frequency0 = 1000000; frequency1 = 30000000; sweep_points = 21; sim_cal = 2; sim_vbat = 3870;
  shoot("placeholder_calibrated");
  // Rough calibration (Wide, or a chip changed), no battery reading
  sim_cal = 1; sim_vbat = -1;
  shoot("placeholder_rough");
  // The shared layouts, with the full font set as the font area would give it
  use_full_set();
  layout_check(true);   render_layout("layout_check");
  layout_check(false);  render_layout("layout_check_uncal");
  layout_settings();    render_layout("layout_settings");
  layout_calibrate(true); render_layout("layout_calibrate_no_card");
  layout_hits();
  fails += checks_failed;
  fontset_use(NULL, 0);
  // The other portrait way up, as Settings stores it
  config._reserved[1] |= 1;
  placeholder_landscape(false);
  if (sim_rotation != 1) { printf("FAIL the flipped setting must turn the panel the other portrait way (rotation %d)\n", sim_rotation); fails++; }

  if (argc == 3 && strcmp(argv[1], "--update") == 0) {
    FILE *f = fopen(argv[2], "w");
    if (!f) { perror(argv[2]); return 1; }
    for (int i = 0; i < n_shots; i++) fprintf(f, "%s %08x\n", shots[i].name, shots[i].hash);
    fclose(f);
    printf("golden: %d screenshots written\n", n_shots);
    return fails != 0;
  }
  if (argc == 3 && strcmp(argv[1], "--check") == 0) {
    FILE *f = fopen(argv[2], "r");
    if (!f) { perror(argv[2]); return 1; }
    char name[64]; unsigned h; int found = 0;
    while (fscanf(f, "%63s %x", name, &h) == 2) {
      for (int i = 0; i < n_shots; i++)
        if (strcmp(shots[i].name, name) == 0) {
          found++;
          if (shots[i].hash != h) { printf("  FAIL screen changed: %s\n", name); fails++; }
        }
    }
    fclose(f);
    if (found != n_shots) { printf("  FAIL golden.txt has %d of the %d screens\n", found, n_shots); fails++; }
    printf("golden: %d screenshots compared\n", n_shots);
  }
  printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
