/* GrimoireVNA: host test of the drawing layer firmware/ui/gfx.c (T027). GPL v3 or later. */
// Builds the firmware's gfx.c for the PC and checks: sizes in both orientations, fills and their
// byte order, UTF-8 decoding, a missing character drawn as '?', glyph blending, that rendering in
// many small bands gives the same pixels as one big band, and display-list overflow.
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "gfx.c"

static int fails = 0;
#define CHECK(cond, ...) do { int ok_ = (cond); printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

// A tiny font: '?' (3 wide), 'A' (4 wide), U+00E9 'é' (5 wide); 2 rows, packed 2-bit coverage
static const uint8_t bits[] = {
  0xCC, 0xC0,                   // '?':  3x2 -> 3 0 3 / 0 3 0 (6 px, 2 bytes)
  0xFF, 0x82,                   // 'A':  4x2 -> 3 3 3 3 / 2 0 0 2
  0xFF, 0xC0, 0x00,             // 'é':  5x2 -> 3 3 3 3 3 / 0 0 0 0 0
};
static const font_glyph_t glyphs[] = {
  { 0, 3, 2, 0, 0, 3 },         // '?'
  { 2, 4, 2, 0, 0, 4 },         // 'A'
  { 4, 5, 2, 0, 0, 5 },         // 'é'
};
static const font_range_t ranges[] = { { '?', '?', 0 }, { 'A', 'A', 1 }, { 0xE9, 0xE9, 2 } };
static const font_t tiny = { glyphs, bits, ranges, 3, 2, 2, 0 };

// The same glyphs run-length coded: coverage << 6 | (run - 1)
static const uint8_t rle_bits[] = {
  0xC0, 0x00, 0xC0, 0x00, 0xC0, 0x00,   // '?': 3 0 3 0 3 0
  0xC3, 0x80, 0x01, 0x80,               // 'A': 3 x4, 2, 0 x2, 2
  0xC4, 0x04,                           // 'é': 3 x5, 0 x5
};
static const font_glyph_t rle_glyphs[] = { { 0, 3, 2, 0, 0, 3 }, { 6, 4, 2, 0, 0, 4 }, { 10, 5, 2, 0, 0, 5 } };
static const font_t tiny_rle = { rle_glyphs, rle_bits, ranges, 3, 2, 2, 1 };

static uint32_t mem[(GFX_MEMORY + (sizeof(void *) - 4) * 2 * GFX_MAX_PRIMS) / 4 + 64];
static uint16_t fb[GFX_LONG * GFX_LONG];   // what the "LCD" received, byte-swapped RGB565
static int flushed_rows, last_w;

static void flush(int y, int h, const uint16_t *buf) {
  last_w = gfx_width();
  memcpy(&fb[y * last_w], buf, (size_t)h * last_w * 2);
  flushed_rows += h;
}

static uint16_t px(int x, int y) { uint16_t v = fb[y * last_w + x]; return (uint16_t)((v >> 8) | (v << 8)); }

static uint32_t render(int band_rows) {
  static uint16_t buf[GFX_LONG * 480];
  memset(fb, 0, sizeof fb);
  flushed_rows = 0;
  gfx_render(0, gfx_height(), buf, band_rows * gfx_width(), flush);
  uint32_t h = 2166136261u;                         // FNV-1a over the frame
  for (int i = 0; i < gfx_width() * gfx_height(); i++) { h = (h ^ (fb[i] & 0xFF)) * 16777619u; h = (h ^ (fb[i] >> 8)) * 16777619u; }
  return h;
}

static void scene(void) {
  gfx_begin(GFX_RGB(0x0B, 0x0B, 0x0D));
  gfx_rect(10, 10, 20, 5, GFX_RGB(0xF8, 0xD0, 0x60));
  gfx_frame(40, 40, 50, 30, 1, GFX_RGB(0x2A, 0x2A, 0x30));
  gfx_hdash(0, 100, 200, 1, 3, 2, GFX_RGB(0x8C, 0x88, 0x84));
  int16_t line[] = { 0, 200, 100, 250, 200, 210, 300, 300 };
  gfx_polyline(line, 4, 2, GFX_RGB(0xF8, 0xD0, 0x60));
  int16_t tri[] = { 50, 400, 90, 470, 10, 470 };
  gfx_poly(tri, 3, GFX_RGB(0xF6, 0xF3, 0xEA));
  gfx_text(100, 20, &tiny, GFX_RGB(0xF6, 0xF3, 0xEA), GFX_LEFT, "A\xC3\xA9?");
}

int main(void) {
  gfx_set_memory(mem, sizeof mem);

  printf("sizes\n");
  CHECK(gfx_width() == 320 && gfx_height() == 480, "portrait by default: %dx%d", gfx_width(), gfx_height());
  gfx_set_orientation(GFX_LANDSCAPE);
  CHECK(gfx_width() == 480 && gfx_height() == 320, "landscape: %dx%d", gfx_width(), gfx_height());
  gfx_set_orientation(GFX_PORTRAIT);

  printf("utf-8\n");
  const char *s = "\xC3\xA9";
  CHECK(gfx_utf8_next(&s) == 0xE9 && *s == 0, "two-byte e-acute decodes to U+00E9");
  s = "\xE2\x84\xA6";
  CHECK(gfx_utf8_next(&s) == 0x2126 && *s == 0, "three-byte Ohm sign decodes to U+2126");
  s = "\xFF" "A";
  CHECK(gfx_utf8_next(&s) == 0xFFFD && *s == 'A', "a bad byte gives U+FFFD and moves one byte");
  s = "\xC3" "A";
  CHECK(gfx_utf8_next(&s) == 0xFFFD, "a cut-short sequence gives U+FFFD");
  s = "\xC3" "A";
  (void)gfx_utf8_next(&s);
  CHECK(*s == 'A', "after a cut-short lead byte the next character is read whole");

  printf("text width\n");
  CHECK(gfx_text_width(&tiny, "A") == 4, "A is 4");
  CHECK(gfx_text_width(&tiny, "A\xC3\xA9") == 9, "A + e-acute is 9 (UTF-8)");
  CHECK(gfx_text_width(&tiny, "\xE2\x84\xA6") == 3, "a character the font lacks counts as '?' (3)");

  printf("rendering\n");
  scene();
  CHECK(!gfx_overflow(), "the scene fits the display list (%d primitives)", gfx_prim_count());
  uint32_t one = render(480);
  CHECK(flushed_rows == 480, "every row is flushed once (%d)", flushed_rows);
  CHECK(px(10, 10) == GFX_RGB(0xF8, 0xD0, 0x60) && px(29, 14) == GFX_RGB(0xF8, 0xD0, 0x60), "rect corners are gold");
  CHECK(px(30, 10) == GFX_RGB(0x0B, 0x0B, 0x0D) && px(10, 15) == GFX_RGB(0x0B, 0x0B, 0x0D), "and stop at its edges");
  CHECK(px(40, 40) == GFX_RGB(0x2A, 0x2A, 0x30) && px(41, 41) == GFX_RGB(0x0B, 0x0B, 0x0D), "frame is 1 px, hollow");
  CHECK(px(0, 100) == GFX_RGB(0x8C, 0x88, 0x84) && px(3, 100) == GFX_RGB(0x0B, 0x0B, 0x0D) && px(5, 100) == GFX_RGB(0x8C, 0x88, 0x84), "dash 3 on, 2 off");
  CHECK(px(100, 20) == GFX_RGB(0xF6, 0xF3, 0xEA), "A's first pixel, coverage 3, is the text colour");
  CHECK(px(101, 21) == GFX_RGB(0x0B, 0x0B, 0x0D), "A's coverage-0 pixel leaves the background");
  uint16_t half = px(100, 21);
  CHECK(half != GFX_RGB(0x0B, 0x0B, 0x0D) && half != GFX_RGB(0xF6, 0xF3, 0xEA), "A's coverage-2 pixel is blended (0x%04X)", half);
  CHECK(px(104, 20) == GFX_RGB(0xF6, 0xF3, 0xEA) && px(108, 20) == GFX_RGB(0xF6, 0xF3, 0xEA), "e-acute follows at x 104, five wide");
  CHECK(px(109, 20) == GFX_RGB(0xF6, 0xF3, 0xEA) && px(110, 20) == GFX_RGB(0x0B, 0x0B, 0x0D), "then '?' at 109: drawn, gap");
  CHECK(px(50, 469) == GFX_RGB(0xF6, 0xF3, 0xEA) && px(5, 469) == GFX_RGB(0x0B, 0x0B, 0x0D), "the triangle is filled inside, not outside");
  uint32_t many = render(7);
  CHECK(one == many, "7-row bands give the same frame as one band (%08X)", many);
  uint32_t odd = render(1);
  CHECK(one == odd, "1-row bands too");
  gfx_begin(GFX_RGB(0x0B, 0x0B, 0x0D));
  gfx_text(100, 20, &tiny, GFX_RGB(0xF6, 0xF3, 0xEA), GFX_LEFT, "A\xC3\xA9?");
  uint32_t packed = render(480);
  gfx_begin(GFX_RGB(0x0B, 0x0B, 0x0D));
  gfx_text(100, 20, &tiny_rle, GFX_RGB(0xF6, 0xF3, 0xEA), GFX_LEFT, "A\xC3\xA9?");
  uint32_t coded = render(1);
  CHECK(packed == coded, "run-length coded glyphs draw the same pixels as packed ones, in 1-row bands too");

  printf("landscape\n");
  gfx_set_orientation(GFX_LANDSCAPE);
  scene();
  gfx_rect(470, 310, 10, 10, GFX_RGB(0xC9, 0x91, 0x2B));
  render(16);
  CHECK(last_w == 480 && flushed_rows == 320, "bands are 480 wide, 320 rows flushed");
  CHECK(px(479, 319) == GFX_RGB(0xC9, 0x91, 0x2B), "the last pixel of the landscape frame is drawn");
  gfx_set_orientation(GFX_PORTRAIT);

  printf("overflow\n");
  gfx_begin(0);
  for (int i = 0; i < GFX_MAX_PRIMS + 5; i++) gfx_rect(0, 0, 1, 1, 0);
  CHECK(gfx_overflow() && gfx_prim_count() == GFX_MAX_PRIMS, "past %d primitives it stops and says so", GFX_MAX_PRIMS);

  printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
