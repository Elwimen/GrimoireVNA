/* GrimoireVNA: the font store (T141). GPL v3 or later. See CREDITS.md. */
// See fontstore.h. The file format is contracts/storage-format.md "Font file (GVF1)"; fontfile.c
// checks an image of one.
#include <string.h>
#include "fontstore.h"
#include "fontfile.h"
#include "crc32.h"

#define HEAD   32                            // the file's header
#define CHUNK  256                           // bytes read from the card at a time
#define FPAGE  2048                          // the flash's erase unit

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

int fontstore_mount(const gvc1_flash_t *fl, uint32_t addr, uint32_t size, uint16_t table_version, font_t *fonts, int max) {
  int count = 0;
  char code[5];
  if (fontfile_map(fl->map(addr), size, table_version, fonts, max, &count, code) != FONTFILE_OK) return 0;
  return count;
}

void fontstore_code(const gvc1_flash_t *fl, uint32_t addr, char code[5]) {
  const uint8_t *a = fl->map(addr);
  code[0] = 0;
  if (memcmp(a, "GVF1", 4)) return;
  memcpy(code, a + 8, 4);
  code[4] = 0;
}

// The CRC of the file as the format defines it: over the whole file, its own field taken as 0
static uint32_t crc_part(uint32_t crc, uint32_t off, const uint8_t *p, uint32_t n) {
  static const uint8_t zero[4] = { 0, 0, 0, 0 };
  for (uint32_t i = 0; i < n; ) {
    uint32_t o = off + i;
    if (o >= 16 && o < 20) { crc = crc32_update(crc, zero, 1); i++; continue; }
    uint32_t run = o < 16 ? 16 - o : n - i;      // up to the CRC field, or to the end
    if (run > n - i) run = n - i;
    crc = crc32_update(crc, p + i, run);
    i += run;
  }
  return crc;
}

fontstore_res_t fontstore_install(const gvc1_flash_t *fl, uint32_t addr, uint32_t size, uint16_t table_version,
                                  const fontstore_src_t *src) {
  uint16_t buf[CHUNK / 2];
  uint8_t *b = (uint8_t *)buf;
  uint8_t head[HEAD];
  uint32_t n = src->size;
  if (n < HEAD) return FONTSTORE_BAD_FILE;
  if (n > size) return FONTSTORE_TOO_BIG;
  if (!src->read(src->ctx, 0, head, HEAD)) return FONTSTORE_READ;
  if (memcmp(head, "GVF1", 4) || rd16(head + 4) != FONTFILE_FORMAT || rd32(head + 12) != n) return FONTSTORE_BAD_FILE;
  if (rd16(head + 6) != table_version) return FONTSTORE_TABLE;
  // Installed already: the area maps (its own CRC right) with this very header
  char code[5];
  int count;
  const uint8_t *area = fl->map(addr);
  if (fontfile_map(area, size, table_version, NULL, 0, &count, code) == FONTFILE_OK && !memcmp(area, head, HEAD))
    return FONTSTORE_SAME;
  // The whole file checked on the card before anything is erased
  uint32_t crc = 0;
  for (uint32_t off = 0; off < n; off += CHUNK) {
    uint32_t k = n - off < CHUNK ? n - off : CHUNK;
    if (!src->read(src->ctx, off, b, k)) return FONTSTORE_READ;
    crc = crc_part(crc, off, b, k);
  }
  if (crc != rd32(head + 16)) return FONTSTORE_BAD_FILE;
  if (fl->power_ok && !fl->power_ok()) return FONTSTORE_LOW_BATTERY;
  // Erase, and write it all but the magic
  fl->erase(addr, (n + FPAGE - 1) / FPAGE * FPAGE);
  for (uint32_t off = 0; off < n; off += CHUNK) {
    uint32_t k = n - off < CHUNK ? n - off : CHUNK;
    if (!src->read(src->ctx, off, b, k)) return FONTSTORE_READ;
    if (k & 1) b[k++] = 0xFF;                   // an odd end: the last half-word's high byte erased
    uint32_t skip = off == 0 ? 4 : 0;           // the magic last
    fl->program(addr + off + skip, buf + skip / 2, (k - skip) / 2);
  }
  // What flash holds, with the magic it will get
  crc = crc_part(crc32_update(0, "GVF1", 4), 4, area + 4, n - 4);
  if (memcmp(area + 4, head + 4, HEAD - 4) || crc != rd32(head + 16)) return FONTSTORE_VERIFY;
  static const uint16_t magic[2] = { 'G' | ('V' << 8), 'F' | ('1' << 8) };
  fl->program(addr, magic, 2);
  if (fontfile_map(area, size, table_version, NULL, 0, &count, code) != FONTFILE_OK) return FONTSTORE_VERIFY;
  return FONTSTORE_OK;
}

#ifndef FONTSTORE_CORE_ONLY
//------------------------------------------------------------------------------
// The unit: the font file on the card, the font area of flash, the screens' font set
//------------------------------------------------------------------------------
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "memmap.h"
#include "fontset.h"
#include "text_table.h"

#define FONTS_FILE "GRIMOIRE/FONTS/BASE.GVF"

static void fl_erase(uint32_t a, uint32_t n) { flash_erase_pages(a, n); }
static void fl_program(uint32_t a, const uint16_t *d, uint32_t n) { flash_program_half_words(a, d, n); }
static const uint8_t *fl_map(uint32_t a) { return (const uint8_t *)a; }
static const gvc1_flash_t font_flash = { fl_erase, fl_program, fl_map, battery_save_ok };

static bool card_read(void *ctx, uint32_t off, void *buf, uint32_t n) {
  FIL *f = ctx;
  UINT got;
  return f_lseek(f, off) == FR_OK && f_read(f, buf, n, &got) == FR_OK && got == n;
}

static font_t installed[F_COUNT];

fontstore_res_t fontstore_start(void) {
  fontstore_res_t r = FONTSTORE_READ;
  if (f_mount(fs_volume, "", 1) == FR_OK && f_open(fs_file, FONTS_FILE, FA_OPEN_EXISTING | FA_READ) == FR_OK) {
    fontstore_src_t s = { (uint32_t)f_size(fs_file), card_read, fs_file };
    r = fontstore_install(&font_flash, MM_FONTS_BASE, MM_FONTS_SIZE, TEXT_TABLE_VERSION, &s);
    f_close(fs_file);
  }
  int n = fontstore_mount(&font_flash, MM_FONTS_BASE, MM_FONTS_SIZE, TEXT_TABLE_VERSION, installed, F_COUNT);
  fontset_use(n == F_COUNT ? installed : NULL, F_COUNT);
  return r;
}
#endif
