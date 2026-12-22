/* GrimoireVNA simulator: USB drive mode's USB side (T093, T099). GPL v3 or later. */
// In place of firmware/drivers/usb/usbdrive.c: the scenarios say what the PC does (sim_pc_*). The
// real one runs in Renode, against its USB model's host (tools/renode/check.sh). While the mode is
// on, the card is the PC's: any card access of the firmware is counted (sim_drive_card_use).
#include <string.h>
#include "sim.h"
#include "modrun.h"
#include "usbdrive.h"

volatile bool usbdrive_on;
static usbdrive_t st;
int sim_drive_starts, sim_drive_stops, sim_drive_card_use;

const usbdrive_t *usbdrive_status(void) { return &st; }

void usbdrive_start(void) {
  memset(&st, 0, sizeof st);
  st.state = USBDRIVE_NO_CARD;
  if (!sim_card) return;
  memset(modrun_take_ram(), 0xA5, 1024);         // its buffers are in the module RAM: the list there is gone
  st.state = USBDRIVE_WAITING;
  st.sectors = 62333952;                         // a 32 GB card: 29.7 GB
  usbdrive_on = true;
  sim_drive_starts++;
}
void usbdrive_poll(void) {}
void usbdrive_stop(void) {
  st.state = USBDRIVE_OFF;
  if (!usbdrive_on) return;
  usbdrive_on = false;
  sim_drive_stops++;
}

void sim_pc(int state, bool wp, uint32_t kb_read, uint32_t kb_written) {
  st.state = (uint8_t)state; st.wp = wp; st.kb_read = kb_read; st.kb_written = kb_written;
}
void sim_drive_reset(void) { usbdrive_on = false; memset(&st, 0, sizeof st); sim_drive_starts = sim_drive_stops = sim_drive_card_use = 0; }
