/* GrimoireVNA: simulator scenario, USB drive (T093, T099). GPL v3 or later. */
// FR-053, contracts/usb-drive.md, with the real input drivers on the modelled hardware and the
// scenario as the PC (sim_usbdrive.c):
//   - from the menu's tile: waiting, connected (with what the PC read and wrote), write protected,
//     ejected; every note fits above the key bar;
//   - the push that opened it is not DONE, nor is a turn or a tap beside the key; DONE by the jog
//     right after opening, and by touch after a touch elsewhere (the 2026-12-19 bug: the touch
//     interrupt left disarmed), and by a long push;
//   - from the Modules list's last row, and back on it: the list read again, the row says so;
//   - the help page open over it: the drive stays on;
//   - no card: said so, USB stays the serial port;
//   - the firmware does not touch the card while the PC has it.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "text.h"
#include "placeholder.h"
#include "modrun.h"
#include "usbdrive.h"
#include "hw_quirks.h"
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
static void settle(void) { sim_loop(0); sim_loop(0); }
static bool clear_above_keys(void) {
  int w = sim_frame_w(), bg = sim_frame[(SCR_KEYS_Y - 1) * w], ok = 1;
  for (int y = SCR_KEYS_Y - 6; y < SCR_KEYS_Y; y++)
    for (int x = 0; x < w; x++) ok &= sim_frame[y * w + x] == bg;
  return ok;
}
static void shot(const char *name) {
  memset(sim_frame, 0, sizeof sim_frame);
  screen_current()->draw(true, 0);
  SIM_CHECK(clear_above_keys(), "%s: nothing runs into the key bar", name);
  sim_shot(name);
}
static void world(void) {
  sim_world_reset(); fonts_full();
  screen_reset(&screen_menu); settle();
}
#define TILE_X 266                            // the menu's USB drive tile
#define TILE_Y (32 + 4 * 65 + 3 * 18 + 30)
static bool on(void) { return screen_current() == &screen_usbdrive && usbdrive_on; }

void scenario_usbdrive(void) {
  printf("usbdrive\n");
  placeholder_init();

  // From the menu by touch: the states
  world();
  sim_tap(TILE_X, TILE_Y); settle();
  SIM_CHECK(on() && sim_drive_starts == 1, "a tap on the menu's USB drive tile: the drive");
  SIM_CHECK(sim_text_shown("waiting") && sim_text_shown("29.7 GB") && sim_text_contains("Connect the unit"), "waiting for the PC, the card's size");
  shot("usbdrive_waiting");
  sim_pc(USBDRIVE_CONNECTED, false, 812, 0); sim_advance(600); settle();
  SIM_CHECK(sim_text_shown("connected") && sim_text_shown("812 KB") && sim_text_contains("eject it on the PC"), "connected: what the PC read, and how to finish");
  sim_pc(USBDRIVE_CONNECTED, false, 20480, 9999); sim_advance(600); settle();
  SIM_CHECK(sim_text_shown("20 MB") && sim_text_shown("9999 KB"), "the counts follow, in MB from 10,000 KB");
  shot("usbdrive_connected");
  sim_pc(USBDRIVE_CONNECTED, true, 20480, 0); settle(); shot("usbdrive_wp");
  SIM_CHECK(sim_text_contains("protected"), "a write-protected card: said so");
  sim_pc(USBDRIVE_EJECTED, false, 20480, 9999); settle();
  SIM_CHECK(sim_text_shown("ejected") && sim_text_contains("Press DONE"), "ejected on the PC");
  shot("usbdrive_ejected");

  // Not DONE: a turn, a tap beside the key. DONE by touch after them
  sim_turn(+1); sim_turn(-1); settle();
  SIM_CHECK(on(), "turning the jog does nothing");
  sim_tap(160, 300); settle();
  SIM_CHECK(on() && hwq_watchdog_armed(), "a tap beside the key does nothing, and the next touch will be seen");
  sim_tap(160, 455); settle();
  SIM_CHECK(screen_current() == &screen_menu && !usbdrive_on && sim_drive_stops == 1, "a tap on DONE: the serial port again, the menu");

  // By the jog: the push that opened it is not DONE, the next one is; a long push too
  SIM_CHECK(!sim_text_shown("DONE"), "the menu is drawn again");
  sim_push(); settle();
  SIM_CHECK(on() && sim_drive_starts == 2, "the jog's push on the tile: the drive, not DONE at once");
  sim_push(); settle();
  SIM_CHECK(screen_current() == &screen_menu && !usbdrive_on, "the next push is DONE");
  sim_push(); settle(); sim_back(); settle();
  SIM_CHECK(screen_current() == &screen_menu && !usbdrive_on && sim_drive_stops == 3, "a long push is DONE");

  // Its help over it: the drive stays on
  sim_push(); settle(); sim_tap(40, 12); settle();
  SIM_CHECK(screen_current() == &screen_help && usbdrive_on, "help over it: the drive stays on");
  SIM_CHECK(sim_text_contains("and the PC"), "help there says the PC has the card");
  shot("help_usbdrive_on");
  sim_tap(160, 455); settle();
  SIM_CHECK(on() && sim_drive_starts == 4, "BACK from help: the same drive, not started again");
  SIM_CHECK(sim_drive_card_use == 0, "the firmware left the card alone (%d uses)", sim_drive_card_use);

  // From the Modules list's last row, and back
  world();
  screen_open(&screen_modules); settle();
  int rows = modrun_rows();
  for (int i = 0; i <= rows; i++) { sim_turn(+1); settle(); }
  SIM_CHECK(sim_text_shown("USB drive") && sim_text_shown("Copy files from a PC") && sim_text_contains("as a drive on a PC"), "Modules: the last row is USB drive");
  shot("modules_usb_row");
  sim_push(); settle();
  SIM_CHECK(on(), "a push on it: the drive");
  static const uint8_t junk[200] = { 1 };
  sim_mod_add("NEW.GVM", junk, sizeof junk);     // what the PC copied
  sim_push(); settle();
  SIM_CHECK(screen_current() == &screen_modules && modrun_rows() == rows + 1 && sim_text_shown("USB drive") && sim_text_contains("serial port again"),
            "DONE: the list read again (the new file in it), still on the USB drive row, which says so");
  sim_turn(-1); sim_turn(-1); settle();      // past Cable Check
  SIM_CHECK(sim_text_shown("NEW.GVM") && !sim_text_contains("serial port again"), "a row up: the copied file");
  SIM_CHECK(sim_drive_card_use == 0, "from Modules too, the firmware left the card alone (%d uses)", sim_drive_card_use);

  // No card
  world();
  sim_card = false;
  sim_tap(TILE_X, TILE_Y); settle();
  SIM_CHECK(screen_current() == &screen_usbdrive && !usbdrive_on && sim_text_contains("No SD card"), "no card: said so, USB stays the serial port");
  shot("usbdrive_nocard");
  sim_push(); settle();
  SIM_CHECK(screen_current() == &screen_menu && sim_drive_starts == 0 && sim_drive_stops == 0, "DONE: the menu, USB never switched");
  sim_world_reset();
}
