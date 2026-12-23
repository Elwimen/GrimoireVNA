/* GrimoireVNA: Saved Results (T063), on DipStick's saved list (dt_ui.c V_SAVED, dt_saved_compare). GPL v3 or later. See CREDITS.md. */
// FR-015, contracts/ui-screens.md "Saved Results": the results on the card, newest first (the
// newest SAVED_MAX), each with its band, when, its best SWR and where. COMPARE opens Antenna Check
// on its band with the saved curve under the live one; DELETE asks again. After Antenna Check's
// SAVE it opens on the new result and says whether it was saved; without a card it says one is
// needed. Card reads happen in enter() and the event handlers (the sweep thread, between draws),
// never while drawing: FatFs shares the LCD buffer.
// Jog: a turn moves through the results and past the last one onto the key bar, then the help mark, a push compares
// (or presses the framed key), a long push goes back (from the key bar: back to the list).
// Touch: a tap selects, a tap on the selected one compares; BACK, DELETE, COMPARE.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "settings.h"
#include "bands.h"
#include "results.h"
#include "screen.h"
#include "screens.h"

#define SAVED_MAX  16                       // results listed
#define VIS_MAX    8                        // rows on the screen at once
#define LIST_Y0    (SCR_STATUS_H + 5)
#define ROW_H      50
#define NOTE_H     44

static uint32_t nums[SAVED_MAX];
static int n;                                // listed, or RESULTS_NO_CARD
static uint8_t sel, first;
static int8_t key;                           // the jog's frame on the key bar, or -1
static bool armed, from_check;               // DELETE pressed once; opened by Antenna Check's SAVE
static int16_t said = 1;                     // what SAVE did: RESULTS_*, or 1: nothing to say
static uint32_t said_seq;
// The rows on the screen, read from the card
typedef struct { uint32_t seq, f, at; uint16_t swr; uint8_t band, ok; } row_t;
static row_t vis[VIS_MAX];

static int list_y1(void) { return SCR_KEYS_Y - NOTE_H; }

static void load_rows(void) {
  for (int i = 0; i < VIS_MAX; i++) {
    int k = first + i;
    vis[i].ok = 0;
    if (n <= 0 || k >= n) continue;
    result_t r;
    if (results_read(nums[k], &r) != RESULTS_OK) { vis[i].seq = nums[k]; continue; }
    vis[i] = (row_t){ r.seq, r.f_best, r.saved_at, r.best_swr100, r.band, 1 };
  }
}
static void load(void) {
  results_cleanup();
  n = results_numbers(nums, SAVED_MAX);
  if (n > 0 && sel >= n) sel = (uint8_t)(n - 1);
  load_rows();
}

void saved_open(int result, uint32_t seq) {
  said = (int16_t)result; said_seq = seq;
  from_check = true;
  screen_open(&screen_saved);
}

static void enter(void) {
  sel = first = 0;
  key = -1; armed = false;
  load();
  if (said == RESULTS_OK) for (int i = 0; i < n; i++) if (nums[i] == said_seq) sel = (uint8_t)i;   // the new one
  if (sel >= first + VIS_MAX) { first = (uint8_t)(sel - VIS_MAX + 1); load_rows(); }
}

//------------------------------------------------------------------------------
// Drawing
//------------------------------------------------------------------------------
static const scr_list_t *list(void) {
  scr_row_t *rows = screens_rows;
  _Static_assert(VIS_MAX <= SCREENS_ROWS, "the rows fit");
  static scr_list_t l;
  int m = n > 0 ? n - first : 0;
  if (m > VIS_MAX) m = VIS_MAX;
  for (int i = 0; i < m; i++) {
    char s[40], f[16];
    const char *band = vis[i].band < BAND_CUSTOM + 1 ? text((text_id_t)band_name(vis[i].band < BAND_COUNT ? vis[i].band : -1)) : "?";
    plot_printf(s, sizeof s, text(T_SAVED_LABEL), (unsigned)vis[i].seq, band);
    const char *name = gfx_strdup(s), *sub = NULL, *state = NULL, *note = NULL;
    if (vis[i].ok) {
      sub = screens_fattime(vis[i].at);
      if (vis[i].swr >= 9999) state = ">99";
      else { plot_printf(s, sizeof s, "%u.%02u", (unsigned)(vis[i].swr / 100), (unsigned)(vis[i].swr % 100)); state = gfx_strdup(s); }
      uint32_t fr = vis[i].f + 500;
      plot_printf(f, sizeof f, "%u.%03u", (unsigned)(fr / 1000000u), (unsigned)(fr / 1000u % 1000u));
      plot_printf(s, sizeof s, text(T_SAVED_AT), f);
      note = gfx_strdup(s);
    }
    rows[i] = (scr_row_t){ name, NULL, sub, state, note, (uint8_t)(vis[i].swr <= 150 ? TONE_ACCENT : TONE_TEXT) };
  }
  l = (scr_list_t){ rows, (uint8_t)m, key < 0 ? (uint8_t)(sel - first) : 255, 0, ROW_H, n <= 0 };
  return &l;
}

enum { K_BACK, K_DELETE, K_COMPARE, K_N };
static const scr_keys_t *keys(void) {
  key_kind_t on = n > 0 ? KEY_NORMAL : KEY_OFF;
  screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 10, 0, KEY_NORMAL }, { text(armed ? T_KEY_DELETE_AGAIN : T_KEY_DELETE), NULL, 12, 0, on },
                      { text(T_KEY_COMPARE), NULL, 14, 0, n > 0 ? KEY_MAIN : KEY_OFF } }, K_N };
  return &screens_keys;
}

typedef struct { int n; uint8_t sel, first, armed; int8_t key; int16_t said, vbat; uint32_t seq0; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  shown_t v;
  memset(&v, 0, sizeof v);
  v.n = n; v.sel = sel; v.first = first; v.armed = armed; v.key = key; v.said = said; v.vbat = (int16_t)screens_vbat();
  v.seq0 = vis[0].seq;
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_SAVED_TITLE), true, NULL, -1, NULL, v.vbat };
  scr_status(&st);
  scr_list(LIST_Y0, list_y1(), list());
  // The note: what SAVE did, or how to use the list
  char s[48];
  const char *note;
  bool hot = false;
  if (said == RESULTS_OK) { plot_printf(s, sizeof s, text(T_SAVED_SAVED), (unsigned)said_seq); note = gfx_strdup(s); hot = true; }
  else if (said == RESULTS_NO_CARD || n == RESULTS_NO_CARD) { note = text(said == RESULTS_NO_CARD ? T_SAVED_NOT_CARD : T_SAVED_NO_CARD); hot = said != 1; }
  else if (said == RESULTS_LOW_BATTERY) { note = text(T_SAVED_NOT_BATTERY); hot = true; }
  else if (said != 1) { note = text(T_SAVED_NOT_IO); hot = true; }
  else if (n == 0) note = text(T_SAVED_EMPTY);
  else if (n == SAVED_MAX) { plot_printf(s, sizeof s, text(T_SAVED_NEWEST), SAVED_MAX); note = gfx_strdup(s); }
  else note = text(T_SAVED_NOTE);
  screens_wrap(11, list_y1() + 6, SCR_W - 22, font(hot ? F_TEXT_13B : F_TEXT_11), hot ? theme->accent : theme->text_dim, note);
  scr_keys(keys());
  if (key >= 0) scr_jog_frame(keys(), key);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

//------------------------------------------------------------------------------
// Input
//------------------------------------------------------------------------------
static bool usable(int k) { return keys()->key[k].kind != KEY_OFF; }

static void leave(void) { UI_DID("back"); from_check = false; said = 1; screen_back(); }

// Its own stack frame: the result is gone before the next screen opens
static __attribute__((noinline)) bool take(void) {
  result_t r;
  if (results_read(nums[sel], &r) != RESULTS_OK) return false;
  check_compare(&r);
  return true;
}
static void compare(void) {
  if (n <= 0 || !take()) return;
  UI_DID("compare");
  bool back = from_check;
  from_check = false; said = 1;
  if (back) screen_back();                  // the Antenna Check this came from
  else screen_open(&screen_check);
}

static void del(void) {
  if (n <= 0) return;
  if (!armed) { armed = true; return; }     // DELETE?: once more to delete
  UI_DID("delete");
  armed = false; said = 1;
  results_delete(nums[sel]);
  load();
  if (n <= 0) key = -1;
}

static void press(int k) {
  if (k != K_DELETE) armed = false;
  if (k == K_BACK) leave();
  else if (k == K_DELETE && usable(K_DELETE)) del();
  else if (k == K_COMPARE && usable(K_COMPARE)) compare();
  else if (k == K_N) screens_help();
}

static void move(int d) {
  armed = false;
  if (key >= 0) {                           // the key bar, then the help mark (K_N); up from the first key, back to the list
    int k = key;
    do { k += d; } while (k >= 0 && k < K_N && !usable(k));
    if (k < 0) { key = n > 0 ? -1 : K_BACK; return; }
    if (k <= K_N) key = (int8_t)k;
    return;
  }
  int s = sel + d;
  if (n <= 0 || s >= n) { key = K_BACK; return; }   // past the last result: the key bar
  if (s < 0) s = 0;
  sel = (uint8_t)s;
  uint8_t f = first;
  if (sel < first) first = sel;
  if (sel >= first + VIS_MAX) first = (uint8_t)(sel - VIS_MAX + 1);
  int vis_rows = (list_y1() - LIST_Y0) / ROW_H;
  if (sel >= first + vis_rows) first = (uint8_t)(sel - vis_rows + 1);
  if (first != f) load_rows();
  UI_DID("move");
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: move(ev->dir); break;
    case INPUT_PUSH: if (key >= 0) press(key); else compare(); break;
    case INPUT_BACK: if (key >= 0) key = -1; else leave(); break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      int r = scr_row_at(list(), LIST_Y0, list_y1(), ev->x, ev->y);
      key = -1;
      if (k >= 0) press(k);
      else if (r >= 0 && first + r == sel) { armed = false; compare(); }
      else if (r >= 0) { armed = false; sel = (uint8_t)(first + r); UI_DID("move"); }
      break;
    }
  }
}

const screen_t screen_saved = { "saved", enter, draw, event, "saved" };

#ifdef UI_COVERAGE
uint32_t saved_cov_state(void) { return (uint32_t)(n + 2) | (uint32_t)sel << 8 | (uint32_t)(key + 1) << 16 | (uint32_t)armed << 20; }
#endif
