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

extern const screen_t screen_menu;           // menu.c: the main menu, tiles (FR-026, T064)
int menu_bottom(void);                       // menu.c: where its last tile ends (it does not scroll)
extern const screen_t screen_check;          // check.c: Antenna Check (T058)
extern const screen_t screen_saved;          // saved.c: Saved Results (T063)
// saved.c: Saved Results after Antenna Check's SAVE, saying what it did (RESULTS_*, and the new number)
void saved_open(int result, uint32_t seq);
// check.c: Antenna Check on a saved result's band, its curve under the live one (COMPARE)
void check_compare(const result_t *r);
extern const screen_t screen_multi;          // multi.c: Multi-band Scan (T062)
extern const screen_t screen_tune;           // tune.c: Tune Mode (T061)
freq_t check_tune_start(void);               // check.c: where Tune Mode starts
// The saved curve Saved Results' COMPARE put under Antenna Check's, for the chart too (T081): its
// points (SWR x 100, 65535 beyond), what they span and when it was saved; NULL when none is shown
const uint16_t *check_compare_curve(int *n, uint32_t *lo, uint32_t *hi, uint32_t *saved_at);
void check_forget(void);                     // check.c: no sweep seen yet (the simulator's fresh unit)
extern const screen_t screen_bands;          // band_list.c: groups, bands, the custom range (T059)
// keypad.c: the frequency keypad (T060). keypad_open() shows it with a title and a note (text ids)
// and the frequency now; a frequency typed goes to done() after the screen below is current again
typedef void (*keypad_done_t)(freq_t f);
extern const screen_t screen_keypad;
void keypad_open(uint16_t title, freq_t now, uint16_t note, keypad_done_t done);
// The same keypad for a whole number from lo to hi (Settings, date and time; owner, 2026-12-21):
// digits, delete and ENTER; unit (e.g. "%", or "") shown beside it; done() gets it as above
typedef void (*keypad_number_t)(uint32_t v);
void keypad_number(uint16_t title, uint32_t now, uint32_t lo, uint32_t hi, const char *unit, keypad_number_t done);
// The same with a title of its own (a module's prompt, copied: up to 23 bytes)
void keypad_number_text(const char *title, uint32_t now, uint32_t lo, uint32_t hi, const char *unit, keypad_number_t done);
// And the frequency keypad, with its MHz, kHz and Hz keys, for lo to hi Hz
void keypad_freq_text(const char *title, uint32_t now, uint32_t lo, uint32_t hi, keypad_done_t done);
// textpad.c: capitals, digits and / ? . - and the space, up to max (TEXTPAD_MAX) of them; done gets the text
#define TEXTPAD_MAX 36
typedef void (*textpad_done_t)(const char *s);
extern const screen_t screen_textpad;
void textpad_open(const char *title, const char *now, int max, textpad_done_t done);
// The typed text s as Hz in units of unit Hz; false when it holds no digit or is out of range
bool keypad_value(const char *s, uint32_t unit, freq_t *out);
// The status bar's calibration state: NO CAL, ROUGH or CAL for measure_cal_t 0, 1, 2 (FR-004)
const char *screens_cal_text(int cal);
// The rows of the list the current screen draws: one array for every list screen, since only the
// current one builds its rows (each time it draws or hit-tests), never two at once
#define SCREENS_ROWS 26
extern scr_row_t screens_rows[SCREENS_ROWS];
// The key bar of the current screen: one for every screen, as the rows. Each screen's keys() fills
// it in whenever it draws or hit-tests, and nothing keeps it for later
extern scr_keys_t screens_keys;
// A trace's values on their way to a chart, for the screen drawing (Antenna Check, Chart): one
// buffer for all, as the rows (scr_chart_trace copies the points into the display list)
#define SCREENS_TRACE 101
extern float screens_trace[SCREENS_TRACE];
extern const screen_t screen_help;           // help.c: a screen's help page, opened by a tap on its title (T073)
void help_open(const char *page, const char *title);   // help page `page` over the current screen
void help_open_text(const char *body, const char *title);   // ... a help text not in the table (kept by the caller)
uint32_t help_cov_state(void);
int help_pages(void);
void screens_help(void);                    // the jog on the help mark, pushed: the current screen's help
void lcd_setBrightness(uint16_t percent);   // ui.c: the backlight, 0..100 %, at once
extern const screen_t screen_cable;          // cable.c: Cable Check (T087)
extern const screen_t screen_chart;          // chart.c: SWR, return loss, R and X, markers (T078)
extern const screen_t screen_chart_range;    // chart.c: the chart's start, stop, center, span (as NanoVNA-D)
// The range the measuring tools share (Charts, Loss/Gain, Filter Check, Dip Finder): set in one, used by
// all, kept in the settings; 100 kHz to 900 MHz until it is set (owner, 2026-12-23)
#define TOOL_RANGE_LO 100000u
#define TOOL_RANGE_HI 900000000u
void tool_range(freq_t *lo, freq_t *hi);
void tool_range_open(void);                  // chart.c: the list that sets it, from a module (its range rows only)
extern const screen_t screen_touchcal;       // touchcal.c: touch calibration and test (T071)
extern const screen_t screen_datetime;       // datetime.c: the clock, setting it (T070)
extern const screen_t screen_about;          // about.c: version, hardware, clock chip, credits (T074)
extern const screen_t screen_calibrate;      // calibrate.c: the ranges, their calibrations, CLEAR and START (T046)
extern const screen_t screen_cal_step;       // calibrate.c: the wizard's steps and its end (T046)
extern const screen_t screen_cal_bands;      // calbands.c: bulk calibration's bands, ticked (owner, 2026-12-21)
void cal_step_open_bulk(uint32_t mask);      // calibrate.c: the step screen running bulk calibration on these bands
extern const screen_t screen_modules;        // modules.c: the module list, OPEN (T097)
bool modview_holds(int x, int y);            // module_view.c: the module on the screen takes a held finger there
extern const screen_t screen_module;         // module_view.c: the running module's view (T096)
// The main menu's TOOLS (settings.tools), chosen in the Modules list (modules.c)
int  settings_tools(void);                  // how many there are
int  settings_tool_at(const char *id);      // where id is among them, or -1
void settings_tool_toggle(const char *id);  // out when it is there, else in at the end if there is room
void modules_open_id(const char *id);        // modules.c: a module by its id, from a menu tile (Coax Test, the PORT 2 tools)
extern const screen_t screen_usbdrive;       // usbdrive_screen.c: the SD card as a USB drive on a PC (T099)
extern const screen_t screen_settings;       // settings_screen.c: the clock chip, update mode (T048, T050)

// The reference SWR is read against (Settings): 50 or 75 ohm
float screens_z0(void);
// The battery for the status bar, rounded so its last digit does not redraw the screen (mV, or <= 0)
int screens_vbat(void);
// gfx_render()'s flush to the LCD: a half of spi_buffer, sent by DMA; h 0: wait for the last one
void screens_flush(int y, int h, const uint16_t *buf);
#include "gfx.h"
// Text wrapped at spaces into width w from (x, y); returns the height it took
int screens_wrap(int x, int y, int w, const font_t *f, gfx_color_t c, const char *s);
// The height the same text would take, without drawing it (to share out the free space)
int screens_wrap_height(int w, const font_t *f, const char *s);
// "1.5 – 31 MHz" for a range in Hz (in the frame's text pool)
const char *screens_range(uint32_t lo, uint32_t hi);
// "2026-12-19 20:40" from a FAT date and time, or "" when unknown
const char *screens_fattime(uint32_t t);

#endif
