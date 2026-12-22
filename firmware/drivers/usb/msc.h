/* GrimoireVNA: USB mass storage, the protocol core (T098), on DipStick's overlay-poc dt_msc.c. GPL v3 or later. See CREDITS.md. */
// The SD card as a mass storage device: Bulk-Only Transport, SCSI transparent command set, one LUN,
// 512-byte sectors (contracts/usb-drive.md). This part knows nothing of USB hardware or of the
// card: the caller passes both in, so it also runs on a PC (tools/host_tests/test_msc.c).
#ifndef MSC_H
#define MSC_H

#include <stdint.h>

#define MSC_SECTOR  512
#define MSC_PACKET  64                           // bulk endpoint size (full speed)

typedef struct {
  // Transport: one transfer each, the bytes moved, or < 0 when it was cut (a reset from the host,
  // unplugged). rx() ends at n bytes or at a short packet.
  int  (*rx)(void *ctx, uint8_t *buf, uint32_t n);
  int  (*tx)(void *ctx, const uint8_t *buf, uint32_t n);   // n == 0 sends a zero-length packet
  // The card, in 512-byte sectors: 0 = done
  int  (*read)(void *ctx, uint32_t lba, uint8_t *buf);
  int  (*write)(void *ctx, uint32_t lba, const uint8_t *buf);
  void (*sync)(void *ctx);
  void *ctx;
  uint8_t *buf;                                  // MSC_SECTOR bytes
  uint32_t sectors;                              // 0: no card
  uint8_t wp;                                    // write protected
  // State
  uint8_t ejected;                               // the PC ejected the drive
  uint8_t key, asc;                              // sense of the last command that failed
  uint32_t rd_sectors, wr_sectors;               // counted for the screen
} msc_t;

// One command whose CBW (n bytes received) is in m->buf: its data phase and the CSW. Returns 0, 1
// when this command ejected the drive, < 0 when the transport was cut: wait for the next CBW.
int msc_command(msc_t *m, int n);

#endif
