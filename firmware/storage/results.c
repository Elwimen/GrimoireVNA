/* GrimoireVNA: saved results as files on the SD card (T063), written as storage/calfiles.c writes calibrations. GPL v3 or later. */
// See results.h.
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "crc32.h"
#include "gvc1.h"
#include "results.h"

static bool mount(void) { return f_mount(fs_volume, "", 1) == FR_OK; }

static void path(char *out, uint32_t seq, const char *ext) {
  plot_printf(out, 40, "%s/RES%05u.%s", RESULTS_DIR, (unsigned)seq, ext);
}

static bool make_dirs(void) {
  FRESULT r = f_mkdir("GRIMOIRE");
  if (r != FR_OK && r != FR_EXIST) return false;
  r = f_mkdir(RESULTS_DIR);
  return r == FR_OK || r == FR_EXIST;
}

static uint32_t number_of(const char *fname) {   // RESnnnnn.xxx -> nnnnn, 0 when not one of ours
  uint32_t v = 0;
  if (strncmp(fname, "RES", 3)) return 0;
  for (int i = 3; i < 8; i++) {
    if (fname[i] < '0' || fname[i] > '9') return 0;
    v = v * 10 + (uint32_t)(fname[i] - '0');
  }
  return v;
}

// The record at p checked whole (header, length, CRC); its body into r
static bool check_file(const char *p, result_t *r) {
  FIL *f = fs_file;
  if (f_open(f, p, FA_OPEN_EXISTING | FA_READ) != FR_OK) return false;
  gvc1_header_t h;
  UINT got;
  bool ok = f_read(f, &h, sizeof h, &got) == FR_OK && got == sizeof h && h.magic == GVC1_MAGIC &&
            h.format == GVC1_FORMAT && h.kind == GVC1_KIND_RESULT && h.state == GVC1_STATE_VALID &&
            h.length == sizeof *r && f_size(f) == sizeof h + sizeof *r &&
            f_read(f, r, sizeof *r, &got) == FR_OK && got == sizeof *r;
  f_close(f);
  return ok && crc32_update(0, r, sizeof *r) == h.crc32 && r->curve_n >= 2 && r->curve_n <= RESULT_CURVE;
}

// The sweep thread's stack is 1.5 KB and FatFs takes half of it to rename a file. What needs a record
// or a folder scan (150 to 250 bytes each) is a function of its own here, never inlined, so its stack
// is free again before the rename (tools/memview, 2026-12-23: SAVE could reach past the stack's end)
#define OWN_FRAME __attribute__((noinline))

static OWN_FRAME bool exists(const char *p) {
  FILINFO fi;
  return f_stat(p, &fi) == FR_OK;
}

static OWN_FRAME bool whole(const char *p) {
  result_t r;
  return check_file(p, &r);
}

static OWN_FRAME bool holds(const char *p, const result_t *r) {
  result_t back;
  return check_file(p, &back) && !memcmp(&back, r, sizeof back);
}

// The lowest-numbered .TMP above `after`, or 0
static OWN_FRAME uint32_t tmp_after(uint32_t after) {
  DIR d;
  FILINFO fi;
  uint32_t next = 0;
  if (f_findfirst(&d, &fi, RESULTS_DIR, "RES?????.TMP") != FR_OK) return 0;
  while (fi.fname[0]) {
    uint32_t v = number_of(fi.fname);
    if (v > after && (!next || v < next)) next = v;
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return next;
}

int results_cleanup(void) {
  if (!mount()) return RESULTS_NO_CARD;
  int touched = 0;
  for (uint32_t n = 0; (n = tmp_after(n)) != 0; touched++) {
    char tmp[40], gvc[40];
    path(tmp, n, "TMP"); path(gvc, n, "GVC");
    if (whole(tmp) && !exists(gvc)) f_rename(tmp, gvc);   // cut between the write and the rename
    else f_unlink(tmp);
  }
  return touched;
}

int results_numbers(uint32_t *out, int max) {
  if (!mount()) return RESULTS_NO_CARD;
  DIR d;
  FILINFO fi;
  int n = 0;
  if (f_findfirst(&d, &fi, RESULTS_DIR, "RES?????.GVC") != FR_OK) return 0;
  while (fi.fname[0]) {
    uint32_t v = number_of(fi.fname);
    if (v && max > 0 && (n < max || v > out[max - 1])) {   // newest first; when full, the oldest goes
      int i = n < max ? n++ : max - 1;
      while (i > 0 && out[i - 1] < v) { out[i] = out[i - 1]; i--; }
      out[i] = v;
    }
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return n;
}

int results_read(uint32_t seq, result_t *r) {
  if (!mount()) return RESULTS_NO_CARD;
  char p[40];
  path(p, seq, "GVC");
  return check_file(p, r) && r->seq == seq ? RESULTS_OK : RESULTS_BAD;
}

// One past the highest number on the card (.GVC or .TMP)
static OWN_FRAME uint32_t next_number(void) {
  DIR d;
  FILINFO fi;
  uint32_t top = 0;
  if (f_findfirst(&d, &fi, RESULTS_DIR, "RES?????.*") != FR_OK) return 1;
  while (fi.fname[0]) {
    uint32_t v = number_of(fi.fname);
    if (v > top) top = v;
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return top + 1;
}

int results_save(result_t *r) {
  if (r->curve_n < 2 || r->curve_n > RESULT_CURVE) return RESULTS_BAD;
  if (!battery_save_ok()) return RESULTS_LOW_BATTERY;
  if (!mount()) return RESULTS_NO_CARD;
  if (!make_dirs()) return RESULTS_IO;
  r->seq = next_number();
  if (r->seq > 99999) return RESULTS_IO;
  char tmp[40], gvc[40];
  path(tmp, r->seq, "TMP"); path(gvc, r->seq, "GVC");
  FIL *f = fs_file;
  if (f_open(f, tmp, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return RESULTS_IO;
  gvc1_header_t h = { GVC1_MAGIC, GVC1_FORMAT, GVC1_KIND_RESULT, GVC1_STATE_VALID, sizeof *r, crc32_update(0, r, sizeof *r) };
  UINT put;
  bool ok = f_write(f, &h, sizeof h, &put) == FR_OK && put == sizeof h &&
            f_write(f, r, sizeof *r, &put) == FR_OK && put == sizeof *r;
  if (f_close(f) != FR_OK) ok = false;
  if (!ok || !holds(tmp, r)) { f_unlink(tmp); return RESULTS_IO; }
  if (f_rename(tmp, gvc) != FR_OK) return RESULTS_IO;
  return RESULTS_OK;
}

int results_delete(uint32_t seq) {
  if (!mount()) return RESULTS_NO_CARD;
  char p[40];
  path(p, seq, "GVC");
  return f_unlink(p) == FR_OK ? RESULTS_OK : RESULTS_IO;
}
