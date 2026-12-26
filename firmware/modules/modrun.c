/* GrimoireVNA: the module runtime (T095), on DipStick's overlay-poc dt_mods.c. GPL v3 or later. See CREDITS.md. */
// modrun.h. The checks and the choice are loader.c's; this file reads the card, keeps the list and
// starts the one module that runs. The list is in the module RAM (modrun.h says why).
#include <string.h>
#include "modrun.h"
#include "chip.h"

#define PIECE 256                            // the scan reads a card file in pieces of this size

typedef struct {
  modrun_mod_t mods[MODRUN_MAX];
  uint8_t row_of[MODRUN_MAX];
  char names[MODRUN_MAX][13];
  uint32_t crc[MODRUN_MAX];                  // a card file's CRC, to know it again (the refusal below)
  uint8_t piece[PIECE];
} tab_t;
_Static_assert(sizeof(tab_t) <= GV_MOD_SIZE, "the module list fits in the module RAM");

static bool valid;
static uint8_t n_mods, n_rows;
static const gv_mod_t *cur;
static char cur_name[20];
// The last refusal at start: put back on its entry by the next scan while the file is the same
static struct { char id[4]; uint16_t version; uint8_t builtin, status; uint32_t crc; } fail;

#ifdef SIM_HW
static uint32_t sim_ram[GV_MOD_SIZE_MAX / 4];
uint8_t *modrun_ram(void) { return (uint8_t *)sim_ram; }
#else
uint8_t *modrun_ram(void) { return (uint8_t *)GV_MOD_BASE; }
#endif
uint32_t modrun_room(void) { return chip_ram_high() == CHIP_RAM_OK ? GV_MOD_SIZE_MAX : GV_MOD_SIZE; }
uint8_t *modrun_take_ram(void) { modrun_stop(); valid = false; return modrun_ram(); }
static tab_t *tab(void) { return (tab_t *)(void *)modrun_ram(); }

static void copy_text(char *dst, const char *src, int n) {
  int i = 0;
  for (; i < n - 1 && src[i]; i++) dst[i] = src[i];
  dst[i] = 0;
}

static void from_header(modrun_mod_t *m, const gv_hdr_t *h) {
  memcpy(m->e.id, h->id, 4);
  m->e.version = h->version;
  copy_text(m->name, h->name, sizeof m->name);
  copy_text(m->info, h->info, sizeof m->info);
}

// A card file read in pieces and checked; its header in *h when it has one
static int check_file(const char *name, gv_hdr_t *h, uint32_t *crc) {
  uint32_t size;
  if (modcard_open(name, &size) < 0) return GV_ERR_DAMAGED;
  uint8_t *piece = tab()->piece;
  uint32_t c = 0, at = 0;
  memset(h, 0, sizeof *h);
  while (at < size) {
    uint32_t want = size - at < PIECE ? size - at : PIECE;
    int got = modcard_read(piece, want);
    if (got <= 0) { modcard_close(); return GV_ERR_DAMAGED; }
    if (at < sizeof *h) memcpy((uint8_t *)h + at, piece, (uint32_t)got < sizeof *h - at ? (uint32_t)got : sizeof *h - at);
    c = gv_crc_piece(c, at, piece, (uint32_t)got);
    at += (uint32_t)got;
  }
  modcard_close();
  *crc = c;
  return gv_check_streamed(h, size, c, modrun_room());
}

// Names as a list sorts them: capitals like small letters
int modrun_name_cmp(const char *a, const char *b) {
  for (;; a++, b++) {
    int x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
    if (x != y || !x) return x - y;
  }
}

int modrun_scan(int *card) {
  modrun_stop();
  tab_t *t = tab();
  n_mods = 0;
  for (int i = 0; i < modrun_builtin_count() && n_mods < MODRUN_MAX; i++) {
    modrun_mod_t *m = &t->mods[n_mods];
    memset(m, 0, sizeof *m);
    from_header(m, modrun_builtins[i].hdr);
    m->e.builtin = 1;
    m->e.status = GV_OK;
    m->builtin = (uint8_t)i;
    t->crc[n_mods++] = 0;
  }
  int nf = modcard_list(t->names, MODRUN_MAX - n_mods);
  *card = nf >= 0;
  for (int i = 0; i < nf && n_mods < MODRUN_MAX; i++) {
    modrun_mod_t *m = &t->mods[n_mods];
    memset(m, 0, sizeof *m);
    copy_text(m->file, t->names[i], sizeof m->file);
    copy_text(m->name, t->names[i], sizeof m->name);
    memcpy(m->e.id, t->names[i], 4);         // a file too damaged for its id: a row of its own
    gv_hdr_t h;
    uint32_t crc = 0;
    m->e.status = (uint8_t)check_file(t->names[i], &h, &crc);
    if (h.magic == GV_MOD_MAGIC && h.hdr_size == sizeof h) from_header(m, &h);
    t->crc[n_mods++] = crc;
  }
  for (int i = 0; i < n_mods; i++) {         // the refusal at start, while it is the same module
    modrun_mod_t *m = &t->mods[i];
    if (fail.status && m->e.status == GV_OK && !memcmp(m->e.id, fail.id, 4) && m->e.version == fail.version &&
        m->e.builtin == fail.builtin && t->crc[i] == fail.crc) m->e.status = fail.status;
  }
  gv_entry_t e[MODRUN_MAX];
  for (int i = 0; i < n_mods; i++) e[i] = t->mods[i].e;
  gv_choose(e, n_mods);
  for (int i = 0; i < n_mods; i++) t->mods[i].e = e[i];
  n_rows = 0;                                // a row for each id, by name (owner, 2026-12-26)
  for (int i = 0; i < n_mods; i++) {
    bool first = true;
    for (int j = 0; j < i; j++) if (!memcmp(e[j].id, e[i].id, 4)) first = false;
    if (!first) continue;
    for (int k = i; k < n_mods; k++) {
      if (!e[k].shown || memcmp(e[k].id, e[i].id, 4)) continue;
      int r = n_rows++;
      for (; r > 0 && modrun_name_cmp(t->mods[t->row_of[r - 1]].name, t->mods[k].name) > 0; r--) t->row_of[r] = t->row_of[r - 1];
      t->row_of[r] = (uint8_t)k;
      break;
    }
  }
  valid = true;
  return n_rows == 0 && nf < 0 ? -1 : n_rows;
}

bool modrun_valid(void) { return valid; }
int modrun_rows(void) { return valid ? n_rows : 0; }
const modrun_mod_t *modrun_row(int r) { return valid && r >= 0 && r < n_rows ? &tab()->mods[tab()->row_of[r]] : NULL; }

static int refuse(const modrun_mod_t *m, uint32_t crc, int st) {
  memcpy(fail.id, m->e.id, 4);
  fail.version = m->e.version; fail.builtin = m->e.builtin; fail.status = (uint8_t)st; fail.crc = crc;
  return st;
}

int modrun_start(int r) {
  modrun_stop();
  const modrun_mod_t *row = modrun_row(r);
  if (!row) return GV_ERR_DAMAGED;
  if (row->e.status != GV_OK) return row->e.status;
  modrun_mod_t m = *row;                     // the list goes: the module takes the RAM
  uint32_t crc = tab()->crc[tab()->row_of[r]];
  valid = false;
  gv_init_t init;
  if (m.e.builtin) {                        // its data from part C into the module RAM (T136)
    const modrun_builtin_t *b = &modrun_builtins[m.builtin];
    uint32_t n = b->data ? (uint32_t)(b->data_end - b->data) : 0;
    if (n > GV_MOD_SIZE) return refuse(&m, crc, GV_ERR_TOO_BIG);
    if (n) memcpy(modrun_ram(), b->data, n);
    init = b->init;
  }
  else {
    uint8_t *ram = modrun_ram();
    uint32_t size = 0;
    int got = modcard_open(m.file, &size) < 0 || size > modrun_room() ? -1 : modcard_read(ram, size);
    modcard_close();
    int st = got != (int)size ? GV_ERR_DAMAGED : gv_check(ram, size, modrun_room());
    if (st != GV_OK) return refuse(&m, crc, st);   // changed on the card since the list
    const gv_hdr_t *h = (const gv_hdr_t *)(const void *)ram;
    memset(ram + h->load_size, 0, h->mem_size - h->load_size);
#ifdef SIM_HW
    init = NULL;                             // the simulator cannot run a unit's code
#else
    init = (gv_init_t)h->init;
#endif
  }
  gv_api_reset();
  const gv_mod_t *mod = init ? init(gv_api()) : NULL;
  if (!mod || !mod->build) return refuse(&m, crc, GV_ERR_NO_START);
  cur = mod;
  copy_text(cur_name, m.name, sizeof cur_name);
  return GV_OK;
}

const gv_mod_t *modrun_current(void) { return cur; }
const char *modrun_current_name(void) { return cur_name; }

void modrun_stop(void) {
  if (cur && cur->leave) cur->leave();
  cur = NULL;
  gv_api_reset();
}
