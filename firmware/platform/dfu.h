/* GrimoireVNA: entering update mode (DFU) (T050). GPL v3 or later. */
#ifndef DFU_H
#define DFU_H

void dfu_enter(void);                       // never returns
void dfu_notice(void);                      // the screen's last words (ui/screens/screens.c)

#endif
