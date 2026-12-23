/* GrimoireVNA: host test of the module loader's checks and choice, firmware/modules/loader.c (T091). GPL v3 or later. */
// contracts/module-api.md: a made-up module file passes, then one fault each, each caught by its
// check in the contract's order (the first that fails decides the message): the magic, the header
// size, the API, base, load_size against the file, mem_size under load_size, init without the Thumb
// bit or outside the file, the CRC, a module too big. Then the choice of one row per id: a newer
// card module runs instead of the built-in one; the same version keeps the built-in one; a refused
// card module leaves the built-in one usable; a refused one alone is shown with its message.
#include <stdio.h>
#include <string.h>
#include "loader.c"
#include "crc32.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

#define FILE_N 512
static uint8_t file[FILE_N];

// A good module file: header, 400 bytes of "code", init 8 bytes past the header, CRC set
static void make(void) {
  memset(file, 0, sizeof file);
  gv_hdr_t h;
  memset(&h, 0, sizeof h);
  h.magic = GV_MOD_MAGIC; h.api = GV_MOD_API; h.hdr_size = sizeof h; h.base = GV_MOD_BASE;
  h.load_size = 96 + 400; h.mem_size = 96 + 400 + 300; h.init = (GV_MOD_BASE + 96 + 8) | 1u;
  strcpy(h.name, "Dip Finder"); strcpy(h.info, "Every dip in a band"); memcpy(h.id, "DIPS", 4); h.version = 3;
  memcpy(file, &h, sizeof h);
  for (int i = 96; i < 496; i++) file[i] = (uint8_t)(i * 7);
}
static void seal(void) {                     // the CRC over the file with its field 0, as gvm_pack.py
  gv_hdr_t *h = (gv_hdr_t *)file;
  h->crc32 = 0;
  h->crc32 = crc32_update(0, file, h->load_size);
}
static gv_check_t run(void) { return gv_check(file, ((gv_hdr_t *)file)->load_size, GV_MOD_SIZE); }

static void checks_in_order(void) {
  printf("the loader's checks, in the contract's order\n");
  gv_hdr_t *h = (gv_hdr_t *)file;
  make(); seal();
  CHECK(run() == GV_OK, "a good module passes");
  make(); h->magic = 0x314D5344u; seal();
  CHECK(run() == GV_ERR_NOT_MODULE, "a DipStick DSM1 file: not a GrimoireVNA module");
  make(); h->hdr_size = 88; seal();
  CHECK(run() == GV_ERR_NOT_MODULE, "the old 88-byte header: not a GrimoireVNA module");
  CHECK(gv_check(file, 40, GV_MOD_SIZE) == GV_ERR_NOT_MODULE, "a file shorter than a header: not a module");
  make(); h->api = 2; h->base = 0; seal();
  CHECK(run() == GV_ERR_API, "API 2 (and a bad base too): the API decides, it is checked first");
  make(); h->base = 0x20000000u; seal();
  CHECK(run() == GV_ERR_DAMAGED, "another base: damaged");
  make(); seal();
  CHECK(gv_check(file, 300, GV_MOD_SIZE) == GV_ERR_DAMAGED, "a short file (load_size says more): damaged");
  make(); h->mem_size = 200; seal();
  CHECK(run() == GV_ERR_DAMAGED, "mem_size under load_size: damaged");
  make(); h->init &= ~1u; seal();
  CHECK(run() == GV_ERR_DAMAGED, "init without the Thumb bit: damaged");
  make(); h->init = (GV_MOD_BASE + 40) | 1u; seal();
  CHECK(run() == GV_ERR_DAMAGED, "init inside the header: damaged");
  make(); h->init = (GV_MOD_BASE + 600) | 1u; seal();
  CHECK(run() == GV_ERR_DAMAGED, "init past the file: damaged");
  make(); seal(); file[300] ^= 0x40;
  CHECK(run() == GV_ERR_CRC, "a byte changed after packing: damaged (CRC)");
  make(); seal(); h->name[0] = 'X';
  CHECK(run() == GV_ERR_CRC, "the header changed after packing: damaged (CRC)");
  make(); h->mem_size = GV_MOD_SIZE + 4; seal();
  CHECK(run() == GV_ERR_RAM, "mem_size over 6 KB on a unit with 32 KB of RAM: more than it has");
  CHECK(gv_check(file, h->load_size, GV_MOD_SIZE_MAX) == GV_OK, "on one with 40 KB: runs");
  make(); h->mem_size = GV_MOD_SIZE_MAX + 4; seal();
  CHECK(run() == GV_ERR_TOO_BIG && gv_check(file, h->load_size, GV_MOD_SIZE_MAX) == GV_ERR_TOO_BIG, "over 14 KB: too big for any");
  make(); h->mem_size = 2000; seal();
  CHECK(gv_check(file, h->load_size, 1500) == GV_ERR_RAM, "more than the room given: refused");
}

// The module list reads each file in pieces: the same answer as the whole file, whatever the piece size
static gv_check_t streamed(uint32_t size, uint32_t piece, uint32_t room) {
  uint32_t c = 0;
  for (uint32_t at = 0; at < size; at += piece) c = gv_crc_piece(c, at, file + at, size - at < piece ? size - at : piece);
  return gv_check_streamed((const gv_hdr_t *)file, size, c, room);
}
static void streamed_same(void) {
  printf("the checks on a file read in pieces\n");
  gv_hdr_t *h = (gv_hdr_t *)file;
  static const uint32_t pieces[] = { 1, 7, 19, 64, 512 };
  int same = 1;
  for (int k = 0; k < 4; k++) {
    make();
    if (k == 2) h->mem_size = GV_MOD_SIZE + 4;
    seal();
    if (k == 1) file[300] ^= 0x40;
    if (k == 3) file[GV_CRC_AT + 1] ^= 1;   // the CRC field itself
    for (unsigned p = 0; p < sizeof pieces / sizeof pieces[0]; p++)
      if (streamed(h->load_size, pieces[p], GV_MOD_SIZE) != run()) same = 0;
  }
  CHECK(same, "pieces of 1, 7, 19, 64 and 512 bytes: as the whole file (good, CRC, too big, the CRC field)");
  make(); seal();
  CHECK(streamed(h->load_size, 7, GV_MOD_SIZE) == GV_OK, "a good module read in pieces of 7 passes");
}

static gv_entry_t E(const char *id, int v, int builtin, int status) {
  gv_entry_t e; memset(&e, 0, sizeof e);
  memcpy(e.id, id, 4); e.version = (uint16_t)v; e.builtin = (uint8_t)builtin; e.status = (uint8_t)status;
  return e;
}

static void choice(void) {
  printf("one row per id\n");
  gv_entry_t e[8];
  int n = 0;
  e[n++] = E("COAX", 1, 1, GV_OK); e[n++] = E("COAX", 2, 0, GV_OK);           // a newer card one
  e[n++] = E("FILT", 1, 1, GV_OK); e[n++] = E("FILT", 1, 0, GV_OK);           // the same version
  e[n++] = E("CHOK", 1, 1, GV_OK); e[n++] = E("CHOK", 3, 0, GV_ERR_CRC);      // a damaged newer one
  e[n++] = E("DIPS", 1, 0, GV_ERR_API);                                       // refused, alone
  e[n++] = E("LOSS", 1, 1, GV_OK);                                            // built in only
  int rows = gv_choose(e, n);
  CHECK(rows == 5, "five ids, five rows (%d)", rows);
  CHECK(!e[0].shown && e[1].shown && e[1].from_card, "COAX: the newer card module runs, the row says from card");
  CHECK(e[2].shown && !e[3].shown && !e[2].from_card, "FILT, the same version: the built-in one runs");
  CHECK(e[4].shown && !e[5].shown && e[4].card_status == GV_ERR_CRC,
        "CHOK: the built-in one runs; the row says the card's copy was refused (CRC)");
  CHECK(e[6].shown && e[6].status == GV_ERR_API, "DIPS refused with nothing built in: shown with its message");
  CHECK(e[7].shown, "LOSS: built in only");
  n = 0;
  e[n++] = E("TDR ", 2, 0, GV_ERR_TOO_BIG); e[n++] = E("TDR ", 1, 1, GV_ERR_NO_START);
  rows = gv_choose(e, n);
  CHECK(rows == 1 && e[0].shown && e[0].status == GV_ERR_TOO_BIG, "nothing usable for an id: one row, the card's message (%d rows)", rows);
}

// A module built by modules/Makefile and packed by gvm_pack.py (modules/build/DIPS.GVM, when given)
static void real_file(const char *path) {
  printf("a real module file: %s\n", path);
  static uint8_t buf[GV_MOD_SIZE + 16];
  FILE *f = fopen(path, "rb");
  if (!f) { CHECK(0, "%s can be read", path); return; }
  uint32_t n = (uint32_t)fread(buf, 1, sizeof buf, f);
  fclose(f);
  gv_hdr_t h; memcpy(&h, buf, sizeof h);
  CHECK(gv_check(buf, n, GV_MOD_SIZE) == GV_OK && !memcmp(h.id, "DIPS", 4),
        "%.20s (%.4s v%u, %u bytes, %u of RAM) passes every check", h.name, h.id, h.version, h.load_size, h.mem_size);
}

int main(int argc, char **argv) {
  checks_in_order();
  streamed_same();
  choice();
  if (argc > 1) real_file(argv[1]);
  printf("%d checks, %d failed\n%s\n", checks, fails, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
