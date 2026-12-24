/* GrimoireVNA: the menu that holding a key opens (ui/screens/flyout.c). GPL v3 or later. */
#ifndef FLYOUT_H
#define FLYOUT_H
#include <stdbool.h>
#include "registry.h"
// Code only an open menu runs: in part C (platform/h4.ld), called only when partc_ok(). The screens'
// options() and pick() are marked with it too
// (a section for each, by its line: in one section their calls to each other would leave no trace for tools/memview)
#define FLYOUT_CODE FLYOUT_CODE_(__LINE__)
#define FLYOUT_CODE_(l) FLYOUT_CODE__(l)
#define FLYOUT_CODE__(l) __attribute__((section(".partc_text." #l), noinline))
bool flyout_at(int x, int y);                 // the current screen has a menu for what is there
bool flyout_event(const input_event_t *ev);   // true when it took the event
void flyout_draw(void);                       // over the screen: scr_keys() calls it, the last thing every screen draws
void flyout_close(void);
bool flyout_shown(void);
#endif
