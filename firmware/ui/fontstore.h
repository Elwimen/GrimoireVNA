/* GrimoireVNA: the font store, fonts installed from the SD card into the font area (T141). GPL v3 or later. */
// FR-028, research R18, data-model.md "Font file and installed fonts". A font file made by
// tools/fontgen (GRIMOIRE/FONTS/BASE.GVF) is copied into the 40 KB font area of flash
// (platform/memmap.h), and the screens draw straight from it, card or not:
//   - the file is checked whole on the card first (header, text-table version, size, CRC): a
//     damaged or foreign file is refused and the installed fonts stay;
//   - the same file as installed is not written again;
//   - the install: erase, write the file with its 4-byte magic left erased, check the CRC of
//     what flash holds, then write the magic. A power cut before the magic leaves an area that
//     does not map: the fallback fonts are used and the install starts again at the next start;
//   - nothing is erased when the battery could not finish (as every save, T049).
// Installed fonts made for another text-table version are not used (FR-028: reinstall).
#ifndef FONTSTORE_H
#define FONTSTORE_H

#include <stdbool.h>
#include <stdint.h>
#include "font.h"
#include "gvc1.h"

// A font file to install: its size and a read of n bytes at off (false: the card failed)
typedef struct {
  uint32_t size;
  bool (*read)(void *ctx, uint32_t off, void *buf, uint32_t n);
  void *ctx;
} fontstore_src_t;

typedef enum {
  FONTSTORE_OK = 0,        // installed
  FONTSTORE_SAME,          // the area holds this file already: nothing written
  FONTSTORE_BAD_FILE,      // not a font file, or damaged: refused, the installed fonts kept
  FONTSTORE_TABLE,         // made for another text-table version: refused, kept
  FONTSTORE_TOO_BIG,       // larger than the area: refused, kept
  FONTSTORE_LOW_BATTERY,   // could not finish: refused, kept
  FONTSTORE_READ,          // the card failed (before the erase: kept; after it: none until the next install)
  FONTSTORE_VERIFY,        // flash does not hold what was written: none until the next install
} fontstore_res_t;

// The fonts installed in the area at addr (size bytes) for this text-table version: fills
// fonts[0..max) in role order and returns how many, or 0 (the fallback fonts)
int fontstore_mount(const gvc1_flash_t *fl, uint32_t addr, uint32_t size, uint16_t table_version, font_t *fonts, int max);
// The installed file's language code (EN, DE, ...), "" when the area holds none
void fontstore_code(const gvc1_flash_t *fl, uint32_t addr, char code[5]);
// Install src into the area, unless it holds that file already
fontstore_res_t fontstore_install(const gvc1_flash_t *fl, uint32_t addr, uint32_t size, uint16_t table_version,
                                  const fontstore_src_t *src);

// On the unit, at start in the sweep thread (the card's thread): install GRIMOIRE/FONTS/BASE.GVF
// when the card holds a new one, then use the installed fonts, or the fallback ones
fontstore_res_t fontstore_start(void);

#endif
