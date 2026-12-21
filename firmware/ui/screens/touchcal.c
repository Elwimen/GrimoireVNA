/* GrimoireVNA: touch calibration and test (T071). GPL v3 or later. */
// contracts/ui-screens.md "Touch calibration and test", data-model.md Settings.touch_cal; from
// Settings. Two pages:
//   - The test: three crosses; each tap leaves a dot where the screen placed it, and says how far
//     from the nearest cross. Keys BACK, CALIBRATE, SAVE (only with a new calibration).
//   - CALIBRATE: two crosses on a clear screen, one after the other, at the two points NanoVNA-D's
//     ui_touch_cal_exec() uses (landscape panel pixels 16,16 and 463,303, CALIBRATION_OFFSET from
//     its corners), so the four raw readings mean what they always did (ui/input_hw.c
//     touch_position). Shown where those points are in portrait, either way up. Readings too
//     close together are refused (the same point tapped twice, a slip). The new calibration is
//     used at once, for the test; SAVE writes the settings record, BACK puts the old one back.
// Jog: on the test, a turn walks the keys and the help mark and a push presses (SC-006: a panel
// that reads wrong cannot lock the user out); during CALIBRATE a long push gives up, keeping the
// calibration as it was. The crosses themselves need the touch panel, by nature.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "input_hw.h"
#include "touch.h"
#include "uiflags.h"
#include "screen.h"
#include "screens.h"

enum { P_TEST, P_FIRST, P_SECOND };
enum { K_BACK, K_CAL, K_SAVE, K_N };
#define RAW_MIN_SPAN 500                     // raw ADC counts between the two readings, each axis
#define TEST_N       3

static const int16_t test_xy[TEST_N][2] = { { 160, 150 }, { 70, 330 }, { 250, 330 } };
static uint8_t page, key_sel;
static bool pending, too_close, saved, not_saved;
static int16_t old_cal[4], raw[4];
static int16_t dot_x = -1, dot_y = -1;

// Where a calibration point (landscape panel pixels) is in portrait, as input_to_portrait turns it
static void target(int i, int *x, int *y) {
  int lx = i ? 480 - 1 - CALIBRATION_OFFSET : CALIBRATION_OFFSET, ly = i ? 320 - 1 - CALIBRATION_OFFSET : CALIBRATION_OFFSET;
  if (UI_FLAGS & UI_FLAG_ROT_ALT) { *x = ly; *y = 480 - 1 - lx; }
  else                            { *x = 320 - 1 - ly; *y = lx; }
}

static const scr_keys_t *keys(void) {
  static scr_keys_t k;
  k = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 10, 0, KEY_NORMAL }, { text(T_KEY_CALIBRATE), NULL, 14, 0, pending ? KEY_NORMAL : KEY_MAIN },
                      { text(T_KEY_SAVE), NULL, 10, 0, pending ? KEY_MAIN : KEY_OFF } }, K_N };
  return &k;
}

static void cross(int x, int y, int r, gfx_color_t c) {
  gfx_hline(x - r, y, 2 * r + 1, 1, c);
  gfx_vline(x, y - r, 2 * r + 1, 1, c);
  gfx_frame(x - 4, y - 4, 9, 9, 1, c);
}

static void enter(void) {
  if (screen_returning()) return;            // back from help: as it was
  page = P_TEST; key_sel = K_CAL; pending = too_close = saved = not_saved = false;
  dot_x = dot_y = -1;
}

static void leave(void) {
  if (pending) memcpy(config._touch_cal, old_cal, sizeof old_cal);   // not saved: the old one again
  pending = false;
  UI_DID("back");
  screen_back();
}

static void calibrate(void) {
  UI_DID("calibrate");
  page = P_FIRST; too_close = false; saved = false;
}

static void save(void) {
  if (!pending) return;
  UI_DID("save");
  not_saved = config_save() != 0;            // refused when the battery is too low (T049)
  pending = not_saved;
  saved = !not_saved;
}

static void press(int k) {
  switch (k) {
    case K_BACK: leave(); break;
    case K_CAL:  calibrate(); break;
    case K_SAVE: save(); break;
    case K_N:    screens_help(); break;
  }
}

static void draw(bool fresh, uint16_t redraw) {
  (void)fresh; (void)redraw;
  const font_t *t13 = font(F_TEXT_13), *t13b = font(F_TEXT_13B), *m10 = font(F_MONO_10);
  char s[40];
  gfx_begin(theme->bg);
  if (page != P_TEST) {                      // a clear screen with one cross
    int x, y;
    target(page == P_SECOND, &x, &y);
    cross(x, y, 12, theme->accent);
    int cy = SCR_H / 2 - 30;
    gfx_text(SCR_W / 2, cy, t13b, theme->text, GFX_CENTER, text(T_TOUCHCAL_TARGET));
    plot_printf(s, sizeof s, text(T_TOUCHCAL_STEP), (unsigned)page);
    gfx_text(SCR_W / 2, cy + t13b->height + 4, m10, theme->text_dim, GFX_CENTER, gfx_strdup(s));
    if (too_close) screens_wrap(40, cy + 50, SCR_W - 80, t13b, theme->accent, text(T_TOUCHCAL_TOO_CLOSE));
  } else {
    scr_status_t st = { text(T_SETTINGS_TOUCHCAL), true, NULL, -1, NULL, (int16_t)screens_vbat() };
    scr_status(&st);
    screens_wrap(10, SCR_STATUS_H + 10, SCR_W - 20, t13, theme->text_dim, text(T_TOUCHCAL_TEST));
    for (int i = 0; i < TEST_N; i++) cross(test_xy[i][0], test_xy[i][1], 12, theme->text);
    if (dot_x >= 0) {
      int best = 9999;
      for (int i = 0; i < TEST_N; i++) {
        int dx = dot_x - test_xy[i][0], dy = dot_y - test_xy[i][1], d = (int)vna_sqrtf((float)(dx * dx + dy * dy));
        if (d < best) best = d;
      }
      plot_printf(s, sizeof s, text(T_TOUCHCAL_OFF), (unsigned)best);
      gfx_text(SCR_W / 2, 356, m10, theme->text, GFX_CENTER, gfx_strdup(s));
    }
    const char *note = not_saved ? text(T_SETTINGS_NOT_SAVED) : saved ? text(T_TOUCHCAL_SAVED) : pending ? text(T_TOUCHCAL_NEW) : NULL;
    if (note) screens_wrap(10, 376, SCR_W - 20, t13b, theme->accent, note);
    scr_keys(keys());
    scr_jog_frame(keys(), key_sel);
    if (dot_x >= 0) gfx_rect(dot_x - 2, dot_y - 2, 5, 5, theme->accent);   // last: over any text it lands on
  }
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

// A tap on a cross: its raw reading. After the second, the calibration if the two are apart.
static void point(void) {
  UI_DID("point");
  int i = page == P_SECOND ? 2 : 0;          // config._touch_cal: [0],[1] the first, [2],[3] the second
  raw[i] = last_touch_x; raw[i + 1] = last_touch_y;
  if (page == P_FIRST) { page = P_SECOND; return; }
  int dx = raw[2] - raw[0], dy = raw[3] - raw[1];
  if ((dx < 0 ? -dx : dx) < RAW_MIN_SPAN || (dy < 0 ? -dy : dy) < RAW_MIN_SPAN) { too_close = true; page = P_FIRST; return; }
  if (!pending) memcpy(old_cal, config._touch_cal, sizeof old_cal);
  memcpy(config._touch_cal, raw, sizeof raw);
  pending = true; too_close = false;
  page = P_TEST; key_sel = K_SAVE; dot_x = dot_y = -1;
}

static void event(const input_event_t *ev) {
  if (page != P_TEST) {
    if (ev->kind == INPUT_TAP) point();
    else if (ev->kind == INPUT_BACK) { UI_DID("back"); page = P_TEST; too_close = false; }   // given up: as it was
    return;
  }
  switch (ev->kind) {
    case INPUT_TURN: {
      int k = key_sel;                       // the keys and the help mark (K_N), SAVE only when usable
      do { k = (k + K_N + 1 + ev->dir) % (K_N + 1); } while (k == K_SAVE && !pending);
      key_sel = (uint8_t)k;
      break;
    }
    case INPUT_PUSH: press(key_sel); break;
    case INPUT_BACK: leave(); break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      if (k >= 0) { press(k); break; }
      if (ev->y > SCR_STATUS_H && ev->y < SCR_KEYS_Y) { dot_x = ev->x; dot_y = ev->y; UI_DID("test"); }
      break;
    }
  }
}

#ifdef UI_COVERAGE
uint32_t touchcal_cov_state(void) { return page | (uint32_t)key_sel << 2 | (uint32_t)pending << 5 | (uint32_t)saved << 6 | (uint32_t)too_close << 7 | (uint32_t)(dot_x >= 0) << 8; }
#endif

const screen_t screen_touchcal = { "touchcal", enter, draw, event, T_HELP_TOUCHCAL };
