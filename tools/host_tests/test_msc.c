/* Modified for GrimoireVNA: moved from DipStick tools/test_msc.c (ae8c9b8); include paths flattened; the reset and no-sector cases added (T092). See CREDITS.md. */
/*
 * USB drive mode's mass storage protocol (firmware/drivers/usb/msc.c) against a scripted host and a
 * RAM disk: every command a PC sends, the error answers, and the rules of the data phase.
 * Run by make -C tools/host_tests check.
 * GPL v3 or later, same as NanoVNA-D.
 */
#include <stdio.h>
#include <stdlib.h>
#include "msc.c"

#define SECTORS 64
static uint8_t disk[SECTORS][MSC_SECTOR], sector_buf[MSC_SECTOR];
static int bad_lba = -1;

// The host: what it sends (queued OUT transfers) and what it got (IN transfers)
#define QMAX 16
static struct { uint8_t d[1024]; uint32_t n; } outq[QMAX], inq[QMAX];
static int out_n, out_pos, in_n;
static int tx_cut = -1;                         // the host resets after this many IN transfers

static int h_rx(void *c, uint8_t *buf, uint32_t n) {
  (void)c;
  if (out_pos >= out_n) return -1;               // nothing more: the host went away
  uint32_t k = outq[out_pos].n < n ? outq[out_pos].n : n;
  memcpy(buf, outq[out_pos].d, k);
  out_pos++;
  return (int)k;
}
static int h_tx(void *c, const uint8_t *buf, uint32_t n) {
  (void)c;
  if (in_n >= QMAX || (tx_cut >= 0 && in_n >= tx_cut)) return -1;
  memcpy(inq[in_n].d, buf, n);
  inq[in_n++].n = n;
  return (int)n;
}
static int d_read(void *c, uint32_t lba, uint8_t *buf) { (void)c; if ((int)lba == bad_lba) return 1; memcpy(buf, disk[lba], MSC_SECTOR); return 0; }
static int d_write(void *c, uint32_t lba, const uint8_t *buf) { (void)c; memcpy(disk[lba], buf, MSC_SECTOR); return 0; }
static int syncs;
static void d_sync(void *c) { (void)c; syncs++; }

static msc_t m = { h_rx, h_tx, d_read, d_write, d_sync, NULL, sector_buf, SECTORS, 0, 0, 0, 0, 0, 0 };

// As usbdrive_poll(): receive a CBW, then the command
static int step(void) { int n = h_rx(NULL, sector_buf, MSC_SECTOR); return n < 0 ? -1 : msc_command(&m, n); }

static void queue(const uint8_t *d, uint32_t n) { memcpy(outq[out_n].d, d, n); outq[out_n++].n = n; }

// One command: its CBW (and OUT data, in 512-byte transfers), then one step()
static uint32_t tag = 0x1000;
static int cmd(uint32_t want, int in, const uint8_t *cb, int cblen, const uint8_t *data) {
  uint8_t c[31] = {0};
  msc_put_le32(c, 0x43425355u); msc_put_le32(c + 4, ++tag); msc_put_le32(c + 8, want);
  c[12] = in ? 0x80 : 0; c[14] = (uint8_t)cblen; memcpy(c + 15, cb, (size_t)cblen);
  out_n = out_pos = in_n = 0;
  queue(c, 31);
  for (uint32_t i = 0; data && i < want; i += MSC_SECTOR) queue(data + i, MSC_SECTOR);
  return (uint32_t)step();
}
// The CSW is the last IN transfer
static int csw_ok(void) {
  const uint8_t *s = inq[in_n - 1].d;
  return in_n >= 1 && inq[in_n - 1].n == 13 && msc_le32(s) == 0x53425355u && msc_le32(s + 4) == tag;
}
static uint32_t residue(void) { return msc_le32(inq[in_n - 1].d + 8); }
static int status(void) { return inq[in_n - 1].d[12]; }

static int fails, checks;
static void expect(const char *what, int ok) { checks++; if (!ok) { fails++; printf("FAIL %s\n", what); } }

static void sense(uint8_t key, uint8_t asc, const char *what) {
  uint8_t cb[6] = {0x03, 0, 0, 0, 18, 0};
  cmd(18, 1, cb, 6, NULL);
  char t[120]; snprintf(t, sizeof t, "%s: sense %02x/%02x (got %02x/%02x)", what, key, asc, inq[0].d[2], inq[0].d[12]);
  expect(t, csw_ok() && status() == 0 && inq[0].n == 18 && inq[0].d[2] == key && inq[0].d[12] == asc);
}

int main(void) {
  uint8_t cb[16];
  // INQUIRY
  memset(cb, 0, sizeof cb); cb[0] = 0x12; cb[4] = 36;
  cmd(36, 1, cb, 6, NULL);
  expect("INQUIRY: 36 bytes, removable, the vendor, CSW passed with nothing left over",
         in_n == 2 && inq[0].n == 36 && inq[0].d[1] == 0x80 && !memcmp(inq[0].d + 8, "Grimoire", 8) && csw_ok() && status() == 0 && residue() == 0);
  cmd(255, 1, cb, 6, NULL);
  expect("INQUIRY asked for 255: 36 bytes (a short packet ends it), residue 219", in_n == 2 && inq[0].n == 36 && residue() == 219 && status() == 0);
  cb[1] = 1;
  cmd(255, 1, cb, 6, NULL);
  expect("INQUIRY for a VPD page: refused, a zero-length packet ends the data", in_n == 2 && inq[0].n == 0 && status() == 1 && residue() == 255);
  sense(MSC_ILLEGAL, MSC_ASC_INVALID_FIELD, "VPD page");
  sense(0, 0, "a second REQUEST SENSE finds nothing");
  // TEST UNIT READY, capacity
  memset(cb, 0, sizeof cb);
  cmd(0, 0, cb, 6, NULL);
  expect("TEST UNIT READY with a card: passed, no data", in_n == 1 && csw_ok() && status() == 0);
  cb[0] = 0x25;
  cmd(8, 1, cb, 10, NULL);
  expect("READ CAPACITY: last sector 63, 512 bytes each", inq[0].n == 8 && msc_be32(inq[0].d) == SECTORS - 1 && msc_be32(inq[0].d + 4) == 512 && status() == 0);
  cb[0] = 0x23;
  cmd(252, 1, cb, 10, NULL);
  expect("READ FORMAT CAPACITIES: 64 sectors, formatted, 512", inq[0].n == 12 && msc_be32(inq[0].d + 4) == SECTORS && inq[0].d[8] == 2 && inq[0].d[11] == 0 && inq[0].d[10] == 2 && residue() == 240);
  cb[0] = 0x1A;
  cmd(192, 1, cb, 6, NULL);
  expect("MODE SENSE (6): not write protected", inq[0].n == 4 && inq[0].d[2] == 0 && status() == 0);
  // WRITE then READ two sectors
  uint8_t pat[1024];
  for (int i = 0; i < 1024; i++) pat[i] = (uint8_t)(i * 7 + 3);
  memset(cb, 0, sizeof cb); cb[0] = 0x2A; msc_put_be32(cb + 2, 5); cb[8] = 2;
  cmd(1024, 0, cb, 10, pat);
  expect("WRITE (10) sectors 5 and 6: passed, on the disk", in_n == 1 && status() == 0 && residue() == 0 && !memcmp(disk[5], pat, 512) && !memcmp(disk[6], pat + 512, 512) && m.wr_sectors == 2);
  cb[0] = 0x28;
  cmd(1024, 1, cb, 10, NULL);
  expect("READ (10) them back: two sectors, the same bytes", in_n == 3 && inq[0].n == 512 && inq[1].n == 512 && !memcmp(inq[0].d, pat, 512) && !memcmp(inq[1].d, pat + 512, 512) && status() == 0 && m.rd_sectors == 2);
  // Errors
  msc_put_be32(cb + 2, 63);
  cmd(1024, 1, cb, 10, NULL);
  expect("READ past the end: refused, a zero-length packet, all of it left over", in_n == 2 && inq[0].n == 0 && status() == 1 && residue() == 1024);
  sense(MSC_ILLEGAL, MSC_ASC_LBA_RANGE, "past the end");
  bad_lba = 8; msc_put_be32(cb + 2, 7); cb[8] = 3;
  cmd(1536, 1, cb, 10, NULL);
  expect("READ over a bad sector: the good one, then zeros, failed", in_n == 4 && !memcmp(inq[0].d, disk[7], 512) && inq[1].d[0] == 0 && inq[2].d[100] == 0 && status() == 1 && residue() == 0);
  sense(MSC_MEDIUM_ERR, MSC_ASC_READ_ERROR, "bad sector");
  bad_lba = -1;
  m.wp = 1;
  uint8_t keep[512]; memcpy(keep, disk[5], 512);
  cb[0] = 0x2A; msc_put_be32(cb + 2, 5); cb[8] = 2;
  { uint8_t other[1024]; memset(other, 0x5A, sizeof other); cmd(1024, 0, cb, 10, other); }
  expect("WRITE to a protected card: its data taken and dropped, the disk unchanged, failed",
         out_pos == 3 && status() == 1 && residue() == 0 && !memcmp(disk[5], keep, 512));
  sense(MSC_PROTECT, MSC_ASC_WRITE_PROT, "write protected");
  memset(cb, 0, sizeof cb); cb[0] = 0x1A;
  cmd(4, 1, cb, 6, NULL);
  expect("MODE SENSE (6): write protected", inq[0].d[2] == 0x80);
  m.wp = 0;
  memset(cb, 0, sizeof cb); cb[0] = 0x28; msc_put_be32(cb + 2, 0); cb[8] = 1;
  cmd(100, 1, cb, 10, NULL);
  expect("READ whose CBW length does not match: phase error", status() == 2);
  memset(cb, 0, sizeof cb); cb[0] = 0xA0;
  cmd(0, 0, cb, 12, NULL);
  expect("an unknown command fails", status() == 1);
  sense(MSC_ILLEGAL, MSC_ASC_INVALID_CMD, "unknown command");
  { uint8_t junk[31] = {1, 2, 3}; out_n = out_pos = in_n = 0; queue(junk, 31);
    expect("not a CBW: ignored, nothing sent", step() == 0 && in_n == 0); }
  out_n = out_pos = in_n = 0;
  expect("the host gone: the step says so", step() < 0);
  // Bulk-Only Mass Storage Reset inside a command: it ends there, without a CSW, and the next
  // command gets its own data and CSW only (the endpoint's side is checked in Renode)
  for (int i = 0; i < 1024; i++) disk[10 + i / 512][i % 512] = (uint8_t)(0xA0 + i / 512);
  memset(cb, 0, sizeof cb); cb[0] = 0x28; msc_put_be32(cb + 2, 10); cb[8] = 2;
  tx_cut = 1;
  expect("a reset after the first of two sectors read: the command ends, no CSW", cmd(1024, 1, cb, 10, NULL) < 0 && in_n == 1);
  tx_cut = -1;
  msc_put_be32(cb + 2, 5); cb[8] = 1;
  cmd(512, 1, cb, 10, NULL);
  expect("the command after it: its own sector and CSW", in_n == 2 && inq[0].d[0] == disk[5][0] && csw_ok() && status() == 0 && residue() == 0);
  cb[0] = 0x2A; msc_put_be32(cb + 2, 20); cb[8] = 2;
  { uint8_t c[31] = {0}, half[512]; memset(half, 0x77, sizeof half);
    msc_put_le32(c, 0x43425355u); msc_put_le32(c + 8, 1024); c[14] = 10; memcpy(c + 15, cb, 10);
    out_n = out_pos = in_n = 0; queue(c, 31); queue(half, 512);
    expect("a reset after the first of two sectors written: that one is on the disk, no CSW", step() < 0 && in_n == 0 && disk[20][9] == 0x77 && disk[21][9] == 0); }
  memset(cb, 0, sizeof cb);
  cmd(0, 0, cb, 6, NULL);
  expect("the command after it: passed", in_n == 1 && csw_ok() && status() == 0);
  cb[0] = 0x28;
  cmd(0, 0, cb, 10, NULL);
  expect("READ of no sectors: passed, not a phase error", in_n == 1 && csw_ok() && status() == 0);
  // No card
  m.sectors = 0;
  memset(cb, 0, sizeof cb);
  cmd(0, 0, cb, 6, NULL);
  expect("no card: not ready", status() == 1);
  sense(MSC_NOT_READY, MSC_ASC_NO_MEDIUM, "no card");
  m.sectors = SECTORS;
  // Eject
  cb[0] = 0x35; cmd(0, 0, cb, 10, NULL);
  expect("SYNCHRONIZE CACHE: passed, the card synced", status() == 0 && syncs == 1);
  memset(cb, 0, sizeof cb); cb[0] = 0x1B; cb[4] = 0x02;
  expect("START STOP UNIT with eject: the step says ejected", cmd(0, 0, cb, 6, NULL) == 1 && status() == 0 && m.ejected && syncs == 2);
  memset(cb, 0, sizeof cb);
  cmd(0, 0, cb, 6, NULL);
  expect("after the eject: not ready", status() == 1);
  printf("%d checks, %d failed\n", checks, fails);
  printf("%s\n", fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
