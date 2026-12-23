/* GrimoireVNA: the band list, groups, bands and the custom range (T059), on DipStick's groups and band list (dt_ui.c V_GROUPS, V_BANDS). GPL v3 or later. See CREDITS.md. */
// FR-011, contracts/ui-screens.md "Bands / groups / custom range", from Antenna Check's BAND:
//   - the bands of a group, each with its edges in the region set in Settings and which
//     calibration a sweep of it would use (its range, "rough", or NO CAL);
//   - BACK to the groups (HF, VHF/UHF, LoRa/ISM, other services) and the custom range; BACK again
//     to Antenna Check;
//   - OPEN on a band: Antenna Check on it. On the custom range: its low edge, then its high edge,
//     on the keypad (data-model.md Settings.custom_range), then Antenna Check on it.
// Jog: turn to move (past the last row: the help mark), push to open, a long push back a level. Touch: a tap selects a row, a tap on
// the selected row opens it; BACK, ▲, ▼, OPEN.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "calsel.h"
#include "settings.h"
#include "bands.h"
#include "screen.h"
#include "screens.h"

#define LIST_Y0     (SCR_STATUS_H + 5)
#define ROW_H       50
#define GROUP_ROWS  (BAND_GROUPS + 1)       // the groups, then the custom range
#define ROW_CUSTOM  BAND_GROUPS
#define ROWS_MAX    10                      // the most bands in a group

static int8_t group;                        // -1: the groups; else the bands of this group
static uint8_t sel, first;
static bool bad;                            // the custom range's edges were wrong
static freq_t new_lo;

static int region(void) { return settings.itu_region; }
static int n_rows(void) { return group < 0 ? GROUP_ROWS : band_group_count(group); }

static void enter(void) {
  if (screen_returning()) return;           // back from the keypad: as it was
  bad = false;
  int b = settings.last_band;
  first = 0;
  if (b < BAND_COUNT) { group = (int8_t)band_group(b); sel = (uint8_t)(b - band_group_first(group)); }
  else { group = -1; sel = ROW_CUSTOM; }
}

// "18.068 – 18.168 MHz": a band's edges to 100 Hz, trailing zeros dropped (60m's 5.2585)
static char *mhz(char *p, freq_t f) {
  unsigned w = (unsigned)(f / 1000000u), d = (unsigned)(f % 1000000u / 100u);   // 4 decimals
  int n = 4;
  while (n && d % 10 == 0) { d /= 10; n--; }
  return p + (n ? plot_printf(p, 16, "%u.%0*u", w, n, d) : plot_printf(p, 16, "%u", w));
}
static const char *edges(freq_t lo, freq_t hi) {
  char s[40], *p = mhz(s, lo);
  p += plot_printf(p, 6, " \xE2\x80\x93 ");
  p = mhz(p, hi);
  plot_printf(p, 6, " MHz");
  return gfx_strdup(s);
}

static const uint16_t kind_name[] = { 0, T_CAL_RANGE_HF, T_CAL_RANGE_VHF, T_CAL_RANGE_LORA, T_CAL_RANGE_WIDE, T_CAL_RANGE_BAND, T_CAL_RANGE_FULL };

static const scr_list_t *list(void) {
  scr_row_t *rows = screens_rows;
  _Static_assert(ROWS_MAX <= SCREENS_ROWS, "the rows fit");
  static scr_list_t l;
  int n = n_rows();
  for (int i = 0; i < n; i++) {
    if (group < 0 && i == ROW_CUSTOM) {
      bool set = settings.custom_hi > settings.custom_lo;
      rows[i] = (scr_row_t){ text(T_BANDS_CUSTOM), NULL, set ? edges(settings.custom_lo, settings.custom_hi) : text(T_BANDS_NONE), NULL, NULL, 0 };
    } else if (group < 0) {
      int f = band_group_first(i), last = f + band_group_count(i) - 1;
      char s[40];
      plot_printf(s, sizeof s, "%s \xE2\x80\x93 %s", text((text_id_t)band_name(f)), text((text_id_t)band_name(last)));
      rows[i] = (scr_row_t){ text((text_id_t)band_group_name(i)), NULL, gfx_strdup(s), NULL, NULL, 0 };
    } else {
      int b = band_group_first(group) + i;
      freq_t lo = band_lo(b, region()), hi = band_hi(b, region());
      uint8_t kind = 0;
      measure_cal_t c = measure_cal_for(lo, hi, &kind);
      const char *state = c == MEASURE_CAL_NONE || kind >= sizeof kind_name / sizeof kind_name[0] ? text(T_BANDS_NO_CAL) : text((text_id_t)kind_name[kind]);
      rows[i] = (scr_row_t){ text((text_id_t)band_name(b)), NULL, edges(lo, hi), state,
                             c == MEASURE_CAL_ROUGH ? text(T_BANDS_ROUGH) : NULL,
                             (uint8_t)(c == MEASURE_CAL_NONE ? TONE_DIM : c == MEASURE_CAL_ROUGH ? TONE_DEEP : TONE_ACCENT) };
    }
  }
  l = (scr_list_t){ rows, (uint8_t)n, sel < n ? sel : 255, first, ROW_H, false };
  return &l;
}

static const scr_keys_t *keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 10, 0, KEY_NORMAL }, { text(T_KEY_UP), NULL, 10, 0, KEY_NORMAL },
                      { text(T_KEY_DOWN), NULL, 10, 0, KEY_NORMAL }, { text(T_KEY_OPEN), NULL, 14, 0, KEY_MAIN } }, 4 };
  return &screens_keys;
}

typedef struct { int8_t group; uint8_t sel, first, bad; int16_t vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  shown_t v;
  memset(&v, 0, sizeof v);
  v.group = group; v.sel = sel; v.first = first; v.bad = bad; v.vbat = (int16_t)screens_vbat();
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  gfx_begin(theme->bg);
  scr_status_t st = { text(group < 0 ? T_BANDS_TITLE : (text_id_t)band_group_name(group)), true, NULL, -1, NULL, v.vbat };
  scr_status(&st);
  int y1 = SCR_KEYS_Y - (bad ? 40 : 0);
  scr_list(LIST_Y0, y1, list());
  if (bad) screens_wrap(11, y1 + 4, SCR_W - 22, font(F_TEXT_13B), theme->accent, text(T_BANDS_CUSTOM_BAD));
  scr_keys(keys());
  if (sel == n_rows()) scr_jog_frame(keys(), keys()->n);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void move(int d) {
  int n = n_rows(), s = sel + d;            // past the last row: the help mark (sel == n)
  sel = (uint8_t)(s < 0 ? 0 : s > n ? n : s);
  if (sel == n) { UI_DID("move"); return; }
  int vis = scr_list_visible(list(), LIST_Y0, SCR_KEYS_Y);
  if (sel < first) first = sel;
  if (sel >= first + vis) first = (uint8_t)(sel - vis + 1);
  UI_DID("move");
}

static void typed_hi(freq_t f) {
  if (f <= new_lo) { bad = true; return; }
  settings.custom_lo = new_lo; settings.custom_hi = f;
  settings.last_band = BAND_CUSTOM;
  screen_back();                            // Antenna Check, on the custom range
}
static void typed_lo(freq_t f) {
  new_lo = f;
  keypad_open(T_BANDS_HIGH, settings.custom_hi > f ? settings.custom_hi : f, T_BANDS_CUSTOM_NOTE, typed_hi);
}

static void open(void) {
  if (sel == n_rows()) { screens_help(); return; }
  if (group < 0 && sel == ROW_CUSTOM) {
    UI_DID("custom");
    bad = false;
    keypad_open(T_BANDS_LOW, settings.custom_lo ? settings.custom_lo : 14000000, T_BANDS_CUSTOM_NOTE, typed_lo);
  } else if (group < 0) {
    UI_DID("open.group");
    group = (int8_t)sel; sel = 0; first = 0;
  } else {
    UI_DID("open.band");
    settings.last_band = (uint8_t)(band_group_first(group) + sel);
    screen_back();                          // Antenna Check, on this band
  }
}

static void back(void) {
  UI_DID("back");
  if (group >= 0) { sel = (uint8_t)group; group = -1; first = 0; return; }
  screen_back();
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: move(ev->dir); break;
    case INPUT_PUSH: open(); break;
    case INPUT_BACK: back(); break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      int r = scr_row_at(list(), LIST_Y0, SCR_KEYS_Y, ev->x, ev->y);
      if (k == 0) back();
      else if (k == 1) move(-1);
      else if (k == 2) move(+1);
      else if (k == 3) open();
      else if (r >= 0 && r == sel) open();
      else if (r >= 0) { sel = (uint8_t)r; UI_DID("move"); }
      break;
    }
  }
}

const screen_t screen_bands = { "bands", enter, draw, event, T_HELP_BANDS };
