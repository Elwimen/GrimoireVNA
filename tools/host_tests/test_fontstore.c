/* GrimoireVNA: host test of the font store, firmware/ui/fontstore.c (T142, written before T141). GPL v3 or later. */
// FR-028, research R18, data-model.md "Font file and installed fonts", on the strict flash model
// (flash_model.h) sized as the 40 KB font area, with the font files tools/fontgen packs:
//   - an empty area: no fonts (the fallback fonts are used);
//   - a file installed: the area maps, and each font draws as its compiled twin;
//   - the same file again: nothing erased or written; another (DE over BASE): installed;
//   - a power cut at every page erase and at many points of the writing: the area never maps
//     a part-written file (the fallback fonts), and the next install finishes;
//   - refused, with the installed fonts left as they were: a damaged file (checked before
//     anything is erased), a file made for another text-table version, one larger than the
//     area, a battery too low to finish;
//   - a card that fails part way: no fonts, and the next install finishes;
//   - installed fonts made for another text-table version are not used.
// Until fontstore.c exists this does not build: the tests are written first (tasks.md).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define BASE  0x08035800u                     // the font area
#define AREA  0xA000u                         // 40 KB
#include "flash_model.h"
#include "gfx.c"
#include "text.c"
#include "text_table.c"
#include "text_keys.c"
#include "text_help.c"
#include "crc32.c"
#include "fontfile.c"
#include "fonts.c"
#define FONTSTORE_CORE_ONLY
#include "fontstore.h"
#include "fontstore.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static const font_t *const compiled[] = {
  &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
  &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72,
};
#define N (int)(sizeof compiled / sizeof compiled[0])

static uint8_t *load(const char *path, uint32_t *len) {
  FILE *f = fopen(path, "rb");
  if (!f) { perror(path); exit(1); }
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(n + 16);
  if (fread(b, 1, n, f) != (size_t)n) { perror(path); exit(1); }
  fclose(f);
  *len = (uint32_t)n;
  return b;
}

// A file on the card: its bytes, and a read that can fail from a given offset (the card pulled)
static struct { const uint8_t *data; uint32_t fail_from; int reads, fail_after; } card;
static bool card_read(void *ctx, uint32_t off, void *buf, uint32_t n) {
  (void)ctx;
  card.reads++;
  if (off + n > card.fail_from || (card.fail_after && card.reads > card.fail_after)) return false;
  memcpy(buf, card.data + off, n);
  return true;
}
static fontstore_src_t src_of(const uint8_t *data, uint32_t len) {
  card.data = data; card.fail_from = 0xFFFFFFFFu; card.reads = 0; card.fail_after = 0;
  return (fontstore_src_t){ len, card_read, NULL };
}

static font_t fonts[N];
static int mounted(uint16_t version) { return fontstore_mount(&fl, BASE, AREA, version, fonts, N); }

// Every font draws a line of text exactly as its compiled twin
static uint8_t gmem[64 * 1024];
static uint16_t strip[320 * 40];
static uint32_t pix_hash;
static void flush(int y, int h, const uint16_t *buf) { (void)y; for (int i = 0; i < 320 * h; i++) pix_hash = pix_hash * 16777619u ^ buf[i]; }
static uint32_t draw(const font_t *f) {
  gfx_begin(0);
  gfx_text(2, 2, f, 0xFFFF, GFX_LEFT, "GrimoireVNA 14.074 MHz 1:1.25 -j50");
  pix_hash = 2166136261u;
  gfx_render(0, f->height + 4, strip, (int)(sizeof strip / sizeof strip[0]), flush);
  return pix_hash;
}
static bool draws_as_compiled(int count) {
  if (count != N) return false;
  for (int i = 0; i < N; i++) if (draw(&fonts[i]) != draw(compiled[i])) return false;
  return true;
}

int main(void) {
  gfx_set_memory(gmem, sizeof gmem);
  uint32_t blen, dlen;
  uint8_t *base = load("build/fontgen/BASE.GVF", &blen);
  uint8_t *de = load("build/fontgen/DE.GVF", &dlen);
  fontstore_src_t s;
  char code[5];

  printf("installing\n");
  wipe();
  CHECK(mounted(TEXT_TABLE_VERSION) == 0, "an empty area: no fonts");
  s = src_of(base, blen);
  CHECK(fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s) == FONTSTORE_OK && faults == 0, "BASE.GVF (%u bytes) installs", blen);
  int n = mounted(TEXT_TABLE_VERSION);
  CHECK(draws_as_compiled(n), "the area maps %d fonts, each drawing as its compiled twin", n);
  CHECK(!memcmp(fl.map(BASE), base, blen), "the area holds the file, byte for byte");
  long before = steps;
  s = src_of(base, blen);
  CHECK(fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s) == FONTSTORE_SAME && steps == before && card.reads == 1,
        "the same file again: nothing erased or written, only its header read");
  s = src_of(de, dlen);
  CHECK(fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s) == FONTSTORE_OK && faults == 0, "DE.GVF over it installs");
  n = mounted(TEXT_TABLE_VERSION);
  fontstore_code(&fl, BASE, code);
  CHECK(n == N && !strcmp(code, "DE"), "the area maps the German file (%s)", code);
  CHECK(mounted(TEXT_TABLE_VERSION + 1) == 0, "installed fonts made for another text-table version are not used");

  printf("a power cut\n");
  // How many steps a whole install of DE over BASE takes
  wipe(); s = src_of(base, blen); fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s);
  long s0 = steps; s = src_of(de, dlen); fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s);
  long total = steps - s0;
  int tried = 0, partial = 0, recovered = 0;
  for (long cut = 0; cut < total; cut += cut < 40 ? 1 : cut > total - 40 ? 1 : 97) {
    wipe(); s = src_of(base, blen); fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s);
    budget = cut;
    s = src_of(de, dlen); fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s);
    budget = -1;
    tried++;
    int m = mounted(TEXT_TABLE_VERSION);
    if (m) { fontstore_code(&fl, BASE, code); if (strcmp(code, "EN") && strcmp(code, "DE")) partial++; else if (!strcmp(code, "DE") && !draws_as_compiled(m)) partial++; }
    s = src_of(de, dlen);
    fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s);   // OK, or SAME when the cut came after the last step
    m = mounted(TEXT_TABLE_VERSION); fontstore_code(&fl, BASE, code);
    if (m == N && !strcmp(code, "DE")) recovered++;
  }
  CHECK(partial == 0, "cut at %d points of %ld steps: never a part-written file in use", tried, total);
  CHECK(recovered == tried && faults == 0, "the next install finishes every time (%d of %d), no flash fault", recovered, tried);

  printf("refusals, the installed fonts kept\n");
  wipe(); s = src_of(base, blen); fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s);
  uint8_t *bad = malloc(dlen + 16);
  memcpy(bad, de, dlen); bad[dlen / 2] ^= 0x40;
  before = steps; s = src_of(bad, dlen);
  CHECK(fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s) == FONTSTORE_BAD_FILE && steps == before && mounted(TEXT_TABLE_VERSION) == N,
        "a damaged file: refused before anything is erased, BASE still in use");
  s = src_of(de, dlen);
  CHECK(fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION + 1, &s) == FONTSTORE_TABLE && steps == before,
        "a file made for another text-table version: refused");
  s = src_of(de, AREA + 2);
  CHECK(fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s) == FONTSTORE_TOO_BIG && steps == before, "larger than the area: refused");
  battery_low = true; s = src_of(de, dlen);
  CHECK(fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s) == FONTSTORE_LOW_BATTERY && steps == before && mounted(TEXT_TABLE_VERSION) == N,
        "the battery too low to finish: refused, BASE still in use");
  battery_low = false;
  s = src_of(de, dlen); card.fail_from = dlen / 2;
  before = steps;
  CHECK(fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s) == FONTSTORE_READ && steps == before && mounted(TEXT_TABLE_VERSION) == N,
        "the card fails while the file is checked: nothing erased, BASE still in use");
  s = src_of(de, dlen); fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s);   // to count a whole install's reads
  int reads = card.reads;
  wipe(); s = src_of(base, blen); fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s);
  s = src_of(de, dlen); card.fail_after = reads * 3 / 4;
  fontstore_res_t r = fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s);
  CHECK(r == FONTSTORE_READ && mounted(TEXT_TABLE_VERSION) == 0, "the card fails while the file is written: no fonts (the fallback ones)");
  s = src_of(de, dlen);
  CHECK(fontstore_install(&fl, BASE, AREA, TEXT_TABLE_VERSION, &s) == FONTSTORE_OK && mounted(TEXT_TABLE_VERSION) == N && faults == 0,
        "and the next install finishes");

  free(bad); free(base); free(de);
  printf("%d checks, %d failed\n%s\n", checks, fails, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
