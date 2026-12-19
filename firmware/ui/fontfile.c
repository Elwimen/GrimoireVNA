/* GrimoireVNA: reading a font file (T031, research R18). GPL v3 or later. */
// See fontfile.h. Nothing in the file is trusted before it is checked: size, magic, format, the
// text-table version, the CRC, then every directory entry's counts and offsets against the file.
#include <string.h>
#include "fontfile.h"
#include "crc32.h"

#define HEAD 32
#define DIRENT 24

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

// [off, off + n) lies inside a file of len bytes and off is aligned to `align`
static int inside(uint32_t off, uint32_t n, uint32_t len, uint32_t align) {
  return off % align == 0 && off >= HEAD && off <= len && n <= len - off;
}

fontfile_err_t fontfile_map(const uint8_t *img, uint32_t len, uint16_t table_version,
                            font_t *fonts, int max, int *count, char code[5]) {
  *count = 0;
  if (len < HEAD) return FONTFILE_SHORT;
  if (memcmp(img, "GVF1", 4) != 0) return FONTFILE_MAGIC;
  if (u16(img + 4) != FONTFILE_FORMAT) return FONTFILE_FORMAT_OTHER;
  uint32_t size = u32(img + 12);
  if (size < HEAD || size > len) return FONTFILE_SHORT;
  // CRC over the whole file with its own field taken as zero
  static const uint8_t zero[4] = { 0, 0, 0, 0 };
  uint32_t crc = crc32_update(0, img, 16);
  crc = crc32_update(crc, zero, 4);
  crc = crc32_update(crc, img + 20, size - 20);
  if (crc != u32(img + 16)) return FONTFILE_CRC;
  if (u16(img + 6) != table_version) return FONTFILE_TABLE_OTHER;
  int n = u16(img + 20);
  if ((uint32_t)n * DIRENT > size - HEAD) return FONTFILE_LAYOUT;
  if (n > max) n = max;
  for (int i = 0; i < n; i++) {
    const uint8_t *d = img + HEAD + i * DIRENT;
    uint16_t nr = u16(d + 4), ng = u16(d + 6);
    uint32_t or_ = u32(d + 8), og = u32(d + 12), ob = u32(d + 16);
    if (d[0] != i || nr == 0 || ng == 0) return FONTFILE_LAYOUT;
    if (!inside(or_, (uint32_t)nr * sizeof(font_range_t), size, 4) ||
        !inside(og, (uint32_t)ng * sizeof(font_glyph_t), size, 4) || !inside(ob, 0, size, 1))
      return FONTFILE_LAYOUT;
    // Every range's glyphs and every glyph's bitmap start must lie inside the file
    const font_range_t *r = (const font_range_t *)(img + or_);
    for (int k = 0; k < nr; k++)
      if (r[k].last < r[k].first || (uint32_t)r[k].glyph + (r[k].last - r[k].first) >= ng) return FONTFILE_LAYOUT;
    const font_glyph_t *g = (const font_glyph_t *)(img + og);
    for (int k = 0; k < ng; k++)
      if (ob + g[k].off > size) return FONTFILE_LAYOUT;
    fonts[i] = (font_t){ g, img + ob, r, (uint8_t)nr, d[1], d[2], d[3] };
  }
  memcpy(code, img + 8, 4);
  code[4] = 0;
  *count = n;
  return FONTFILE_OK;
}
