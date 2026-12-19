/* GrimoireVNA: reading a font file (T031, research R18). GPL v3 or later. */
// A font file (GVF1) is made on the PC by tools/fontgen --pack and installed into the font area
// of flash (T141). fontfile_map() checks an image of one and builds each font's font_t pointing
// into it, so the fonts are drawn straight from flash. The layout is in tools/fontgen/fontgen.py
// and contracts/storage-format.md "Font file".
#ifndef FONTFILE_H
#define FONTFILE_H

#include <stdint.h>
#include "font.h"

#define FONTFILE_FORMAT 1

typedef enum {
  FONTFILE_OK = 0,
  FONTFILE_SHORT,          // smaller than its header, or than the size it gives
  FONTFILE_MAGIC,          // not a GrimoireVNA font file
  FONTFILE_FORMAT_OTHER,   // made for another file format
  FONTFILE_TABLE_OTHER,    // made for another text-table version (FR-028: reinstall)
  FONTFILE_CRC,            // damaged
  FONTFILE_LAYOUT,         // a directory entry points outside the file, or is misaligned
} fontfile_err_t;

// Check img (len bytes) and fill fonts[role] for each of its fonts (at most max), roles in
// tools/fontgen's order. *count gets the number of fonts, *code the language code (4 chars + 0).
fontfile_err_t fontfile_map(const uint8_t *img, uint32_t len, uint16_t table_version,
                            font_t *fonts, int max, int *count, char code[5]);

#endif
