/* GrimoireVNA: host test of GVC1 records, firmware/storage/gvc1.c (T037, written before T041). GPL v3 or later. */
// contracts/storage-format.md "Record format: GVC1":
//   - the header's layout and states, and the CRC (zlib's CRC-32);
//   - a record in memory or a file: every wrong field, a truncated file, a newer format are empty;
//   - in flash: save and load, on a model of the STM32F303's flash that refuses a second program
//     of a half-word after an erase and counts it as a fault; a power cut at every step of a save
//     never leaves a valid record that is not the one being saved; retiring empties it;
//   - DipStick's and the stock firmware's data in the same area count as empty (FR-007).
// Until gvc1.c exists this does not build: the tests are written first (tasks.md, US1).
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gvc1.h"
#include "gvc1.c"
#include "crc32.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

//------------------------------------------------------------------------------
// The flash: 2 KB pages; every half-word is programmed at most once after its page is erased
//------------------------------------------------------------------------------
#define BASE   0x0803F000u
#define AREA   0x1000u                        // two pages
#define PAGE   0x800u
static uint8_t mem[AREA];
static uint8_t programmed[AREA / 2];
static int faults;                            // a program the chip would refuse
static long budget = -1;                      // steps left before the power goes (-1: no cut)
static long steps;

static bool power(void) { steps++; if (budget < 0) return true; if (budget == 0) return false; budget--; return true; }

static void f_erase(uint32_t addr, uint32_t size) {
  if (addr < BASE || addr + size > BASE + AREA || (addr - BASE) % PAGE || size % PAGE) { faults++; return; }
  for (uint32_t p = addr - BASE; p < addr - BASE + size; p += PAGE) {
    if (!power()) {                           // cut part way through this page
      memset(&mem[p], 0xFF, PAGE / 2);
      return;
    }
    memset(&mem[p], 0xFF, PAGE);
    memset(&programmed[p / 2], 0, PAGE / 2);
  }
}
static void f_program(uint32_t addr, const uint16_t *data, uint32_t n) {
  if (addr < BASE || addr + 2 * n > BASE + AREA || (addr & 1)) { faults++; return; }
  for (uint32_t i = 0; i < n; i++) {
    uint32_t o = addr - BASE + 2 * i;
    if (programmed[o / 2]) { faults++; continue; }
    if (!power()) return;
    programmed[o / 2] = 1;
    mem[o] &= (uint8_t)data[i]; mem[o + 1] &= (uint8_t)(data[i] >> 8);   // bits only go 1 -> 0
  }
}
static const uint8_t *f_map(uint32_t addr) { return &mem[addr - BASE]; }
static const gvc1_flash_t fl = { f_erase, f_program, f_map };

static void wipe(void) { memset(mem, 0xFF, sizeof mem); memset(programmed, 0, sizeof programmed); faults = 0; budget = -1; }

//------------------------------------------------------------------------------
static uint8_t body_a[300], body_b[300];
static uint8_t file[1024];

static uint32_t make_file(uint8_t kind, const void *body, uint32_t n) {
  gvc1_header_t h;
  gvc1_seal(&h, kind, body, n);
  memcpy(file, &h, sizeof h);
  memcpy(file + sizeof h, body, n);
  return (uint32_t)sizeof h + n;
}

static void header_and_crc(void) {
  printf("header and CRC\n");
  CHECK(offsetof(gvc1_header_t, magic) == 0 && offsetof(gvc1_header_t, format) == 4 && offsetof(gvc1_header_t, kind) == 6 &&
        offsetof(gvc1_header_t, state) == 7 && offsetof(gvc1_header_t, length) == 8 && offsetof(gvc1_header_t, crc32) == 12,
        "the fields are where the contract puts them");
  CHECK(!memcmp(&(uint32_t){ GVC1_MAGIC }, "GVC1", 4), "the magic reads GVC1 in memory");
  CHECK(crc32_update(0, "123456789", 9) == 0xCBF43926u, "CRC-32 is zlib's (123456789 -> cbf43926)");
  gvc1_header_t h;
  gvc1_seal(&h, GVC1_KIND_CAL, body_a, sizeof body_a);
  CHECK(h.magic == GVC1_MAGIC && h.format == GVC1_FORMAT && h.kind == GVC1_KIND_CAL && h.state == GVC1_STATE_VALID &&
        h.length == sizeof body_a && h.crc32 == crc32_update(0, body_a, sizeof body_a), "a sealed header is valid, with the body's CRC");
}

static void records(void) {
  printf("records in memory and files\n");
  uint32_t n = make_file(GVC1_KIND_CAL, body_a, sizeof body_a), len = 0;
  const void *b = gvc1_check(file, n, GVC1_KIND_CAL, &len);
  CHECK(b == file + 16 && len == sizeof body_a && !memcmp(b, body_a, len), "a sealed record reads back");
  CHECK(!gvc1_check(file, n, GVC1_KIND_SETTINGS, &len), "asked for another kind: empty");
  CHECK(!gvc1_check(file, n - 1, GVC1_KIND_CAL, &len), "a truncated file is empty");
  CHECK(!gvc1_check(file, 10, GVC1_KIND_CAL, &len), "shorter than the header: empty");
  struct { const char *what; int off; uint8_t v; } bad[] = {
    { "a wrong magic", 0, 'X' }, { "a newer format", 4, 2 }, { "a wrong kind", 6, 9 },
    { "state written, not yet valid", 7, GVC1_STATE_WRITTEN }, { "state retired", 7, GVC1_STATE_RETIRED },
    { "a length past the end", 9, 0x10 }, { "a body that fails its CRC", 16 + 100, 0x5A },
  };
  for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    make_file(GVC1_KIND_CAL, body_a, sizeof body_a);
    file[bad[i].off] = (uint8_t)(file[bad[i].off] ^ (bad[i].off == 7 ? file[7] ^ bad[i].v : bad[i].v));
    CHECK(!gvc1_check(file, n, GVC1_KIND_CAL, &len), "%s: empty", bad[i].what);
  }
  memset(file, 0xFF, sizeof file);
  CHECK(!gvc1_check(file, sizeof file, GVC1_KIND_SETTINGS, &len), "erased flash: empty");
}

static void flash(void) {
  printf("flash\n");
  uint32_t len = 0;
  wipe();
  CHECK(gvc1_flash_save(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, body_a, sizeof body_a), "save");
  const uint8_t *b = gvc1_flash_load(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, &len);
  CHECK(b && len == sizeof body_a && !memcmp(b, body_a, len), "load gives the body back");
  CHECK(faults == 0, "no half-word programmed twice, nothing outside the area (%d faults)", faults);
  CHECK(!gvc1_flash_load(&fl, BASE + PAGE, PAGE, GVC1_KIND_CAL, &len), "another kind: empty");
  CHECK(mem[0] == 0xFF && !memcmp(mem, mem + 1, PAGE - 1), "the page before the area is untouched");
  CHECK(!gvc1_flash_save(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, body_a, PAGE), "a body that does not fit is refused");
  gvc1_flash_save(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, body_a, sizeof body_a);
  gvc1_flash_retire(&fl, BASE + PAGE, PAGE);
  CHECK(!gvc1_flash_load(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, &len), "retired: empty");

  // A power cut at every step of saving B over A
  wipe();
  gvc1_flash_save(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, body_a, sizeof body_a);
  steps = 0;
  gvc1_flash_save(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, body_b, sizeof body_b);
  long total = steps;
  int wrong = 0, old_whole = 0, empty = 0, new_whole = 0;
  for (long cut = 0; cut <= total; cut++) {
    wipe();
    gvc1_flash_save(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, body_a, sizeof body_a);
    budget = cut;
    gvc1_flash_save(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, body_b, sizeof body_b);
    budget = -1;
    b = gvc1_flash_load(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, &len);
    if (!b) empty++;
    else if (len == sizeof body_a && !memcmp(b, body_a, len)) old_whole++;
    else if (len == sizeof body_b && !memcmp(b, body_b, len)) new_whole++;
    else wrong++;
  }
  CHECK(wrong == 0 && total > 10, "a cut at each of %ld steps: never a wrong record (old %d, empty %d, new %d)", total, old_whole, empty, new_whole);
  CHECK(new_whole == 1, "only the save that finished has the new record");
}

static void foreign(void) {
  printf("DipStick and stock data\n");
  uint32_t len = 0;
  static config_t c;
  memset(&c, 0, sizeof c);
  c.magic = CONFIG_MAGIC;
  c.checksum = 0x12345678;
  wipe();
  memcpy(mem + PAGE, &c, sizeof c);
  CHECK(!gvc1_flash_load(&fl, BASE + PAGE, PAGE, GVC1_KIND_SETTINGS, &len), "DipStick's settings (CONFIG_MAGIC) in the area: empty");
  static properties_t p;
  memset(&p, 0x3C, sizeof p);
  p.magic = PROPERTIES_MAGIC;
  wipe();
  memcpy(mem, &p, sizeof p < AREA ? sizeof p : AREA);
  CHECK(!gvc1_flash_load(&fl, BASE, AREA, GVC1_KIND_CAL, &len) && !gvc1_flash_load(&fl, BASE, AREA, GVC1_KIND_SETTINGS, &len),
        "a stock calibration slot (PROPERTIES_MAGIC) in the area: empty");
  uint32_t x = 1;
  for (unsigned i = 0; i < AREA; i++) { x = x * 1103515245u + 12345u; mem[i] = (uint8_t)(x >> 16); }
  CHECK(!gvc1_flash_load(&fl, BASE, AREA, GVC1_KIND_SETTINGS, &len), "noise: empty");
}

int main(void) {
  for (unsigned i = 0; i < sizeof body_a; i++) { body_a[i] = (uint8_t)(i * 7 + 1); body_b[i] = (uint8_t)(i * 13 + 5); }
  header_and_crc();
  records();
  flash();
  foreign();
  printf("%s: %d of %d checks failed\n", fails ? "FAILED" : "ALL PASSED", fails, checks);
  return fails != 0;
}
