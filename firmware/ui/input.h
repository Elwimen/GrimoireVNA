/* GrimoireVNA: input, from the jog and the touch panel to screen events (T032). GPL v3 or later. */
// Turns the hardware's button and touch events into what a screen acts on: a turn of the jog
// (with hold-to-repeat), a push, BACK (a long push), and a tap at a point of the portrait screen.
// The hardware is reached through input_hw_t, so the host tests and the simulator drive the same
// code on a fake timeline. The behaviour is DipStick's, proven on the H4:
//   - the jog's lever is mounted for landscape: its UP is "next" with the ports on top, and the
//     flipped screen turns it round; Settings can reverse it;
//   - held, a turn repeats after 0.4 s, about 8 a second, then 3 and 8 steps at a time after 2 s
//     and 4 s; the handler is called for each step. The repeats come from one input_poll() to the
//     next, so the main loop sweeps and draws between them and the screen follows live; a repeat
//     that changes what is measured (Tune's frequency) is drawn with its reading, if that is quick;
//   - after a hold, and after a push or long push, the buttons' last state is taken as it is now
//     (buttons interrupt on the press only, and btn_wait_release() does not record the release:
//     a stale last_button would hide the next press, T020; the simulator's model found the push
//     case, T035);
//   - a push held 0.5 s or more is BACK;
//   - a tap comes as the finger lands. Only where holding it opens a menu (owner, 2026-12-24) it comes as
//     the finger lifts, or as INPUT_HOLD the moment it has been down for the time Settings gives (0.5 s), however long it stays;
//   - nothing waits for the finger: what it did is drawn, and USB commands run (DipStick issues #93 and
//     #37), while it is still down. It must lift before it can tap again.
#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { INPUT_TURN, INPUT_PUSH, INPUT_BACK, INPUT_TAP, INPUT_HOLD } input_kind_t;

typedef struct {
  input_kind_t kind;
  int8_t dir;              // INPUT_TURN: +1 next (down a list, more), -1 back, after the swaps above
                           // (a screen whose jog sets a value may turn it round, as DipStick did)
  uint8_t repeat;          // INPUT_TURN: 0 for the turn itself, 1.. while held
  int16_t x, y;            // INPUT_TAP, INPUT_HOLD: portrait pixels, 0..319, 0..479
} input_event_t;

// What input needs from the unit (the firmware's are in input_hw.c; the tests bring their own)
typedef struct {
  uint32_t (*now_ms)(void);
  void     (*sleep_ms)(uint32_t ms);
  uint16_t (*btn_check)(void);          // buttons.c: EVT_* of the buttons newly pressed
  uint16_t (*btn_wait_release)(void);   // buttons.c: EVT_BUTTON_DOWN_LONG, EVT_BUTTON_SINGLE_CLICK or 0
  uint16_t (*turn_held)(void);          // buttons.c get_buttons(): EVT_UP or EVT_DOWN while the jog is held so, else 0
  void     (*buttons_settle)(void);     // buttons.c: last_button = now, after a hold
  int      (*touch_check)(void);        // touch.c: EVT_TOUCH_*
  void     (*touch_point)(int *lx, int *ly);   // input_hw.c touch_position(): landscape panel pixels
  uint8_t  (*flags)(void);              // UI_FLAG_* (uiflags.h)
  bool     (*measured)(void);           // measure_fresh(): a sweep of the current settings completed
  uint32_t (*holds)(int x, int y);      // how long a finger held there opens a menu (ms; Settings), 0: there is none
} input_hw_t;

typedef void (*input_handler_t)(const input_event_t *ev);

// What the interrupts asked for: the same bits as nanovna.h's OP_LEVER and OP_TOUCH (input_hw.c checks)
#define INPUT_OP_LEVER  0x01
#define INPUT_OP_TOUCH  0x02

// Process what the interrupts asked for (OP_LEVER, OP_TOUCH from nanovna.h), and a jog still held,
// calling the handler for each event; returns how many events it delivered. Called on every pass
// of the main loop, asked or not
int input_poll(const input_hw_t *hw, uint8_t requested, input_handler_t handler);
bool input_hold_due(const input_hw_t *hw);   // a held jog, or a finger still down, wants input_poll() now: the sweep stops for it
bool input_waiting(void);                    // do not draw: the last repeat's reading is not in yet, or a finger
                                             // rests on the screen (some screens draw at every pass)

// Landscape panel pixels to portrait screen pixels for the rotation in flags
void input_to_portrait(uint8_t flags, int lx, int ly, int *x, int *y);
// The chart's landscape view (T080): taps in the panel's landscape pixels, the jog not turned round
// by the portrait setting. Off again when the view goes back to portrait.
void input_set_landscape(bool on);

#endif
