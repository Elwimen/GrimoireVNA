/* GrimoireVNA: calibrations as files on the SD card (T043). GPL v3 or later. */
// contracts/storage-format.md, data-model.md "Calibration", research R15. Each calibration is one
// GVC1 record (storage/gvc1.h, kind CAL) in GRIMOIRE/CAL/: CALnnnnn.GVC, or SLOTn.GVC from the
// serial `save n`. Its body is a 32-byte head, then the error terms point by point, 40 bytes a
// point (5 complex float32 terms, in NanoVNA-D's order: ED, ES, ER, ET, EX), so a sweep reads
// only the points around its frequencies.
//
// Saving writes <name>.TMP, CRC computed on the way, reads it back and checks the CRC, then
// deletes the file it replaces and renames .TMP to .GVC. At the next start calfiles_cleanup()
// finishes a save cut between the delete and the rename (a .TMP that checks and has no .GVC) and
// deletes any other .TMP, so the previous calibration stays in use.
//
// The card's FATFS and FIL are fs_volume and fs_file (nanovna.h): at the end of the LCD's pixel
// buffer. Every function here opens and closes its file before it returns, so the screen may draw
// between calls, never during one (the shared SPI bus, constitution III).
#ifndef CALFILES_H
#define CALFILES_H

#include <stdbool.h>
#include <stdint.h>

#define CALFILES_DIR      "GRIMOIRE/CAL"
#define CALFILES_BANDS    "BANDS"        // bulk calibration: one file a band, Bnn.GVC (calbulk.h)
#define CALFILE_TERMS     5
#define CALFILE_NAME_MAX  13              // 8.3 and its zero

typedef struct {
  uint32_t lo, hi;                        // range_lo, range_hi, Hz
  uint16_t points;                        // 2..1,001
  uint8_t  steps;                         // CAL_STEP_* (measure/calsel.h)
  uint8_t  kind;                          // CAL_KIND_*
  uint8_t  unit_id[12];                   // the MCU's unique ID
  uint8_t  clock_chip;                    // the chip setting when made
  uint8_t  reserved[3];
  uint32_t made_at;                       // FAT date and time (get_fattime), 0 unknown
} calfile_head_t;
_Static_assert(sizeof(calfile_head_t) == 32, "the calibration body's head is 32 bytes");

typedef float calfile_point_t[CALFILE_TERMS][2];   // 40 bytes

typedef struct {
  char name[CALFILE_NAME_MAX];
  calfile_head_t head;
  bool readable;                          // its record checks (magic, kind, length, CRC)
} calfile_entry_t;

#define CALFILES_OK         0
#define CALFILES_NO_CARD   -1
#define CALFILES_IO        -2             // a read or write failed, or read back wrong
#define CALFILES_BAD       -3             // not a valid calibration record, or no such point
#define CALFILES_LOW_BATTERY -4           // a save not started: the battery could not finish it (T049)

// The unit's MCU unique ID (96 bits)
void calfiles_unit_id(uint8_t id[12]);

// At start: finish or remove what a power cut left (see above). Returns how many it touched.
int calfiles_cleanup(void);

// The calibrations on the card, every record checked; returns how many, or CALFILES_NO_CARD
int calfiles_list(calfile_entry_t *out, int max);

// Save a calibration: get(k) gives point k's terms. replace: a file this one replaces (or NULL);
// slot >= 0 names it SLOTn.GVC, else the next CALnnnnn.GVC. name_out gets the name.
typedef void (*calfile_point_fn)(uint16_t k, calfile_point_t out, void *ctx);
int calfiles_save(const calfile_head_t *head, calfile_point_fn get, void *ctx, const char *replace, int slot,
                  char name_out[CALFILE_NAME_MAX]);

// Points first .. first + n - 1 of a calibration (its head checked, not its CRC: calfiles_list does)
int calfiles_read_points(const char *name, uint16_t first, uint16_t n, calfile_point_t *out);
// The same for many reads of one file: opened once, on the shared fs_file, so nothing else may use the
// card until calfiles_points_close()
int calfiles_points_open(const char *name);
int calfiles_points_get(uint16_t first, uint16_t n, calfile_point_t *out);
void calfiles_points_close(void);
// The full range's calibration, CALFILES_FULL, saved in parts in order: points first.. of head->points;
// the last part completes it (read back, then renamed over the old one, as calfiles_save)
#define CALFILES_FULL "FULL.GVC"
int calfiles_save_part(const calfile_head_t *head, uint16_t first, uint16_t n, calfile_point_fn get, void *ctx);

int calfiles_delete(const char *name);

// Band calibrations (bulk calibration, measure/calbulk.h): CALFILES_BANDS/Bnn.GVC in CALFILES_DIR,
// one a band (nn: the band id), saved as calfiles_save saves (through .TMP, read back), each
// replacing only its band's. They are not in calfiles_list: the store keeps only which exist.
int  calfiles_save_band(int band, const calfile_head_t *head, calfile_point_fn get, void *ctx);
void calfiles_band_name(int band, char out[16]);          // "BANDS/Bnn.GVC", as calfiles_read_points takes it
typedef void (*calfile_band_fn)(int band, const calfile_head_t *head, void *ctx);
int  calfiles_bands(calfile_band_fn each, void *ctx);     // each valid band file (CRC checked): how many, or NO_CARD
int  calfiles_read_head(const char *name, calfile_head_t *head);   // its head only (no CRC: calfiles_bands checks it)
int  calfiles_bands_delete(void);                        // every band file
// The bulk run's raw readings between its steps: n bytes at offset of BANDS/SPOOL.TMP (cleaned up at start)
int  calfiles_spool(bool write, uint32_t offset, void *p, uint32_t n);
void calfiles_spool_drop(void);

#endif
