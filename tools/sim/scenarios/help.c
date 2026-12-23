/* GrimoireVNA: simulator scenario, the help pages (T067, T073). GPL v3 or later. */
// FR-024, Story 3 scenario 2: every screen's help page opens from its title and all of it fits.
//   - every help page, in the full fonts and in the fallback fonts a unit uses without the font
//     file: at most 3 pages, nothing drawn in the rows above the key bar, the first page shot
//     (every page of one that has more);
//   - no help file on the card, no card, the card with the PC: a page that says so;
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
#include "helpfile.h"
#include "usbdrive.h"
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
extern const char long_help[];              // coverage.c: a help text of several pages

// Nothing drawn in the 6 rows above the key bar
static bool clear_above_keys(void) {
  int w = sim_frame_w(), bg = sim_frame[(SCR_KEYS_Y - 1) * w], ok = 1;
  for (int y = SCR_KEYS_Y - 6; y < SCR_KEYS_Y; y++)
    for (int x = 0; x < w; x++) ok &= sim_frame[y * w + x] == bg;
  return ok;
}

static const struct { const char *name, *id, *title; } pages[] = {
  { "menu", "menu", "Menu" }, { "check", "check", "Antenna Check" }, { "bands", "bands", "Bands" },
  { "keypad", "keypad", "Frequency" }, { "tune", "tune", "Tune" }, { "multi", "multi", "Multi-band Scan" },
  { "saved", "saved", "Saved Results" }, { "calibrate", "calibrate", "Calibrate" },
  { "cal_step", "cal_step", "Calibrate HF" }, { "settings", "settings", "Settings" }, { "about", "about", "About" },
  { "datetime", "datetime", "Date and time" }, { "touchcal", "touchcal", "Touch calibration" },
  { "chart", "chart", "SWR" }, { "cable", "cable", "Cable Check" }, { "usbdrive", "usbdrive", "USB drive" },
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

  // The pages are on the card: without the file, without a card, and with the card at the PC, help says so
  screen_reset(&screen_settings); settle();
  sim_help_missing = true;
  sim_tap(30, 12); settle();
  SIM_CHECK(screen_current() == &screen_help && sim_text_shown("HELP") && sim_text_contains("copy the GRIMOIRE") && help_pages() == 1, "a card without the help file: what to do");
  memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0);
  sim_shot("help_missing");
  sim_help_missing = false; sim_card = false;
  sim_tap(160, 455); settle(); sim_tap(30, 12); settle();
  SIM_CHECK(screen_current() == &screen_help && sim_text_contains("Put it in to read it"), "no card: put it in");
  sim_card = true;
  sim_tap(160, 455); settle();
  SIM_CHECK(screen_current() == &screen_settings, "BACK from help");
  screen_open(&screen_usbdrive); settle(); sim_tap(40, 12); settle();
  SIM_CHECK(screen_current() == &screen_help && usbdrive_on && sim_text_contains("and the PC") && sim_drive_card_use == 0, "in USB drive mode: the card is the PC's, and is left alone");
  sim_tap(160, 455); settle(); sim_push(); settle();
  SIM_CHECK(screen_current() == &screen_settings && !usbdrive_on, "BACK, then DONE");

  // Every screen's page is in the file
  static const screen_t *const all[] = { &screen_menu, &screen_check, &screen_saved, &screen_multi, &screen_tune, &screen_bands, &screen_keypad,
    &screen_cable, &screen_chart, &screen_chart_range, &screen_touchcal, &screen_datetime, &screen_about, &screen_calibrate, &screen_cal_step,
    &screen_cal_bands, &screen_modules, &screen_module, &screen_usbdrive, &screen_settings };
  for (unsigned k = 0; k < sizeof all / sizeof all[0]; k++) {
    char b[HELPFILE_MAX];
    int n = all[k]->help ? helpfile_load(all[k]->help, b, sizeof b) : 0;
    SIM_CHECK(n > 40 && n < (int)sizeof b - 1, "%s: its help page \"%s\" is in the file (%d)", all[k]->name, all[k]->help ? all[k]->help : "-", n);
  }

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
