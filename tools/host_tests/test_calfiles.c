/* GrimoireVNA: host test of calibration files, firmware/storage/calfiles.c (T043). GPL v3 or later. */
// The real FatFs on a RAM disk (an 8 MB FAT16 image made by mkfs.vfat, see the Makefile):
//   - an empty card lists nothing; saving makes GRIMOIRE/CAL/CAL00001.GVC, CAL00002.GVC, ...;
//   - listing checks every record: a flipped byte, a cut-short file, a foreign file are not
//     readable; reading points gives back what was saved;
//   - SLOTn.GVC from `save n`, replaced in place; replacing a CALnnnnn removes the old one;
//   - a power cut after any sector write of a save, then a start (cleanup): the card holds the
//     old calibration or the new one, whole, and never a readable wrong one.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "ch.h"
#include "nanovna.h"
#include "diskio.h"

pixel_t spi_buffer[SPI_BUFFER_SIZE];
int plot_printf(char *str, int size, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  int n = vsnprintf(str, size, fmt, ap);
  va_end(ap);
  return n;
}

//------------------------------------------------------------------------------
// The card: an image in RAM; after `budget` sector writes the power is gone (writes are lost)
//------------------------------------------------------------------------------
#define SECTOR 512
static uint8_t *disk, *pristine;
static size_t disk_size;
static long budget = -1, writes;
DSTATUS disk_initialize(BYTE pdrv) { (void)pdrv; return 0; }
DSTATUS disk_status(BYTE pdrv) { (void)pdrv; return 0; }
DRESULT disk_read(BYTE pdrv, BYTE *buf, LBA_t sector, UINT count) {
  (void)pdrv;
  if ((sector + count) * SECTOR > disk_size) return RES_PARERR;
  memcpy(buf, disk + sector * SECTOR, count * SECTOR);
  return RES_OK;
}
DRESULT disk_write(BYTE pdrv, const BYTE *buf, LBA_t sector, UINT count) {
  (void)pdrv;
  if ((sector + count) * SECTOR > disk_size) return RES_PARERR;
  for (UINT i = 0; i < count; i++) {
    writes++;
    if (budget == 0) continue;                // the power is gone
    if (budget > 0) budget--;
    memcpy(disk + (sector + i) * SECTOR, buf + i * SECTOR, SECTOR);
  }
  return RES_OK;
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buf) {
  (void)pdrv;
  if (cmd == GET_SECTOR_COUNT) *(LBA_t *)buf = disk_size / SECTOR;
  if (cmd == GET_SECTOR_SIZE) *(WORD *)buf = SECTOR;
  if (cmd == GET_BLOCK_SIZE) *(DWORD *)buf = 1;
  return RES_OK;
}
DWORD get_fattime(void) { return 0x5B930000u; }   // 2025-12-19

#undef strchr                                 // ff.c defines its own
#include "ff.c"
#include "ffunicode.c"
#include "crc32.c"
#include "gvc1.c"
static bool battery_low;
bool battery_save_ok(void) { return !battery_low; }
#define CALFILES_UID
void calfiles_unit_id(uint8_t id[12]) { for (int i = 0; i < 12; i++) id[i] = (uint8_t)(i + 1); }
#include "calfiles.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static void term(uint16_t k, calfile_point_t out, void *ctx) {
  int seed = *(int *)ctx;
  for (int t = 0; t < CALFILE_TERMS; t++) { out[t][0] = seed + t + k * 0.001f; out[t][1] = -seed - t - k * 0.002f; }
}
static calfile_head_t head_of(uint32_t lo, uint32_t hi, uint16_t points) {
  calfile_head_t h;
  memset(&h, 0, sizeof h);
  h.lo = lo; h.hi = hi; h.points = points; h.steps = 0x0F; h.kind = 1; h.clock_chip = 1; h.made_at = get_fattime();
  calfiles_unit_id(h.unit_id);
  return h;
}
static int count_readable(calfile_entry_t *e, int n) { int r = 0; for (int i = 0; i < n; i++) r += e[i].readable; return r; }
static const calfile_entry_t *find(calfile_entry_t *e, int n, const char *name) {
  for (int i = 0; i < n; i++) if (!strcmp(e[i].name, name)) return &e[i];
  return NULL;
}
// The seed a file's points were made with, from its point 0
static int seed_of(const char *name) {
  calfile_point_t p;
  if (calfiles_read_points(name, 0, 1, &p) != CALFILES_OK) return -1;
  return (int)(p[0][0] + 0.5f);
}

static void reboot(void) { budget = -1; f_mount(NULL, "", 0); }

static void basics(void) {
  printf("saving, listing, reading\n");
  calfile_entry_t e[16];
  CHECK(calfiles_list(e, 16) == 0 && calfiles_cleanup() == 0, "an empty card: no calibrations, nothing to clean up");
  calfile_head_t h = head_of(1500000, 31000000, 201);
  int seed = 10;
  char name[CALFILE_NAME_MAX];
  CHECK(calfiles_save(&h, term, &seed, NULL, -1, name) == CALFILES_OK && !strcmp(name, "CAL00001.GVC"), "the first is CAL00001.GVC (%s)", name);
  seed = 20;
  CHECK(calfiles_save(&h, term, &seed, NULL, -1, name) == CALFILES_OK && !strcmp(name, "CAL00002.GVC"), "the next CAL00002.GVC (%s)", name);
  int n = calfiles_list(e, 16);
  CHECK(n == 2 && count_readable(e, n) == 2 && !memcmp(&e[0].head, &h, sizeof h), "both listed, readable, with their head");
  calfile_point_t p[3], q[3];
  term(100, q[0], &seed); term(101, q[1], &seed); term(102, q[2], &seed);
  CHECK(calfiles_read_points("CAL00002.GVC", 100, 3, p) == CALFILES_OK && !memcmp(p, q, sizeof p), "points 100-102 read back as saved");
  CHECK(calfiles_read_points("CAL00002.GVC", 200, 2, p) == CALFILES_BAD, "points past the end are refused");
  FILINFO fi;
  CHECK(f_stat(CALFILES_DIR "/CAL00001.GVC", &fi) == FR_OK && fi.fsize == 16 + 32 + 201 * 40, "a file is 16 + 32 + 40 bytes a point (%u)", (unsigned)fi.fsize);

  // Replacing
  seed = 30;
  CHECK(calfiles_save(&h, term, &seed, "CAL00001.GVC", -1, name) == CALFILES_OK && !strcmp(name, "CAL00003.GVC"), "a replacement takes the next number");
  n = calfiles_list(e, 16);
  CHECK(n == 2 && !find(e, n, "CAL00001.GVC") && find(e, n, "CAL00003.GVC"), "and the one it replaced is gone");
  seed = 40; calfiles_save(&h, term, &seed, NULL, 0, name);
  seed = 50;
  CHECK(calfiles_save(&h, term, &seed, NULL, 0, name) == CALFILES_OK && !strcmp(name, "SLOT0.GVC") && seed_of("SLOT0.GVC") == 50,
        "save 0 twice: one SLOT0.GVC, the newer");
  CHECK(calfiles_delete("CAL00002.GVC") == CALFILES_OK && calfiles_list(e, 16) == 2, "delete");
  battery_low = true;
  long w0 = writes;
  CHECK(calfiles_save(&h, term, &seed, NULL, -1, name) == CALFILES_LOW_BATTERY && writes == w0 && calfiles_list(e, 16) == 2,
        "battery too low: the save is refused before anything is written (T049)");
  battery_low = false;

  // Records that do not check
  FIL *f = fs_file;
  f_open(f, CALFILES_DIR "/CAL00003.GVC", FA_OPEN_EXISTING | FA_WRITE | FA_READ);
  f_lseek(f, 16 + 32 + 40 * 7 + 3);
  UINT put; uint8_t b = 0x5A; f_write(f, &b, 1, &put); f_close(f);
  f_open(f, CALFILES_DIR "/CAL00009.GVC", FA_CREATE_ALWAYS | FA_WRITE);
  gvc1_header_t gh; gvc1_seal(&gh, GVC1_KIND_CAL, &h, sizeof h);
  f_write(f, &gh, sizeof gh, &put); f_write(f, &h, sizeof h, &put); f_close(f);     // a head, no points
  f_open(f, CALFILES_DIR "/DIPSTICK.GVC", FA_CREATE_ALWAYS | FA_WRITE);
  f_write(f, "50KHZ-TO-900MHZ", 15, &put); f_close(f);
  n = calfiles_list(e, 16);
  const calfile_entry_t *a = find(e, n, "CAL00003.GVC"), *c = find(e, n, "CAL00009.GVC"), *d = find(e, n, "DIPSTICK.GVC");
  CHECK(a && !a->readable && c && !c->readable && d && !d->readable && find(e, n, "SLOT0.GVC")->readable,
        "a flipped byte, a record cut short and a foreign file are listed but not readable; the rest are");
}

// The full range's file, saved in five parts of a 1,001-point calibration
static int save_full(int seed, int parts) {
  calfile_head_t h = head_of(100000, 900000000, 1001);
  int r = CALFILES_OK;
  for (int k = 0; k < parts && r == CALFILES_OK; k++) r = calfiles_save_part(&h, (uint16_t)(200 * k), k == 4 ? 201 : 200, term, &seed);
  return r;
}
static void full_range(void) {
  printf("a calibration saved in parts\n");
  calfile_entry_t e[16];
  CHECK(save_full(60, 5) == CALFILES_OK, "five parts saved");
  int n = calfiles_list(e, 16);
  const calfile_entry_t *f = find(e, n, CALFILES_FULL);
  FILINFO fi;
  CHECK(f && f->readable && f->head.points == 1001 && f_stat(CALFILES_DIR "/" CALFILES_FULL, &fi) == FR_OK && fi.fsize == 16 + 32 + 1001 * 40, "listed and readable, 1,001 points");
  calfile_point_t p[4], q[4];
  int seed = 60, wrong = 0;
  CHECK(calfiles_points_open(CALFILES_FULL) == CALFILES_OK, "opened once for many reads");
  for (int k = 0; k + 4 <= 1001; k += 199) {   // over every seam between two parts
    for (int i = 0; i < 4; i++) term((uint16_t)(k + i), q[i], &seed);
    if (calfiles_points_get((uint16_t)k, 4, p) != CALFILES_OK || memcmp(p, q, sizeof p)) wrong++;
  }
  term(1000, q[0], &seed);
  CHECK(!wrong && calfiles_points_get(1000, 1, p) == CALFILES_OK && !memcmp(p[0], q[0], sizeof p[0]), "its points as saved, over the seams too");
  CHECK(calfiles_points_get(1000, 2, p) == CALFILES_BAD, "past the end: refused");
  calfiles_points_close();
  calfile_head_t h = head_of(100000, 900000000, 1001);
  seed = 70;
  CHECK(calfiles_save_part(&h, 0, 200, term, &seed) == CALFILES_OK && calfiles_save_part(&h, 400, 200, term, &seed) == CALFILES_BAD &&
        calfiles_save_part(&h, 200, 200, term, &seed) == CALFILES_BAD, "a part left out: the rest refused");
  CHECK(seed_of(CALFILES_FULL) == 60, "the old one still there");
  CHECK(calfiles_cleanup() == 1 && seed_of(CALFILES_FULL) == 60, "a start removes what was begun");
  battery_low = true;
  CHECK(save_full(80, 5) == CALFILES_LOW_BATTERY && seed_of(CALFILES_FULL) == 60, "battery too low: refused, the old one kept");
  battery_low = false;

  // A power cut after each sector write (every 7th, and the last ones, where the names change)
  memcpy(pristine, disk, disk_size);
  reboot(); writes = 0; save_full(7, 5);
  long total = writes;
  int bad = 0, old_n = 0, new_n = 0;
  for (long cut = 0; cut <= total; cut += cut < total - 20 ? 7 : 1) {
    memcpy(disk, pristine, disk_size); reboot();
    budget = cut; save_full(7, 5); reboot();
    calfiles_cleanup();
    int s = seed_of(CALFILES_FULL);
    n = calfiles_list(e, 16);
    const calfile_entry_t *a = find(e, n, CALFILES_FULL);
    if (!a || !a->readable || (s != 60 && s != 7)) bad++; else if (s == 7) new_n++; else old_n++;
  }
  CHECK(!bad && old_n && new_n, "power cut anywhere in %ld writes: the old calibration (%d) or the new (%d), never neither (%d)", total, old_n, new_n, bad);
}

// A power cut after each sector write of one save, then a start
static void power_cuts(const char *what, const char *replace, int slot, const char *old_name, const char *new_prefix) {
  calfile_head_t h = head_of(45000000, 475000000, 101);
  memcpy(disk, pristine, disk_size);
  reboot();
  writes = 0;
  int seed = 7;
  char name[CALFILE_NAME_MAX];
  calfiles_save(&h, term, &seed, replace, slot, name);
  long total = writes;
  int bad = 0, neither = 0, old_n = 0, new_n = 0;
  for (long cut = 0; cut <= total; cut++) {
    memcpy(disk, pristine, disk_size);
    reboot();
    budget = cut;
    calfiles_save(&h, term, &seed, replace, slot, name);
    reboot();
    calfiles_cleanup();
    calfile_entry_t e[16];
    int n = calfiles_list(e, 16);
    bool has_old = false, has_new = false;
    for (int i = 0; i < n; i++) {
      if (!e[i].readable) continue;
      int s = seed_of(e[i].name);
      if (!strcmp(e[i].name, old_name) && s == 3) has_old = true;
      else if (!strncmp(e[i].name, new_prefix, strlen(new_prefix)) && s == 7) has_new = true;
      else if (s != 3) bad++;                         // a readable calibration that is neither
    }
    if (!has_old && !has_new) neither++;
    old_n += has_old; new_n += has_new;
  }
  CHECK(bad == 0 && neither == 0, "%s, a cut after each of %ld writes: always the old or the new, whole (old %d, new %d)",
        what, total, old_n, new_n);
}

// Band calibrations (bulk): their own folder, one a band, not in the list; the spool
static int bands_seen, band_ids[40];
static void seen(int b, const calfile_head_t *h, void *ctx) { (void)h; (void)ctx; band_ids[bands_seen++] = b; }
static void bands(void) {
  printf("band calibrations and the spool\n");
  calfile_head_t h = head_of(13825000, 14525000, 201);
  h.kind = 5;
  int seed = 7;
  calfile_entry_t e[16];
  int listed = calfiles_list(e, 16);
  bands_seen = 0;
  CHECK(calfiles_bands(seen, NULL) == 0, "no band files yet");
  CHECK(calfiles_save_band(5, &h, term, &seed) == CALFILES_OK && calfiles_save_band(12, &h, term, &seed) == CALFILES_OK,
        "bands 5 and 12 saved");
  CHECK(calfiles_list(e, 16) == listed, "not in the calibration list");
  bands_seen = 0;
  CHECK(calfiles_bands(seen, NULL) == 2 && band_ids[0] + band_ids[1] == 17, "both found, by band id");
  char name[16];
  calfiles_band_name(5, name);
  calfile_head_t back;
  CHECK(!strcmp(name, "BANDS/B05.GVC") && seed_of(name) == 7 && calfiles_read_head(name, &back) == CALFILES_OK &&
        !memcmp(&back, &h, sizeof h), "B05.GVC: its points and head read back");
  seed = 8;
  CHECK(calfiles_save_band(5, &h, term, &seed) == CALFILES_OK && seed_of(name) == 8, "band 5 again: replaced, band 12 untouched");
  bands_seen = 0;
  CHECK(calfiles_bands(seen, NULL) == 2, "still two band files");
  float a[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, b[8];
  CHECK(calfiles_spool(true, 4096, a, sizeof a) == CALFILES_OK && calfiles_spool(true, 0, a, 16) == CALFILES_OK &&
        calfiles_spool(false, 4096, b, sizeof b) == CALFILES_OK && !memcmp(a, b, sizeof a), "the spool keeps readings at their offsets");
  reboot();
  calfiles_cleanup();
  CHECK(calfiles_spool(false, 0, b, 16) == CALFILES_IO, "a start removes a spool left by a cut");
  calfiles_spool(true, 0, a, 16);
  calfiles_spool_drop();
  CHECK(calfiles_spool(false, 0, b, 16) == CALFILES_IO, "dropped: gone");
  bands_seen = 0;
  CHECK(calfiles_bands_delete() == CALFILES_OK && calfiles_bands(seen, NULL) == 0, "every band file deleted");
}

int main(int argc, char **argv) {
  if (argc != 2) { printf("usage: calfiles card.img\n"); return 2; }
  FILE *img = fopen(argv[1], "rb");
  if (!img) { perror(argv[1]); return 2; }
  fseek(img, 0, SEEK_END); disk_size = (size_t)ftell(img); fseek(img, 0, SEEK_SET);
  disk = malloc(disk_size); pristine = malloc(disk_size);
  if (!disk || !pristine || fread(pristine, 1, disk_size, img) != disk_size) return 2;
  fclose(img);
  memcpy(disk, pristine, disk_size);          // a blank card
  basics();
  bands();

  static uint8_t *blank; blank = malloc(disk_size); memcpy(blank, pristine, disk_size);
  memcpy(disk, pristine, disk_size); reboot();
  full_range();
  memcpy(pristine, blank, disk_size); free(blank);

  // The card each power cut starts from: an old calibration (seed 3) in SLOT2 and CAL00001..5
  memcpy(disk, pristine, disk_size);
  reboot();
  calfile_head_t h = head_of(45000000, 475000000, 101);
  int seed = 3;
  char name[CALFILE_NAME_MAX];
  calfiles_save(&h, term, &seed, NULL, 2, name);
  for (int i = 0; i < 5; i++) calfiles_save(&h, term, &seed, NULL, -1, name);
  memcpy(pristine, disk, disk_size);
  printf("power cuts\n");
  power_cuts("save 2 over SLOT2", NULL, 2, "SLOT2.GVC", "SLOT2");
  power_cuts("a new calibration replacing CAL00005", "CAL00005.GVC", -1, "CAL00005.GVC", "CAL00006");
  printf("%s: %d of %d checks failed\n", fails ? "FAILED" : "ALL PASSED", fails, checks);
  return fails != 0;
}
