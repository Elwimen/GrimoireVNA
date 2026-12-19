/* GrimoireVNA: host test of the fonts tools/fontgen makes (T028). GPL v3 or later. */
// The Makefile runs tools/fontgen/fontgen.py into build/fontgen, then builds this with the
// generated fonts.c and the firmware's gfx.c. It checks that the texts of the text table can be
// drawn without '?', that characters a typeface lacks came from Inter (Omega in the title font),
// that the accented Latin letters are there, that a character no font has falls back to '?',
// and that a glyph really draws (pixels set in a rendered frame).
#include <stdio.h>
#include <string.h>
#include "gfx.c"
#include "text.c"
#include "text_table.c"
#include "fonts.c"

static int fails = 0;
#define CHECK(cond, ...) do { int ok_ = (cond); printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static const font_t *const text_fonts[] = {
  &font_title_14, &font_title_16, &font_title_26, &font_text_11, &font_text_13, &font_text_13b,
  &font_text_14b, &font_mono_9, &font_mono_10, &font_mono_10b, &font_mono_11b, &font_mono_12, &font_mono_14,
};
static const char *const text_font_names[] = {
  "title_14", "title_16", "title_26", "text_11", "text_13", "text_13b", "text_14b",
  "mono_9", "mono_10", "mono_10b", "mono_11b", "mono_12", "mono_14",
};

static int has(const font_t *f, uint32_t cp) { return glyph_of(f, cp) != NULL; }

// Every character of s is in f (no '?' substitution)
static int covers(const font_t *f, const char *s, uint32_t *missing) {
  while (*s) {
    uint32_t cp = gfx_utf8_next(&s);
    if (cp != '\n' && !has(f, cp)) { *missing = cp; return 0; }
  }
  return 1;
}

static uint32_t mem[(GFX_MEMORY + (sizeof(void *) - 4) * 2 * GFX_MAX_PRIMS) / 4 + 64];
static int lit;
static void count_lit(int y, int h, const uint16_t *buf) {
  (void)y;
  for (int i = 0; i < h * gfx_width(); i++) if (buf[i] != 0) lit++;
}

int main(void) {
  printf("every text of the table, in every text font\n");
  for (unsigned f = 0; f < sizeof text_fonts / sizeof text_fonts[0]; f++) {
    int ok = 1; uint32_t miss = 0; int id = 0;
    for (int i = 0; i < T_COUNT && ok; i++) if (!covers(text_fonts[f], text_en[i], &miss)) { ok = 0; id = i; }
    CHECK(ok, "%-9s draws all %d texts%s%s", text_font_names[f], T_COUNT, ok ? "" : ", lacks a character of ", ok ? "" : text_key[id]);
  }

  printf("characters taken from Inter, accented letters, the '?' fallback\n");
  CHECK(has(&font_title_26, 0x03A9), "the title font has Omega (Bricolage has none: from Inter)");
  CHECK(has(&font_mono_11b, 0x2713) && has(&font_mono_11b, 0x232B), "the mono key font has the check mark and the delete key (from Inter)");
  int acc = 1;
  for (uint32_t c = 0xC0; c <= 0xFF; c++) acc &= has(&font_text_13, c);
  CHECK(acc && has(&font_text_13, 0x152) && has(&font_text_13, 0x153) && has(&font_text_13, 0x178), "text_13 has all of U+00C0-00FF and the French ligatures");
  CHECK(!has(&font_text_13, 0x0416) && gfx_text_width(&font_text_13, "\xD0\x96") == gfx_text_width(&font_text_13, "?"), "a Cyrillic letter is not there and is drawn as '?'");
  CHECK(has(&font_mono_72, '1') && !has(&font_mono_72, 'A'), "the big readout holds digits only");

  printf("metrics\n");
  CHECK(font_text_13.height >= 13 && font_text_13.height <= 20, "text_13 line is %d px", font_text_13.height);
  CHECK(font_mono_72.height >= 72, "mono_72 line is %d px", font_mono_72.height);
  int w1 = gfx_text_width(&font_mono_14, "0000"), w2 = gfx_text_width(&font_mono_14, "1111");
  CHECK(w1 == w2 && w1 > 0, "the mono font is monospaced (%d = %d)", w1, w2);

  printf("drawing\n");
  gfx_set_memory(mem, sizeof mem);
  static uint16_t buf[320 * 16];
  gfx_begin(0);
  gfx_text(10, 100, &font_title_26, 0xFFFF, GFX_LEFT, text(T_CAL_PART_LOAD));
  lit = 0;
  gfx_render(0, 480, buf, sizeof buf / 2, count_lit);
  CHECK(lit > 200, "\"%s\" in title_26 sets %d pixels", text(T_CAL_PART_LOAD), lit);

  printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
