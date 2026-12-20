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

static bool exists(const char *p) {
  FILINFO fi;
  return f_stat(p, &fi) == FR_OK;
}

int calfiles_cleanup(void) {
  if (!mount()) return CALFILES_NO_CARD;
  DIR d;
  FILINFO fi;
  int touched = 0;
  if (f_findfirst(&d, &fi, CALFILES_DIR, "*.TMP") != FR_OK) return 0;
  while (fi.fname[0]) {
    char tmp[40], gvc[40];
    calfile_head_t h;
    path(tmp, fi.fname);
    strcpy(gvc, tmp);
    strcpy(gvc + strlen(gvc) - 3, "GVC");
    if (check_file(tmp, &h) && !exists(gvc)) f_rename(tmp, gvc);   // the save was cut after its delete
    else f_unlink(tmp);
    touched++;
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return touched;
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
static unsigned next_number(void) {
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

int calfiles_save(const calfile_head_t *head, calfile_point_fn get, void *ctx, const char *replace, int slot,
                  char name_out[CALFILE_NAME_MAX]) {
  if (head->points < 2) return CALFILES_BAD;
  if (!battery_save_ok()) return CALFILES_LOW_BATTERY;
  if (!mount()) return CALFILES_NO_CARD;
  if (!make_dirs()) return CALFILES_IO;
  char base[CALFILE_NAME_MAX], tmp[40], gvc[40];
  if (slot >= 0) plot_printf(base, sizeof base, "SLOT%d", slot);
  else plot_printf(base, sizeof base, "CAL%05u", next_number());
  path(tmp, base); strcat(tmp, ".TMP");
  path(gvc, base); strcat(gvc, ".GVC");

  // Write: the header (its CRC after the body), the head, the points
  FIL *f = fs_file;
  if (f_open(f, tmp, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return CALFILES_IO;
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
  // Read it back before it may count
  calfile_head_t back;
  if (!ok || !check_file(tmp, &back) || memcmp(&back, head, sizeof back)) { f_unlink(tmp); return CALFILES_IO; }
  // Then the old one goes, and the new one takes its name
  if (replace && replace[0]) { char old[40]; path(old, replace); f_unlink(old); }
  if (exists(gvc)) f_unlink(gvc);
  if (f_rename(tmp, gvc) != FR_OK) return CALFILES_IO;
  if (name_out) { strcpy(name_out, base); strcat(name_out, ".GVC"); }
  return CALFILES_OK;
}

int calfiles_read_points(const char *name, uint16_t first, uint16_t n, calfile_point_t *out) {
  if (!mount()) return CALFILES_NO_CARD;
  char p[40];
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

int calfiles_delete(const char *name) {
  if (!mount()) return CALFILES_NO_CARD;
  char p[40];
  path(p, name);
  return f_unlink(p) == FR_OK ? CALFILES_OK : CALFILES_IO;
}
