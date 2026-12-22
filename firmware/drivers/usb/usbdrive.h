/* GrimoireVNA: USB drive mode, the SD card as a USB drive (T098), on DipStick's overlay-poc dt_usbdrive.c. GPL v3 or later. See CREDITS.md. */
// contracts/usb-drive.md. While it is on, the H4 is a USB drive instead of the serial port, and the
// card belongs to the PC: the firmware neither reads nor writes it. The sweep thread's loop
// (main.c) calls usbdrive_poll() in place of the sweep, between input and drawing, so the drive's
// screen (ui/screens/usbdrive_screen.c) is a screen like any other.
#ifndef USBDRIVE_H
#define USBDRIVE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { USBDRIVE_OFF, USBDRIVE_NO_CARD, USBDRIVE_WAITING, USBDRIVE_CONNECTED, USBDRIVE_EJECTED } usbdrive_state_t;

typedef struct {
  uint8_t state;                     // usbdrive_state_t
  bool wp;                           // the card is write protected
  uint32_t sectors;                  // the card's size, 512-byte sectors
  uint32_t kb_read, kb_written;      // by the PC so far
} usbdrive_t;

extern volatile bool usbdrive_on;    // from start to stop: the shell and the sweeps stay away
void usbdrive_start(void);           // USB becomes the drive; without a card (USBDRIVE_NO_CARD) it stays the serial port
void usbdrive_poll(void);            // serve the PC for up to about 100 ms, less when it wants nothing or the user does
void usbdrive_stop(void);            // DONE: the card written out, USB the serial port again, the card's calibrations listed again
const usbdrive_t *usbdrive_status(void);

uint32_t sd_card_sectors(bool *wp);  // sd_spi.c: the card's size from its CSD, 0 unknown

#endif
