/* GrimoireVNA: simulator scenario, the help pages (T067, T073). GPL v3 or later. */
// FR-024, Story 3 scenario 2: every screen's help page opens from its title and all of it fits.
//   - every help page, in the full fonts and in the fallback fonts a unit uses without the font
//     file: at most 3 pages, nothing drawn in the rows above the key bar, the first page shot
//     (every page of one that has more);
//   - part C (where the pages are) missing: a page that says so, never the page's own text;
//   - a tap on Antenna Check's title opens its help with that title; BACK shows the screen as it
//     was (the jog's frame still on the key bar), without its enter();
//   - the jog: on Antenna Check's key bar, the help mark is the walk's last place; a push there
//     opens help; turning moves the pages, a tap on the text the next page.
// The look check (sim_gfx.c) covers the contrast of every page drawn here.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "text.h"
#include "placeholder.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

static font_t full[F_COUNT];
static void fonts_full(bool on) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(on ? full : NULL, F_COUNT);
}
static void settle(void) { sim_loop(0); sim_loop(0); }
uint32_t check_cov_state(void);
extern bool sim_partc_missing;              // sim_modules.c
extern const char long_help[];              // coverage.c: a help text of several pages

// Nothing drawn in the 6 rows above the key bar
static bool clear_above_keys(void) {
  int w = sim_frame_w(), bg = sim_frame[(SCR_KEYS_Y - 1) * w], ok = 1;
  for (int y = SCR_KEYS_Y - 6; y < SCR_KEYS_Y; y++)
    for (int x = 0; x < w; x++) ok &= sim_frame[y * w + x] == bg;
  return ok;
}

static const struct { const char *name; uint16_t id; const char *title; } pages[] = {
  { "menu", T_HELP_MENU, "Menu" }, { "check", T_HELP_CHECK, "Antenna Check" }, { "bands", T_HELP_BANDS, "Bands" },
  { "keypad", T_HELP_KEYPAD, "Frequency" }, { "tune", T_HELP_TUNE, "Tune" }, { "multi", T_HELP_MULTI, "Multi-band Scan" },
  { "saved", T_HELP_SAVED, "Saved Results" }, { "calibrate", T_HELP_CALIBRATE, "Calibrate" },
  { "cal_step", T_HELP_CAL_STEP, "Calibrate HF" }, { "settings", T_HELP_SETTINGS, "Settings" }, { "about", T_HELP_ABOUT, "About" },
  { "datetime", T_HELP_DATETIME, "Date and time" }, { "touchcal", T_HELP_TOUCHCAL, "Touch calibration" },
  { "chart", T_HELP_CHART, "SWR" }, { "cable", T_HELP_CABLE, "Cable Check" }, { "usbdrive", T_HELP_USBDRIVE, "USB drive" },
};

static void every_page(bool unit) {
  for (unsigned i = 0; i < sizeof pages / sizeof pages[0]; i++) {
    screen_reset(&screen_menu);
    help_open(pages[i].id, pages[i].title);
    int n = help_pages();
    printf("  help %-10s %d page(s)%s\n", pages[i].name, n, unit ? ", fallback fonts" : "");
    SIM_CHECK(n >= 1 && n <= 3, "help %s%s: %d pages (at most 3)", pages[i].name, unit ? " (fallback fonts)" : "", n);
    for (int p = 0; p < n; p++) {
      char name[40];
      memset(sim_frame, 0, sizeof sim_frame);
      screen_draw(REDRAW_CLRSCR);
      SIM_CHECK(clear_above_keys(), "help %s page %d%s: the text ends above the key bar", pages[i].name, p + 1, unit ? " (fallback fonts)" : "");
      if (!unit) {
        if (n > 1) snprintf(name, sizeof name, "help_%s_%d", pages[i].name, p + 1);
        else snprintf(name, sizeof name, "help_%s", pages[i].name);
        sim_shot(name);
      }
      sim_turn(+1);
    }
  }
}

void scenario_help(void) {
  printf("help\n");
  sim_world_reset();
  placeholder_init();
  fonts_full(true);
  every_page(false);
  fonts_full(false);
  every_page(true);
  fonts_full(true);

  // Part C missing or another build's: the help pages are not read, the page says what to do
  sim_partc_missing = true;
  screen_reset(&screen_settings); settle();
  sim_tap(30, 12); settle();
  SIM_CHECK(screen_current() == &screen_help && sim_text_shown("HELP") && sim_text_contains("The help pages are missing"),
            "part C missing: help says so");
  SIM_CHECK(help_pages() == 1, "part C missing: one page");
  memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0);
  sim_shot("help_missing");
  sim_tap(160, 455); settle();
  SIM_CHECK(screen_current() == &screen_settings, "part C missing: BACK from help");
  sim_partc_missing = false;

  // Paging, on a text longer than any page today (a translation may be): the jog turns pages,
  // a tap on the text shows the next one, after the last the first
  screen_reset(&screen_menu);
  help_open_text(long_help, "Long");
  int n = help_pages();
  SIM_CHECK(n >= 2, "a long help text takes more than one page (%d)", n);
  for (int p = 0; p < n; p++) {
    char name[24];
    memset(sim_frame, 0, sizeof sim_frame); screen_draw(REDRAW_CLRSCR);
    SIM_CHECK(clear_above_keys(), "long help page %d: the text ends above the key bar", p + 1);
    snprintf(name, sizeof name, "help_long_%d", p + 1);
    sim_shot(name);
    SIM_CHECK(help_cov_state() == (uint32_t)p, "the jog turns to page %d", p + 1);
    sim_turn(+1); settle();
  }
  SIM_CHECK(help_cov_state() == (uint32_t)(n - 1), "turning past the last page stays on it");
  sim_tap(160, 200); settle();
  SIM_CHECK(help_cov_state() == 0, "a tap on the text after the last page: the first");

  // A tap on the title: help with that title; BACK: the screen as it was
  sim_world_reset();
  screen_reset(&screen_check); settle();
  for (int i = 0; i < 12 && !(check_cov_state() >> 12 & 1); i++) { sim_push(); settle(); }   // the MODEs, then KEYS
  SIM_CHECK(check_cov_state() >> 12 & 1, "the pushes reach KEYS");
  sim_turn(+1); settle();                                                 // from the main key on to the help mark
  memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0);
  sim_shot("help_mark_jog");
  sim_push(); settle();
  SIM_CHECK(screen_current() == &screen_help && sim_text_shown("Antenna Check") && sim_text_shown("HELP"),
            "the jog's push on the help mark: Antenna Check's help");
  sim_back(); settle();
  SIM_CHECK(screen_current() == &screen_check, "BACK from help: Antenna Check");
  sim_turn(+1); sim_push(); settle();                                     // still on the key bar: the help mark to MENU, pushed
  SIM_CHECK(screen_current() == &screen_check && screen_depth() == 1, "after help the jog is still on the key bar (MENU at the bottom does nothing)");

  screen_reset(&screen_settings); settle();
  sim_tap(30, 12); settle();
  SIM_CHECK(screen_current() == &screen_help && sim_text_shown("Settings"), "a tap on Settings' title: its help, titled Settings");
  memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0);
  sim_shot("help_settings_tap");
  sim_tap(160, 200); settle();
  SIM_CHECK(screen_current() == &screen_help, "a tap on the text keeps the help open");
  sim_tap(160, 455); settle();
  SIM_CHECK(screen_current() == &screen_settings, "BACK: Settings again");
  sim_world_reset();
}
