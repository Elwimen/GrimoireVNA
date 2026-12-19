/* Modified for GrimoireVNA: moved from DipStick vna_modules/dt_mod_api.h (DT-2.0 test 7 + overlay-poc ae8c9b8); include paths flattened. See CREDITS.md. */
/*
 * DipStick modules: measurement screens loaded from the SD card (make TARGET=F303 MODS=1).
 * The contract between the firmware and a module. A module is a small binary, linked to run at
 * DT_MOD_BASE, kept as DIPSTICK/MODS/<name>.DSM on the card. Advanced > Modules lists the ones
 * found; opening one copies it into RAM, checks it and runs it until BACK.
 *
 * A module draws nothing itself: it fills a dt_mod_view_t (title, rows, a note, its action key)
 * and the firmware draws that as a list screen in the theme in use. Everything else it needs
 * from the unit goes through dt_mod_api_t. Change either struct only by adding to the end, and
 * raise DT_MOD_API when a change would break a module built for the old one.
 * GPL v3 or later, same as NanoVNA-D.
 */
#pragma once
#include <stdint.h>

#define DT_MOD_MAGIC 0x314D5344u     // "DSM1" at the start of the file
#define DT_MOD_API   1               // the firmware loads only modules built for this version
#define DT_MOD_BASE  0x20006800u     // where a module runs: the top 6 KB of the 32 KB every H4 has
#define DT_MOD_SIZE  0x1800u         // code, data and zeroed data together
#define DT_MOD_ROWS  8               // rows a module can show
#define DT_MOD_DIR   "DIPSTICK/MODS"

typedef struct {
  const char *label;                 // left-hand text
  const char *value;                 // right-hand text, may be NULL
  uint8_t good, warn;                // draw the value in the good / warn colour
  uint8_t stars;                     // 1-5: rating left of the value, 0 none
} dt_mod_row_t;

typedef struct {
  const char *title;                 // status bar, e.g. "DIP FINDER"
  const char *note;                  // a line or two under the rows, may be NULL
  const char *action;                // the main key (BACK, UP and DOWN are the firmware's), NULL none
  dt_mod_row_t rows[DT_MOD_ROWS];
  uint8_t n_rows;
  uint8_t sel;                       // the highlighted row (set by the firmware before build())
} dt_mod_view_t;

// What the firmware offers a module. Check api->size before using an entry added after version 1.
typedef struct {
  uint16_t version;                  // DT_MOD_API
  uint16_t size;                     // sizeof this struct in the firmware
  // Sweep lo..hi on both ports with the calibration that covers it. Returns the points swept,
  // 0 if no calibration covers the range. The data stays until the next sweep.
  int      (*sweep)(uint32_t lo, uint32_t hi, uint16_t points);
  void     (*s11)(int i, float *re, float *im);   // calibrated reflection at point i of the last sweep
  void     (*s21)(int i, float *re, float *im);   // calibrated transmission (PORT 2)
  uint32_t (*freq)(int i);                        // frequency of point i of the last sweep
  int      (*band)(uint32_t *lo, uint32_t *hi, const char **name);   // the band in use: 1, or 0 if none
  char    *(*fmt_uint)(char *p, uint32_t v);      // digits at p, returns the end (terminated)
  char    *(*fmt_fixed)(char *p, float v, int decimals);
  void     (*redraw)(void);                       // draw the view now (e.g. "Measuring..." before a sweep)
} dt_mod_api_t;

// What a module gives back from its init function
typedef struct {
  void (*build)(dt_mod_view_t *v);   // fill the view: called before every draw, starts zeroed
  void (*action)(void);              // the action key
  void (*select)(int row);           // jog push or a tap on a row
  void (*leave)(void);               // BACK: the module is about to be dropped (may be NULL)
} dt_mod_t;

typedef const dt_mod_t *(*dt_mod_init_t)(const dt_mod_api_t *api);

// The first bytes of a module file, and of the module in RAM
typedef struct {
  uint32_t magic;                    // DT_MOD_MAGIC
  uint16_t api;                      // DT_MOD_API it was built for
  uint16_t hdr_size;                 // sizeof(dt_mod_hdr_t)
  uint32_t base;                     // DT_MOD_BASE it was linked for
  uint32_t load_size;                // bytes in the file
  uint32_t mem_size;                 // load_size plus the zeroed data: at most DT_MOD_SIZE
  uint32_t crc;                      // CRC-32 of the file with this field as 0 (tools/dsm_pack.py)
  dt_mod_init_t init;
  char name[20];                     // shown in the list
  char info[40];                     // the note under the list
} dt_mod_hdr_t;

#if defined(__arm__)
_Static_assert(sizeof(dt_mod_hdr_t) == 88, "the module header is part of the file format");
#endif
