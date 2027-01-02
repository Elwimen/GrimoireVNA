/* GrimoireVNA: Calibrate, the ranges and the wizard's steps (T046). GPL v3 or later. */
// contracts/ui-screens.md, the design canvas's Calibrate and Calibration step boards.
//
// Calibrate lists the ranges of FR-003 with the calibration each has on the card (CALIBRATED and
// its date, CHIP CHANGED, NONE), then any calibration made on another unit (listed, never used).
// Without a card it says so and nothing can start. Jog: turn to move, push to START. Turning past
// the last row puts the jog on CLEAR (SC-006: the jog alone reaches every key): turning then walks
// the rows that have a calibration, a push presses CLEAR, turning past the end goes on to the help
// mark, and turning back past the start or a long push goes back to the rows. CLEAR deletes the selected row's calibration when pressed twice. "This band only"
// joins the list with the bands (US2).
//
// The step screen follows measure/calwizard.c: the range, the four steps, what to attach and where
// (the approved port drawing: ports on top, PORT 2 left, PORT 1 right), and a part that reads
// wrong. Jog: push to MEASURE; a turn walks MEASURE, SKIP (THRU only) and the help mark for the
// push; a long push is BACK. At the end it says whether the calibration was saved, and OK returns to Calibrate.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "calstore.h"
#include "calwizard.h"
#include "calbulk.h"
#include "bands.h"
#include "screen.h"
#include "screens.h"

#define ROWS_MAX   SCREENS_ROWS             // the ranges, Bands, then other units' files as many as fit
#define R_BANDS    (-2)                     // the Bands row: bulk calibration (calbulk.h, calbands.c)
#define LIST_Y0    (SCR_STATUS_H + 7)

//------------------------------------------------------------------------------
// Calibrate: the ranges
//------------------------------------------------------------------------------
static const uint16_t range_name[CALW_BAND] = { T_CAL_RANGE_HF, T_CAL_RANGE_VHF, T_CAL_RANGE_LORA, T_CAL_RANGE_FULL };

typedef struct { int8_t range; int8_t file; } row_ref_t;    // a preset range (and its file), R_BANDS, or another unit's file (range -1)
static row_ref_t refs[ROWS_MAX];
#define rows screens_rows                   // shared by the list screens (screens.h)
_Static_assert(ROWS_MAX <= SCREENS_ROWS, "Calibrate's rows fit");
static int n_rows, sel, first, armed = -1;
static bool card, clearing;               // clearing: the jog is on CLEAR, walking the rows that have a calibration
static bool help_on;                        // the jog on the status bar's help mark, after CLEAR
static bool bulk;                           // the step screen runs bulk calibration (calbulk.h), not the wizard
static bool full;                           // ... for the full range's parts, not for bands
static void step_open_full(void);

static bool mine(const calfile_head_t *h) {
  uint8_t id[12];
  calfiles_unit_id(id);
  return !memcmp(h->unit_id, id, 12);
}

// Which rows there are, from the store's list of the card (no text: the events need this too, and
// they come between draws)
static int count_rows(void) {
  const calfile_entry_t *l;
  int n = calstore_list(&l);
  card = n >= 0;
  n_rows = 0;
  for (int r = 0; r < CALW_BAND; r++) {
    int f = -1;
    for (int i = 0; i < n; i++) {
      const calfile_head_t *h = &l[i].head;
      if (l[i].readable && mine(h) && h->kind == calw_ranges[r].kind && h->lo == calw_ranges[r].lo && h->hi == calw_ranges[r].hi) f = i;
    }
    refs[n_rows++] = (row_ref_t){ (int8_t)r, (int8_t)(card ? f : -1) };
  }
  refs[n_rows++] = (row_ref_t){ R_BANDS, -1 };
  for (int i = 0; card && i < n && n_rows < ROWS_MAX; i++)
    if (l[i].readable && !mine(&l[i].head)) refs[n_rows++] = (row_ref_t){ -1, (int8_t)i };
  if (sel >= n_rows) sel = n_rows - 1;
  return n;
}

// Their words, for drawing
static void build(void) {
  const calfile_entry_t *l;
  count_rows();
  calstore_list(&l);
  for (int k = 0; k < n_rows; k++) {
    scr_row_t *w = &rows[k];
    int r = refs[k].range, f = refs[k].file;
    memset(w, 0, sizeof *w);
    if (r == R_BANDS) {                     // the band calibrations
      int nb = 0;
      for (uint32_t m = calstore_bands(); m; m &= m - 1) nb++;
      char s[48];
      plot_printf(s, sizeof s, text(T_CAL_BANDS_COUNT), (unsigned)nb);
      w->name = text(T_CAL_RANGE_BANDS);
      w->sub = nb ? gfx_strdup(s) : text(T_CAL_BANDS_NONE);
      w->state = text(!card ? T_CAL_STATE_NO_CARD : nb ? T_CAL_STATE_OK : T_CAL_STATE_NONE);
      w->state_tone = card && nb ? TONE_ACCENT : TONE_DIM;
      continue;
    }
    if (r < 0) {                            // another unit's
      char s[40];
      plot_printf(s, sizeof s, "%s", l[f].name);
      w->name = gfx_strdup(s);
      w->sub = screens_range(l[f].head.lo, l[f].head.hi);
      w->state = text(T_CAL_STATE_OTHER_UNIT); w->note = text(T_CAL_NOT_USED); w->state_tone = TONE_DEEP;
      continue;
    }
    w->name = text((text_id_t)range_name[r]);
    if (!card) { w->sub = screens_range(calw_ranges[r].lo, calw_ranges[r].hi); w->state = text(T_CAL_STATE_NO_CARD); w->state_tone = TONE_DIM; continue; }
    if (f < 0) { w->sub = screens_range(calw_ranges[r].lo, calw_ranges[r].hi); w->state = text(T_CAL_STATE_NONE); w->state_tone = TONE_DIM; continue; }
    char s[48], pts[24];
    plot_printf(pts, sizeof pts, text(T_CAL_POINTS), (unsigned)l[f].head.points);
    plot_printf(s, sizeof s, "%s \xC2\xB7 %s", screens_range(l[f].head.lo, l[f].head.hi), pts);
    w->sub = gfx_strdup(s);
    if (l[f].head.clock_chip != config._band_mode) { w->state = text(T_CAL_STATE_CHIP); w->note = text(T_CAL_ROUGH); w->state_tone = TONE_DEEP; }
    else { w->state = text(T_CAL_STATE_OK); w->note = screens_fattime(l[f].head.made_at); w->state_tone = TONE_ACCENT; }
  }
}

static bool row_has_file(int r) { return r >= 0 && r < n_rows && (refs[r].file >= 0 || (refs[r].range == R_BANDS && calstore_bands())); }

static const scr_keys_t *list_keys(void) {
  bool on_clear = clearing;
  int r = sel;
  screens_keys = (scr_keys_t){ { { text(T_KEY_MENU), NULL, 10, 0, KEY_NORMAL },
                      { text(armed >= 0 ? T_KEY_CLEAR_AGAIN : T_KEY_CLEAR), NULL, 10, 0,
                        !card || !row_has_file(r) ? KEY_OFF : on_clear ? KEY_MAIN : KEY_NORMAL },
                      { text(T_KEY_START), NULL, 14, 0, !card || on_clear || refs[r].range == -1 ? KEY_OFF : KEY_MAIN } }, 3 };
  return &screens_keys;
}

static int list_y0(void) { return card ? LIST_Y0 : LIST_Y0 + 92; }

static void list_enter(void) {
  calstore_scan(false);                     // a card may have gone in since
  sel = 0; first = 0; armed = -1; clearing = false; help_on = false;
  count_rows();
}

static void list_draw(bool fresh, uint16_t redraw) {
  (void)fresh; (void)redraw;
  build();
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_CAL_TITLE), true, NULL, card ? 0 : 1, text(card ? T_STATUS_SD_OK : T_STATUS_NO_SD), (int16_t)screens_vbat() };
  scr_status(&st);
  if (!card) {                              // the no-card box
    int x = 6, y = LIST_Y0 - 1, w = SCR_W - 12, h = 86;
    gfx_rect(x, y, w, h, theme->surface);
    gfx_frame(x, y, w, h, 1, theme->accent);
    gfx_text(x + 10, y + 8, font(F_TITLE_14), theme->text, GFX_LEFT, text(T_CAL_NO_CARD_TITLE));
    screens_wrap(x + 10, y + 8 + font(F_TITLE_14)->height + 3, w - 20, font(F_TEXT_13B), theme->text, text(T_CAL_NO_CARD_TEXT));
  }
  int vis = (SCR_KEYS_Y - list_y0()) / 50;
  int r = sel;
  if (r < first) first = r;
  if (r >= first + vis) first = r - vis + 1;
  scr_list_t l = { rows, (uint8_t)n_rows, (uint8_t)sel, (uint8_t)first, 50, !card };
  scr_list(list_y0(), SCR_KEYS_Y, &l);
  if (armed >= 0) gfx_text(SCR_W - 8, SCR_KEYS_Y - font(F_MONO_10)->height - 4, font(F_MONO_10), theme->accent, GFX_RIGHT, text(T_CAL_CLEAR_HINT));
  scr_keys(list_keys());
  if (help_on) scr_jog_frame(list_keys(), list_keys()->n);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void start(void) {
  if (!card || sel >= n_rows || refs[sel].range == -1) return;
  if (refs[sel].range == R_BANDS) { UI_DID("open.bands"); screen_open(&screen_cal_bands); return; }
  UI_DID("start");
  if (refs[sel].range == CALW_FULL) { step_open_full(); return; }
  calw_begin(&calw_unit_ops, (uint8_t)refs[sel].range, 0, 0);
  bulk = full = false;
  screen_open(&screen_cal_step);
}

static void clear(void) {
  int r = sel;
  if (!card || !row_has_file(r)) return;
  if (armed != r) { armed = r; return; }    // pressed twice
  UI_DID("clear");
  if (refs[r].range == R_BANDS) calstore_bands_delete();
  else calstore_delete(refs[r].file);
  armed = -1;
  clearing = false;
}

// The next row in direction d that has a calibration, or -1
static int next_with_file(int from, int d) {
  for (int r = from + d; r >= 0 && r < n_rows; r += d) if (row_has_file(r)) return r;
  return -1;
}

static void list_move(int d) {
  armed = -1;
  UI_DID("move");
  if (help_on) { if (d < 0) help_on = false; return; }   // back from the help mark to the rows
  if (clearing) {                           // on CLEAR: through the rows that have a calibration
    int r = next_with_file(sel, d);
    if (r >= 0) sel = r;
    else { clearing = false; help_on = d > 0; }   // past the end: the help mark; before the start: the rows
    return;
  }
  int s = sel + d;
  if (s >= n_rows) {                        // past the last row: onto CLEAR, at the first row it can clear
    int r = card ? next_with_file(-1, 1) : -1;
    if (r >= 0) { clearing = true; sel = r; }
    else help_on = true;                    // nothing to clear: the help mark
    return;
  }
  sel = s < 0 ? 0 : s;
}

static void list_event(const input_event_t *ev) {
  count_rows();                             // a CLEAR or a save may have changed the list since the draw
  if (clearing && !row_has_file(sel)) clearing = false;
  switch (ev->kind) {
    case INPUT_TURN: list_move(ev->dir); break;
    case INPUT_PUSH: if (help_on) screens_help(); else if (clearing) clear(); else { armed = -1; start(); } break;
    case INPUT_BACK:
      if (help_on) { help_on = false; break; }
      if (clearing) { clearing = false; armed = -1; break; }   // off CLEAR, back to the rows
      UI_DID("menu"); screen_back(); break;
    case INPUT_TAP: {
      int k = scr_key_at(list_keys(), ev->x, ev->y);
      help_on = false;
      scr_list_t l = { rows, (uint8_t)n_rows, 0, (uint8_t)first, 50, !card };
      int r = scr_row_at(&l, list_y0(), SCR_KEYS_Y, ev->x, ev->y);
      if (k == 0) { UI_DID("menu"); screen_back(); }
      else if (k == 1) clear();
      else if (k == 2) start();
      else if (r >= 0 && card) {
        if (r == sel) start();
        else { sel = r; armed = -1; clearing = false; UI_DID("move"); }
      }
      break;
    }
  }
}

const screen_t screen_calibrate = { "calibrate", list_enter, list_draw, list_event, "calibrate" };

//------------------------------------------------------------------------------
// The steps
//------------------------------------------------------------------------------
static uint8_t last;                        // the last measurement's result
static bool busy;
static int8_t last_band = -1;               // bulk: the band where a part read wrong
static uint8_t c_step(void) { return bulk ? calb_step() : calw_step(); }
static uint8_t c_done(void) { return bulk ? calb_done_mask() : calw_done_mask(); }

static void progress(void) { screen_draw(0); }   // a band measured or saved: the screen says which
void cal_step_open_bulk(uint32_t mask) {
  if (!calb_begin(&calb_unit_ops, mask)) return;
  bulk = true; full = false;
  calb_unit_progress = progress;
  screen_open(&screen_cal_step);
}
static void step_open_full(void) {
  calb_begin(&calb_full_ops, (1u << CALW_PARTS) - 1);
  bulk = full = true;
  calb_unit_progress = progress;
  screen_open(&screen_cal_step);
}
// Where the jog's push acts: the main key (MEASURE, or OK at the end), SKIP (THRU only), or the
// help mark; a turn walks them in that order
enum { P_MAIN, P_SKIP, P_HELP };
static uint8_t place;
static const uint16_t part_name[4] = { T_CAL_PART_OPEN, T_CAL_PART_SHORT, T_CAL_PART_LOAD, T_CAL_PART_THRU };
static const uint16_t step_name[4] = { T_CAL_PART_OPEN, T_CAL_PART_SHORT, T_CAL_STEP_LOAD, T_CAL_PART_THRU };
static const uint16_t part_how[4] = { T_CAL_HOW_OPEN, T_CAL_HOW_SHORT, T_CAL_HOW_LOAD, T_CAL_HOW_THRU };

static const scr_keys_t *step_keys(void) {
  uint8_t s = c_step();
  if (s == CALW_FINISHED) { screens_keys = (scr_keys_t){ { { text(T_KEY_OK), NULL, 1, 0, place == P_HELP ? KEY_NORMAL : KEY_MAIN } }, 1 }; return &screens_keys; }
  key_kind_t measure = busy ? KEY_OFF : place != P_MAIN ? KEY_NORMAL : KEY_MAIN;
  if (s == CALW_THRU)
    screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 0, 72, KEY_NORMAL }, { text(T_KEY_SKIP), NULL, 0, 72, place == P_SKIP ? KEY_MAIN : KEY_NORMAL },
                        { text(busy ? T_KEY_MEASURING : T_KEY_MEASURE), NULL, 1, 0, measure } }, 3 };
  else
    screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 0, 72, KEY_NORMAL }, { text(busy ? T_KEY_MEASURING : T_KEY_MEASURE), NULL, 1, 0, measure } }, 2 };
  return &screens_keys;
}

// The unit seen from the front, ports on top, scaled from the design's 200 x 120 drawing
#define K(v) ((v) * 173 / 200)
static void ports(int bx, int by, uint8_t s) {
  bool thru = s == CALW_THRU;
  // The port not in use is greyed: its connector in line_2, its labels in text_dim (4.5:1, FR-020)
  gfx_color_t p1 = theme->text, p2 = thru ? theme->text : theme->line_2, p2t = thru ? theme->text : theme->text_dim;
  gfx_color_t a = theme->accent;
  const font_t *m = font(F_MONO_10);
  gfx_frame(bx + K(10), by + K(56), K(180), K(60), 1, theme->line_2);         // the unit
  gfx_frame(bx + K(72), by + K(64), K(56), K(44), 1, theme->line);            // its screen
  gfx_frame(bx + K(24), by + K(44), K(26), K(12), 1, p2);                     // PORT 2
  int ly = by + K(60), ly2 = ly + m->height - 3;                              // the labels under the connectors
  gfx_text(bx + K(37), ly, m, p2t, GFX_CENTER, text(T_CAL_PORT2));
  gfx_text(bx + K(37), ly2, m, p2t, GFX_CENTER, "S21");
  gfx_frame(bx + K(150), by + K(44), K(26), K(12), 1, p1);                    // PORT 1
  gfx_text(bx + K(163), ly, m, p1, GFX_CENTER, text(T_CAL_PORT1));
  gfx_text(bx + K(163), ly2, m, p1, GFX_CENTER, "S11");
  int cx = bx + K(163);
  const font_t *lf = font(F_MONO_11B);
  if (thru) {                                                                 // a cable from PORT 1 to PORT 2
    gfx_vline(cx, by + K(14), K(30), 1, a);
    gfx_hline(bx + K(37), by + K(14), K(126) + 1, 1, a);
    gfx_vline(bx + K(37), by + K(14), K(30), 1, a);
    gfx_text(bx + K(100), by + K(9) - lf->ascent, lf, a, GFX_CENTER, text(T_CAL_PART_THRU));
    return;
  }
  gfx_rect(bx + K(150), by + K(10), K(26), K(30), theme->bg);                 // the part
  gfx_frame(bx + K(150), by + K(10), K(26), K(30), 1, a);
  if (s == CALW_OPEN) gfx_vline(cx, by + K(34), K(10), 1, a);
  else if (s == CALW_SHORT) { gfx_vline(cx, by + K(26), K(18), 1, a); gfx_hline(bx + K(157), by + K(26), K(12) + 1, 1, a); }
  else { gfx_vline(cx, by + K(40), K(4), 1, a); gfx_frame(bx + K(159), by + K(28), K(8) + 1, K(12) + 1, 1, a); gfx_vline(cx, by + K(24), K(4), 1, a); }
  gfx_text(bx + K(142), by + K(29) - lf->ascent, lf, a, GFX_RIGHT, text((text_id_t)part_name[s]));
}

static void step_enter(void) { last = CALW_RIGHT; last_band = -1; busy = false; place = P_MAIN; }

static void step_draw(bool fresh, uint16_t redraw) {
  (void)fresh; (void)redraw;
  uint8_t s = c_step();
  char t[64];
  gfx_begin(theme->bg);
  if (full) plot_printf(t, sizeof t, "%s %s", text(T_CAL_TITLE), text(T_CAL_RANGE_FULL));
  else if (bulk) plot_printf(t, sizeof t, "%s", text(T_CAL_BANDS_TITLE));
  else plot_printf(t, sizeof t, "%s %s", text(T_CAL_TITLE), calw_range() < CALW_BAND ? text((text_id_t)range_name[calw_range()]) : text(T_CAL_RANGE_BAND));
  scr_status_t st = { gfx_strdup(t), true, NULL, 0, text(T_STATUS_SD_OK), (int16_t)screens_vbat() };
  scr_status(&st);
  const font_t *mono13 = font(F_MONO_13), *mono10 = font(F_MONO_10), *b11 = font(F_MONO_11B), *t20 = font(F_TITLE_20), *body = font(F_TEXT_13);
  int y = SCR_STATUS_H + 10;
  if (full) gfx_text(8, y, mono13, theme->text, GFX_LEFT, screens_range(calw_ranges[CALW_FULL].lo, calw_ranges[CALW_FULL].hi));
  else if (bulk) {
    plot_printf(t, sizeof t, text(T_CAL_BANDS_TICKED), (unsigned)calb_bands());
    gfx_text(8, y, mono13, theme->text, GFX_LEFT, gfx_strdup(t));
  } else gfx_text(8, y, mono13, theme->text, GFX_LEFT, screens_range(calw_lo(), calw_hi()));
  plot_printf(t, sizeof t, text(T_CAL_POINTS), (unsigned)(full ? CALW_FULL_POINTS : SWEEP_POINTS_MAX));
  gfx_text(SCR_W - 8, gfx_text_baseline(mono13, y, mono10), mono10, theme->text_dim, GFX_RIGHT, gfx_strdup(t));
  y += mono13->height + 10;
  // The four steps
  int cw = (SCR_W - 16 - 9) / 4;
  for (int i = 0; i < 4; i++) {
    bool did = c_done() & (1 << i), now = i == s;
    gfx_color_t c = now ? theme->accent : did ? theme->accent_deep : theme->line;
    int x = 8 + i * (cw + 3);
    gfx_rect(x, y, cw, 4, c);
    plot_printf(t, sizeof t, "%s %s", did ? "\xE2\x9C\x93" : now ? "\xE2\x80\xBA" : " ", text((text_id_t)step_name[i]));
    gfx_text(x, y + 7, b11, now ? theme->accent : did ? theme->accent_deep : theme->text_dim, GFX_LEFT, gfx_strdup(t));
  }
  y += 7 + b11->height + 10;
  gfx_hline(8, y, SCR_W - 16, 1, theme->line);
  y += 10;
  if (s == CALW_FINISHED) {
    gfx_text(8, y, t20, theme->text, GFX_LEFT, text(T_CAL_DONE_TITLE));
    y += t20->height + 6;
    if (bulk && !full) {
      char a[128];
      if (calb_unsaved()) plot_printf(a, sizeof a, text(T_CAL_BANDS_DONE_SOME), (unsigned)calb_saved(), (unsigned)calb_unsaved());
      else plot_printf(a, sizeof a, text(T_CAL_BANDS_DONE), (unsigned)calb_saved());
      screens_wrap(8, y, SCR_W - 16, body, calb_unsaved() ? theme->accent : theme->text, gfx_strdup(a));
    } else {
      int r = full ? calb_save_error() : calw_saved();
      screens_wrap(8, y, SCR_W - 16, body, r == 0 ? theme->text : theme->accent,
                   text(r == 0 ? T_CAL_DONE_SAVED : r == CALFILES_LOW_BATTERY ? T_CAL_DONE_BATTERY : T_CAL_DONE_FAILED));
    }
  } else {
    plot_printf(t, sizeof t, text(T_CAL_STEP), (unsigned)(s + 1));
    gfx_text(8, y, b11, theme->accent_deep, GFX_LEFT, gfx_strdup(t));
    y += b11->height + 6;
    char a[128];
    plot_printf(a, sizeof a, text(T_CAL_ATTACH), text((text_id_t)part_name[s]), text(s == CALW_THRU ? T_CAL_PORT2 : T_CAL_PORT1));
    y += screens_wrap(8, y, SCR_W - 16, t20, theme->text, gfx_strdup(a)) + 6;
    y += screens_wrap(8, y, SCR_W - 16, body, theme->text_dim, text((text_id_t)part_how[s])) + 10;
    // The picture, between the words and the warning (or the keys)
    bool prog = bulk && calb_at() >= 0;      // a run under way: which band, in the warning's place
    int warn_h = last || prog ? 44 : 0, bottom = SCR_KEYS_Y - 8 - (warn_h ? warn_h + 8 : 0);
    if (bottom - y >= K(120)) {
      gfx_rect(8, y, SCR_W - 16, bottom - y, theme->surface);
      gfx_frame(8, y, SCR_W - 16, bottom - y, 1, theme->line);
      ports((SCR_W - K(200)) / 2, y + (bottom - y - K(120)) / 2, s);
    }
    if (prog) {
      int wy = SCR_KEYS_Y - 8 - warn_h, b = calb_band(calb_at());
      gfx_rect(8, wy, SCR_W - 16, warn_h, theme->surface);
      gfx_frame(8, wy, SCR_W - 16, warn_h, 1, theme->line_2);
      if (full) plot_printf(a, sizeof a, text(calb_saving() ? T_CAL_PARTS_SAVING : T_CAL_PARTS_MEASURING), (unsigned)(calb_at() + 1), (unsigned)calb_bands());
      else plot_printf(a, sizeof a, text(calb_saving() ? T_CAL_BANDS_SAVING : T_CAL_BANDS_MEASURING), text((text_id_t)band_name(b)),
                  (unsigned)(calb_at() + 1), (unsigned)calb_bands());
      screens_wrap(16, wy + 5, SCR_W - 32, font(F_TEXT_13B), theme->text, gfx_strdup(a));
    } else if (last) {                      // the part that read wrong
      int wy = SCR_KEYS_Y - 8 - warn_h;
      gfx_rect(8, wy, SCR_W - 16, warn_h, theme->surface);
      gfx_frame(8, wy, SCR_W - 16, warn_h, 1, theme->accent);
      const char *msg;
      if (last == CALB_CARD) msg = text(T_CAL_BANDS_CARD);
      else if (last == CALW_OPEN_WAS_LOAD) msg = text(T_CAL_REDO_OPEN);
      else if (last == CALW_SAME_PAIR) msg = text(T_CAL_SAME_PAIR);
      else {
        plot_printf(a, sizeof a, text(T_CAL_WRONG_PART), text(last == CALW_READS_OPEN ? T_CAL_PART_OPEN : last == CALW_READS_SHORT ? T_CAL_PART_SHORT : T_CAL_PART_LOAD));
        msg = gfx_strdup(a);
      }
      if (bulk && !full && last_band >= 0 && last != CALB_CARD) {   // the band where it read wrong
        char m[160];
        plot_printf(m, sizeof m, text(T_CAL_BANDS_AT), text((text_id_t)band_name(last_band)), msg);
        msg = gfx_strdup(m);
      }
      screens_wrap(16, wy + 5, SCR_W - 32, font(F_TEXT_13B), theme->text, msg);
    }
  }
  scr_keys(step_keys());
  if (place == P_HELP) scr_jog_frame(step_keys(), step_keys()->n);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void measure(void) {
  UI_DID("measure");
  busy = true;
  last = CALW_RIGHT;
  screen_draw(0);                           // MEASURING on the screen before the sweep
  if (bulk) { last = calb_measure(); last_band = (int8_t)calb_failed_band(); }
  else last = calw_measure();
  busy = false;
}
static void skip(void) {
  UI_DID("skip");
  last = CALW_RIGHT;
  if (!bulk) { calw_skip(); return; }
  busy = true;
  calb_skip();                              // the run's end: every band saved, the screen saying which
  busy = false;
}
static void step_back(void) {
  bool done = c_step() == CALW_FINISHED, from_list = bulk && done && screen_depth() > 2;
  if (done) UI_DID("ok");
  else { UI_DID("back"); if (bulk) calb_abort(); else calw_abort(); }
  if (bulk) calb_unit_progress = NULL;
  bulk = full = false;
  screen_back();
  if (from_list && screen_current() == &screen_cal_bands) screen_back();   // a run done: Calibrate (BACK part way: the bands again)
}

static void step_event(const input_event_t *ev) {
  uint8_t s = c_step();
  switch (ev->kind) {
    case INPUT_TURN: {                      // MEASURE, SKIP (THRU only), the help mark
      int p = place + ev->dir;
      if (s != CALW_THRU && p == P_SKIP) p += ev->dir;
      place = (uint8_t)(p < P_MAIN ? P_HELP : p > P_HELP ? P_MAIN : p);
      break;
    }
    case INPUT_PUSH:
      if (place == P_HELP) screens_help();
      else if (s == CALW_FINISHED) step_back();
      else if (s == CALW_THRU && place == P_SKIP) skip();
      else measure();
      break;
    case INPUT_BACK: step_back(); break;
    case INPUT_TAP: {
      int k = scr_key_at(step_keys(), ev->x, ev->y);
      if (k >= 0) place = P_MAIN;
      if (s == CALW_FINISHED) { if (k == 0) step_back(); break; }
      if (k == 0) step_back();
      else if (s == CALW_THRU && k == 1) skip();
      else if (k == (s == CALW_THRU ? 2 : 1)) measure();
      break;
    }
  }
}

const screen_t screen_cal_step = { "cal_step", step_enter, step_draw, step_event, "cal_step", NULL, NULL, screen_always };
