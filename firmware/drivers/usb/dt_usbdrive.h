/* Modified for GrimoireVNA: moved from DipStick vna_modules/dt_usbdrive.h (DT-2.0 test 7 + overlay-poc ae8c9b8); include paths flattened. See CREDITS.md. */
/*
 * USB drive mode (make TARGET=F303 USBDRIVE=1): the SD card as a USB drive, run from
 * Advanced > Modules. The USB side is dt_usbdrive.c, the protocol dt_msc.c, the screen dt_mods.c.
 * GPL v3 or later, same as NanoVNA-D.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint32_t sectors;                  // the card's size, 512-byte sectors
  uint32_t kb_read, kb_written;      // by the PC so far
  uint8_t connected;                 // the PC has it as a drive
  uint8_t ejected;                   // the PC ejected it
} dt_usbdrive_t;

// Until stop() says DONE (polled, also while a transfer waits); status() redraws.
// Returns 0, or -1 when there is no card (USB stays the serial port).
int dt_usbdrive_run(bool (*stop)(void), void (*status)(const dt_usbdrive_t *st));
extern volatile bool dt_usbdrive_on;           // while it runs, the shell leaves USB alone
uint32_t sd_card_sectors(bool *wp);            // sd_spi.c: the card's size from its CSD, 0 unknown
