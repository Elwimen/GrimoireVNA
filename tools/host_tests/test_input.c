/* GrimoireVNA: host test of input, firmware/ui/input.c (T032). GPL v3 or later. */
// Drives input_poll() with a fake jog, touch panel and clock: push and long push, the direction
// swaps, hold-to-repeat timing and speed-up, the stale-button reset after a hold, taps turned to
// portrait both ways up, and the wait for the finger to lift (released, stuck, a USB command).
#include <stdio.h>
#include <string.h>
#include "input.c"

static int fails = 0;
#define CHECK(cond, ...) do { int ok_ = (cond); printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

// The fake unit
static uint32_t now;                 // ms
static uint16_t check_status, release_status;
static uint32_t held_until;          // the jog is held up or down until this time
static int settled, settled_at;
static int touch_seq[400], touch_n, touch_i;   // what touch_check() returns, call by call
static int lx = 100, ly = 50;
static bool console;
static uint8_t flags;

static uint32_t f_now(void) { return now; }
static void f_sleep(uint32_t ms) { now += ms; }
static uint16_t f_check(void) { return check_status; }
static uint16_t f_release(void) { return release_status; }
static uint16_t f_held(void) { return now < held_until ? check_status : 0; }
static void f_settle(void) { settled++; settled_at = (int)now; }
static int f_touch(void) { return touch_i < touch_n ? touch_seq[touch_i++] : EVT_TOUCH_NONE; }
static void f_point(int *x, int *y) { *x = lx; *y = ly; }
static bool f_console(void) { return console; }
static uint8_t f_flags(void) { return flags; }
static bool measured = true;         // a sweep of the current settings completed
static bool f_measured(void) { return measured; }
static bool menu_there;             // holding the finger there opens a menu
static bool f_holds(int x, int y) { (void)x; (void)y; return menu_there; }
static const input_hw_t hw = { f_now, f_sleep, f_check, f_release, f_held, f_settle, f_touch, f_point, f_console, f_flags, f_measured, f_holds };

static input_event_t got[400];
static uint32_t got_at[400];
static int n_got;
static void handler(const input_event_t *ev) { if (n_got < 400) { got_at[n_got] = now; got[n_got++] = *ev; } }

// The main loop on a held jog: a press asks for the first poll, then a pass every 10 ms, until
// the poll after the release
static int passes;
static void hold_loop(void) {
  passes = 1;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  while (held.dir) { now += 10; passes++; input_poll(&hw, 0, handler); }
}
// A screen whose turn changes what is measured (Tune)
static void tuning(const input_event_t *ev) { handler(ev); measured = false; }

static void reset(void) {
  held.dir = 0; held.wait = false; measured = true;
  now = 0; check_status = release_status = 0; held_until = 0; settled = 0; touch_n = touch_i = 0;
  console = false; menu_there = false; flags = 0; n_got = 0;
}

int main(void) {
  printf("push\n");
  reset(); check_status = EVT_BUTTON_SINGLE_CLICK; release_status = EVT_BUTTON_SINGLE_CLICK;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(n_got == 1 && got[0].kind == INPUT_PUSH && settled == 1, "a short push is PUSH, and the buttons are settled after it");
  reset(); check_status = EVT_BUTTON_SINGLE_CLICK; release_status = EVT_BUTTON_DOWN_LONG;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(n_got == 1 && got[0].kind == INPUT_BACK && settled == 1, "a long push is BACK, and the buttons are settled after it");
  reset(); check_status = EVT_BUTTON_SINGLE_CLICK;
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(n_got == 0, "nothing when only a touch was asked for");

  printf("direction\n");
  reset(); check_status = EVT_UP;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(n_got == 1 && got[0].kind == INPUT_TURN && got[0].dir == 1 && got[0].repeat == 0, "UP is +1 (next) with the ports on top");
  reset(); check_status = EVT_DOWN;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(n_got == 1 && got[0].dir == -1, "DOWN is -1");
  reset(); check_status = EVT_UP; flags = UI_FLAG_ROT_ALT;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(got[0].dir == -1, "the flipped screen turns it round");
  reset(); check_status = EVT_UP; flags = UI_FLAG_JOG_REV;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(got[0].dir == -1, "Settings' jog reverse turns it round");
  reset(); check_status = EVT_UP; flags = UI_FLAG_JOG_REV | UI_FLAG_ROT_ALT;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(got[0].dir == 1, "both together cancel");

  printf("hold to repeat\n");
  reset(); check_status = EVT_UP; held_until = 390;
  hold_loop();
  CHECK(n_got == 1 && settled == 1, "held 0.39 s: the turn only, then the buttons are settled");
  reset(); check_status = EVT_UP; held_until = 1000;
  hold_loop();
  CHECK(n_got > 1 && got_at[1] >= 400 && got[1].repeat == 1, "held 1 s: repeats start at %u ms", n_got > 1 ? got_at[1] : 0);
  int gaps_ok = 1;
  for (int i = 2; i < n_got && i < 9; i++) if (got_at[i] - got_at[i - 1] < 120) gaps_ok = 0;
  CHECK(gaps_ok, "about 8 a second at first (120 ms apart)");
  reset(); check_status = EVT_DOWN; held_until = 5000;
  hold_loop();
  int all_dir = 1, ones = 1, threes = 1, eights = 1;
  for (int i = 0; i < n_got; i++) all_dir &= got[i].dir == -1;
  for (int i = 1; i < n_got; i++) {          // the events of one repeat share its time
    int k = 0;
    for (int j = 1; j < n_got; j++) k += got_at[j] == got_at[i];
    if (got_at[i] < 1990) ones &= k == 1;
    else if (got_at[i] > 2010 && got_at[i] < 3990) threes &= k == 3;
    else if (got_at[i] > 4010) eights &= k == 8;
  }
  CHECK(all_dir, "every repeat keeps the direction");
  CHECK(ones && threes && eights && got_at[n_got - 1] > 4800, "faster after 2 s (3 steps) and after 4 s (8 steps)");
  CHECK(settled == 1 && settled_at >= 5000, "after the release the buttons are settled (T020), at %d ms", settled_at);


  printf("the screen follows a held jog\n");
  reset(); check_status = EVT_UP; held_until = 1000;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(now < 50 && held.dir, "a held turn gives the main loop back at once (%u ms)", now);
  now = 300;
  CHECK(!input_hold_due(&hw), "the sweep is left alone before the first repeat");
  now = 450;
  CHECK(input_hold_due(&hw) && input_poll(&hw, 0, handler) == 1 && !input_waiting() && !input_hold_due(&hw),
        "due at 0.4 s: one repeat, drawn at once when nothing new is measured");
  now = 1100;
  CHECK(!input_hold_due(&hw), "let go: nothing is due");
  reset(); check_status = EVT_UP; held_until = 3000;
  input_poll(&hw, INPUT_OP_LEVER, tuning);
  now = 450; measured = true;                 // the first turn's sweep is long done
  input_poll(&hw, 0, tuning);
  CHECK(n_got == 2 && input_waiting(), "a repeat that changes what is measured waits for its reading");
  now += 150;
  CHECK(!input_hold_due(&hw), "its sweep is not stopped by the next repeat");
  measured = true;
  CHECK(input_poll(&hw, 0, tuning) == 0 && !input_waiting(), "the reading in: it is drawn before the next repeat");
  CHECK(input_poll(&hw, 0, tuning) == 1 && input_waiting(), "then the next repeat");
  now += 390;
  CHECK(!input_hold_due(&hw), "a slow sweep gets 0.4 s");
  now += 10;
  CHECK(input_hold_due(&hw) && input_poll(&hw, 0, tuning) == 0 && !input_waiting(), "and is then drawn without a reading");
  CHECK(input_poll(&hw, 0, tuning) == 1 && !input_waiting(), "the repeats after it do not wait: nothing was measured to keep up with");
  // Let go and pressed again between two passes
  reset(); check_status = EVT_UP; held_until = 5000;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  now = 100; check_status = EVT_DOWN;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(n_got == 2 && got[1].dir == -1 && got[1].repeat == 0, "let go and turned the other way within one pass: a new turn");
  reset(); check_status = EVT_UP; held_until = 50;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  now = 100; check_status = EVT_BUTTON_SINGLE_CLICK; release_status = EVT_BUTTON_SINGLE_CLICK;
  input_poll(&hw, INPUT_OP_LEVER, handler);
  CHECK(n_got == 2 && got[1].kind == INPUT_PUSH, "let go and pushed within one pass: the push arrives");

  printf("taps\n");
  reset(); touch_seq[0] = EVT_TOUCH_PRESSED; touch_seq[1] = EVT_TOUCH_DOWN; touch_seq[2] = EVT_TOUCH_NONE; touch_n = 3;
  lx = 100; ly = 50;
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(n_got == 1 && got[0].kind == INPUT_TAP && got[0].x == 319 - 50 && got[0].y == 100, "ports on top: panel (100,50) is portrait (%d,%d)", got[0].x, got[0].y);
  CHECK(now == 10, "then waits for the finger to lift (%u ms)", now);
  reset(); touch_seq[0] = EVT_TOUCH_PRESSED; touch_n = 1; flags = UI_FLAG_ROT_ALT;
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(got[0].x == 50 && got[0].y == 479 - 100, "flipped: panel (100,50) is portrait (%d,%d)", got[0].x, got[0].y);
  int corners = 1, x, y;
  for (int f = 0; f < 2; f++) {
    input_to_portrait(f ? UI_FLAG_ROT_ALT : 0, 0, 0, &x, &y);     corners &= x >= 0 && x < 320 && y >= 0 && y < 480;
    input_to_portrait(f ? UI_FLAG_ROT_ALT : 0, 479, 319, &x, &y); corners &= x >= 0 && x < 320 && y >= 0 && y < 480;
  }
  CHECK(corners, "the panel's corners land on the portrait screen both ways up");
  reset(); touch_seq[0] = EVT_TOUCH_PRESSED; for (int i = 1; i < 400; i++) touch_seq[i] = EVT_TOUCH_DOWN; touch_n = 400;
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(now == 2000, "a panel that stays pressed is let go after 2 s (%u ms)", now);
  reset(); touch_seq[0] = EVT_TOUCH_PRESSED; for (int i = 1; i < 400; i++) touch_seq[i] = EVT_TOUCH_DOWN; touch_n = 400; console = true;
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(now == 0, "a USB command waiting ends the wait at once");
  reset(); touch_seq[0] = EVT_TOUCH_DOWN; touch_n = 1;
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(n_got == 0, "a touch still down from before is not a new tap");

  printf("holding a finger\n");
  #define FINGER(n) do { reset(); menu_there = true; touch_seq[0] = EVT_TOUCH_PRESSED; for (int i = 1; i < (n); i++) touch_seq[i] = EVT_TOUCH_DOWN; touch_n = (n); } while (0)
  FINGER(20);
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(n_got == 1 && got[0].kind == INPUT_TAP && got[0].x == 319 - 50 && got[0].y == 100 && got_at[0] == 190, "a menu there, let go after 0.2 s: a tap, as the finger lifts (%u ms)", got_at[0]);
  FINGER(100);
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(n_got == 1 && got[0].kind == INPUT_HOLD && got[0].x == 319 - 50 && got[0].y == 100 && got_at[0] == 500, "held: INPUT_HOLD at 0.5 s, the finger still down (%u ms)", got_at[0]);
  CHECK(now > 900 && now < 1000, "and its lifting is waited for: no tap of its own (%u ms)", now);
  FINGER(400);
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(n_got == 1 && now == 2500, "stuck down: let go 2 s after the menu opened (%u ms)", now);
  FINGER(100); menu_there = false;
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(n_got == 1 && got[0].kind == INPUT_TAP && got_at[0] == 0, "no menu there: a tap at once, however long");
  FINGER(100); console = true;
  input_poll(&hw, INPUT_OP_TOUCH, handler);
  CHECK(n_got == 1 && got[0].kind == INPUT_TAP && now == 0, "a USB command waiting: a tap at once");

  printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
