/* GrimoireVNA: the screen registry, which screen is shown and where BACK goes (T034). GPL v3 or later. */
// Every screen is a screen_t: it starts afresh in enter(), draws itself in draw() (between
// gfx_begin() and gfx_render(), only when what it shows changed, unless `fresh`), and acts on the
// input events of ui/input.h in event(). The registry keeps a short stack of open screens: a
// screen opens another with screen_open(), BACK returns with screen_back().
//
// UI_DID("name") marks that a function of a screen ran (a key's action, opening a row, a step of
// a value). It is nothing on the unit; the simulator's coverage walk (tools/sim/scenarios/
// coverage.c) builds with UI_COVERAGE and checks that every function each screen lists there
// can be reached with the jog alone and with touch alone (SC-006).
#ifndef REGISTRY_H
#define REGISTRY_H

#include <stdbool.h>
#include <stdint.h>
#include "input.h"

// A menu of options that holding a key, a tag or a row opens (ui/screens/flyout.c)
#define FLYOUT_MAX 10                          // Cable Check's coax types
typedef struct {
  uint8_t id;                                  // the screen's own number for what is held, from 1; 0: nothing there
  uint8_t n, sel;                              // the options, and the one in use now
  const char *opt[FLYOUT_MAX];                 // texts, valid for this frame
} flyout_t;

typedef struct screen {
  const char *name;                            // for the simulator and the logs
  void (*enter)(void);                         // made current by screen_open/screen_reset: its first state
  void (*draw)(bool fresh, uint16_t redraw);   // fresh: the screen is new, draw it all; redraw: REDRAW_* flags
  void (*event)(const input_event_t *ev);
  const char *help;                            // its help page's name (FR-024, storage/helpfile.h), NULL for none
  // With x >= 0: sets m->id for what is at x, y. Then (both) fills the options of m->id. NULL: no menus
  void (*options)(flyout_t *m, int x, int y);
  void (*pick)(int id, int i);                 // option i of menu id chosen
  bool (*measures)(void);                      // it wants the main loop to sweep now. NULL: never, and then PORT 1 is silent
} screen_t;

#define SCREEN_STACK 6

void screen_reset(const screen_t *s);          // s alone on the stack (power-on, the main menu)
void screen_open(const screen_t *s);           // on top of the current one (a full stack drops its oldest)
void screen_back(void);                        // to the one below; nothing at the bottom
// On top of the current one, which BACK then shows again as it was, without its enter() (help)
void screen_open_over(const screen_t *s);
// In enter(): true when screen_back() came back to this screen (from the keypad, say), false
// when it is opened or reset afresh. A screen that keeps its state across a screen on top checks it.
bool screen_returning(void);
const screen_t *screen_current(void);
bool screen_measures(void);                    // the current one wants the sweep (main.c)
bool screen_always(void);                      // a measures() that always does
int  screen_depth(void);
void screen_draw(uint16_t redraw);             // draw_all(): the current screen
void screen_event(const input_event_t *ev);    // input_poll()'s handler: to the current screen
// help.c: a tap on the current screen's title opens its help page; true when it took the event
bool help_filter(const input_event_t *ev);

#ifdef UI_COVERAGE
void ui_did(const char *fn);
#define UI_DID(fn) ui_did(fn)
#else
#define UI_DID(fn) ((void)0)
#endif

#endif
