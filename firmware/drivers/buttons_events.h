/* GrimoireVNA: the jog's event codes, without the hardware (T032), split from drivers/buttons.h. See CREDITS.md. GPL v3 or later. */
// What btn_check() and btn_wait_release() return. Here alone, with no hardware header, so the
// screen-independent input code (ui/input.c) and its host tests use the same codes.
#ifndef BUTTONS_EVENTS_H
#define BUTTONS_EVENTS_H

// Events from btn_check() and btn_wait_release()
#define NO_EVENT                    0
#define EVT_BUTTON_SINGLE_CLICK     0x01
#define EVT_BUTTON_DOUBLE_CLICK     0x02
#define EVT_BUTTON_DOWN_LONG        0x04
#define EVT_UP                      0x10
#define EVT_DOWN                    0x20
#define EVT_REPEAT                  0x40

#endif
