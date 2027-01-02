/* GrimoireVNA: Cable Check, a cable's length, far end and loss (T087). GPL v3 or later. */
// (Named cable_screen.c: analysis/cable.c holds the analysis, and the build names objects by file name.)
// FR-040, Story 5 scenario 1, analysis/cable.c (DipStick's Cable Check). The HF range (1.5 to 31 MHz,
// 201 points) is swept again and again with the cable on PORT 1:
//   - COAX: the coax type and its velocity factor (data-model.md Settings.coax_type, coax_vf for
//     Custom), kept in the settings record;
//   - the length, in metres or feet (Settings' units), in the big digits; UNCALIBRATED marks it
//     without a calibration that covers the sweep (FR-007);
//   - the far end: open, shorted (and the distance to the short), something on it (no length), or
//     too long for the sweep;
//   - the loss one way on the band in use (Antenna Check's), and a table for every HF band.
// Jog: a turn walks the coax types, Custom last; on Custom a push starts setting the velocity
// factor (a turn sets it, a push finishes, as Settings); else a push goes to the key bar (KEYS, its
// walk ending on the help mark); a long push leaves the key bar, or the screen. Touch: COAX the next
// type, on Custom the keypad for the velocity factor (%); a tap on the coax row the next type.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "settings.h"
#include "bands.h"
#include "cable.h"
#include "screen.h"
#include "screens.h"
#include "flyout.h"

#define SW_LO     1500000u                   // the HF calibration's range (FR-003)
#define SW_HI     31000000u
#define CUSTOM    CABLE_TYPES                // the place after the types
#define COAX_Y    (SCR_STATUS_H + 6)
#define COAX_H    26
enum { K_MENU, K_COAX, K_N };

static bool keys_on, setting;
static uint8_t key_sel;
static cable_result_t res;
static bool have;

static int type_now(void) { return settings.coax_type < CABLE_TYPES ? settings.coax_type : CUSTOM; }
static float vf_now(void) { return settings.coax_type < CABLE_TYPES ? cable_types[settings.coax_type].vf : settings.coax_vf / 1000.0f; }

static void s11(int i, float *re, float *im) { measure_s11(i, re, im); }
static const antenna_sweep_t sweep = { 0, measure_freq, s11, 0 };
static antenna_sweep_t sw(void) { antenna_sweep_t s = sweep; s.points = measure_points(); return s; }
static bool fresh_sweep(void) { return measure_fresh() && measure_freq(0) == SW_LO && measure_points() >= 8; }
static measure_cal_t cal_now(void) { return measure_cal_covers(SW_LO, SW_HI) ? measure_cal_state() : MEASURE_CAL_NONE; }

static const scr_keys_t *keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_MENU), NULL, 10, 0, KEY_NORMAL },
                      { type_now() == CUSTOM ? text(T_CABLE_CUSTOM) : cable_types[type_now()].name, text(T_KEY_COAX), 16, 0, KEY_MAIN, true } }, K_N };
  return &screens_keys;
}

static void enter(void) {
  if (screen_returning()) return;            // back from help or the keypad: as it was
  measure_set_range(SW_LO, SW_HI, MEASURE_POINTS_MAX);
  keys_on = setting = false; key_sel = K_COAX; have = false;
}

static void save(void) { config_save(); }    // a refusal (battery low) keeps it in use; Settings says so
static void set_type(int t) {
  settings.coax_type = (uint8_t)(t == CUSTOM ? 0xFF : t);
  if (t == CUSTOM && (settings.coax_vf < 300 || settings.coax_vf > 990)) settings.coax_vf = 660;
  save();
  UI_DID("coax");
}
static void typed_vf(uint32_t v) { settings.coax_vf = (uint16_t)(v * 10); save(); }
static void next_type(void) {
  int t = type_now();
  if (t == CUSTOM) { UI_DID("vf"); keypad_number(T_CABLE_VF_TITLE, (settings.coax_vf + 5) / 10, 30, 99, "%", typed_vf); return; }
  set_type(t + 1);
}

static void back(void) { UI_DID("menu"); screen_back(); }
static void press(int k) {
  switch (k) {
    case K_MENU: back(); break;
    case K_COAX: next_type(); break;
    default:     screens_help(); break;
  }
}

// A length in metres, in Settings' units: "10.03 m", "32.9 ft"
static const char *length_str(float m, bool unit) {
  char s[24];
  float v = settings.units ? m * 3.28084f : m;
  int c = v < 100 ? (int)(v * 100 + 0.5f) : (int)(v * 10 + 0.5f);
  if (v < 100) plot_printf(s, sizeof s, "%d.%02d%s%s", c / 100, c % 100, unit ? " " : "", unit ? (settings.units ? "ft" : "m") : "");
  else plot_printf(s, sizeof s, "%d.%d%s%s", c / 10, c % 10, unit ? " " : "", unit ? (settings.units ? "ft" : "m") : "");
  return gfx_strdup(s);
}
static const char *db_str(float db) {
  char s[16];
  int c = (int)(db * 100 + 0.5f);
  plot_printf(s, sizeof s, "%d.%02d", c / 100, c % 100);
  return gfx_strdup(s);
}

typedef struct { uint8_t type, keys_on, key_sel, setting, cal, have, units; uint16_t vf; int16_t vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  if (fresh_sweep() && (!have || (redraw & REDRAW_PLOT))) {
    antenna_sweep_t s = sw();
    cable_analyze(&s, 10000000, 30000000, &res);
    have = true;
  }
  shown_t v;
  memset(&v, 0, sizeof v);
  v.type = (uint8_t)type_now(); v.keys_on = keys_on; v.key_sel = key_sel; v.setting = setting; v.cal = (uint8_t)cal_now();
  v.have = have; v.units = settings.units; v.vf = settings.coax_vf; v.vbat = (int16_t)screens_vbat();
  if (!fresh && !(have && (redraw & REDRAW_PLOT)) && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;

  const font_t *m10 = font(F_MONO_10), *m11b = font(F_MONO_11B), *m13 = font(F_MONO_13), *t13 = font(F_TEXT_13), *t13b = font(F_TEXT_13B);
  char s[48];
  measure_cal_t cal = (measure_cal_t)v.cal;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_CABLE_TITLE), true, NULL, (int8_t)cal, screens_cal_text(cal), v.vbat };
  scr_status(&st);

  // COAX: the type and its velocity factor
  int y = COAX_Y;
  gfx_rect(8, y, SCR_W - 16, COAX_H, theme->surface);
  gfx_frame(8, y, SCR_W - 16, COAX_H, 1, setting ? theme->accent : theme->line);
  gfx_text(16, gfx_text_mid(m11b, y, COAX_H), m11b, theme->accent_deep, GFX_LEFT, text(T_CABLE_COAX));
  gfx_text(70, gfx_text_mid(m13, y, COAX_H), m13, theme->text, GFX_LEFT, type_now() == CUSTOM ? text(T_CABLE_CUSTOM) : cable_types[type_now()].name);
  plot_printf(s, sizeof s, text(T_CABLE_VF), (unsigned)(vf_now() * 100 + 0.5f));
  gfx_text(SCR_W - 16, gfx_text_mid(m13, y, COAX_H), m13, setting ? theme->accent : theme->text_dim, GFX_RIGHT, gfx_strdup(s));
  y += COAX_H + 6;

  // LENGTH
  // A load first: with most of the signal absorbed the phase is noise and would look aliased too
  bool loaded = have && (res.flags & CABLE_LOADED), alias = have && !loaded && (res.flags & CABLE_ALIAS);
  float len = have ? cable_length_m(&res, vf_now()) : 0;
  scr_big_t big = { text(T_CABLE_LENGTH), have && !loaded && !alias ? length_str(len, false) : text(T_READOUT_WAIT), 0,
                    cal == MEASURE_CAL_NONE ? text(T_CHECK_UNCALIBRATED) : NULL, cal == MEASURE_CAL_NONE };
  int by = y + 4 + m10->height;                      // where scr_big puts the digits
  y += scr_big(y, &big);
  if (have && !loaded && !alias) {                   // the unit right after the digits, on their baseline
    const font_t *bf = font(F_MONO_72);
    gfx_text(4 + gfx_text_width(bf, big.value) + 8, gfx_text_baseline(bf, by, m13), m13, theme->text_dim, GFX_LEFT, settings.units ? "ft" : "m");
  }
  y += 6;

  // The far end
  const char *end;
  if (!have) end = text(T_READOUT_WAIT);
  else if (loaded) end = text(T_CABLE_LOADED);
  else if (alias) end = text(T_CABLE_ALIAS);
  else if (res.flags & CABLE_SHORT) { plot_printf(s, sizeof s, text(T_CABLE_SHORT), length_str(len, true)); end = gfx_strdup(s); }
  else end = text(T_CABLE_OPEN);
  y += screens_wrap(8, y, SCR_W - 16, t13b, loaded || alias ? theme->accent : theme->text, end) + 8;

  // The loss on the band in use, and the HF table
  int b = settings.last_band < BAND_COUNT ? settings.last_band : -1;
  int hf0 = band_group_first(BAND_GROUP_HF), hfn = band_group_count(BAND_GROUP_HF);
  bool ok_loss = have && !loaded && !alias;
  if (b >= 0) {
    freq_t c = band_lo(b, settings.itu_region) / 2 + band_hi(b, settings.itu_region) / 2;
    plot_printf(s, sizeof s, text(T_CABLE_LOSS_BAND), text((text_id_t)band_name(b)));
    gfx_text(8, y, m10, theme->text_dim, GFX_LEFT, gfx_strdup(s));
    antenna_sweep_t sv = sw();
    const char *val = ok_loss && c >= SW_LO && c <= SW_HI ? db_str(cable_loss_at(&sv, c)) : text(T_READOUT_WAIT);
    plot_printf(s, sizeof s, "%s dB", val);
    gfx_text(SCR_W - 8, y - 2, m13, theme->text, GFX_RIGHT, gfx_strdup(s));
    y += m13->height + 6;
  }
  gfx_hline(8, y, SCR_W - 16, 1, theme->line);
  y += 4;
  gfx_text(8, y, m10, theme->text_dim, GFX_LEFT, text(T_CABLE_TABLE));
  y += m10->height + 4;
  int rows = (hfn + 1) / 2, rh = (SCR_KEYS_Y - 6 - y) / (rows ? rows : 1);
  if (rh > 30) rh = 30;
  antenna_sweep_t sv = sw();
  for (int i = 0; i < hfn; i++) {
    int bb = hf0 + i, col = i / rows, row = i % rows, x = 8 + col * (SCR_W - 16) / 2, ry = y + row * rh;
    freq_t c = band_lo(bb, settings.itu_region) / 2 + band_hi(bb, settings.itu_region) / 2;
    gfx_text(x + 4, gfx_text_mid(t13, ry, rh), t13, bb == b ? theme->accent : theme->text, GFX_LEFT, text((text_id_t)band_name(bb)));
    plot_printf(s, sizeof s, "%s dB", ok_loss ? db_str(cable_loss_at(&sv, c)) : text(T_READOUT_WAIT));
    gfx_text(x + (SCR_W - 16) / 2 - 10, gfx_text_mid(m13, ry, rh), m13, theme->text_dim, GFX_RIGHT, gfx_strdup(s));
  }

  if (setting) screens_wrap(8, SCR_KEYS_Y - 4 - t13->height, SCR_W - 16, t13, theme->accent, text(T_CABLE_SETTING));
  scr_keys(keys());
  if (keys_on) scr_jog_frame(keys(), key_sel);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN:
      if (keys_on) { key_sel = (uint8_t)((key_sel + K_N + 1 + ev->dir) % (K_N + 1)); break; }   // K_N: the help mark
      if (setting) {                             // the velocity factor by 1 %
        int vf = settings.coax_vf + ev->dir * 10;
        settings.coax_vf = (uint16_t)(vf < 300 ? 300 : vf > 990 ? 990 : vf);
        UI_DID("vf");
        break;
      }
      set_type((type_now() + CUSTOM + 1 + ev->dir) % (CUSTOM + 1));
      break;
    case INPUT_PUSH:
      if (keys_on) { press(key_sel); break; }
      if (setting) { setting = false; save(); break; }
      if (type_now() == CUSTOM) { setting = true; break; }
      keys_on = true; key_sel = K_COAX;
      break;
    case INPUT_BACK:
      if (setting) { setting = false; save(); break; }
      if (keys_on) { keys_on = false; break; }
      back();
      break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      setting = false;
      if (k >= 0) { keys_on = false; press(k); break; }
      if (ev->y >= COAX_Y && ev->y < COAX_Y + COAX_H) next_type();
      break;
    }
  }
}

#ifdef UI_COVERAGE
uint32_t cable_cov_state(void) { return (uint32_t)type_now() | (uint32_t)keys_on << 4 | (uint32_t)key_sel << 5 | (uint32_t)setting << 7; }
void cable_cov_result(cable_result_t *r, float *len) { *r = res; *len = have ? cable_length_m(&res, vf_now()) : 0; }
#endif

// Held, COAX or its row: every type
FLYOUT_CODE static void options(flyout_t *m, int x, int y) {
  if (x >= 0) m->id = scr_key_at(keys(), x, y) == K_COAX || (y >= COAX_Y && y < COAX_Y + COAX_H);
  m->n = CABLE_TYPES + 1; m->sel = (uint8_t)type_now();
  for (int i = 0; i < CABLE_TYPES; i++) m->opt[i] = cable_types[i].name;
  m->opt[CUSTOM] = text(T_CABLE_CUSTOM);
}
FLYOUT_CODE static void pick(int id, int i) { (void)id; keys_on = setting = false; set_type(i); }
_Static_assert(CABLE_TYPES + 1 <= FLYOUT_MAX, "the coax types fit a menu");

const screen_t screen_cable = { "cable", enter, draw, event, "cable", options, pick, screen_always };
