/* GrimoireVNA: the help pages, a text file on the SD card (owner, 2026-12-23). GPL v3 or later. */
// See helpfile.h.
#include <stdbool.h>
#include "helpfile.h"

int helpfile_page(int (*next)(void *ctx), void *ctx, const char *name, char *buf, int size) {
  enum { AT_START, IN_NAME, IN_END, OTHER } line = AT_START;   // the line so far: nothing, "[" and name's first k, "[name]", not that
  int n = 0, k = 0, c;
  bool in = false;                           // in the page wanted
  while ((c = next(ctx)) >= 0) {
    if (c == '\r') continue;                 // a file edited on Windows
    if (in) {
      if (line == AT_START && c == '[') break;   // the next page
      if (n < size - 1) buf[n++] = (char)c;
      line = c == '\n' ? AT_START : OTHER;
      continue;
    }
    if (c == '\n') { in = line == IN_END; line = AT_START; k = 0; }
    else if (line == AT_START && c == '[') line = IN_NAME;
    else if (line == IN_NAME && name[k] && c == name[k]) k++;
    else if (line == IN_NAME && !name[k] && c == ']') line = IN_END;
    else line = OTHER;
  }
  while (n > 0 && buf[n - 1] == '\n') n--;
  if (size > 0) buf[n] = 0;
  return n > 0 ? n : HELPFILE_MISSING;
}

#ifndef HELPFILE_CORE_ONLY
#include "ch.h"
#include "hal.h"
#include "nanovna.h"

static int next_byte(void *f) {
  uint8_t b;
  UINT got;
  return f_read((FIL *)f, &b, 1, &got) == FR_OK && got ? b : -1;   // from the FIL's own sector buffer
}

int helpfile_load(const char *name, char *buf, int size) {
  if (f_mount(fs_volume, "", 1) != FR_OK) return HELPFILE_NO_CARD;
  if (f_open(fs_file, HELPFILE_PATH, FA_OPEN_EXISTING | FA_READ) != FR_OK) return HELPFILE_MISSING;
  int n = helpfile_page(next_byte, fs_file, name, buf, size);
  f_close(fs_file);
  return n;
}
#endif
