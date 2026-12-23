/* GrimoireVNA: the module loader's checks and choice (T095, the part with no hardware), from DipStick's overlay-poc dt_mods.c (dt_mod_check). GPL v3 or later. See CREDITS.md. */
// See loader.h.
#include <string.h>
#include "loader.h"
#include "crc32.h"

// The checks after the magic and the header size need the whole header; the CRC is the caller's
// (computed with its own field taken as 0), so a file read in pieces is checked the same way
gv_check_t gv_check_streamed(const gv_hdr_t *hp, uint32_t size, uint32_t crc, uint32_t room) {
  gv_hdr_t h;
  if (size < sizeof h) return GV_ERR_NOT_MODULE;
  memcpy(&h, hp, sizeof h);
  if (h.magic != GV_MOD_MAGIC || h.hdr_size != sizeof h) return GV_ERR_NOT_MODULE;
  if (h.api != GV_MOD_API) return GV_ERR_API;
  // base, the sizes and init: the file's own account of itself
  uint32_t lo = h.base + sizeof h, hi = h.base + h.load_size;
  if (h.base != GV_MOD_BASE || h.load_size != size || h.mem_size < h.load_size ||
      !(h.init & 1u) || (h.init & ~1u) < lo || (h.init & ~1u) >= hi) return GV_ERR_DAMAGED;
  if (crc != h.crc32) return GV_ERR_CRC;
  if (h.mem_size > GV_MOD_SIZE_MAX) return GV_ERR_TOO_BIG;
  if (h.mem_size > room) return GV_ERR_RAM;
  return GV_OK;
}

uint32_t gv_crc_piece(uint32_t c, uint32_t at, const uint8_t *p, uint32_t n) {
  static const uint8_t zero[4] = { 0, 0, 0, 0 };
  for (uint32_t end = at + n; at < end; ) {   // the bytes of the crc32 field count as 0
    if (at >= GV_CRC_AT && at < GV_CRC_AT + 4) {
      uint32_t k = GV_CRC_AT + 4 - at;
      if (k > end - at) k = end - at;
      c = crc32_update(c, zero, k); p += k; at += k;
      continue;
    }
    uint32_t k = at < GV_CRC_AT ? GV_CRC_AT - at : end - at;
    if (k > end - at) k = end - at;
    c = crc32_update(c, p, k); p += k; at += k;
  }
  return c;
}

gv_check_t gv_check(const uint8_t *file, uint32_t size, uint32_t room) {
  if (size < sizeof(gv_hdr_t)) return GV_ERR_NOT_MODULE;
  return gv_check_streamed((const gv_hdr_t *)(const void *)file, size, gv_crc_piece(0, 0, file, size), room);
}

int gv_choose(gv_entry_t *e, int n) {
  int rows = 0;
  for (int i = 0; i < n; i++) e[i].shown = e[i].from_card = 0, e[i].card_status = GV_OK;
  for (int i = 0; i < n; i++) {
    bool first = true;                       // the first entry of its id does the choosing
    for (int j = 0; j < i; j++) if (!memcmp(e[j].id, e[i].id, 4)) first = false;
    if (!first) continue;
    int best = -1, bi = -1, refused = -1;    // the best usable; a built-in one; a refused card one
    for (int j = i; j < n; j++) {
      if (memcmp(e[j].id, e[i].id, 4)) continue;
      if (e[j].builtin && (bi < 0 || e[j].version > e[bi].version)) bi = j;
      if (e[j].status != GV_OK) { if (!e[j].builtin && refused < 0) refused = j; continue; }
      if (best < 0 || e[j].version > e[best].version ||
          (e[j].version == e[best].version && e[j].builtin && !e[best].builtin)) best = j;
    }
    int show = best >= 0 ? best : refused;   // nothing usable: the refused one, with its message
    if (show < 0) continue;
    e[show].shown = 1;
    if (best >= 0 && !e[best].builtin && bi >= 0) e[best].from_card = 1;
    if (best >= 0 && e[best].builtin && refused >= 0) e[best].card_status = e[refused].status;   // refused on its row
    rows++;
  }
  return rows;
}
