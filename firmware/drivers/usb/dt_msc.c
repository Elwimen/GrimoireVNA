/* Modified for GrimoireVNA: moved from DipStick vna_modules/dt_msc.c (DT-2.0 test 7 + overlay-poc ae8c9b8); include paths flattened. See CREDITS.md. */
/*
 * USB drive mode: the SD card as a USB mass storage device (Bulk-Only Transport, SCSI
 * transparent command set, one LUN, 512-byte sectors). This part knows nothing of USB hardware
 * or of the card: the caller passes both in (dt_msc_t), so it also runs on a PC
 * (tools/test_msc.c). The USB side is vna_modules/dt_usbdrive.c.
 *
 * Each data phase is either complete or ended early with a short packet, and the CSW reports
 * the residue. Nothing here stalls an endpoint, so every command ends in a CSW the host reads.
 * GPL v3 or later, same as NanoVNA-D.
 */
#include <stdint.h>
#include <string.h>

#define DT_MSC_SECTOR  512
#define DT_MSC_PACKET  64                        // bulk endpoint size (full speed)

typedef struct {
  // Transport: one transfer each, the bytes moved, or < 0 when the host went away (bus reset,
  // unplugged) or the user pressed DONE. rx() ends at n bytes or at a short packet.
  int  (*rx)(void *ctx, uint8_t *buf, uint32_t n);
  int  (*tx)(void *ctx, const uint8_t *buf, uint32_t n);   // n == 0 sends a zero-length packet
  // The card, in 512-byte sectors: 0 = done
  int  (*read)(void *ctx, uint32_t lba, uint8_t *buf);
  int  (*write)(void *ctx, uint32_t lba, const uint8_t *buf);
  void (*sync)(void *ctx);
  void *ctx;
  uint8_t *buf;                                  // DT_MSC_SECTOR bytes
  uint32_t sectors;                              // 0: no card
  uint8_t wp;                                    // write protected
  // State
  uint8_t ejected;                               // the PC ejected the drive
  uint8_t key, asc;                              // sense of the last command that failed
  uint32_t rd_sectors, wr_sectors;               // counted for the screen
} dt_msc_t;

// Sense keys and codes used here
#define MSC_NOT_READY   0x02
#define MSC_MEDIUM_ERR  0x03
#define MSC_ILLEGAL     0x05
#define MSC_PROTECT     0x07
#define MSC_ASC_INVALID_CMD   0x20
#define MSC_ASC_LBA_RANGE     0x21
#define MSC_ASC_INVALID_FIELD 0x24
#define MSC_ASC_WRITE_PROT    0x27
#define MSC_ASC_NO_MEDIUM     0x3A
#define MSC_ASC_WRITE_FAULT   0x0C
#define MSC_ASC_READ_ERROR    0x11

static uint32_t msc_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void msc_put_be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static uint32_t msc_le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }
static void msc_put_le32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

static int msc_fail(dt_msc_t *m, uint8_t key, uint8_t asc) { m->key = key; m->asc = asc; return 1; }
static int msc_ready(dt_msc_t *m) { return m->sectors && !m->ejected; }

// One reply of len bytes in buf, for a host that asked for want: complete, or short and ended
// with a short (or zero-length) packet. *done gets the bytes sent; < 0 if the transport ended.
static int msc_reply(dt_msc_t *m, const uint8_t *buf, uint32_t len, uint32_t want, uint32_t *done) {
  if (len > want) len = want;
  if (len && m->tx(m->ctx, buf, len) < 0) return -1;
  if (len < want && len % DT_MSC_PACKET == 0 && m->tx(m->ctx, buf, 0) < 0) return -1;
  *done = len;
  return 0;
}

// One command: CBW, data, CSW. Returns 0, 1 when this command ejected the drive, < 0 when the
// transport ended (the caller decides whether to wait for the host again).
int dt_msc_step(dt_msc_t *m) {
  uint8_t cbw[31], *b = m->buf;
  int n = m->rx(m->ctx, b, DT_MSC_SECTOR);
  if (n < 0) return -1;
  if (n != 31 || msc_le32(b) != 0x43425355u) return 0;   // not a CBW: ignore it, the host resets
  memcpy(cbw, b, sizeof cbw);
  const uint8_t *cb = cbw + 15;
  const uint32_t tag = msc_le32(cbw + 4), want = msc_le32(cbw + 8);
  const int in = (cbw[12] & 0x80) != 0;
  uint32_t done = 0, len = 0;
  int bad = 0, ejected = 0;                      // bad: 1 failed, 2 phase error
  const uint8_t key0 = m->key, asc0 = m->asc;    // REQUEST SENSE reports the one before it
  m->key = m->asc = 0;

  switch (cb[0]) {
  case 0x00:                                     // TEST UNIT READY
    if (!msc_ready(m)) bad = msc_fail(m, MSC_NOT_READY, MSC_ASC_NO_MEDIUM);
    break;
  case 0x03:                                     // REQUEST SENSE
    memset(b, 0, 18);
    b[0] = 0x70; b[2] = key0; b[7] = 10; b[12] = asc0;
    len = 18;
    break;
  case 0x12:                                     // INQUIRY
    if (cb[1] & 0x01) { bad = msc_fail(m, MSC_ILLEGAL, MSC_ASC_INVALID_FIELD); break; }   // no VPD pages
    memset(b, ' ', 36);
    b[0] = 0x00;                                 // direct access block device
    b[1] = 0x80;                                 // removable: the PC writes through, so DONE is safe sooner
    b[2] = 0x02; b[3] = 0x02; b[4] = 31; b[5] = b[6] = b[7] = 0;
    memcpy(b + 8, "DipStick", 8);
    memcpy(b + 16, "NanoVNA SD card", 15);
    memcpy(b + 32, "1.0 ", 4);
    len = 36;
    break;
  case 0x1A:                                     // MODE SENSE (6): header only, write protect
    b[0] = 3; b[1] = 0; b[2] = m->wp ? 0x80 : 0; b[3] = 0;
    len = 4;
    break;
  case 0x5A:                                     // MODE SENSE (10)
    memset(b, 0, 8);
    b[1] = 6; b[3] = m->wp ? 0x80 : 0;
    len = 8;
    break;
  case 0x1B:                                     // START STOP UNIT
    if ((cb[4] & 0x03) == 0x02) {                // LoEj and not Start: the PC ejected it
      if (m->sync) m->sync(m->ctx);
      m->ejected = 1; ejected = 1;
    }
    break;
  case 0x1E:                                     // PREVENT ALLOW MEDIUM REMOVAL
  case 0x2F:                                     // VERIFY (10)
    break;
  case 0x35:                                     // SYNCHRONIZE CACHE (10)
    if (m->sync) m->sync(m->ctx);
    break;
  case 0x23:                                     // READ FORMAT CAPACITIES
    if (!msc_ready(m)) { bad = msc_fail(m, MSC_NOT_READY, MSC_ASC_NO_MEDIUM); break; }
    memset(b, 0, 12);
    b[3] = 8;
    msc_put_be32(b + 4, m->sectors);
    b[8] = 0x02;                                 // formatted media
    b[10] = DT_MSC_SECTOR >> 8; b[11] = DT_MSC_SECTOR & 0xFF;
    len = 12;
    break;
  case 0x25:                                     // READ CAPACITY (10)
    if (!msc_ready(m)) { bad = msc_fail(m, MSC_NOT_READY, MSC_ASC_NO_MEDIUM); break; }
    msc_put_be32(b, m->sectors - 1);
    msc_put_be32(b + 4, DT_MSC_SECTOR);
    len = 8;
    break;
  case 0x28:                                     // READ (10)
  case 0x2A: {                                   // WRITE (10)
    const int wr = cb[0] == 0x2A;
    const uint32_t lba = msc_be32(cb + 2), cnt = (uint32_t)cb[7] << 8 | cb[8];
    if (in == wr || want != cnt * DT_MSC_SECTOR) { bad = 2; break; }   // not what the CBW says it moves
    if (!msc_ready(m)) { bad = msc_fail(m, MSC_NOT_READY, MSC_ASC_NO_MEDIUM); break; }
    if (lba > m->sectors || cnt > m->sectors - lba) { bad = msc_fail(m, MSC_ILLEGAL, MSC_ASC_LBA_RANGE); break; }
    if (wr && m->wp) { bad = msc_fail(m, MSC_PROTECT, MSC_ASC_WRITE_PROT); break; }
    for (uint32_t i = 0; i < cnt; i++) {
      if (wr) {
        if (m->rx(m->ctx, b, DT_MSC_SECTOR) != DT_MSC_SECTOR) return -1;
        if (!bad && m->write(m->ctx, lba + i, b)) bad = msc_fail(m, MSC_MEDIUM_ERR, MSC_ASC_WRITE_FAULT);
        if (!bad) m->wr_sectors++;
      } else {
        if (!bad && m->read(m->ctx, lba + i, b)) bad = msc_fail(m, MSC_MEDIUM_ERR, MSC_ASC_READ_ERROR);
        if (bad) memset(b, 0, DT_MSC_SECTOR);    // the rest as zeros: the CSW says it failed
        else m->rd_sectors++;
        if (m->tx(m->ctx, b, DT_MSC_SECTOR) < 0) return -1;
      }
      done += DT_MSC_SECTOR;
    }
    break;
  }
  default:
    bad = msc_fail(m, MSC_ILLEGAL, MSC_ASC_INVALID_CMD);
  }

  // The rest of the data phase: the reply built above (IN), or data nobody wanted (OUT)
  if (want && done == 0) {
    if (in) { if (msc_reply(m, b, bad ? 0 : len, want, &done) < 0) return -1; }
    else while (done < want) {
      uint32_t k = want - done > DT_MSC_SECTOR ? DT_MSC_SECTOR : want - done;
      int r = m->rx(m->ctx, b, k);
      if (r < 0) return -1;
      done += (uint32_t)r;
      if ((uint32_t)r < k) break;                // the host ended it short
    }
  }
  // CSW
  msc_put_le32(b, 0x53425355u);
  msc_put_le32(b + 4, tag);
  msc_put_le32(b + 8, want > done ? want - done : 0);
  b[12] = (uint8_t)bad;
  if (m->tx(m->ctx, b, 13) < 0) return -1;
  return ejected;
}
