/* GrimoireVNA: what a module was set to, kept on the card between two times it is opened (owner, 2027-01-02). GPL v3 or later. */
// A file of its own, GRIMOIRE/<ID>.SET: the format's version, how many bytes, a check sum, and the bytes of the
// variables listed. Without a card, or with a file that is damaged or of another version, the module starts as it
// always did. Read in init(); written when something goes out and when the module closes, and only if it changed.
//   What is ON or SENDING is never in the list: nothing goes out by itself.
#ifndef SETUP_H
#define SETUP_H
#include "gv_mod.h"
typedef struct { void *at; uint8_t n; } kept_t;
#define KEEP(v) { &(v), sizeof(v) }
#define SETUP_MAX 120

static int setup_sum(const uint8_t *b, int n) {
  unsigned s = 7;
  for (int i = 0; i < n; i++) if (i != 2 && i != 3) s = s * 31 + b[i];
  return (int)(s & 0xFFFF);
}
// To and from the bytes of the file; returns how many
static int setup_copy(uint8_t *b, const kept_t *k, int count, int out) {
  int n = 4;
  for (int i = 0; i < count; i++) for (int j = 0; j < k[i].n && n < SETUP_MAX; j++, n++) {
    uint8_t *v = (uint8_t *)k[i].at + j;
    if (out) b[n] = *v; else *v = b[n];
  }
  return n;
}
static int setup_load(const gv_api_t *api, const char *file, uint8_t version, const kept_t *k, int count) {
  uint8_t b[SETUP_MAX + 1];
  int n = 4;
  for (int i = 0; i < count; i++) n += k[i].n;
  if (api->file_read(file, 0, b, sizeof b) != n || b[0] != version || b[1] != n) return 0;
  if ((b[2] | b[3] << 8) != setup_sum(b, n)) return 0;
  setup_copy(b, k, count, 0);
  return 1;
}
static void setup_save(const gv_api_t *api, const char *file, uint8_t version, const kept_t *k, int count) {
  uint8_t b[SETUP_MAX], was[16];
  int n = setup_copy(b, k, count, 1), sum, same = 1;
  b[0] = version; b[1] = (uint8_t)n;
  sum = setup_sum(b, n);
  b[2] = (uint8_t)sum; b[3] = (uint8_t)(sum >> 8);
  for (int i = 0; i <= n && same; i++) {        // in small pieces: the stack is short
    if (i % 16 == 0) { int left = n - i < 16 ? n - i : 16; same = api->file_read(file, (uint32_t)i, was, 16) == left; }
    if (i < n && b[i] != was[i % 16]) same = 0;
  }
  if (same || api->file_open(file, 0) < 0) return;
  api->file_write(b, (uint32_t)n);
  api->file_close();
}
#endif
