/* GrimoireVNA: GVC1 records, the stored format of settings, calibrations and saved results (interface for T041; tested by T037). GPL v3 or later. */
// contracts/storage-format.md "Record format: GVC1". A record is a 16-byte header and a body. It
// counts only when its magic, format, kind, state, length and CRC all check: anything else is
// empty, so DipStick's or the stock firmware's data in the same place is empty (FR-007).
//
// In flash (the settings record) a record becomes valid only after its body is written and read
// back: the header goes in with the half-word that holds kind and state left erased (0xFFFF), and
// that half-word is written last. A power cut at any step leaves no valid record, never a wrong
// one. Every half-word is programmed once after an erase (the flash refuses a second write of a
// programmed half-word, except possibly to 0x0000; nothing here depends on that exception), so
// retiring a flash record erases its area.
//
// In a file on the card (calibrations, saved results) the state is written valid (0x7F) before the
// CRC is computed; gvc1_seal() makes such a header, and gvc1_check() reads any record.
#ifndef GVC1_H
#define GVC1_H

#include <stdbool.h>
#include <stdint.h>

#define GVC1_MAGIC            0x31435647u    // "GVC1", little-endian
#define GVC1_FORMAT           1
#define GVC1_KIND_SETTINGS    1
#define GVC1_KIND_CAL         2
#define GVC1_KIND_RESULT      3
#define GVC1_STATE_WRITTEN    0xFF
#define GVC1_STATE_VALID      0x7F
#define GVC1_STATE_RETIRED    0x00

typedef struct {
  uint32_t magic;
  uint16_t format;
  uint8_t  kind;
  uint8_t  state;
  uint32_t length;                           // body bytes
  uint32_t crc32;                            // CRC-32 (lib/crc32.h) of the body
} gvc1_header_t;
_Static_assert(sizeof(gvc1_header_t) == 16, "GVC1 header is 16 bytes");

// The body of the record at p (size bytes readable there), if it is a valid record of this kind
// whose body fits in size: returns it and its length; else NULL (empty)
const void *gvc1_check(const void *p, uint32_t size, uint8_t kind, uint32_t *length);

// A valid header for a body, for a file: state valid, CRC over the body
void gvc1_seal(gvc1_header_t *h, uint8_t kind, const void *body, uint32_t length);

// Flash, through the unit's driver (platform/hardware.h) or a test's model
typedef struct {
  void (*erase)(uint32_t addr, uint32_t size);                          // whole pages
  void (*program)(uint32_t addr, const uint16_t *data, uint32_t halfwords);
  const uint8_t *(*map)(uint32_t addr);                                 // read it in place
  bool (*power_ok)(void);           // NULL, or false when the battery could not finish a save (T049)
} gvc1_flash_t;

// Save a record into the area at addr (area bytes, whole pages): erase, write the header with
// kind and state erased, write the body, read it all back, then write kind and state valid.
// Returns false, leaving no valid record, if it does not fit or does not read back; and false,
// touching nothing (the old record stays), when power_ok() says the battery is too low.
bool gvc1_flash_save(const gvc1_flash_t *fl, uint32_t addr, uint32_t area, uint8_t kind,
                     const void *body, uint32_t length);
// The body of the valid record of this kind in the area, or NULL
const void *gvc1_flash_load(const gvc1_flash_t *fl, uint32_t addr, uint32_t area, uint8_t kind, uint32_t *length);
// Retire it: erase the area
void gvc1_flash_retire(const gvc1_flash_t *fl, uint32_t addr, uint32_t area);

#endif
