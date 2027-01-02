/* GrimoireVNA: the card's side of the modules (T095, T094): GRIMOIRE/MODULES and a module's own file. GPL v3 or later. */
// modrun.h. On the shared fs_volume and fs_file (nanovna.h), like results.c; called only from
// enter() and event handlers, never while drawing (FatFs shares the LCD buffer).
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "modrun.h"

static bool mount(void) { return f_mount(fs_volume, "", 1) == FR_OK; }

int modcard_list(char names[][13], int max) {
  if (!mount()) return -1;
  DIR d;
  FILINFO fi;
  int n = 0;
  if (f_findfirst(&d, &fi, GV_MOD_DIR, "*.GVM") != FR_OK) return 0;
  while (fi.fname[0] && n < max) {
    if (!(fi.fattrib & AM_DIR) && strlen(fi.fname) <= 12) strcpy(names[n++], fi.fname);
    if (f_findnext(&d, &fi) != FR_OK) break;
  }
  f_closedir(&d);
  return n;
}

static bool open_card;

int modcard_open(const char *name, uint32_t *size) {
  char p[sizeof GV_MOD_DIR + 14];
  strcpy(p, GV_MOD_DIR "/");
  strcat(p, name);
  if (f_open(fs_file, p, FA_OPEN_EXISTING | FA_READ) != FR_OK) return -1;
  open_card = true;
  *size = (uint32_t)f_size(fs_file);
  return 0;
}

int modcard_read(uint8_t *dst, uint32_t n) {
  UINT got = 0;
  return open_card && f_read(fs_file, dst, n, &got) == FR_OK ? (int)got : -1;
}

void modcard_close(void) {
  if (open_card) f_close(fs_file);
  open_card = false;
}

static bool open_file, for_reading;

// append 2: to read from it, and it stays open: a read then takes some 2 ms, not 22 (measured, 2027-01-02)
int modfile_open(const char *name, int append) {
  if (!mount()) return -1;
  for_reading = append == 2;
  FRESULT r = f_mkdir("GRIMOIRE");
  if (r != FR_OK && r != FR_EXIST) return -1;
  char p[9 + 14];
  strcpy(p, "GRIMOIRE/");
  strcat(p, name);
  if (f_open(fs_file, p, for_reading ? FA_OPEN_EXISTING | FA_READ : append ? FA_OPEN_APPEND | FA_WRITE : FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return -1;
  open_file = true;
  return 0;
}

int modfile_read(const char *name, uint32_t offset, void *dst, uint32_t n) {
  if (open_file && for_reading) {
    UINT got = 0;
    return f_lseek(fs_file, offset) == FR_OK && f_read(fs_file, dst, n, &got) == FR_OK ? (int)got : -1;
  }
  if (open_file || !mount() || strlen(name) > 20) return -1;
  char p[9 + 21];
  strcpy(p, "GRIMOIRE/");
  strcat(p, name);
  if (f_open(fs_file, p, FA_OPEN_EXISTING | FA_READ) != FR_OK) return -1;
  UINT got = 0;
  FRESULT r = offset ? f_lseek(fs_file, offset) : FR_OK;
  if (r == FR_OK) r = f_read(fs_file, dst, n, &got);
  f_close(fs_file);
  return r == FR_OK ? (int)got : -1;
}

bool modfile_reading(void) { return open_file && for_reading; }
int modfile_write(const void *p, uint32_t n) {
  if (!open_file || for_reading) return -1;
  UINT put = 0;
  return f_write(fs_file, p, n, &put) == FR_OK ? (int)put : -1;
}

void modfile_close(void) {
  if (open_file) f_close(fs_file);
  open_file = false;
}
