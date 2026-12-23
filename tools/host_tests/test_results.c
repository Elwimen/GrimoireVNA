/* GrimoireVNA: host test of saved results, firmware/storage/results.c (T063). GPL v3 or later. */
// The real FatFs on a RAM disk (the 8 MB FAT16 image of test_calfiles):
//   - no card: nothing saved, nothing listed; an empty card lists nothing;
//   - saving makes GRIMOIRE/RESULTS/RES00001.GVC, RES00002.GVC, ... and reads back what was saved;
//   - the list is newest first, and the newest max when there are more; a deleted one is gone and
//     its number is not given again while a higher one is there;
//   - a flipped byte, a foreign file: not readable;
//   - a battery too low to finish: nothing written;
//   - a power cut after any sector write of a save, then a start (cleanup): the card holds the
//     results before it, or those and the new one whole, and never a readable wrong one.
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

#define SECTOR 512
static uint8_t *disk, *pristine;
static size_t disk_size;
static long budget = -1, writes;
static bool no_card;
DSTATUS disk_initialize(BYTE pdrv) { (void)pdrv; return no_card ? STA_NODISK | STA_NOINIT : 0; }
DSTATUS disk_status(BYTE pdrv) { (void)pdrv; return no_card ? STA_NODISK | STA_NOINIT : 0; }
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
    if (budget == 0) continue;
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
DWORD get_fattime(void) { return 0x5B930000u; }

#undef strchr
#include "ff.c"
#include "ffunicode.c"
#include "crc32.c"
static bool battery_low;
bool battery_save_ok(void) { return !battery_low; }
#include "results.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static result_t sample(int seed) {
  result_t r;
  memset(&r, 0, sizeof r);
  r.band = (uint8_t)(seed % 26); r.curve_n = RESULT_CURVE; r.best_swr100 = (uint16_t)(110 + seed);
  r.band_lo = 14000000; r.band_hi = 14350000; r.sweep_lo = 13825000; r.sweep_hi = 14525000;
  r.f_best = 14074000 + (uint32_t)seed; r.saved_at = 0x5B930000u + (uint32_t)seed;
  for (int i = 0; i < RESULT_CURVE; i++) r.curve[i] = (uint16_t)(100 + (i - 20) * (i - 20) + seed);
  return r;
}
static bool same(const result_t *a, const result_t *b) { return !memcmp(a, b, sizeof *a); }
static void reboot(void) { f_mount(NULL, "", 0); }
static bool file_there(const char *p) { FILINFO fi; return f_stat(p, &fi) == FR_OK; }

static void basics(void) {
  printf("saving and listing\n");
  uint32_t nums[8];
  result_t r = sample(1), back;
  no_card = true;
  CHECK(results_save(&r) == RESULTS_NO_CARD && results_numbers(nums, 8) == RESULTS_NO_CARD, "no card: not saved, not listed");
  no_card = false; reboot();
  CHECK(results_numbers(nums, 8) == 0, "an empty card: nothing listed");
  for (int i = 1; i <= 5; i++) { r = sample(i); results_save(&r); }
  CHECK(r.seq == 5 && file_there("GRIMOIRE/RESULTS/RES00005.GVC"), "five saved: RES00001 to RES00005.GVC");
  int n = results_numbers(nums, 8);
  CHECK(n == 5 && nums[0] == 5 && nums[4] == 1, "listed newest first (%d: %u .. %u)", n, (unsigned)nums[0], (unsigned)nums[n - 1]);
  n = results_numbers(nums, 3);
  CHECK(n == 3 && nums[0] == 5 && nums[1] == 4 && nums[2] == 3, "with room for 3: the newest 3");
  result_t want = sample(3); want.seq = 3;
  CHECK(results_read(3, &back) == RESULTS_OK && same(&back, &want), "read back as saved");
  CHECK(results_delete(5) == RESULTS_OK && results_read(5, &back) == RESULTS_BAD && results_numbers(nums, 8) == 4, "deleted: gone");
  r = sample(6); results_save(&r);
  CHECK(r.seq == 5, "the next number after a delete: one past the highest there (5)");
  results_delete(2); r = sample(7); results_save(&r);
  CHECK(r.seq == 6, "a gap below the highest is not filled (6)");

  printf("refusals\n");
  FIL *f = fs_file;
  UINT put;
  uint8_t junk[176] = { 'G', 'V', 'C', '1' };
  f_open(f, "GRIMOIRE/RESULTS/RES00090.GVC", FA_CREATE_ALWAYS | FA_WRITE); f_write(f, junk, sizeof junk, &put); f_close(f);
  CHECK(results_read(90, &back) == RESULTS_BAD, "a foreign file: not readable");
  f_open(f, "GRIMOIRE/RESULTS/RES00004.GVC", FA_OPEN_EXISTING | FA_READ | FA_WRITE); f_lseek(f, 60);
  uint8_t b; UINT got; f_read(f, &b, 1, &got); b ^= 0x10; f_lseek(f, 60); f_write(f, &b, 1, &put); f_close(f);
  CHECK(results_read(4, &back) == RESULTS_BAD, "a flipped byte: not readable (the CRC)");
  battery_low = true; long w = writes; r = sample(8);
  CHECK(results_save(&r) == RESULTS_LOW_BATTERY && writes == w, "the battery too low: refused, nothing written");
  battery_low = false;

  printf("what power cuts left\n");
  FILINFO fi;
  r = sample(8); results_save(&r);                          // a whole one, its rename undone: the cut came just before it
  char was[40], tmp[40];
  snprintf(was, sizeof was, "GRIMOIRE/RESULTS/RES%05u.GVC", (unsigned)r.seq);
  snprintf(tmp, sizeof tmp, "GRIMOIRE/RESULTS/RES%05u.TMP", (unsigned)r.seq);
  f_rename(was, tmp);
  f_open(f, "GRIMOIRE/RESULTS/RES00200.TMP", FA_CREATE_ALWAYS | FA_WRITE); f_write(f, junk, 50, &put); f_close(f);
  f_open(f, "GRIMOIRE/RESULTS/RESABCDE.TMP", FA_CREATE_ALWAYS | FA_WRITE); f_write(f, junk, 50, &put); f_close(f);
  CHECK(results_cleanup() == 2, "two of ours cleaned up in one go");
  CHECK(results_read(r.seq, &back) == RESULTS_OK && same(&back, &r), "the whole one is a result again");
  CHECK(f_stat("GRIMOIRE/RESULTS/RES00200.TMP", &fi) != FR_OK, "the cut-short one is gone");
  CHECK(f_stat("GRIMOIRE/RESULTS/RESABCDE.TMP", &fi) == FR_OK, "a file that is not ours stays");
  CHECK(results_cleanup() == 0, "nothing left to do");
}

int main(int argc, char **argv) {
  if (argc != 2) { printf("usage: results card.img\n"); return 2; }
  FILE *img = fopen(argv[1], "rb");
  if (!img) { perror(argv[1]); return 2; }
  fseek(img, 0, SEEK_END); disk_size = (size_t)ftell(img); fseek(img, 0, SEEK_SET);
  disk = malloc(disk_size); pristine = malloc(disk_size);
  if (!disk || !pristine || fread(pristine, 1, disk_size, img) != disk_size) return 2;
  fclose(img);
  memcpy(disk, pristine, disk_size);
  basics();

  printf("power cuts\n");
  memcpy(disk, pristine, disk_size); reboot();
  result_t r;
  for (int i = 1; i <= 3; i++) { r = sample(i); results_save(&r); }
  memcpy(pristine, disk, disk_size);
  long w0 = writes; reboot(); r = sample(9); results_save(&r); long total = writes - w0;
  int tried = 0, wrong = 0, whole = 0;
  for (long cut = 0; cut <= total; cut++) {
    memcpy(disk, pristine, disk_size); reboot();
    budget = cut; r = sample(9); results_save(&r); budget = -1;
    reboot(); results_cleanup(); reboot();
    tried++;
    uint32_t nums[8]; result_t back;
    int n = results_numbers(nums, 8);
    for (int i = 0; i < n; i++) {
      if (results_read(nums[i], &back) != RESULTS_OK) continue;
      result_t want = sample(nums[i] <= 3 ? (int)nums[i] : 9); want.seq = nums[i];
      if (!same(&back, &want)) wrong++;
    }
    if (n == 4) whole++;
    if (n < 3) wrong++;
  }
  CHECK(wrong == 0, "cut after each of a save's %ld sector writes: the old three always there, nothing readable wrong", total);
  CHECK(whole > 0, "and the new one whole in %d of %d", whole, tried);

  free(disk); free(pristine);
  printf("%d checks, %d failed\n%s\n", checks, fails, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
