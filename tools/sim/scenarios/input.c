/* GrimoireVNA: simulator scenario, scripted input into the screen registry (T034). GPL v3 or later. */
// The scripted jog and touch reach the current screen through the firmware's input.c and the
// registry as the user gives them (a tap at a portrait point arrives at that point, either way
// up), and the registry's stack opens, goes BACK and keeps its bottom.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "uiflags.h"
#include "screens/registry.h"
#include "../sim.h"

static input_event_t got[64];
static int n_got, entered[3], drawn[3], drawn_fresh[3];

#define RECORDER(i)                                                                             \
  static void enter##i(void) { entered[i]++; }                                                  \
  static void draw##i(bool fresh, uint16_t redraw) { (void)redraw; drawn[i]++; drawn_fresh[i] += fresh; } \
  static void event##i(const input_event_t *ev) { if (n_got < 64) got[n_got++] = *ev; }
RECORDER(0)
RECORDER(1)
RECORDER(2)
static const screen_t rec[3] = { { "rec0", enter0, draw0, event0 }, { "rec1", enter1, draw1, event1 }, { "rec2", enter2, draw2, event2 } };

static void clear(void) { n_got = 0; memset(entered, 0, sizeof entered); memset(drawn, 0, sizeof drawn); memset(drawn_fresh, 0, sizeof drawn_fresh); }

void scenario_input(void) {
  printf("input\n");
  sim_world_reset();
  clear();
  screen_reset(&rec[0]);
  SIM_CHECK(entered[0] == 1 && screen_current() == &rec[0] && screen_depth() == 1, "reset enters the screen, alone on the stack");
  sim_loop(0); sim_loop(0);
  SIM_CHECK(drawn[0] == 2 && drawn_fresh[0] == 1, "the first draw is fresh, the next is not (%d, %d)", drawn[0], drawn_fresh[0]);

  // The jog, through input.c
  clear();
  sim_turn(+1); sim_turn(-1); sim_push(); sim_back();
  SIM_CHECK(n_got == 4 && got[0].kind == INPUT_TURN && got[0].dir == 1 && got[1].dir == -1 &&
            got[2].kind == INPUT_PUSH && got[3].kind == INPUT_BACK, "turn, turn back, push and long push arrive as they were given");
  clear();
  sim_hold(+1, 1000);
  SIM_CHECK(n_got > 3 && got[0].repeat == 0 && got[n_got - 1].repeat > 0, "a held turn repeats (%d events)", n_got);
  clear();
  config._reserved[1] = UI_FLAG_JOG_REV;
  sim_turn(+1);
  SIM_CHECK(n_got == 1 && got[0].dir == -1, "Settings' reversed jog turns it round");
  config._reserved[1] = 0;

  // Touch, either way up
  clear();
  sim_tap(30, 400);
  config._reserved[1] = UI_FLAG_ROT_ALT;
  sim_tap(30, 400);
  config._reserved[1] = 0;
  SIM_CHECK(n_got == 2 && got[0].kind == INPUT_TAP && got[0].x == 30 && got[0].y == 400 && got[1].x == 30 && got[1].y == 400,
            "a tap arrives where it was given, ports on top and the other way up");

  // The stack
  clear();
  screen_open(&rec[1]);
  SIM_CHECK(screen_current() == &rec[1] && screen_depth() == 2 && entered[1] == 1, "open puts a screen on top");
  sim_push();
  SIM_CHECK(n_got == 1, "events go to the top screen");
  sim_loop(0);
  SIM_CHECK(drawn[1] == 2 && drawn_fresh[1] == 1 && drawn[0] == 0, "only the top screen draws, fresh once");
  screen_back();
  SIM_CHECK(screen_current() == &rec[0] && entered[0] == 1, "back returns to the screen below and enters it again");
  screen_back();
  SIM_CHECK(screen_current() == &rec[0] && screen_depth() == 1, "back at the bottom stays");
  for (int i = 0; i < SCREEN_STACK + 2; i++) screen_open(&rec[1 + i % 2]);
  SIM_CHECK(screen_depth() == SCREEN_STACK, "a full stack drops its oldest (%d)", screen_depth());
  screen_reset(&rec[2]);
  SIM_CHECK(screen_depth() == 1 && screen_current() == &rec[2], "reset empties the stack");
}
