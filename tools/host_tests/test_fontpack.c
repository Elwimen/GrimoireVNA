/* GrimoireVNA: host test of font files, firmware/ui/fontfile.c (T031). GPL v3 or later. */
// The Makefile packs build/fontgen/BASE.GVF (English) and DE.GVF (with the German letters) with
// tools/fontgen, from the same run as the compiled fonts.c. This test maps the files with the
// firmware's fontfile_map() and checks that each font draws exactly as its compiled twin, that the
// German file carries its letters, and that damaged or foreign files are refused.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.c"
#include "text.c"
#include "text_table.c"
#include "text_keys.c"
#include "text_help.c"
#include "crc32.c"
#include "fontfile.c"
#include "fonts.c"

static int fails = 0;
#define CHECK(cond, ...) do { int ok_ = (cond); printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static const font_t *const compiled[] = {
  &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
  &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72,
};
#define N (int)(sizeof compiled / sizeof compiled[0])

static uint8_t *load(const char *path, uint32_t *len) {
  FILE *f = fopen(path, "rb");
  if (!f) { perror(path); exit(1); }
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(n + 16);                     // malloc: aligned like the font area in flash
  if (fread(b, 1, n, f) != (size_t)n) { perror(path); exit(1); }
  fclose(f);
  *len = (uint32_t)n;
  return b;
}

static uint32_t mem[(GFX_MEMORY + (sizeof(void *) - 4) * 2 * GFX_MAX_PRIMS) / 4 + 64];
static uint32_t frame_hash;
static void hash_band(int y, int h, const uint16_t *buf) {
  (void)y;
  for (int i = 0; i < h * gfx_width(); i++) { frame_hash = (frame_hash ^ (buf[i] & 0xFF)) * 16777619u; frame_hash = (frame_hash ^ (buf[i] >> 8)) * 16777619u; }
}
// The frame of every text of the table drawn in font f, hashed
static uint32_t draw_all_texts(const font_t *f) {
  static uint16_t buf[320 * 24];
  frame_hash = 2166136261u;
  for (int i = 0; i < T_COUNT; i += 20) {
    gfx_begin(0);
    for (int k = i, y = 0; k < T_COUNT && k < i + 20; k++, y += 24) gfx_text(2, y, f, 0xFFFF, GFX_LEFT, text_en[k]);
    gfx_render(0, 480, buf, sizeof buf / 2, hash_band);
  }
  return frame_hash;
}

static fontfile_err_t map_copy(const uint8_t *img, uint32_t len, font_t *fonts, int *count) {
  char code[5];
  return fontfile_map(img, len, TEXT_TABLE_VERSION, fonts, N, count, code);
}

int main(void) {
  gfx_set_memory(mem, sizeof mem);
  uint32_t len, dlen;
  uint8_t *base = load("build/fontgen/BASE.GVF", &len);
  uint8_t *de = load("build/fontgen/DE.GVF", &dlen);

  printf("BASE.GVF (%u bytes)\n", len);
  font_t fonts[N]; int count = 0; char code[5];
  fontfile_err_t e = fontfile_map(base, len, TEXT_TABLE_VERSION, fonts, N, &count, code);
  CHECK(e == FONTFILE_OK && count == N && strcmp(code, "EN") == 0, "maps: %d fonts, language %s (result %d)", count, code, e);
  CHECK(len <= 40 * 1024, "fits the 40 KB font area");
  for (int i = 0; i < count; i++) {
    CHECK(fonts[i].height == compiled[i]->height && fonts[i].ascent == compiled[i]->ascent && fonts[i].rle == compiled[i]->rle,
          "font %d metrics as compiled (line %d)", i, fonts[i].height);
    CHECK(draw_all_texts(&fonts[i]) == draw_all_texts(compiled[i]), "font %d draws every text of the table as its compiled twin", i);
  }

  printf("DE.GVF (%u bytes)\n", dlen);
  font_t dfonts[N]; int dcount = 0;
  e = fontfile_map(de, dlen, TEXT_TABLE_VERSION, dfonts, N, &dcount, code);
  CHECK(e == FONTFILE_OK && dcount == N && strcmp(code, "DE") == 0 && dlen <= 40 * 1024, "maps: %d fonts, language %s, fits the area", dcount, code);
  CHECK(glyph_of(&dfonts[3], 0xE4) && glyph_of(&dfonts[3], 0xDF) && !glyph_of(&fonts[3], 0xE4),
        "text 13 has a-umlaut and sharp s in DE.GVF, not in BASE.GVF");

  printf("refusals\n");
  uint8_t *bad = malloc(len + 16);
  memcpy(bad, base, len); bad[len / 2] ^= 0x40;
  CHECK(map_copy(bad, len, fonts, &count) == FONTFILE_CRC && count == 0, "a flipped byte: the CRC");
  CHECK(map_copy(base, len - 1, fonts, &count) == FONTFILE_SHORT, "one byte short");
  CHECK(map_copy(base, 20, fonts, &count) == FONTFILE_SHORT, "shorter than the header");
  memcpy(bad, base, len); bad[0] = 'X';
  CHECK(map_copy(bad, len, fonts, &count) == FONTFILE_MAGIC, "another magic number");
  CHECK(fontfile_map(base, len, TEXT_TABLE_VERSION + 1, fonts, N, &count, code) == FONTFILE_TABLE_OTHER, "made for another text-table version");
  // A directory entry pointing outside the file, with the CRC made right again
  memcpy(bad, base, len);
  uint32_t far = len + 1000;
  memcpy(bad + 32 + 24 * 2 + 16, &far, 4);
  memset(bad + 16, 0, 4); uint32_t c = crc32_update(0, bad, len); memcpy(bad + 16, &c, 4);
  CHECK(map_copy(bad, len, fonts, &count) == FONTFILE_LAYOUT, "a font's bitmaps outside the file (CRC correct)");
  // A glyph range claiming more glyphs than the font has
  memcpy(bad, base, len);
  uint32_t or0; memcpy(&or0, bad + 32 + 8, 4);
  uint16_t big = 60000; memcpy(bad + or0 + 2, &big, 2);
  memset(bad + 16, 0, 4); c = crc32_update(0, bad, len); memcpy(bad + 16, &c, 4);
  CHECK(map_copy(bad, len, fonts, &count) == FONTFILE_LAYOUT, "a range past the font's glyphs (CRC correct)");

  printf("crc32\n");
  CHECK(crc32_update(0, "123456789", 9) == 0xCBF43926u, "the standard check value 0xCBF43926");

  free(bad); free(base); free(de);
  printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
