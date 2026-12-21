/* GrimoireVNA: input (T032), from DipStick's dt_ui.c input handling (DT-2.0 test 7 + overlay-poc ae8c9b8), made screen-independent. GPL v3 or later. See CREDITS.md. */
// See input.h. No hardware or firmware header here beyond the event codes, so it builds anywhere.
#include "input.h"
#include "uiflags.h"
#include "buttons_events.h"
#include "touch.h"

#define HOLD_DELAY_MS   400
#define WAIT_UP_MS      2000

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

// Jog held up or down: repeat until it is let go
static int hold(const input_hw_t *hw, int d, input_handler_t handler) {
  uint32_t t0 = hw->now_ms(), last = t0;
  int n = 0, delivered = 0;
  while (hw->turn_held()) {
    hw->sleep_ms(10);
    uint32_t now = hw->now_ms();
    if (now - t0 < HOLD_DELAY_MS) continue;
    if (now - last < (n < 8 ? 120u : 60u)) continue;
    last = now;
    int steps = n < 24 ? 1 : n < 48 ? 3 : 8;      // faster after 2 s, faster still after 4 s
    for (int i = 0; i < steps; i++) {
      input_event_t ev = { INPUT_TURN, (int8_t)d, (uint8_t)(n < 255 ? n + 1 : 255), 0, 0 };
      handler(&ev);
      delivered++;
    }
    n++;
  }
  hw->buttons_settle();                            // the release is not a new press
  return delivered;
}

int input_poll(const input_hw_t *hw, uint8_t requested, input_handler_t handler) {
  int delivered = 0;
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
      input_event_t ev = { INPUT_TURN, (int8_t)d, 0, 0, 0 };
      handler(&ev);
      delivered++;
      delivered += hold(hw, d, handler);
    }
  }
  if (requested & INPUT_OP_TOUCH) {
    if (hw->touch_check() == EVT_TOUCH_PRESSED) {
      int lx, ly, x, y;
      hw->touch_point(&lx, &ly);
      input_to_portrait(hw->flags(), lx, ly, &x, &y);
      input_event_t ev = { INPUT_TAP, 0, 0, (int16_t)x, (int16_t)y };
      handler(&ev);
      delivered++;
      // Not "until RELEASED": what the tap started may have seen the release already
      for (uint32_t t = 0; t < WAIT_UP_MS && hw->touch_check() != EVT_TOUCH_NONE && !hw->console_waiting(); t += 10)
        hw->sleep_ms(10);
    }
  }
  return delivered;
}
