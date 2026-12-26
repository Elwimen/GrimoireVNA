/* GrimoireVNA: simulator scenario, every function of every screen with the jog alone and with touch alone (T034, constitution V, SC-006). GPL v3 or later. */
// Each story registers its screens in `registered` below, with the functions each one offers:
// the names its code marks with UI_DID() (ui/screens/registry.h). For every registered screen
// the walk explores breadth-first what the user can do, once with the jog alone (turn either
// way, push, long push) and once with touch alone (a tap on every point of a 10 px grid):
//   - a state is what the screen shows (the hash of its fresh drawing's display list, sim_gfx.c),
//     reached from the screen's first state by a path of inputs; the path is replayed from a fresh
//     unit for every try;
//   - an input that takes the user to another screen is the end of that path (that screen is
//     walked on its own);
//   - a function marked on the way is reached.
// The walk ends when every listed function has been reached (a screen whose value has no end,
// the readout's frequency, has endless states). It fails for a listed function that is not
// reached either way, for a function marked but not listed (the list is kept honest, over the
// states walked), and for a walk that grew past its bounds before reaching them all.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "screens/screen.h"
#include "screens/registry.h"
#include "placeholder.h"
#include "screens/screens.h"
#include "text.h"
#include "../sim.h"

typedef struct {
  const screen_t *screen;
  const char *const *fns;          // NULL-terminated: the functions it offers
  void (*setup)(void);             // the unit's state before the screen opens (NULL: as it starts)
  uint32_t (*state)(void);         // what tells its states apart, for a screen whose drawing has no
                                   // end of variants (the keypad's numbers); NULL: its drawing
  const char *const *touch_only;   // NULL-terminated, or NULL: functions that need the touch panel by
                                   // nature (touch calibration's crosses); checked with touch alone
} cov_screen_t;

//------------------------------------------------------------------------------
// The walk
//------------------------------------------------------------------------------
#define COV_FNS        32
#define COV_DEPTH      40
#define COV_STATES     160
#define COV_GRID       10

enum { STEP_TURN_NEXT, STEP_TURN_BACK, STEP_PUSH, STEP_BACK, STEP_TAP };
typedef struct { uint8_t kind; int16_t x, y; } step_t;

static step_t paths[COV_STATES][COV_DEPTH];
static uint8_t path_len[COV_STATES];
static uint32_t state_key[COV_STATES];
static int n_states;

static bool recording;
static const char *marked[COV_FNS];
static int n_marked;
void ui_did(const char *fn) {
  if (!recording) return;
  for (int i = 0; i < n_marked; i++) if (!strcmp(marked[i], fn)) return;
  if (n_marked < COV_FNS) marked[n_marked++] = fn;
}

static void apply(const step_t *s) {
  switch (s->kind) {
    case STEP_TURN_NEXT: sim_turn(+1); break;
    case STEP_TURN_BACK: sim_turn(-1); break;
    case STEP_PUSH:      sim_push(); break;
    case STEP_BACK:      sim_back(); break;
    default:             sim_tap(s->x, s->y); break;
  }
}

// From a fresh unit, the screen's first state, then the path. False when it left the screen.
static bool replay(const cov_screen_t *c, const step_t *p, int n) {
  sim_world_reset();
  if (c->setup) c->setup();
  screen_reset(c->screen);
  recording = true;
  for (int i = 0; i < n; i++) apply(&p[i]);
  recording = false;
  if (screen_current() != c->screen || screen_depth() != 1) return false;
  sim_list_hash = 0;
  screen_draw(0);                            // not drawn since the reset: a fresh, whole drawing
  if (!sim_list_hash) { printf("  FAIL %s drew nothing when it was fresh\n", c->screen->name); sim_fails++; sim_list_hash = 1; }
  return true;
}

static bool was_marked(const char *fn);
static bool walking_touch;
static bool all_marked(const cov_screen_t *c) {
  for (int i = 0; c->fns[i]; i++) if (!was_marked(c->fns[i])) return false;
  if (walking_touch && c->touch_only)
    for (int i = 0; c->touch_only[i]; i++) if (!was_marked(c->touch_only[i])) return false;
  return true;
}

static bool known(uint32_t key) {
  for (int i = 0; i < n_states; i++) if (state_key[i] == key) return true;
  return false;
}

// Walk one screen with one hand; returns false when the walk outgrew its bounds
static bool walk(const cov_screen_t *c, bool touch) {
  walking_touch = touch;
  n_marked = 0;
  n_states = 0;
  bool complete = true;
  sim_draw_each = false;
  sim_list_only = true;
  replay(c, NULL, 0);
  state_key[0] = c->state ? c->state() : sim_list_hash;
  path_len[0] = 0;
  n_states = 1;
  int n_steps = touch ? (320 / COV_GRID) * (480 / COV_GRID) : 4;
  for (int s = 0; s < n_states && !all_marked(c); s++) {
    if (path_len[s] == COV_DEPTH) { complete = false; continue; }
    for (int k = 0; k < n_steps; k++) {
      step_t st = { STEP_TAP, 0, 0 };
      if (touch) { st.x = (int16_t)(k % (320 / COV_GRID) * COV_GRID + COV_GRID / 2); st.y = (int16_t)(k / (320 / COV_GRID) * COV_GRID + COV_GRID / 2); }
      else st.kind = (uint8_t)k;
      int n = path_len[s];
      paths[s][n] = st;                      // the spare slot after the path
      if (!replay(c, paths[s], n + 1)) continue;
      uint32_t key = c->state ? c->state() : sim_list_hash;
      if (known(key)) continue;
      if (n_states == COV_STATES) { complete = false; continue; }
      memcpy(paths[n_states], paths[s], sizeof(step_t) * (n + 1));
      path_len[n_states] = (uint8_t)(n + 1);
      state_key[n_states++] = key;
    }
  }
  sim_draw_each = true;
  sim_list_only = false;
  return complete || all_marked(c);
}

static bool was_marked(const char *fn) {
  for (int i = 0; i < n_marked; i++) if (!strcmp(marked[i], fn)) return true;
  return false;
}

// Walk a screen both ways; returns the failures, printing each unless quiet. missing[0] and
// missing[1] get the functions missed with the jog and with touch (a bit per listed function).
static int cover(const cov_screen_t *c, bool quiet, uint32_t missing[2]) {
  int fails = 0;
  for (int touch = 0; touch < 2; touch++) {
    const char *hand = touch ? "touch" : "the jog";
    missing[touch] = 0;
    if (!walk(c, touch)) { fails++; if (!quiet) printf("  FAIL %s with %s: the walk outgrew %d states or %d steps\n", c->screen->name, hand, COV_STATES, COV_DEPTH); }
    for (int i = 0; c->fns[i]; i++)
      if (!was_marked(c->fns[i])) {
        missing[touch] |= 1u << i; fails++;
        if (!quiet) printf("  FAIL %s: \"%s\" is not reached with %s alone\n", c->screen->name, c->fns[i], hand);
      }
    if (touch && c->touch_only)
      for (int i = 0; c->touch_only[i]; i++)
        if (!was_marked(c->touch_only[i])) {
          fails++;
          if (!quiet) printf("  FAIL %s: \"%s\" is not reached with touch\n", c->screen->name, c->touch_only[i]);
        }
    for (int i = 0; i < n_marked; i++) {
      bool listed = false;
      for (int j = 0; c->fns[j]; j++) if (!strcmp(c->fns[j], marked[i])) listed = true;
      if (c->touch_only) for (int j = 0; c->touch_only[j]; j++) if (!strcmp(c->touch_only[j], marked[i])) listed = true;
      if (!listed) { fails++; if (!quiet) printf("  FAIL %s: \"%s\" is marked but not in its list\n", c->screen->name, marked[i]); }
    }
    if (!quiet) printf("  %s with %s: %d states\n", c->screen->name, hand, n_states);
  }
  return fails;
}

//------------------------------------------------------------------------------
// The walk's own test: a small screen with a list and two keys. Its help (a tap on the title)
// has no jog way in, so the walk must find that missing with the jog, and nothing with touch.
//------------------------------------------------------------------------------
static const scr_row_t t_rows[] = { { "One", "1", 0, 0, 0, 0 }, { "Two", "2", 0, 0, 0, 0 },
                                    { "Three", "3", 0, 0, 0, 0 }, { "Four", "4", 0, 0, 0, 0 } };
static const scr_keys_t t_keys = { { { "MENU", NULL, 10, 0, KEY_NORMAL }, { "OPEN", NULL, 14, 0, KEY_MAIN } }, 2 };
static int t_sel;
#define T_Y0 (SCR_STATUS_H + 5)

static void t_other_draw(bool fresh, uint16_t redraw) { (void)fresh; (void)redraw; gfx_begin(theme->surface); sim_render(); }
static const screen_t t_other = { "cov_other", NULL, t_other_draw, NULL };

static void t_enter(void) { t_sel = 0; }
static void t_draw(bool fresh, uint16_t redraw) {
  (void)fresh; (void)redraw;
  gfx_begin(theme->bg);
  scr_status_t st = { "Test", true, NULL, -1, NULL, 0 };
  scr_status(&st);
  scr_list_t l = { t_rows, 4, (uint8_t)t_sel, 0, 30, false };
  scr_list(T_Y0, SCR_KEYS_Y, &l);
  scr_keys(&t_keys);
  sim_render();
}
static void t_open(void) { UI_DID(t_sel == 3 ? "open.last" : "open"); }
static void t_menu(void) { UI_DID("menu"); screen_open(&t_other); }
static void t_event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: t_sel = (t_sel + ev->dir + 4) % 4; UI_DID("move"); break;
    case INPUT_PUSH: t_open(); break;
    case INPUT_BACK: t_menu(); break;
    case INPUT_TAP: {
      scr_list_t l = { t_rows, 4, (uint8_t)t_sel, 0, 30, false };
      int r = scr_row_at(&l, T_Y0, SCR_KEYS_Y, ev->x, ev->y), k = scr_key_at(&t_keys, ev->x, ev->y);
      if (scr_title_at(ev->x, ev->y)) UI_DID("help");
      else if (k == 0) t_menu();
      else if (k == 1) t_open();
      else if (r >= 0 && r == t_sel) t_open();
      else if (r >= 0) { t_sel = r; UI_DID("move"); }
      break;
    }
  }
}
static const screen_t t_screen = { "cov_test", t_enter, t_draw, t_event };
static const char *const t_fns[] = { "move", "open", "open.last", "menu", "help", NULL };

static void walk_self_test(void) {
  cov_screen_t c = { &t_screen, t_fns, NULL, NULL, NULL };
  uint32_t missing[2];
  int fails = cover(&c, true, missing);
  SIM_CHECK(missing[0] == 1u << 4 && missing[1] == 0 && fails == 1,
            "the walk's test screen: help missed with the jog alone and nothing else (jog %x, touch %x, %d failures)",
            missing[0], missing[1], fails);
}

//------------------------------------------------------------------------------
// The registered screens: each story adds its screens and their functions here
//------------------------------------------------------------------------------
#include "calstore.h"
#include "calwizard.h"
#include "calsel.h"
static void cal_one(void) { sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, 0, false); }
static void cal_begun(void) { calw_begin(&calw_unit_ops, CALW_HF, 0, 0); }
uint32_t keypad_cov_state(void);
uint32_t check_cov_state(void);
uint32_t tune_cov_state(void);
uint32_t multi_cov_state(void);
uint32_t settings_cov_state(void);
uint32_t datetime_cov_state(void);
uint32_t touchcal_cov_state(void);
uint32_t chart_cov_state(void);
uint32_t cable_cov_state(void);
uint32_t saved_cov_state(void);
#include "results.h"
static void three_saved(void) {
  for (int i = 0; i < 3; i++) {
    result_t r;
    memset(&r, 0, sizeof r);
    r.band = 5; r.curve_n = 2; r.best_swr100 = (uint16_t)(118 + i); r.f_best = 14074000; r.sweep_lo = 13825000; r.sweep_hi = 14525000;
    results_save(&r);
  }
}
static void keypad_from_readout(void) {   // as the readout opens it: the frequency typed goes nowhere here
  keypad_open(T_KEYPAD_FREQ_TITLE, 14200000, T_KEYPAD_HOWTO, NULL);
}
static const char *const menu_fns[] = { "help", "open.check", "open.charts", "open.tune", "open.multi", "open.saved", "open.tool", "open.modules", "open.calibrate", "open.settings", "open.usbdrive", "open.about", NULL };
static const char *const calibrate_fns[] = { "help", "move", "start", "open.bands", "clear", "menu", NULL };
static const char *const cal_step_fns[] = { "help", "measure", "skip", "back", "ok", NULL };
static const char *const check_fns[] = { "help", "target", "mode", "band.next", "band.prev", "bands", "cal", "menu", NULL };
static const char *const tune_fns[] = { "help", "freq.up", "freq.down", "step", "freq.type", "menu", NULL };
static const char *const multi_fns[] = { "help", "move", "open.band", "group", "scan", "menu", NULL };
static const char *const saved_fns[] = { "help", "move", "compare", "delete", "back", NULL };
static const char *const bands_fns[] = { "help", "move", "open.group", "open.band", "custom", "back", NULL };
static const char *const keypad_fns[] = { "help", "digit", "point", "delete", "clear", "enter", "refused", "back", NULL };
static const char *const about_fns[] = { "help", "back", NULL };
static const char *const settings_fns[] = { "help", "move", "chip", "brightness", "orientation", "jog", "menu_style", "region", "units", "reference", "keys_hide", "keys_delay", "hold", "open.datetime", "open.touchcal", "dfu", "open.about", "menu", NULL };
static const char *const typed_touch[] = { "type", NULL };   // a number typed on the keypad: the jog turns it instead
static const char *const keypad_n_fns[] = { "help", "digit", "delete", "clear", "enter", "refused", "back", NULL };
static void keypad_for_brightness(void) { keypad_number(T_SETTINGS_BRIGHTNESS, 70, 10, 100, "%", NULL); }
static const char *const datetime_fns[] = { "help", "field", "plus", "minus", "set", "back", NULL };
static const char *const touchcal_fns[] = { "help", "calibrate", "back", NULL };
static const char *const touchcal_touch[] = { "point", "test", "save", NULL };   // the crosses need the panel
static const char *const chart_fns[] = { "help", "move", "chart", "marker", "range", "landscape", "portrait", "back", NULL };
static const char *const cable_fns[] = { "help", "coax", "vf", "menu", NULL };
static const char *const help_fns[] = { "page", "back", NULL };
uint32_t chart_range_cov_state(void);
static const char *const chart_range_fns[] = { "help", "range.move", "range.keypad", "range.band", "range.bandwidth", "range.trace", "range.back", NULL };
#include "modrun.h"
#include "settings.h"
uint32_t modules_cov_state(void);
uint32_t module_cov_state(void);
static const uint8_t not_a_module[200] = { 'N', 'O', 'P', 'E' };
static void modules_two(void) { sim_mod_add("NOPE.GVM", not_a_module, sizeof not_a_module); }   // Dip Finder, and a refused file
static void run_id(const char *id) {
  int card, rows = modrun_scan(&card);
  for (int r = 0; r < rows; r++) if (!memcmp(modrun_row(r)->e.id, id, 4)) { modrun_start(r); return; }
}
static void dips_running(void) {             // Dip Finder opened on 20 m, with a calibration that covers it
  sim_add_cal("CAL00002.GVC", 1000000, 60000000, CAL_KIND_HF, 0, false);
  settings.last_band = 5; settings.range_lo = 13000000; settings.range_hi = 15000000;
  run_id("DIPS");
}
static const char *const modules_fns[] = { "help", "move", "scroll", "open", "choose", "tick", "done", "usbdrive", "back", NULL };
static const char *const usbdrive_fns[] = { "done", NULL };
static const char *const usbdrive_touch[] = { "help", NULL };
static void test_running(void) { run_id("TEST"); }   // sim_testmod.c
static const char *const module_dips_fns[] = { "help", "range", "action", "back", NULL };   // one dip: no row to move to
static const char *const module_fns[] = { "help", "move", "select", "action", "marker", "back", NULL };
// A help text long enough for three pages, as a language file's might be
const char long_help[] =                     // also scenarios/help.c
  "## One\nThis paragraph is long enough to take several lines on the help screen, so that a few of them fill a page and the help needs more than one.\n\n"
  "## Two\nThis paragraph is long enough to take several lines on the help screen, so that a few of them fill a page and the help needs more than one.\n\n"
  "## Three\nThis paragraph is long enough to take several lines on the help screen, so that a few of them fill a page and the help needs more than one.\n\n"
  "## Four\nThis paragraph is long enough to take several lines on the help screen, so that a few of them fill a page and the help needs more than one.\n\n"
  "## Five\nThis paragraph is long enough to take several lines on the help screen, so that a few of them fill a page and the help needs more than one.\n\n"
  "## Six\nThis paragraph is long enough to take several lines on the help screen, so that a few of them fill a page and the help needs more than one.\n\n"
  "## Seven\nThis paragraph is long enough to take several lines on the help screen, so that a few of them fill a page and the help needs more than one.\n\n"
  "## Eight\nThis paragraph is long enough to take several lines on the help screen, so that a few of them fill a page and the help needs more than one.";
static void help_long(void) { help_open_text(long_help, "Long"); }
uint32_t cal_bands_cov_state(void);
static const char *const cal_bands_fns[] = { "help", "move", "tick", "group", "page.down", "page.up", "start", "back", NULL };
static void bulk_begun(void) {               // bulk calibration begun on 20m and 40m
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, 0, false);
  cal_step_open_bulk((1u << 3) | (1u << 5));
}
static const char *const cal_bulk_fns[] = { "help", "measure", "skip", "back", "ok", NULL };
static const cov_screen_t registered[] = {
  { &screen_menu, menu_fns, cal_one },       // T064: the tiles (calibrated: every tile in reach)
  { &screen_about, about_fns, NULL },             // T074
  { &screen_calibrate, calibrate_fns, cal_one },   // T046: a calibration to CLEAR
  { &screen_cal_step, cal_step_fns, cal_begun },   // T046: the wizard begun on HF
  { &screen_cal_bands, cal_bands_fns, cal_one, cal_bands_cov_state },   // bulk calibration's bands
  { &screen_cal_step, cal_bulk_fns, bulk_begun },  // bulk calibration's steps
  { &screen_settings, settings_fns, NULL, settings_cov_state },   // T048, T050, T069
  { &screen_keypad, keypad_fns, keypad_from_readout, keypad_cov_state },   // T060, from the readout
  { &screen_check, check_fns, NULL, check_cov_state },   // T058
  { &screen_bands, bands_fns, NULL, NULL },               // T059
  { &screen_tune, tune_fns, NULL, tune_cov_state },       // T061
  { &screen_multi, multi_fns, cal_one, multi_cov_state }, // T062: an HF calibration to scan with
  { &screen_saved, saved_fns, three_saved, saved_cov_state },   // T063: three results on the card
  { &screen_datetime, datetime_fns, NULL, datetime_cov_state, typed_touch },   // T070
  { &screen_keypad, keypad_n_fns, keypad_for_brightness, keypad_cov_state },     // the number keypad
  { &screen_touchcal, touchcal_fns, NULL, touchcal_cov_state, touchcal_touch },   // T071
  { &screen_chart, chart_fns, cal_one, chart_cov_state },   // T078
  { &screen_chart_range, chart_range_fns, cal_one, chart_range_cov_state },   // the chart's range (as NanoVNA-D)
  { &screen_cable, cable_fns, cal_one, cable_cov_state },   // T087
  { &screen_modules, modules_fns, modules_two, modules_cov_state },   // T097
  { &screen_usbdrive, usbdrive_fns, NULL, NULL, usbdrive_touch },   // T099: DONE is the jog's only function (contracts/usb-drive.md)
  { &screen_module, module_dips_fns, dips_running, module_cov_state },   // T096: Dip Finder's list view
  { &screen_module, module_fns, test_running, module_cov_state },       // T096: every view (sim_testmod.c)
  { &screen_help, help_fns, help_long, help_cov_state },         // T073: a help text of several pages
};

void scenario_coverage(void) {
  printf("coverage\n");
  walk_self_test();
  placeholder_init();
  for (unsigned i = 0; i < sizeof registered / sizeof registered[0]; i++) {
    uint32_t missing[2];
    sim_fails += cover(&registered[i], false, missing);
  }
}
