/* GrimoireVNA: the screens (T047 on). GPL v3 or later. */
// Every screen the firmware has, as the registry knows them (ui/screens/registry.h), and what
// the screens share. The simulator's coverage walk lists each one with its functions
// (tools/sim/scenarios/coverage.c).
#ifndef SCREENS_H
#define SCREENS_H

#include <stdbool.h>
#include <stdint.h>
#include "measure.h"
#include "results.h"
#include "registry.h"
#include "screen.h"

extern const screen_t screen_menu;           // menu.c: the main menu (minimal for M0, T047)
extern const screen_t screen_check;          // check.c: Antenna Check (T058)
extern const screen_t screen_tiles;          // menu_tiles.c: the tile menu (T130 mock-up; the main menu with T064)
int tiles_bottom(void);                      // menu_tiles.c: where its last tile ends (the mock-up's question: does it scroll)
extern const screen_t screen_saved;          // saved.c: Saved Results (T063)
// saved.c: Saved Results after Antenna Check's SAVE, saying what it did (RESULTS_*, and the new number)
void saved_open(int result, uint32_t seq);
// check.c: Antenna Check on a saved result's band, its curve under the live one (COMPARE)
void check_compare(const result_t *r);
extern const screen_t screen_multi;          // multi.c: Multi-band Scan (T062)
extern const screen_t screen_tune;           // tune.c: Tune Mode (T061)
freq_t check_tune_start(void);               // check.c: where Tune Mode starts
void check_forget(void);                     // check.c: no sweep seen yet (the simulator's fresh unit)
extern const screen_t screen_bands;          // band_list.c: groups, bands, the custom range (T059)
extern const screen_t screen_readout;        // m0_readout.c: SWR, R and X at one frequency (M0 only)
// keypad.c: the frequency keypad (T060). keypad_open() shows it with a title and a note (text ids)
// and the frequency now; a frequency typed goes to done() after the screen below is current again
typedef void (*keypad_done_t)(freq_t f);
extern const screen_t screen_keypad;
void keypad_open(uint8_t title, freq_t now, uint8_t note, keypad_done_t done);
// The typed text s as Hz in units of unit Hz; false when it holds no digit or is out of range
bool keypad_value(const char *s, uint32_t unit, freq_t *out);
// The rows of the list the current screen draws: one array for every list screen, since only the
// current one builds its rows (each time it draws or hit-tests), never two at once
#define SCREENS_ROWS 20
extern scr_row_t screens_rows[SCREENS_ROWS];
void readout_forget(void);                    // m0_readout.c: back to the first frequency (the simulator's fresh unit)
extern const screen_t screen_placeholder;    // ../placeholder.c: About for now (version, sweep, calibration)
extern const screen_t screen_calibrate;      // calibrate.c: the ranges, their calibrations, CLEAR and START (T046)
extern const screen_t screen_cal_step;       // calibrate.c: the wizard's steps and its end (T046)
extern const screen_t screen_settings;       // settings_screen.c: the clock chip, update mode (T048, T050)

// The battery for the status bar, rounded so its last digit does not redraw the screen (mV, or <= 0)
int screens_vbat(void);
// gfx_render()'s flush to the LCD: the band is spi_buffer, which lcd_bulk sends
void screens_flush(int y, int h, const uint16_t *buf);
#include "gfx.h"
// Text wrapped at spaces into width w from (x, y); returns the height it took
int screens_wrap(int x, int y, int w, const font_t *f, gfx_color_t c, const char *s);
// "1.5 – 31 MHz" for a range in Hz (in the frame's text pool)
const char *screens_range(uint32_t lo, uint32_t hi);
// "2026-12-19 20:40" from a FAT date and time, or "" when unknown
const char *screens_fattime(uint32_t t);

#endif
