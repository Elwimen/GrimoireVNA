/* GrimoireVNA: input (T032), from DipStick's dt_ui.c input handling (DT-2.0 test 7 + overlay-poc ae8c9b8), made screen-independent. GPL v3 or later. See CREDITS.md. */
// See input.h. No hardware or firmware header here beyond the event codes, so it builds anywhere.
#include "input.h"
#include "uiflags.h"
#include "buttons_events.h"
#include "touch.h"

#define HOLD_DELAY_MS   400
#define HOLD_READING_MS 400                        // how long a repeat waits for its reading (a slow sweep)

static bool landscape;                          // the chart's landscape view (T080): the panel as it is
void input_set_landscape(bool on) { landscape = on; }

void input_to_portrait(uint8_t flags, int lx, int ly, int *x, int *y) {
  if (landscape) { *x = lx; *y = ly; return; }  // the panel's own landscape pixels
  // The panel is 480 x 320 in landscape; portrait turns it a quarter turn either way
  if (flags & UI_FLAG_ROT_ALT) { *x = ly;            *y = 480 - 1 - lx; }
  else                         { *x = 320 - 1 - ly;  *y = lx; }
}

static int turn_dir(const input_hw_t *hw, uint16_t status) {
  int d = (status & EVT_UP) ? 1 : (status & EVT_DOWN) ? -1 : 0;
  uint8_t f = hw->flags();
  if ((f & UI_FLAG_ROT_ALT) && !landscape) d = -d;   // landscape is one way only
  if (f & UI_FLAG_JOG_REV) d = -d;
  return d;
}

// The jog held up or down. The main loop sweeps and draws between the repeats, so this is kept from
// one input_poll() to the next.
static struct {
  int8_t dir;                                      // 0: not held
  bool wait;                                       // the last repeat changed what is measured: its reading first
  uint8_t n;                                       // repeats so far
  uint32_t t0, last;                               // when it was turned, when it last repeated
} held;

static void turn(const input_hw_t *hw, int d, input_handler_t handler) {
  held.dir = (int8_t)d; held.wait = false; held.n = 0;
  held.t0 = held.last = hw->now_ms();
  input_event_t ev = { INPUT_TURN, (int8_t)d, 0, 0, 0 };
  handler(&ev);
}

static bool repeat_due(const input_hw_t *hw) {
  uint32_t now = hw->now_ms();
  return now - held.t0 >= HOLD_DELAY_MS && now - held.last >= (held.n < 8 ? 120u : 60u);
}

static int repeat(const input_hw_t *hw, input_handler_t handler) {
  held.last = hw->now_ms();
  uint32_t t = held.last - held.t0;
  int steps = t < 2000 ? 1 : t < 4000 ? 3 : 8;     // faster after 2 s, faster still after 4 s
  if (held.n < 255) held.n++;
  bool had = hw->measured();
  input_event_t ev = { INPUT_TURN, held.dir, held.n, 0, 0 };
  for (int i = 0; i < steps; i++) handler(&ev);
  held.wait = had && !hw->measured();
  return steps;
}

// One pass of a held jog; returns how many events it delivered. *requested loses what it handled
static int hold(const input_hw_t *hw, uint8_t *requested, input_handler_t handler) {
  if (*requested & INPUT_OP_LEVER) hw->sleep_ms(10);   // a press or a bounce: as it is once settled
  uint16_t status = hw->turn_held();
  if (!status) {                                   // let go; what was pressed since is a press of its own
    hw->buttons_settle();                          // the release is not a new press
    held.dir = 0;
    return 0;
  }
  if (*requested & INPUT_OP_LEVER) {               // let go and turned again within one pass
    *requested &= (uint8_t)~INPUT_OP_LEVER;
    turn(hw, turn_dir(hw, status), handler);
    return 1;
  }
  if (held.wait) { held.wait = false; return 0; }  // the reading is in, or late: drawn before the next repeat
  return repeat_due(hw) ? repeat(hw, handler) : 0;
}

// The finger, from one input_poll() to the next: nothing waits for it, so what it did is drawn while it
// is still down (owner, 2026-12-24: a menu that came only as the finger lifted)
static struct {
  enum { UP, PRESSING, DONE } state;               // PRESSING: where holding opens a menu, a tap or a hold yet;
  int16_t x, y;                                    // DONE: its event is out, and it is still down
  uint32_t t0, hold;                               // when it landed; how long makes a hold
  bool quiet;                                      // still down, and nothing came of it in this pass
} finger;

static bool finger_up(const input_hw_t *hw) {
  for (int k = 0; k < 2; k++) {                    // twice, 10 ms apart: a light touch can miss once
    int s = hw->touch_check();
    if (s == EVT_TOUCH_PRESSED || s == EVT_TOUCH_DOWN) return false;
    if (!k) hw->sleep_ms(10);
  }
  return true;
}

static int touch(const input_hw_t *hw, uint8_t requested, input_handler_t handler) {
  input_event_t ev = { INPUT_TAP, 0, 0, finger.x, finger.y };
  if (finger.state == UP) {
    if (!(requested & INPUT_OP_TOUCH) || hw->touch_check() != EVT_TOUCH_PRESSED) return 0;
    int lx, ly, x, y;
    hw->touch_point(&lx, &ly);
    input_to_portrait(hw->flags(), lx, ly, &x, &y);
    finger.x = ev.x = (int16_t)x; finger.y = ev.y = (int16_t)y;
    finger.t0 = hw->now_ms();
    finger.hold = hw->holds(x, y);
    if (finger.hold) { finger.state = PRESSING; return 0; }
    finger.state = DONE;
  } else if (finger_up(hw)) {
    bool tap = finger.state == PRESSING;
    finger.state = UP;
    if (!tap) return 0;
  } else {
    if (finger.state == DONE || hw->now_ms() - finger.t0 < finger.hold) return 0;
    ev.kind = INPUT_HOLD;
    finger.state = DONE;
  }
  handler(&ev);
  return 1;
}

int input_poll(const input_hw_t *hw, uint8_t requested, input_handler_t handler) {
  int delivered = held.dir ? hold(hw, &requested, handler) : 0;
  if (requested & INPUT_OP_LEVER) {
    uint16_t status = hw->btn_check();
    if (status & EVT_BUTTON_SINGLE_CLICK) {
      input_event_t ev = { hw->btn_wait_release() == EVT_BUTTON_DOWN_LONG ? INPUT_BACK : INPUT_PUSH, 0, 0, 0, 0 };
      hw->buttons_settle();                        // btn_wait_release() does not record the release
      handler(&ev);
      delivered++;
    }
    int d = turn_dir(hw, status);
    if (d) {
      turn(hw, d, handler);
      hw->sleep_ms(10);                            // the press's bounce is not a second turn
      delivered++;
    }
  }
  delivered += touch(hw, requested, handler);
  finger.quiet = finger.state != UP && !delivered;
  return delivered;
}

bool input_waiting(void) { return (held.dir && held.wait) || finger.quiet; }

bool input_hold_due(const input_hw_t *hw) {
  if (finger.state != UP) return true;             // to see it lift, or be held long enough
  if (!held.dir || !hw->turn_held()) return false;
  return held.wait ? hw->now_ms() - held.last >= HOLD_READING_MS : repeat_due(hw);
}
