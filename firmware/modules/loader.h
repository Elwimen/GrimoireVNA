/* GrimoireVNA: the module loader's checks and choice (T095, the part with no hardware), from DipStick's overlay-poc dt_mods.c. GPL v3 or later. See CREDITS.md. */
// contracts/module-api.md "The loader's checks, in order" and "Which one runs". Pure functions, so
// the host tests (tools/host_tests/test_loader.c, T091) run them on made-up module files; reading the
// card and running a module is the firmware's (modules/modules.c).
#ifndef LOADER_H
#define LOADER_H

#include <stdint.h>
#include <stdbool.h>
#include "grimoire_module.h"

// The checks, in the contract's order; the first that fails decides the row's message
typedef enum {
  GV_OK,
  GV_ERR_NOT_MODULE,    // "Not a GrimoireVNA module."             magic, header size
  GV_ERR_API,           // "Made for another GrimoireVNA version." api
  GV_ERR_DAMAGED,       // "The module file is damaged."           base, sizes, init
  GV_ERR_CRC,           // "The module file is damaged (CRC)."
  GV_ERR_TOO_BIG,       // "The module is too big for this firmware."
  GV_ERR_RAM,           // "Needs more memory than this unit has."
  GV_ERR_NO_START,      // "The module did not start."             init gave no build()
} gv_check_t;

// A card module's file, `size` bytes read (all of it, or as much as there was room for), against
// the module RAM's `room` on this unit (modrun_room). Checks up to the size; GV_ERR_NO_START is the caller's,
// after running init.
gv_check_t gv_check(const uint8_t *file, uint32_t size, uint32_t room);

// The same checks for a file read in pieces (the module list): its header, its size, and its CRC as
// gv_crc_piece() gives it, fed every byte in order from 0 (the crc32 field's bytes count as 0)
gv_check_t gv_check_streamed(const gv_hdr_t *h, uint32_t size, uint32_t crc, uint32_t room);
#define GV_CRC_AT 20                         // the crc32 field's offset in the header
uint32_t gv_crc_piece(uint32_t crc, uint32_t at, const uint8_t *p, uint32_t n);
_Static_assert(__builtin_offsetof(gv_hdr_t, crc32) == GV_CRC_AT, "GV_CRC_AT is the crc32 field");

// One per module found: built in, or a file on the card (checked, status GV_OK or why not)
typedef struct {
  char id[4];
  uint16_t version;
  uint8_t builtin;
  uint8_t status;       // gv_check_t
  uint8_t shown;        // set by gv_choose: this entry is its id's row
  uint8_t from_card;    // set by gv_choose on the shown entry: a card module runs instead of a built-in one
  uint8_t card_status;  // set by gv_choose on a shown built-in entry: a card copy of it was refused
                        // (its gv_check_t, for the row's message); GV_OK none
} gv_entry_t;

// One row per id: the newer version runs; the same version, the built-in one. A refused card
// module is "refused on its row": with a usable built-in one, that row runs the built-in one and
// says why the card's copy was refused (card_status); with nothing usable, the refused entry itself
// is the row, with its message. Returns the rows shown.
int gv_choose(gv_entry_t *e, int n);

#endif
