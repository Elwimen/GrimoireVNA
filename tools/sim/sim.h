/* GrimoireVNA: the PC simulator's harness (T034), from DipStick's tools/sim/dt_sim.c. GPL v3 or later. See CREDITS.md. */
// The firmware's screen code (firmware/ui and its screens) runs on the PC against these
// stand-ins: an LCD that is a frame in memory, a clock that moves only when the firmware sleeps
// or a scenario says so, and a jog and touch panel that scenarios drive. Input goes through the
// firmware's own ui/input.c into the screen registry, as ui_process() does on the unit.
//
// Scenarios (scenarios/*.c) each have one entry point, called in order by main.c. They take
// screenshots (sim_shot: out/<name>.ppm and a golden hash) and make checks (SIM_CHECK).
#ifndef SIM_H
#define SIM_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "ch.h"
#include "nanovna.h"

// The LCD: what lcd_bulk() sent, portrait or landscape as gfx was set
#define SIM_FRAME_MAX (480 * 480)
extern uint16_t sim_frame[SIM_FRAME_MAX];
int  sim_frame_w(void);
int  sim_frame_h(void);
uint32_t sim_frame_hash(void);
void sim_render(void);                     // gfx_render() the display list into the frame
void sim_shot(const char *name);           // out/<name>.ppm and the golden hash
// The coverage walk's fast drawing (sim_gfx.c): with sim_list_only, gfx_render() only hashes the
// display list into sim_list_hash (never 0 once drawn)
extern bool sim_list_only;
extern uint32_t sim_list_hash;
bool sim_text_shown(const char *s);         // the last frame drew this text (exactly)
bool sim_text_contains(const char *s);      // ... a text with this in it (a line of wrapped text)
// The look check (sim_gfx.c, FR-020, T066): every frame's colours are tokens, every text has at
// least 4.5:1 contrast with what is under it. Findings are kept once per pair of colours.
enum { SIM_LOOK_COLOUR, SIM_LOOK_CONTRAST, SIM_LOOK_OVERLAP };
#define SIM_LOOK_MAX 64
typedef struct { int kind; uint16_t fg, bg; char screen[16]; char text[64]; } sim_look_finding_t;
typedef struct {
  sim_look_finding_t f[SIM_LOOK_MAX];
  int n, more;
  long frames, texts;
  double min;                              // the lowest contrast seen
} sim_look_t;
extern sim_look_t sim_look;
double sim_contrast(uint16_t a, uint16_t b);

// The unit around the screens; sim_world_reset() puts it back as it starts
extern int sim_cal, sim_vbat, sim_rotation;   // sim_cal: -1 chosen from the card (sim_measure.c), else forced
extern int sim_brightness;                   // the last lcd_setBrightness(), -1 none
extern uint32_t sim_rtc_dr, sim_rtc_tr;     // the RTC's date and time registers (BCD); DR 0: never set
// Measuring (sim_measure.c): the calibration's range, a completed sweep of the current settings,
// the simulated antenna's impedance
extern bool sim_fresh;
#include <complex.h>
double complex sim_antenna_z(freq_t f);
extern double complex (*sim_component)(double f);   // a part on PORT 1 instead of the antenna: its Z
extern double sim_noise;                   // S11 off by this much, differently at each point
// The card's calibrations and the part on PORT 1 for the wizard (sim_measure.c)
#include "calfiles.h"
extern bool sim_card;
// PORT 2 (sim_measure.c): what joins the ports, and its values; and whether calibrations have THRU
enum { SIM_P2_NONE, SIM_P2_THRU, SIM_P2_ATTEN, SIM_P2_LOWPASS, SIM_P2_BANDPASS, SIM_P2_CHOKE, SIM_P2_CRYSTAL };
extern int sim_port2;
extern double sim_p2_db, sim_p2_f, sim_p2_bw, sim_p2_z;
extern bool sim_cal_thru;
extern uint32_t sim_bands;                  // band calibration files on the card (bulk calibration)
extern int sim_full_parts;                  // the full range's calibration: parts saved in the last run
extern int sim_spool_fail;                  // > 0: this many spool writes, then one fails; 0: the next fails
extern int sim_n_cals, sim_saves, sim_holds, sim_part, sim_config_saves, sim_dfu;
void sim_add_cal(const char *name, uint32_t lo, uint32_t hi, uint8_t kind, uint8_t chip, bool other_unit);
void sim_world_reset(void);
// The modules (sim_modules.c): files in GRIMOIRE/MODULES on the card, kept by the caller
void sim_mod_reset(void);
void sim_mod_add(const char *name, const uint8_t *data, uint32_t size);
extern bool sim_card_modules;               // the modules that come on the card (LC Match) listed too
extern int sim_mod_written;
void sim_radio_size(const float *size, int n, double rate);   // the first signal's strength over time, 0 .. 1
void sim_radio_lora(double f, double counts, const uint8_t *p, int n, int cr, double ppm);   // a LoRa packet on PORT 2, once
void sim_radio_meshtastic(double f, double counts, const uint8_t *p, int n, double ppm);   // the same as Meshtastic sends it: 250 kHz, SF 11
void sim_radio_key(const char *s, double wpm);  // the signal on PORT 2 keyed in Morse
void sim_radio_echo(double f, double counts);  // what a module sent last (tx_stream), on PORT 2
void sim_modfiles_clear(void);                // what modules wrote to the card
extern bool sim_help_missing;               // the card has no help file
// USB drive mode (sim_usbdrive.c): what the PC does (usbdrive_state_t, write protected, KB moved),
// and what the firmware did: starts, stops, uses of the card while it is the PC's
void sim_drive_reset(void);
void sim_pc(int state, bool wp, uint32_t kb_read, uint32_t kb_written);
extern int sim_drive_starts, sim_drive_stops, sim_drive_card_use;

// The clock, in ms
uint32_t sim_now(void);
void sim_advance(uint32_t ms);

// Input, as the user gives it with a hand on the unit (hw_quirks.c): the real drivers and the
// unit's input glue (ui/input_hw.c) take it into the registry over passes of the main loop, each
// drawing unless sim_draw_each is false (the coverage walk)
extern bool sim_draw_each;
void sim_turn(int dir);                    // +1: the jog's UP, "next" with the ports on top
void sim_hold(int dir, int ms);            // turn and hold for ms (repeats)
void sim_push(void);
void sim_back(void);                       // a long push
void sim_tap(int x, int y);                // portrait pixels, as the user sees the screen
void sim_loop(uint16_t redraw);            // one pass of the main loop: input asked for, then draw_all()

// Checks
extern int sim_fails;
#define SIM_CHECK(cond, ...) do { if (!(cond)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); sim_fails++; } } while (0)

// The scenarios, in the order main.c runs them
void scenario_about(void);
void scenario_modules(void);
void sim_module_row(const char *name);      // the module list: the jog to the row of that name
const char *modules_cov_name(void);
int modules_cov_first(void);
void scenario_usbdrive(void);
void scenario_tools(void);
void scenario_lcmatch(void);
void scenario_flyout(void);
void scenario_crystal(void);
void scenario_counter(void);
void scenario_modmeter(void);
void scenario_siggen(void);
void scenario_packet(void);
void scenario_digital(void);
void scenario_sstv(void);
void scenario_textrx(void);
void scenario_dcf77(void);
void scenario_picrx(void);
void scenario_nav(void);
void scenario_mesh(void);
void scenario_meshtas(void);
extern void (*sim_source_played)(void);      // called as the generator starts to play
extern uint32_t sim_source_f; extern int sim_source_drive; extern int32_t sim_source_lo, sim_source_hi;   // the generator: 0 off; the offsets of its last 100 ms
void sim_radio(double err, double noise);     // what is on PORT 2 for the receiver alone: nothing, the crystal off by err
void sim_radio_add(double f, double counts);
void sim_radio_mod(double fm_dev, double fm_rate, double am, double am_rate);   // the first signal's
void sim_radio_move(double hz);              // the first signal, further by hz
void sim_finger_down(int x, int y, uint32_t ms);   // a finger down for ms from now: the caller runs the passes
void sim_finger_hold(int x, int y);         // a finger held there for 0.8 s
extern double sim_cable_m, sim_cable_vf, sim_cable_db100, sim_cable_z0;
extern int sim_cable_end;
void scenario_calbulk(void);
void scenario_layouts(void);
void scenario_input(void);
void scenario_calibrate(void);
void scenario_first_start(void);
void scenario_settings(void);
void scenario_keypad(void);
void scenario_check(void);
void scenario_tune(void);
void scenario_multi(void);
void scenario_saved(void);
void scenario_menu(void);
void sim_settings_reset(void);
void scenario_coverage(void);
void scenario_hw_quirks(void);
void scenario_chart(void);
void scenario_cable(void);
void scenario_datetime(void);
void scenario_touchcal(void);
void scenario_help(void);
void scenario_look(void);                  // last: reports the look check of every frame drawn

#endif
