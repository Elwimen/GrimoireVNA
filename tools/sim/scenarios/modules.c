/* GrimoireVNA: simulator scenario, modules (T093). GPL v3 or later. */
// FR-050..FR-055, contracts/module-api.md, on the simulator's card (sim_modules.c) and the built-in
// modules built for the PC (Dip Finder, and sim_testmod.c):
//   - nothing runs before OPEN; the list: name, what it does, version, built in or card;
//   - a file that is not a module is refused on its row, with the reason;
//   - no card: the built-in modules are still listed and run;
//   - a damaged newer card copy: the built-in one runs, and the note says why the card's was refused;
//   - a newer card copy that passes: it is the row ("CARD"); one that does not start is refused,
//     and the built-in one is usable again;
//   - Dip Finder finds the dip on 20 m; BACK stops it;
//   - the views: list (select opens the keypad), big number, chart with the marker.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "text.h"
#include "calsel.h"
#include "settings.h"
#include "placeholder.h"
#include "modrun.h"
#include "chip.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

static font_t full[F_COUNT];
static void fonts_full(void) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
}
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void settle(void) { sim_loop(0); sim_loop(0); }
static void key_tap(int x) { sim_tap(x, 455); settle(); }
#define BACK_X 60
#define MAIN_X 250                           // OPEN, and a module's action key
static void row_tap(int r) { sim_tap(160, SCR_STATUS_H + 5 + 50 * r + 25); settle(); }

// A module file as gvm_pack.py makes one: id, version, CRC (bad_crc: one byte changed after)
static uint8_t gvm[2][600];
static const uint8_t *make_gvm(int k, const char *id, int version, bool bad_crc) {
  uint8_t *f = gvm[k];
  memset(f, 0, sizeof gvm[k]);
  gv_hdr_t h;
  memset(&h, 0, sizeof h);
  h.magic = GV_MOD_MAGIC; h.api = GV_MOD_API; h.hdr_size = sizeof h; h.base = GV_MOD_BASE;
  h.load_size = sizeof gvm[k]; h.mem_size = sizeof gvm[k] + 200; h.init = (GV_MOD_BASE + 96 + 8) | 1u;
  strcpy(h.name, "Dip Finder"); strcpy(h.info, "A newer Dip Finder"); memcpy(h.id, id, 4); h.version = (uint16_t)version;
  memcpy(f, &h, sizeof h);
  for (unsigned i = sizeof h; i < sizeof gvm[k]; i++) f[i] = (uint8_t)(i * 13);
  ((gv_hdr_t *)f)->crc32 = gv_crc_piece(0, 0, f, sizeof gvm[k]);
  if (bad_crc) f[300] ^= 1;
  return f;
}
static const uint8_t not_module[200] = { 'P', 'K', 3, 4 };

void sim_module_row(const char *name) {
  for (int i = 0; i < 24 && modules_cov_first(); i++) { sim_turn(-1); settle(); }
  for (int i = 0; i < 8; i++) { sim_turn(-1); settle(); }
  for (int i = 0; i < 24 && strcmp(modules_cov_name(), name); i++) { sim_turn(+1); settle(); }
  SIM_CHECK(!strcmp(modules_cov_name(), name), "the list has %s (at %s)", name, modules_cov_name());
}
static const modrun_mod_t *by_id(const char *id) {
  for (int i = 0; i < modrun_rows(); i++) if (!memcmp(modrun_row(i)->e.id, id, 4)) return modrun_row(i);
  return NULL;
}
static void open_list(void) {
  screen_reset(&screen_menu);
  screen_open(&screen_modules); settle();
}

void scenario_modules(void) {
  printf("modules\n");
  sim_world_reset();
  memcpy(settings.tools, "CABLCOAXLOSSFILTCHOK\0\0\0", 24);
  placeholder_init();
  fonts_full();
  sim_add_cal("CAL00001.GVC", 1000000, 60000000, CAL_KIND_HF, config._band_mode, false);
  settings.last_band = 5;                    // 20 m in Antenna Check
  settings.range_lo = 13000000; settings.range_hi = 15000000;

  memcpy(settings.tools, "CABLCOAXLOSSFILTCHOK\0\0\0", 24);   // Dip Finder without a tick beside its version
  // The list: the built-in modules, and a file that is not a module refused on its row
  SIM_CHECK(modrun_current() == NULL, "nothing runs at power-on (FR-052)");
  sim_mod_add("NOPE.GVM", not_module, sizeof not_module);
  open_list();
  SIM_CHECK(screen_current() == &screen_modules && modrun_rows() == 7, "seven rows: six built in, one file on the card");
  SIM_CHECK(sim_text_shown("Dip Finder") && sim_text_shown("Every dip in the range") && sim_text_shown("BUILT IN") && sim_text_shown("v2"),
            "a row: name, what it does, version, built in");
  SIM_CHECK(sim_text_contains("Only load modules you trust"), "the note: only load modules you trust");
  SIM_CHECK(modrun_current() == NULL, "listing runs nothing");
  shot("modules_list");
  // By name, Cable Check among the modules, USB drive last (owner, 2026-12-26)
  {
    static const char *const want[] = { "Cable Check", "Choke Check", "Coax Test", "Dip Finder", "Filter Check", "Loss/Gain", "NOPE.GVM", "Test module", "USB drive" };
    for (int i = 0; i < 9; i++) { SIM_CHECK(!strcmp(modules_cov_name(), want[i]), "row %d: %s (%s)", i, want[i], modules_cov_name()); sim_turn(+1); settle(); }
  }
  // A tap never moves the list: the first and the last row shown stay under the finger, the second tap opens
  open_list();
  for (int r = 5; r >= 0; r -= 5) {
    static const char *const at[] = { "Cable Check", "", "", "", "", "Loss/Gain" };
    row_tap(r);
    SIM_CHECK(!strcmp(modules_cov_name(), at[r]) && modules_cov_first() == 0, "a tap on row %d: %s, the list where it was", r, at[r]);
  }
  row_tap(5); row_tap(5);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Loss/Gain"), "a second tap in the same place opens the same one");
  key_tap(BACK_X);
  SIM_CHECK(screen_current() == &screen_modules && !strcmp(modules_cov_name(), "Loss/Gain") && modules_cov_first() == 0, "back: the same row, the list where it was");
  // Up and down scroll it, and stop at the ends
  key_tap(125);
  SIM_CHECK(modules_cov_first() == 3 && sim_text_shown("USB drive"), "down: to the end (%d)", modules_cov_first());
  shot("modules_scrolled");
  key_tap(125);
  SIM_CHECK(modules_cov_first() == 3, "at the end: no further");
  row_tap(3);
  SIM_CHECK(!strcmp(modules_cov_name(), "NOPE.GVM") && modules_cov_first() == 3, "a tap there: that row");
  key_tap(85);
  SIM_CHECK(modules_cov_first() == 0, "up: the top again");
  sim_module_row("NOPE.GVM");
  SIM_CHECK(sim_text_shown("NOPE.GVM") && sim_text_shown("Not a GrimoireVNA module.") && sim_text_shown("REFUSED"),
            "a file that is not a module: refused on its row, with the reason");
  key_tap(MAIN_X);
  SIM_CHECK(screen_current() == &screen_modules && modrun_current() == NULL, "OPEN on the refused row does nothing");

  // No card: the built-in modules still listed
  sim_world_reset(); fonts_full();
  memcpy(settings.tools, "CABLCOAXLOSSFILTCHOK\0\0\0", 24);
  sim_card = false;
  open_list();
  SIM_CHECK(modrun_rows() == 6 && sim_text_shown("Dip Finder") && sim_text_contains("No SD card"), "no card: the built-in modules listed, the note says so");
  shot("modules_nocard");
  sim_module_row("Dip Finder");
  key_tap(MAIN_X);
  SIM_CHECK(screen_current() == &screen_module && modrun_current() != NULL, "no card: a built-in module opens");

  // A newer card copy, damaged: the built-in one is the row, the note says why the card's was refused
  sim_world_reset(); fonts_full();
  memcpy(settings.tools, "CABLCOAXLOSSFILTCHOK\0\0\0", 24);
  sim_mod_add("DIPS2.GVM", make_gvm(0, "DIPS", 3, true), sizeof gvm[0]);
  open_list();
  sim_module_row("Dip Finder");
  SIM_CHECK(modrun_rows() == 6 && sim_text_shown("BUILT IN") && sim_text_contains("copy was refused") && sim_text_contains("(CRC)"),
            "a damaged newer card copy: the built-in row, and why the card's was refused");
  shot("modules_card_refused");

  // A big card module (over 6 KB): only on a unit whose RAM above 32 KB works
  extern chip_ram_t sim_high_ram;
  sim_world_reset(); fonts_full();
  memcpy(settings.tools, "CABLCOAXLOSSFILTCHOK\0\0\0", 24);
  make_gvm(0, "BIGM", 1, false); strcpy(((gv_hdr_t *)gvm[0])->name, "Big one"); ((gv_hdr_t *)gvm[0])->mem_size = 7000; ((gv_hdr_t *)gvm[0])->crc32 = gv_crc_piece(0, 0, gvm[0], sizeof gvm[0]);
  sim_mod_add("BIGM.GVM", gvm[0], sizeof gvm[0]);
  int bcard; modrun_scan(&bcard);
  SIM_CHECK(by_id("BIGM") && by_id("BIGM")->e.status == GV_OK, "7,000 bytes of RAM, 40 KB there: may run");
  sim_high_ram = CHIP_RAM_NONE;
  open_list();
  sim_module_row("Big one");
  SIM_CHECK(by_id("BIGM")->e.status == GV_ERR_RAM && sim_text_contains("more memory than this unit has"), "32 KB only: refused on its row, with the reason");
  shot("modules_big_refused");
  sim_high_ram = CHIP_RAM_OK;

  // A newer card copy that passes: it is the row; it cannot start here, so it is refused and the built-in one runs
  sim_world_reset(); fonts_full();
  memcpy(settings.tools, "CABLCOAXLOSSFILTCHOK\0\0\0", 24);
  sim_mod_add("DIPS2.GVM", make_gvm(1, "DIPS", 3, false), sizeof gvm[1]);
  open_list();
  sim_module_row("Dip Finder");
  SIM_CHECK(sim_text_shown("CARD") && sim_text_shown("v3") && sim_text_contains("A newer copy on the card"), "a newer card copy: its row, from the card");
  key_tap(MAIN_X);
  SIM_CHECK(screen_current() == &screen_modules && sim_text_contains("copy was refused") && sim_text_contains("not start.") && sim_text_shown("v2"),
            "the card copy did not start: refused, the built-in one on the row again");
  key_tap(MAIN_X);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Dip Finder"), "the built-in one opens");

  // Dip Finder on 20 m: SCAN finds the dip; BACK stops it
  settings.last_band = 5; settings.range_lo = 13000000; settings.range_hi = 15000000;
  sim_add_cal("CAL00001.GVC", 1000000, 60000000, CAL_KIND_HF, config._band_mode, false);
  settle();
  SIM_CHECK(sim_text_contains("Press SCAN") && sim_text_contains("13.000 to"), "before SCAN: what it will do, on the tools' range");
  key_tap(MAIN_X);
  SIM_CHECK(sim_text_contains("14.0"), "SCAN: the dip near 14.07 MHz");
  shot("module_dips");
  key_tap(BACK_X);
  SIM_CHECK(screen_current() == &screen_modules && modrun_current() == NULL && modrun_rows() == 6, "BACK: the module stopped, the list again");

  // The same antenna's dip in the full range: 1 part in 60,000 of it is under SWR 2
  settings.range_lo = settings.range_hi = 0;
  sim_module_row("Dip Finder"); key_tap(MAIN_X); key_tap(MAIN_X);
  SIM_CHECK(sim_text_contains("No calibration covers this range"), "the full range without its calibration: says so");
  sim_add_cal("FULL.GVC", 100000, 900000000, CAL_KIND_FULL, config._band_mode, false);
  key_tap(MAIN_X);
  shot("module_dips_full");
  SIM_CHECK(sim_text_contains("14.") && !sim_text_contains("No dip"), "with it: the dip at 14 MHz found in 0.1-900 MHz");
  key_tap(BACK_X);

  // The views of the test module: list, select opens the keypad, big number, chart and its marker
  sim_module_row("Test module"); key_tap(MAIN_X);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Test module") && sim_text_shown("220"), "the test module's list view");
  shot("module_list_view");
  row_tap(1); row_tap(1);
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_shown("Value"), "a push on a row: the keypad, with the module's prompt");
  sim_back(); settle();
  SIM_CHECK(screen_current() == &screen_module && modrun_current() != NULL, "BACK from the keypad: the module still runs");
  key_tap(MAIN_X);
  SIM_CHECK(sim_text_shown("47.3") && sim_text_shown("\xCE\xA9"), "the big view: the value and its unit");
  shot("module_big");
  key_tap(MAIN_X);
  SIM_CHECK(sim_text_shown("SWR") && sim_text_shown("14.000") && sim_text_shown("14.350") && sim_text_contains("14.175 1.00"),
            "the chart view: the scale, the range, the marker in the middle");
  sim_turn(1); settle(); sim_turn(1); settle();
  SIM_CHECK(sim_text_contains("14.189"), "the jog moves the marker");
  sim_advance(1100); settle();
  SIM_CHECK(!sim_text_shown("BACK") && sim_text_contains("14.189"), "the chart's keys hide after a second (Settings: Both), its reading stays");
  shot("module_chart");
  key_tap(BACK_X);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("BACK"), "a tap brings them back, and does nothing else");
  key_tap(BACK_X);
  SIM_CHECK(screen_current() == &screen_modules && modrun_current() == NULL, "BACK: stopped");
}
