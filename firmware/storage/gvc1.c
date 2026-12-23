/* GrimoireVNA: GVC1 records (T041). GPL v3 or later. */
// See gvc1.h and contracts/storage-format.md. No hardware header: the flash is reached through
// gvc1_flash_t, so the host tests run this file on a model of the F303's flash.
#include <stddef.h>
#include <string.h>
#include "gvc1.h"
#include "crc32.h"

const void *gvc1_check(const void *p, uint32_t size, uint8_t kind, uint32_t *length) {
  gvc1_header_t h;
  if (!p || size < sizeof h) return NULL;
  memcpy(&h, p, sizeof h);
  if (h.magic != GVC1_MAGIC || h.format != GVC1_FORMAT || h.kind != kind || h.state != GVC1_STATE_VALID) return NULL;
  if (h.length > size - sizeof h) return NULL;
  const uint8_t *body = (const uint8_t *)p + sizeof h;
  if (crc32_update(0, body, h.length) != h.crc32) return NULL;
  if (length) *length = h.length;
  return body;
}

void gvc1_seal(gvc1_header_t *h, uint8_t kind, const void *body, uint32_t length) {
  h->magic = GVC1_MAGIC;
  h->format = GVC1_FORMAT;
  h->kind = kind;
  h->state = GVC1_STATE_VALID;
  h->length = length;
  h->crc32 = crc32_update(0, body, length);
}

// Program bytes at addr (even), n bytes; an odd last byte is padded with 0xFF
static void program_bytes(const gvc1_flash_t *fl, uint32_t addr, const uint8_t *src, uint32_t n) {
  uint16_t buf[16];                          // small: the settings are also saved on main()'s 512-byte stack
  while (n) {
    uint32_t hw = 0;
    while (hw < 16 && n) {
      uint16_t v = src[0];
      v |= (uint16_t)((n > 1 ? src[1] : 0xFF) << 8);
      buf[hw++] = v;
      src += n > 1 ? 2 : 1;
      n -= n > 1 ? 2 : 1;
    }
    fl->program(addr, buf, hw);
    addr += 2 * hw;
  }
}

bool gvc1_flash_save(const gvc1_flash_t *fl, uint32_t addr, uint32_t area, uint8_t kind,
                     const void *body, uint32_t length) {
  if (length > area - sizeof(gvc1_header_t)) return false;
  if (fl->power_ok && !fl->power_ok()) return false;      // the battery could not finish it: start nothing
  gvc1_header_t h;
  gvc1_seal(&h, kind, body, length);
  const uint8_t *hb = (const uint8_t *)&h;
  fl->erase(addr, area);
  // The header without its kind and state half-word (offsets 6-7), then the body
  program_bytes(fl, addr, hb, 6);
  program_bytes(fl, addr + 8, hb + 8, sizeof h - 8);
  program_bytes(fl, addr + sizeof h, body, length);
  // Read it all back before it may count
  const uint8_t *m = fl->map(addr);
  if (memcmp(m, hb, 6) || memcmp(m + 8, hb + 8, sizeof h - 8) || memcmp(m + sizeof h, body, length) ||
      m[6] != 0xFF || m[7] != 0xFF)
    return false;
  // Valid: kind and state, the last half-word written
  uint16_t ks = (uint16_t)(kind | (GVC1_STATE_VALID << 8));
  fl->program(addr + 6, &ks, 1);
  uint32_t got;
  return gvc1_flash_load(fl, addr, area, kind, &got) != NULL && got == length;
}

const void *gvc1_flash_load(const gvc1_flash_t *fl, uint32_t addr, uint32_t area, uint8_t kind, uint32_t *length) {
  return gvc1_check(fl->map(addr), area, kind, length);
}

void gvc1_flash_retire(const gvc1_flash_t *fl, uint32_t addr, uint32_t area) {
  fl->erase(addr, area);
}
