/* GrimoireVNA: calibrations as files on the SD card (T043). GPL v3 or later. */
// See calfiles.h.
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "crc32.h"
#include "gvc1.h"
#include "calfiles.h"

#ifndef CALFILES_UID
void calfiles_unit_id(uint8_t id[12]) { memcpy(id, (const void *)0x1FFFF7AC, 12); }   // F303: UID_BASE
#endif

#define BODY_HEAD  (sizeof(gvc1_header_t))
#define POINTS_AT  (BODY_HEAD + sizeof(calfile_head_t))

static bool mount(void) { return f_mount(fs_volume, "", 1) == FR_OK; }

static void path(char *out, const char *name) {
  strcpy(out, CALFILES_DIR "/");
  strcat(out, name);
}

static bool make_dirs(void) {
  FRESULT r = f_mkdir("GRIMOIRE");
  if (r != FR_OK && r != FR_EXIST) return false;
  r = f_mkdir(CALFILES_DIR);
  if (r != FR_OK && r != FR_EXIST) return false;
  r = f_mkdir(CALFILES_DIR "/" CALFILES_BANDS);
  return r == FR_OK || r == FR_EXIST;
}

// The file at p: a valid calibration record? Fills head. Streams the body through the CRC.
static bool check_file(const char *p, calfile_head_t *head) {
  FIL *f = fs_file;
  if (f_open(f, p, FA_OPEN_EXISTING | FA_READ) != FR_OK) return false;
  gvc1_header_t h;
  UINT got;
  bool ok = f_read(f, &h, sizeof h, &got) == FR_OK && got == sizeof h &&
            h.magic == GVC1_MAGIC && h.format == GVC1_FORMAT && h.kind == GVC1_KIND_CAL && h.state == GVC1_STATE_VALID &&
            h.length >= sizeof(calfile_head_t) && f_size(f) == BODY_HEAD + h.length;
  uint32_t crc = 0, left = ok ? h.length : 0;
  uint8_t buf[64];
  bool first = true;
  while (ok && left) {
    UINT n = left < sizeof buf ? left : sizeof buf;
    if (f_read(f, buf, n, &got) != FR_OK || got != n) { ok = false; break; }
    if (first) {
      if (n < sizeof *head) { ok = false; break; }
      memcpy(head, buf, sizeof *head);
      first = false;
    }
    crc = crc32_update(crc, buf, n);
    left -= n;
  }
  f_close(f);
  if (ok && (crc != h.crc32 || h.length != sizeof(calfile_head_t) + (uint32_t)head->points * sizeof(calfile_point_t)))
    ok = false;
  return ok;
}

// A function of its own, never inlined: what it keeps on the stack is free again before a rename,
// which takes half of the sweep thread's stack (results.c says more; tools/memview shows it)
#define OWN_FRAME __attribute__((noinline))

static OWN_FRAME bool exists(const char *p) {
  FILINFO fi;
  return f_stat(p, &fi) == FR_OK;
}

// In folder sub ("" or CALFILES_BANDS): finish or remove each .TMP (the spool always goes)
static int cleanup_in(const char *sub) {
  char dir[40];
  strcpy(dir, CALFILES_DIR);
  if (sub[0]) { strcat(dir, "/"); strcat(dir, sub); }
  DIR d;
  FILINFO fi;
  int touched = 0;
  if (f_findfirst(&d, &fi, dir, "*.TMP") != FR_OK) return 0;
  while (fi.fname[0]) {
    char tmp[48], gvc[48];
    calfile_head_t h;
    strcpy(tmp, dir); strcat(tmp, "/"); strcat(tmp, fi.fname);
    strcpy(gvc, tmp);
    strcpy(gvc + strlen(gvc) - 3, "GVC");
    if (strcmp(fi.fname, "SPOOL.TMP") && check_file(tmp, &h) && !exists(gvc)) f_rename(tmp, gvc);   // the save was cut after its delete
    else f_unlink(tmp);
    touched++;
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return touched;
}

int calfiles_cleanup(void) {
  if (!mount()) return CALFILES_NO_CARD;
  return cleanup_in("") + cleanup_in(CALFILES_BANDS);
}

int calfiles_list(calfile_entry_t *out, int max) {
  if (!mount()) return CALFILES_NO_CARD;
  DIR d;
  FILINFO fi;
  int n = 0;
  if (f_findfirst(&d, &fi, CALFILES_DIR, "*.GVC") != FR_OK) return 0;
  while (fi.fname[0] && n < max) {
    char p[40];
    if (strlen(fi.fname) < CALFILE_NAME_MAX) {
      calfile_entry_t *e = &out[n++];
      memset(e, 0, sizeof *e);
      strcpy(e->name, fi.fname);
      path(p, fi.fname);
      e->readable = check_file(p, &e->head);
      if (!e->readable) memset(&e->head, 0, sizeof e->head);
    }
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return n;
}

// The next CALnnnnn number: one past the highest on the card (.GVC or .TMP)
static OWN_FRAME unsigned next_number(void) {
  DIR d;
  FILINFO fi;
  unsigned top = 0;
  if (f_findfirst(&d, &fi, CALFILES_DIR, "CAL?????.*") != FR_OK) return 1;
  while (fi.fname[0]) {
    unsigned v = 0;
    for (int i = 3; i < 8 && fi.fname[i] >= '0' && fi.fname[i] <= '9'; i++) v = v * 10 + (unsigned)(fi.fname[i] - '0');
    if (v > top) top = v;
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return top + 1;
}

static int save_as(const calfile_head_t *head, calfile_point_fn get, void *ctx, const char *replace, const char *base);

int calfiles_save(const calfile_head_t *head, calfile_point_fn get, void *ctx, const char *replace, int slot,
                  char name_out[CALFILE_NAME_MAX]) {
  if (head->points < 2) return CALFILES_BAD;
  if (!battery_save_ok()) return CALFILES_LOW_BATTERY;
  if (!mount()) return CALFILES_NO_CARD;
  if (!make_dirs()) return CALFILES_IO;
  char base[CALFILE_NAME_MAX];
  if (slot >= 0) plot_printf(base, sizeof base, "SLOT%d", slot);
  else plot_printf(base, sizeof base, "CAL%05u", next_number());
  int r = save_as(head, get, ctx, replace, base);
  if (r == CALFILES_OK && name_out) { strcpy(name_out, base); strcat(name_out, ".GVC"); }
  return r;
}

int calfiles_save_band(int band, const calfile_head_t *head, calfile_point_fn get, void *ctx) {
  if (head->points < 2 || band < 0 || band > 99) return CALFILES_BAD;
  if (!battery_save_ok()) return CALFILES_LOW_BATTERY;
  if (!mount()) return CALFILES_NO_CARD;
  if (!make_dirs()) return CALFILES_IO;
  char base[16];
  calfiles_band_name(band, base);
  base[strlen(base) - 4] = 0;               // without .GVC
  return save_as(head, get, ctx, NULL, base);
}

void calfiles_band_name(int band, char out[16]) {
  plot_printf(out, 16, CALFILES_BANDS "/B%02d.GVC", band);
}

static int finish(bool ok, const calfile_head_t *head, const char *replace, const char *tmp, const char *gvc);

// The whole file, open and empty: the header (its CRC after the body), the head, the points. Closes it
static OWN_FRAME bool write_all(FIL *f, const calfile_head_t *head, calfile_point_fn get, void *ctx) {
  gvc1_header_t h = { GVC1_MAGIC, GVC1_FORMAT, GVC1_KIND_CAL, GVC1_STATE_VALID,
                      (uint32_t)(sizeof *head + (uint32_t)head->points * sizeof(calfile_point_t)), 0 };
  UINT put;
  bool ok = f_write(f, &h, sizeof h, &put) == FR_OK && put == sizeof h;
  uint32_t crc = crc32_update(0, head, sizeof *head);
  ok = ok && f_write(f, head, sizeof *head, &put) == FR_OK && put == sizeof *head;
  for (uint16_t k = 0; ok && k < head->points; k++) {
    calfile_point_t pt;
    get(k, pt, ctx);
    crc = crc32_update(crc, pt, sizeof pt);
    ok = f_write(f, pt, sizeof pt, &put) == FR_OK && put == sizeof pt;
  }
  h.crc32 = crc;
  ok = ok && f_lseek(f, 0) == FR_OK && f_write(f, &h, sizeof h, &put) == FR_OK && put == sizeof h;
  if (f_close(f) != FR_OK) ok = false;
  return ok;
}

// base: a name in CALFILES_DIR without its extension (it may start with a folder)
static int save_as(const calfile_head_t *head, calfile_point_fn get, void *ctx, const char *replace, const char *base) {
  char tmp[48], gvc[48];
  path(tmp, base); strcat(tmp, ".TMP");
  path(gvc, base); strcat(gvc, ".GVC");
  if (f_open(fs_file, tmp, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return CALFILES_IO;
  return finish(write_all(fs_file, head, get, ctx), head, replace, tmp, gvc);
}

static OWN_FRAME bool holds(const char *p, const calfile_head_t *head) {
  calfile_head_t back;
  return check_file(p, &back) && !memcmp(&back, head, sizeof back);
}
static OWN_FRAME void drop(const char *name) { char old[40]; path(old, name); f_unlink(old); }

// A file written to tmp becomes gvc: read back before it may count
static int finish(bool ok, const calfile_head_t *head, const char *replace, const char *tmp, const char *gvc) {
  if (!ok || !holds(tmp, head)) { f_unlink(tmp); return CALFILES_IO; }
  // Then the old one goes, and the new one takes its name
  if (replace && replace[0]) drop(replace);
  if (exists(gvc)) f_unlink(gvc);
  if (f_rename(tmp, gvc) != FR_OK) return CALFILES_IO;
  return CALFILES_OK;
}

int calfiles_read_points(const char *name, uint16_t first, uint16_t n, calfile_point_t *out) {
  if (!mount()) return CALFILES_NO_CARD;
  char p[48];
  path(p, name);
  FIL *f = fs_file;
  if (f_open(f, p, FA_OPEN_EXISTING | FA_READ) != FR_OK) return CALFILES_IO;
  gvc1_header_t h;
  calfile_head_t head;
  UINT got;
  int r = CALFILES_OK;
  if (f_read(f, &h, sizeof h, &got) != FR_OK || got != sizeof h || f_read(f, &head, sizeof head, &got) != FR_OK ||
      got != sizeof head || h.magic != GVC1_MAGIC || h.kind != GVC1_KIND_CAL || h.state != GVC1_STATE_VALID ||
      (uint32_t)first + n > head.points)
    r = CALFILES_BAD;
  else if (f_lseek(f, POINTS_AT + (uint32_t)first * sizeof(calfile_point_t)) != FR_OK ||
           f_read(f, out, (UINT)n * sizeof(calfile_point_t), &got) != FR_OK || got != (UINT)n * sizeof(calfile_point_t))
    r = CALFILES_IO;
  f_close(f);
  return r;
}

static uint16_t open_points;
int calfiles_points_open(const char *name) {
  if (!mount()) return CALFILES_NO_CARD;
  char p[48];
  path(p, name);
  if (f_open(fs_file, p, FA_OPEN_EXISTING | FA_READ) != FR_OK) return CALFILES_IO;
  gvc1_header_t h;
  calfile_head_t head;
  UINT got;
  if (f_read(fs_file, &h, sizeof h, &got) != FR_OK || got != sizeof h || f_read(fs_file, &head, sizeof head, &got) != FR_OK ||
      got != sizeof head || h.magic != GVC1_MAGIC || h.kind != GVC1_KIND_CAL || h.state != GVC1_STATE_VALID) {
    f_close(fs_file);
    return CALFILES_BAD;
  }
  open_points = head.points;
  return CALFILES_OK;
}
int calfiles_points_get(uint16_t first, uint16_t n, calfile_point_t *out) {
  UINT got, want = (UINT)n * sizeof(calfile_point_t);
  if ((uint32_t)first + n > open_points) return CALFILES_BAD;
  return f_lseek(fs_file, POINTS_AT + (uint32_t)first * sizeof(calfile_point_t)) == FR_OK &&
         f_read(fs_file, out, want, &got) == FR_OK && got == want ? CALFILES_OK : CALFILES_IO;
}
void calfiles_points_close(void) { f_close(fs_file); }

int calfiles_save_part(const calfile_head_t *head, uint16_t first, uint16_t n, calfile_point_fn get, void *ctx) {
  static uint32_t crc;                      // of the head and the points so far
  static uint16_t next;                     // the point the next part starts at: a part missing fails the rest
  if (head->points < 2 || (first && first != next) || (uint32_t)first + n > head->points) { next = 0; return CALFILES_BAD; }
  next = 0;
  if (!first && !battery_save_ok()) return CALFILES_LOW_BATTERY;
  if (!mount()) return CALFILES_NO_CARD;
  if (!first && !make_dirs()) return CALFILES_IO;
  char tmp[48], gvc[48];
  path(gvc, CALFILES_FULL);
  strcpy(tmp, gvc); strcpy(tmp + strlen(tmp) - 3, "TMP");
  FIL *f = fs_file;
  if (f_open(f, tmp, first ? FA_OPEN_EXISTING | FA_WRITE : FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return CALFILES_IO;
  gvc1_header_t h = { GVC1_MAGIC, GVC1_FORMAT, GVC1_KIND_CAL, GVC1_STATE_VALID,
                      (uint32_t)(sizeof *head + (uint32_t)head->points * sizeof(calfile_point_t)), 0 };
  UINT put;
  bool ok = true;
  if (!first) {                             // the header without its CRC: a file cut here does not check
    crc = crc32_update(0, head, sizeof *head);
    ok = f_write(f, &h, sizeof h, &put) == FR_OK && put == sizeof h && f_write(f, head, sizeof *head, &put) == FR_OK && put == sizeof *head;
  } else ok = f_lseek(f, POINTS_AT + (uint32_t)first * sizeof(calfile_point_t)) == FR_OK;
  for (uint16_t k = first; ok && k < first + n; k++) {
    calfile_point_t pt;
    get(k, pt, ctx);
    crc = crc32_update(crc, pt, sizeof pt);
    ok = f_write(f, pt, sizeof pt, &put) == FR_OK && put == sizeof pt;
  }
  bool last = first + n == head->points;
  if (last) {
    h.crc32 = crc;
    ok = ok && f_lseek(f, 0) == FR_OK && f_write(f, &h, sizeof h, &put) == FR_OK && put == sizeof h;
  }
  if (f_close(f) != FR_OK) ok = false;
  if (last || !ok) return finish(ok, head, NULL, tmp, gvc);
  next = (uint16_t)(first + n);
  return CALFILES_OK;
}

int calfiles_delete(const char *name) {
  if (!mount()) return CALFILES_NO_CARD;
  char p[48];
  path(p, name);
  return f_unlink(p) == FR_OK ? CALFILES_OK : CALFILES_IO;
}

//------------------------------------------------------------------------------
// Band calibrations (bulk calibration): CALFILES_BANDS/Bnn.GVC
//------------------------------------------------------------------------------
int calfiles_bands(calfile_band_fn each, void *ctx) {
  if (!mount()) return CALFILES_NO_CARD;
  DIR d;
  FILINFO fi;
  int n = 0;
  if (f_findfirst(&d, &fi, CALFILES_DIR "/" CALFILES_BANDS, "B??.GVC") != FR_OK) return 0;
  while (fi.fname[0]) {
    int b = (fi.fname[1] - '0') * 10 + (fi.fname[2] - '0');
    if (fi.fname[1] >= '0' && fi.fname[1] <= '9' && fi.fname[2] >= '0' && fi.fname[2] <= '9') {
      char p[48];
      calfile_head_t h;
      path(p, CALFILES_BANDS "/");
      strcat(p, fi.fname);
      if (check_file(p, &h)) { each(b, &h, ctx); n++; }
    }
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return n;
}

int calfiles_read_head(const char *name, calfile_head_t *head) {
  if (!mount()) return CALFILES_NO_CARD;
  char p[48];
  path(p, name);
  FIL *f = fs_file;
  if (f_open(f, p, FA_OPEN_EXISTING | FA_READ) != FR_OK) return CALFILES_IO;
  gvc1_header_t h;
  UINT got;
  int r = f_read(f, &h, sizeof h, &got) == FR_OK && got == sizeof h && h.magic == GVC1_MAGIC && h.kind == GVC1_KIND_CAL &&
          h.state == GVC1_STATE_VALID && f_read(f, head, sizeof *head, &got) == FR_OK && got == sizeof *head ? CALFILES_OK : CALFILES_BAD;
  f_close(f);
  return r;
}

int calfiles_bands_delete(void) {
  if (!mount()) return CALFILES_NO_CARD;
  DIR d;
  FILINFO fi;
  if (f_findfirst(&d, &fi, CALFILES_DIR "/" CALFILES_BANDS, "B??.GVC") != FR_OK) return CALFILES_OK;
  while (fi.fname[0]) {
    char p[48];
    path(p, CALFILES_BANDS "/");
    strcat(p, fi.fname);
    f_unlink(p);
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return CALFILES_OK;
}

#define SPOOL_PATH CALFILES_DIR "/" CALFILES_BANDS "/SPOOL.TMP"

int calfiles_spool(bool write, uint32_t offset, void *p, uint32_t n) {
  if (!mount()) return CALFILES_NO_CARD;
  if (write && !make_dirs()) return CALFILES_IO;
  FIL *f = fs_file;
  if (f_open(f, SPOOL_PATH, write ? FA_OPEN_ALWAYS | FA_WRITE : FA_OPEN_EXISTING | FA_READ) != FR_OK) return CALFILES_IO;
  UINT done = 0;
  bool ok = f_lseek(f, offset) == FR_OK && (write ? f_write(f, p, n, &done) : f_read(f, p, n, &done)) == FR_OK && done == n;
  if (f_close(f) != FR_OK) ok = false;
  return ok ? CALFILES_OK : CALFILES_IO;
}

void calfiles_spool_drop(void) {
  if (mount()) f_unlink(SPOOL_PATH);
}
