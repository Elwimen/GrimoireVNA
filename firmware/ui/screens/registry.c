/* GrimoireVNA: the screen registry (T034). GPL v3 or later. */
// See registry.h. No hardware or firmware header beyond input.h, so the simulator builds it as is.
#include <stddef.h>
#include "registry.h"
#include "flyout.h"

static const screen_t *stack[SCREEN_STACK];
static bool over[SCREEN_STACK];                  // opened with screen_open_over()
static int depth;
static bool fresh;                               // the current screen has not been drawn yet
static bool returning;                           // enter() runs because screen_back() came back to it

static void enter_top(void) {
  const screen_t *s = stack[depth - 1];
  flyout_close();
  if (s->enter) s->enter();
  fresh = true;
}

void screen_reset(const screen_t *s) {
  stack[0] = s;
  over[0] = false;
  depth = 1;
  enter_top();
}

static void push(const screen_t *s, bool o) {
  if (depth == SCREEN_STACK) {
    for (int i = 1; i < SCREEN_STACK; i++) { stack[i - 1] = stack[i]; over[i - 1] = over[i]; }
    depth--;
  }
  over[depth] = o;
  stack[depth++] = s;
  enter_top();
}

void screen_open(const screen_t *s) { push(s, false); }
void screen_open_over(const screen_t *s) { push(s, true); }

void screen_back(void) {
  if (depth <= 1) return;
  depth--;
  flyout_close();
  if (over[depth]) { fresh = true; return; }   // the screen below as it was
  returning = true;
  enter_top();
  returning = false;
}

bool screen_returning(void) { return returning; }

const screen_t *screen_current(void) { return depth ? stack[depth - 1] : NULL; }
bool screen_always(void) { return true; }
bool screen_measures(void) { const screen_t *s = screen_current(); return s && s->measures && s->measures(); }
int screen_depth(void) { return depth; }

void screen_draw(uint16_t redraw) {
  if (!depth) return;
  bool f = fresh;
  fresh = false;
  stack[depth - 1]->draw(f, redraw);
}

void screen_event(const input_event_t *ev) {
  if (!depth) return;
  if (flyout_event(ev)) { fresh = true; return; }   // the menu opened, moved or gone: all drawn again
  if (help_filter(ev)) return;
  if (stack[depth - 1]->event) stack[depth - 1]->event(ev);
}
