/* GrimoireVNA: Multi-band Scan (T062), on DipStick's (dt_ui.c dt_multi_reset, dt_multi_scan). GPL v3 or later. See CREDITS.md. */
// FR-014, contracts/ui-screens.md, Story 2 scenario 5. Every band of a group is swept in turn
// (51 points over its edges, DipStick's) with the calibration that covers it, one band per
// completed sweep so the screen keeps drawing; a band no calibration covers is not swept (NO CAL).
// Each row: the band, its best SWR and where, and its rating (none above 3:1 or with nothing
// connected).
// Jog: a turn moves through the bands and past the last one onto the key bar, then the help mark (as Calibrate's list
// does), a push opens Antenna Check on the band, or presses the framed key; a long push goes back
// (from the key bar: back to the list). Touch: a tap selects a band, a tap on the selected one opens
// it; MENU, GROUP (the next group, scanned at once), SCAN (again).
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "measure.h"
#include "settings.h"
#include "antenna.h"
#include "bands.h"
#include "screen.h"
#include "screens.h"
#include "flyout.h"

#define POINTS    51                        // DipStick's scan sweep
#define ROWS_MAX  10
#define LIST_Y0   (SCR_STATUS_H + 5)
#define ROW_H     50
enum { S_WAIT, S_DONE, S_NO_CAL, S_SCANNING };

static uint8_t group, n, sel, first;
static int8_t scanning;                     // the row being swept, or -1
static int8_t key;                          // the jog's frame on the key bar, or -1
static struct { uint8_t state, rating, cal, open; float swr; freq_t f; } row[ROWS_MAX];

static int region(void) { return settings.itu_region; }
static int band_of(int i) { return band_group_first(group) + i; }

// The next band with a calibration, from row i on: its sweep set, or the scan is over
static void sweep_from(int i) {
  for (; i < n; i++) {
    int b = band_of(i);
    if (measure_cal_for(band_lo(b, region()), band_hi(b, region()), NULL) == MEASURE_CAL_NONE) { row[i].state = S_NO_CAL; continue; }
    row[i].state = S_SCANNING;
    scanning = (int8_t)i;
    measure_set_range(band_lo(b, region()), band_hi(b, region()), POINTS);
    return;
  }
  scanning = -1;
}

static void scan(void) {
  n = (uint8_t)band_group_count(group);
  if (n > ROWS_MAX) n = ROWS_MAX;
  for (int i = 0; i < n; i++) row[i].state = S_WAIT;
  sweep_from(0);
}

static void enter(void) {
  if (screen_returning()) { if (scanning >= 0) sweep_from(scanning); return; }   // back from Antenna Check: as it was
  int b = settings.last_band;
  group = (uint8_t)(b < BAND_COUNT ? band_group(b) : BAND_GROUP_HF);
  sel = first = 0;
  key = -1;
  scan();
}

// A completed sweep of the band being scanned: its best point
static void take(void) {
  int i = scanning, b = band_of(i);
  static const antenna_sweep_t sw = { 0, measure_freq, measure_s11, 0 };
  antenna_sweep_t s = sw;
  s.points = measure_points();
  s.z0 = screens_z0();                      // Settings' reference
  antenna_result_t r;
  measure_cal_t c = measure_cal_state();
  antenna_analyze(&s, band_center(b, region()), band_lo(b, region()), band_hi(b, region()), c, &r);
  row[i].swr = r.swr_dip; row[i].f = r.f_dip; row[i].cal = (uint8_t)c; row[i].open = (r.flags & ANT_OPEN) != 0;
  row[i].rating = c != MEASURE_CAL_NONE && !(r.flags & ANT_OPEN) ? antenna_rating(r.swr_dip) : 0;
  row[i].state = S_DONE;
  sweep_from(i + 1);
}

//------------------------------------------------------------------------------
// Drawing
//------------------------------------------------------------------------------
static const char *fmt_swr(float v) {
  char s[16];
  if (!(v < 99.99f)) return gfx_strdup(">99");
  int c = (int)(v * 100 + 0.5f);
  plot_printf(s, sizeof s, "%d.%02d", c / 100, c % 100);
  return gfx_strdup(s);
}

static const scr_list_t *list(void) {
  scr_row_t *rows = screens_rows;
  _Static_assert(ROWS_MAX <= SCREENS_ROWS, "the rows fit");
  static scr_list_t l;
  for (int i = 0; i < n; i++) {
    const char *sub = NULL, *state = NULL, *note = NULL;
    uint8_t tone = TONE_DIM;
    char s[40], m[16];
    switch (row[i].state) {
      case S_WAIT:     sub = text(T_MULTI_WAITING); break;
      case S_SCANNING: sub = text(T_MULTI_SCANNING); tone = TONE_DEEP; break;
      case S_NO_CAL:   sub = text(T_MULTI_NO_CAL); state = text(T_STATUS_NO_CAL); break;
      default: {
        if (row[i].open) { sub = text(T_MULTI_HIGH); state = ">99"; break; }
        freq_t f = row[i].f + 500;
        plot_printf(m, sizeof m, "%u.%03u", (unsigned)(f / 1000000u), (unsigned)(f / 1000u % 1000u));
        plot_printf(s, sizeof s, text(T_MULTI_BEST_AT), m);
        sub = gfx_strdup(s);
        state = fmt_swr(row[i].swr);
        note = row[i].rating ? text((text_id_t)(T_RATING_1 + row[i].rating - 1)) : NULL;
        tone = row[i].rating >= 3 ? TONE_ACCENT : TONE_TEXT;
      }
    }
    rows[i] = (scr_row_t){ text((text_id_t)band_name(band_of(i))), NULL, sub, state, note, tone };
  }
  l = (scr_list_t){ rows, n, key < 0 ? sel : 255, first, ROW_H, false };
  return &l;
}

enum { K_MENU, K_GROUP, K_SCAN, K_N };
static const scr_keys_t *keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_MENU), NULL, 0, 62, KEY_NORMAL }, { text((text_id_t)band_group_name(group)), text(T_KEY_GROUP), 1, 0, KEY_NORMAL, true },
                      { text(T_KEY_SCAN), NULL, 0, 90, scanning >= 0 ? KEY_OFF : KEY_MAIN } }, K_N };
  return &screens_keys;
}

typedef struct { uint8_t group, sel, first, n; int8_t scanning, key; uint8_t st[ROWS_MAX]; float swr[ROWS_MAX]; int16_t vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  if (scanning >= 0 && measure_fresh() && measure_points() == POINTS && measure_freq(0) == band_lo(band_of(scanning), region())) take();
  shown_t v;
  memset(&v, 0, sizeof v);
  v.group = group; v.sel = sel; v.first = first; v.n = n; v.scanning = scanning; v.key = key; v.vbat = (int16_t)screens_vbat();
  for (int i = 0; i < n; i++) { v.st[i] = row[i].state; v.swr[i] = row[i].swr; }
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_MULTI_TITLE), true, NULL, -1, NULL, v.vbat };
  scr_status(&st);
  scr_list(LIST_Y0, SCR_KEYS_Y, list());
  scr_keys(keys());
  if (key >= 0) scr_jog_frame(keys(), key);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

//------------------------------------------------------------------------------
// Input
//------------------------------------------------------------------------------
static bool usable(int k) { return keys()->key[k].kind != KEY_OFF; }

static void open_band(void) {
  UI_DID("open.band");
  settings.last_band = (uint8_t)band_of(sel);
  screen_open(&screen_check);
}
static void set_group(int g) {
  UI_DID("group");
  group = (uint8_t)g;
  sel = first = 0;
  scan();
}
static void next_group(void) { set_group((group + 1) % BAND_GROUPS); }
FLYOUT_CODE static void options(flyout_t *m, int x, int y) {   // GROUP held
  if (x >= 0) m->id = scr_key_at(keys(), x, y) == K_GROUP;
  m->n = BAND_GROUPS; m->sel = group;
  for (int i = 0; i < BAND_GROUPS; i++) m->opt[i] = text((text_id_t)band_group_name(i));
}
FLYOUT_CODE static void pick(int id, int i) { (void)id; key = -1; set_group(i); }
static void leave(void) { UI_DID("menu"); screen_back(); }

static void press(int k) {
  if (k == K_MENU) leave();
  else if (k == K_GROUP) next_group();
  else if (k == K_SCAN && usable(K_SCAN)) { UI_DID("scan"); scan(); }
  else if (k == K_N) screens_help();
}

static void move(int d) {
  if (key >= 0) {                           // the key bar, then the help mark (K_N); up from the first key, back to the list
    int k = key;
    do { k += d; } while (k >= 0 && k < K_N && !usable(k));
    if (k < 0) { key = -1; return; }
    if (k <= K_N) key = (int8_t)k;
    return;
  }
  int s = sel + d;
  if (s >= n) { key = K_MENU; return; }     // past the last band: the key bar
  sel = (uint8_t)(s < 0 ? 0 : s);
  int vis = scr_list_visible(list(), LIST_Y0, SCR_KEYS_Y);
  if (sel < first) first = sel;
  if (sel >= first + vis) first = (uint8_t)(sel - vis + 1);
  UI_DID("move");
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: move(ev->dir); break;
    case INPUT_PUSH: if (key >= 0) press(key); else open_band(); break;
    case INPUT_BACK: if (key >= 0) key = -1; else leave(); break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      int r = scr_row_at(list(), LIST_Y0, SCR_KEYS_Y, ev->x, ev->y);
      key = -1;
      if (k >= 0) press(k);
      else if (r >= 0 && r == sel) open_band();
      else if (r >= 0) { sel = (uint8_t)r; UI_DID("move"); }
      break;
    }
  }
}

static bool measures(void) { return scanning >= 0; }   // once round, then it is done
const screen_t screen_multi = { "multi", enter, draw, event, "multi", options, pick, measures };

#ifdef UI_COVERAGE
uint32_t multi_cov_state(void) { return group | (uint32_t)sel << 4 | (uint32_t)(key + 1) << 8 | (uint32_t)(scanning + 1) << 12; }
#endif
