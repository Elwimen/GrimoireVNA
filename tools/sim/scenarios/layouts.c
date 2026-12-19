/* GrimoireVNA: simulator scenario, the shared layouts (T033, T034; was tools/sim/screens.c). GPL v3 or later. */
// A few screens of the design canvas built from the layouts of ui/screens/screen.h, with the full
// font set as the font area would give it, and the layouts' hit tests.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "screens/screen.h"
#include "../fonts.h"
#include "../sim.h"

// The full font set, in role order, as fontset_use() takes it from an installed font file
static font_t full_set[F_COUNT];
static void use_full_set(void) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full_set[i] = *f[i];
  fontset_use(full_set, F_COUNT);
}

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
    int x, w; scr_key_box(&keys_check, i, &x, &w);
    SIM_CHECK(scr_key_at(&keys_check, x + w / 2, SCR_KEYS_Y + 24) == i, "key %d's centre", i);
    SIM_CHECK(scr_key_at(&keys_check, x + w, SCR_KEYS_Y + 24) == i, "the gap after key %d", i);
  }
  int x, w, x0, w0; scr_key_box(&keys_check, keys_check.n - 1, &x, &w); scr_key_box(&keys_check, 0, &x0, &w0);
  SIM_CHECK(x + w == SCR_W - x0, "the keys fill the bar to its right edge, the same margin as the left (%d)", x + w);
  SIM_CHECK(scr_key_at(&keys_check, 160, SCR_KEYS_Y - 1) == -1, "a tap above the bar is no key");
  SIM_CHECK(scr_title_at(20, 10) && !scr_title_at(300, 10) && !scr_title_at(20, 30), "the title is the status bar's left half");
  scr_list_t l = { settings_rows, 13, 0, 0, 30, false };
  SIM_CHECK(scr_list_visible(&l, SCR_STATUS_H + 5, SCR_KEYS_Y) == 13, "13 settings rows fit (%d)", scr_list_visible(&l, SCR_STATUS_H + 5, SCR_KEYS_Y));
  SIM_CHECK(scr_row_at(&l, 31, SCR_KEYS_Y, 100, 31 + 30 * 4 + 10) == 4, "a tap finds its row");
  SIM_CHECK(scr_row_at(&l, 31, SCR_KEYS_Y, 100, 20) == -1, "a tap above the list is no row");
  scr_keys_t off = { { { "A", NULL, 1, 0, KEY_OFF } }, 1 };
  SIM_CHECK(scr_key_at(&off, 160, SCR_KEYS_Y + 20) == -1, "a key that is off takes no tap");
}


static void render_layout(const char *name) {
  sim_render();
  sim_shot(name);
}

void scenario_layouts(void) {
  printf("layouts\n");
  use_full_set();
  layout_check(true);   render_layout("layout_check");
  layout_check(false);  render_layout("layout_check_uncal");
  layout_settings();    render_layout("layout_settings");
  layout_calibrate(true); render_layout("layout_calibrate_no_card");
  layout_hits();
  fontset_use(NULL, 0);
}
