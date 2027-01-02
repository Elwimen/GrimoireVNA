/* GrimoireVNA: the module contract in C, Module API v1 (T094), grown from DipStick's overlay-poc dt_mod_api.h (DT-2.0 test 7 + overlay-poc ae8c9b8). GPL v3 or later. See CREDITS.md. */
// specs/001-grimoirevna-firmware/contracts/module-api.md. Shared by the firmware (modules/api.c,
// loader.c, the view drawing) and every module, card or built in. A module draws nothing itself: it
// fills a gv_view_t, and the firmware draws it in its own look. Change the structs only by adding
// to their ends, and raise GV_MOD_API when a change would break a module built for the old one.
#ifndef GRIMOIRE_MODULE_H
#define GRIMOIRE_MODULE_H

#include <stddef.h>
#include <stdint.h>

#define GV_MOD_MAGIC 0x314D5647u     // "GVM1" at the start of the file
#define GV_MOD_API   1               // the firmware runs only modules built for this version
#define GV_MOD_BASE  0x20006800u     // where a card module runs, and a built-in one keeps its data
#define GV_MOD_SIZE  0x1800u         // 6 KB: code, data and zeroed data (a built-in module: data only)
#define GV_MOD_SIZE_MAX 0x3800u      // 14 KB for a card module, on units whose RAM above 32 KB passes the test at
                                     // start (platform/chip.h); others refuse one over GV_MOD_SIZE
#define GV_MOD_DIR   "GRIMOIRE/MODULES"
#define GV_FLAG_BUILTIN 0x0001u      // header flags bit 0: built into part C

//------------------------------------------------------------------------------
// Views: what a module shows, drawn by the firmware
//------------------------------------------------------------------------------
enum { GV_VIEW_LIST, GV_VIEW_BIG, GV_VIEW_CHART };
#define GV_ROWS        10            // list rows (Choke Check: the 10 HF bands); the big view uses the first 4 as its detail rows
#define GV_LINES       20
#define GV_LINE        38
#define GV_CHART_MAX   101           // points of a chart trace

typedef struct {
  const char *label;                 // left-hand text
  const char *value;                 // right-hand text, may be NULL
  uint8_t good, warn;                // the value in the good / warn colour
  uint8_t rating;                    // 1-5: five squares beside the value; 0 none
} gv_row_t;

// A part of a circuit the firmware draws under a list view, from the left (`from`) to the right (`to`)
enum { GV_COIL, GV_CAPACITOR, GV_RESISTOR };
enum { GV_SERIES, GV_GROUND, GV_ACROSS };
#define GV_PARTS       4
typedef struct {
  uint8_t kind;                      // GV_COIL...
  uint8_t ground;                    // GV_SERIES, GV_GROUND: from the line to ground, or GV_ACROSS (one part, the
                                     // last): from end to end across the others, which are in series then
  const char *name, *value;          // "L1", "270 nH"
} gv_part_t;

#define GV_HOLD        (-1)          // select()'s row for a held finger
typedef struct {
  uint8_t kind;                      // GV_VIEW_*
  const char *title;                 // the status bar, e.g. "Dip Finder"
  const char *note;                  // a line or two at the bottom, may be NULL
  const char *action;                // the main key (BACK and moving are the firmware's), NULL none
  // GV_VIEW_LIST, and the big view's detail rows
  gv_row_t rows[GV_ROWS];
  uint8_t n_rows;
  uint8_t sel;                       // the highlighted row (set by the firmware before build())
  // GV_VIEW_BIG
  const char *big_label;             // over the big value, e.g. "Z0"
  const char *big_value;             // e.g. "50.3"
  const char *big_unit;              // after it, e.g. "ohm"; may be NULL
  uint8_t big_rating;                // 1-5, 0 none
  // GV_VIEW_CHART: n_series series of `points` values each, evenly from x_lo to x_hi (Hz)
  const float *series[2];
  uint8_t n_series;
  uint16_t points;                   // up to GV_CHART_MAX
  float ymin, ymax;                  // the scale
  const char *ylabel;                // e.g. "dB"
  uint32_t x_lo, x_hi;
  int16_t marker;                    // the marker's point (set by the firmware before build(): the jog
                                     // and taps move it); the module may move it, or set -1 for none
  const char *marker_text;           // its reading, in the marker row
  // Any view (check api->size covers `range` before setting it: an older firmware's view has no such field)
  uint8_t range;                     // 1: a RANGE key, which sets the range api->range gives
  // Check api->view_size covers these before setting them
  uint8_t log;                       // chart: log scales. The series, ymin and ymax are log10 values (ymin, ymax
                                     // whole, at most 5 apart: -1 is labelled 0.1, 3 is 1k), and the points are
                                     // evenly spaced on a log frequency scale from x_lo to x_hi
  const char *key2;                  // one more key, left of the action: calls the module's key2()
  // A list view with up to 6 rows: a circuit under the note (GV_PARTS parts at most). Check view_size as above
  const gv_part_t *circuit;          // NULL: none
  uint8_t n_circuit;
  const char *from, *to;             // what its ends go to, e.g. "RADIO" and "ANTENNA"
  // Added 2026-12-30: a chart's marker that snaps and picks
  const uint8_t *stops;              // the points the jog steps through, rising (past the last: the keys); a tap near one goes to it
  uint8_t n_stops;                   // 0: the marker goes point by point
  uint8_t pick;                      // 1: a push, or a tap on the marker, calls select() with the marker's point
  uint8_t hold;                      // 1: a finger held anywhere above the keys calls select(GV_HOLD)
  // A list view without rows: lines of text, as they come in from the air (added 2027-01-02, check view_size); up to
  // GV_LINES of GV_LINE characters, the note under them
  const char *const *lines;
  uint8_t n_lines;
  // A list view without rows: pic_h rows of the screen under the title are the module's, for api->picture; lines and the
  // note come under them. They stay when the rest is drawn again, and are blank after another screen (2027-01-02)
  uint16_t pic_h;
  // GV_VIEW_BIG with series[0]: a small chart of it under the note, ymin to ymax, ylabel over it
} gv_view_t;

//------------------------------------------------------------------------------
// The firmware's side: gv_api_t, version 1. Check api->size before using an entry added after v1.
//------------------------------------------------------------------------------
#define GV_RGB(r, g, b) ((uint16_t)(((g) & 0x1C) << 11 | ((b) & 0xF8) << 5 | ((r) & 0xF8) | ((g) & 0xE0) >> 5))   // as the display wants it
#define GV_TX_OFF INT32_MIN
#define GV_TX_END (INT32_MIN + 1)
typedef struct { uint16_t year; uint8_t month, day, hour, minute, second; } gv_time_t;
typedef struct { uint32_t f; float re, im; } gv_point_t;

// A LoRa packet while api->lora puts it together: it goes on; it is whole; its CRC is wrong; not a header; a header that
// says the long interleaver, which is not known here
#define GV_LORA_MOST 255
enum { GV_LORA_MORE, GV_LORA_GOOD, GV_LORA_BAD, GV_LORA_NOT, GV_LORA_LONG };
typedef struct { uint16_t nib, need; uint8_t len, cr, crc, buf[GV_LORA_MOST + 2]; } gv_lora_t;

typedef struct {
  uint16_t version;                  // GV_MOD_API
  uint16_t size;                     // sizeof this struct in the firmware
  // Sweep lo..hi on both ports with the calibration that covers it: the points swept, 0 if none
  // covers the range. The data stays until the next sweep.
  int      (*sweep)(uint32_t lo, uint32_t hi, uint16_t points);
  void     (*s11)(int i, float *re, float *im);   // calibrated reflection at point i
  void     (*s21)(int i, float *re, float *im);   // calibrated transmission (PORT 2)
  uint32_t (*freq)(int i);
  int      (*cal_state)(void);                    // 0 none, 1 rough, 2 calibrated: the last sweep's
  int      (*band)(uint32_t *lo, uint32_t *hi, const char **name);   // the band in use: 1, or 0
  float    (*z_ref)(void);                        // 50 or 75 ohm (Settings)
  char    *(*fmt_uint)(char *p, uint32_t v);      // digits at p, returns the end (terminated)
  char    *(*fmt_fixed)(char *p, float v, int decimals);
  void     (*redraw)(void);                       // draw the view now ("Measuring..." before a sweep)
  // The number keypad for a whole number lo..hi, `now` shown: done(v) runs once a number is entered
  // and this module's view is current again; nothing on BACK. prompt: up to 23 bytes (copied).
  void     (*keypad)(const char *prompt, uint32_t now, uint32_t lo, uint32_t hi, const char *unit,
                     void (*done)(uint32_t v));
  // Inside GRIMOIRE/ only; < 0 no card. append 1: behind what is there; 2 (2027-01-02): to read from it with file_read,
  // whose name then does not count: some 2 ms a read, not 22. Nothing is drawn while a file is open
  int      (*file_open)(const char *name, int append);
  int      (*file_write)(const void *p, uint32_t n);
  void     (*file_close)(void);
  int      (*now)(gv_time_t *t);                  // 0 when the clock has not been set
  void     (*set_tick)(uint32_t ms);              // tick() every ms (at least 20; 0 stops)
  int      (*copy_sweep)(gv_point_t *dst, int max);   // the last sweep's frequencies and S11
  int      (*cal_steps)(void);   // the last sweep's calibration: bit 0 OPEN, 1 SHORT, 2 LOAD, 3 THRU (PORT 2 needs THRU)
  void     (*range)(uint32_t *lo, uint32_t *hi);  // the range the measuring tools share, set by the user
  uint16_t view_size;                // sizeof gv_view_t in the firmware
  // Measuring all the time: the main loop sweeps lo..hi from now on, so the jog and the screen keep
  // working, and tick() runs after each whole sweep of it. 0, and nothing changed, when no
  // calibration covers the range; points 0 stops it.
  int      (*live)(uint32_t lo, uint32_t hi, uint16_t points);
  // Added 2026-12-26: check api->size covers them
  int      (*units)(void);                        // 0 metres, 1 feet (Settings)
  // The bands of a group (GV_BANDS_HF...): how many there are; k's edges in the user's ITU region and its name
  int      (*bands)(int group, int k, uint32_t *lo, uint32_t *hi, const char **name);
  // Added 2026-12-29: the receiver alone, for a signal from outside (firmware/measure/receiver.h). The unit's
  // own signal is off and nothing sweeps until rx(0, ...), which also runs when the module goes.
  uint32_t (*rx)(uint32_t lo, int port, int gain, uint32_t *uhz);   // the LO as it is, in Hz and millionths; 0: out of range
  int      (*rx_samples)(int16_t *dst, int n, int skip);            // 192,000 a second; fewer: a key or a touch came
  int      (*rx_iq)(float *dst, int n, int buffers, int skip);      // around 12 kHz, pairs of buffers x 250 us each
  int32_t  (*clock_ppb)(const int32_t *set);                        // the crystal's known error; set: kept in the settings
  uint32_t (*ms)(void);                           // milliseconds since the start, added 2026-12-30
  float   *(*rx_buffer)(void);                    // 800 floats to work in between rx(lo, ...) and rx(0, ...): the sweep's own, idle then
  // Added 2026-12-30: a signal 48 kHz over the LO (rx), without a gap: n pairs, Hz from there and the amplitude in
  // counts, each the mean over `every` of 96,000 values a second. 0: a key or a touch came
  int      (*rx_demod)(float *dst, int n, int every, int skip);
  // Added 2027-01-01: PORT 1 as a generator (firmware/measure/receiver.h). Nothing sweeps until tx(0, 0), which
  // also runs when the module goes. tx: 10 kHz to 290 MHz, drive 0 .. 3, or -1: silent, and no sweep on PORT 1 either; f, or 0 when out of range. tx_play:
  // next() every 250 us gives millihertz from f, or GV_TX_OFF, or GV_TX_END; 1 at the end, 0: a key or a touch came
  uint32_t (*tx)(uint32_t f, int drive);
  int      (*tx_play)(int32_t (*next)(uint32_t slot));
  // Added 2027-01-02: a pad of capitals, digits and / ? . - to change the text in buf (size with its end, 37 at
  // most); done() after ENTER, not after BACK. Does not block, as keypad()
  void     (*text)(const char *prompt, char *buf, int size, void (*done)(void));
  // tx_play with per_second values, 100 to 50,000, by the CPU's clock; *late (may be NULL): how many were skipped
  int      (*tx_stream)(int32_t (*next)(uint32_t n), uint32_t per_second, uint32_t *late);
  // The station, kept in the settings: 0 the callsign (with an SSID, up to 11), 1 the locator (4 to 10); "" not set
  const char *(*station)(int what, const char *set);
  // n bytes from offset on of a file under GRIMOIRE/; how many there were, -1: no card, no such file, or one is open
  int      (*file_read)(const char *name, uint32_t offset, void *dst, uint32_t n);
  // What is `shift` Hz over the LO (under it: a minus) as a complex signal around 0 Hz, without a gap, while the screen
  // and the keys go on: `rate` values a second, 96,000 or that halved up to four times; block() gets each millisecond's,
  // real and imaginary in turn, in counts. It runs over everything else, so it is short, and calls nothing of this
  // table. After rx(); rx_buffer is not the module's meanwhile. Returns rate; 0: not possible. block 0: ends it, and
  // returns how many milliseconds were lost. rate 192,000 (2027-01-02; an older firmware returns 0): the samples as they
  // are, the LO at 0 Hz: iq points to 192 of 16 bits, and a call may take up to 7 ms now and then
  uint32_t (*rx_stream)(uint32_t rate, float shift, void (*block)(float *iq, int n));
  void     (*set_now)(const gv_time_t *t);        // the unit's clock: this second begins now. Checks nothing
  // One row, 0 .. pic_h - 1, of the view's picture: 320 values of GV_RGB. Not while a file is open; only in tick()
  void     (*picture)(int y, const uint16_t *row);
  // Work for receivers, in the flash for all of them (firmware/measure/tools.h says how each is used). They may be
  // called in rx_stream's block() too
  const uint32_t *turn;                           // 256 steps of a turn: the cosine in the low 16 bits, the sine in the high ones
  int      (*fourier)(uint32_t *z, int n, uint32_t *power);   // 256 or 128 such pairs: the strongest one's place, its power and that of all
  void     (*aes)(const uint8_t *key, uint8_t *block);  // AES-128: 16 bytes encrypted in place
  int      (*lora)(gv_lora_t *l, const uint16_t *sym, int bits, int n, int head);   // symbols to bytes
} gv_api_t;
enum { GV_BANDS_HF, GV_BANDS_VHF_UHF, GV_BANDS_LORA, GV_BANDS_OTHER };
#define GV_API_HAS(a, member) ((a)->size >= offsetof(gv_api_t, member) + sizeof (a)->member)   // the firmware has it

//------------------------------------------------------------------------------
// The module's side
//------------------------------------------------------------------------------
typedef struct {
  void (*build)(gv_view_t *v);       // fill the view: called before every draw, v starts zeroed
  void (*action)(void);              // the action key
  void (*select)(int row);           // jog push or a tap on a row (list views; a chart with `pick`: the marker's point)
  void (*tick)(void);                // with api->set_tick or api->live (may be NULL)
  void (*leave)(void);               // BACK: about to be dropped (may be NULL)
  void (*key2)(void);                // the view's key2; called only when the view has one
} gv_mod_t;

typedef const gv_mod_t *(*gv_init_t)(const gv_api_t *api);

#if defined(__GNUC__) && !defined(__clang__)
#define GV_NONSTRING __attribute__((nonstring))
#else
#define GV_NONSTRING
#endif

// The first 96 bytes of a module, in the file and in memory. Fixed-width fields only (init is an
// address, not a pointer), so the PC build (GV_MOD_HOST) reads the same layout.
typedef struct {
  uint32_t magic;                    // GV_MOD_MAGIC
  uint16_t api;                      // GV_MOD_API it was built for
  uint16_t hdr_size;                 // 96
  uint32_t base;                     // GV_MOD_BASE
  uint32_t load_size;                // the file's size
  uint32_t mem_size;                 // load_size plus the zeroed data: at most GV_MOD_SIZE_MAX
  uint32_t crc32;                    // CRC-32 (zlib) of the file with this field 0 (gvm_pack.py)
  uint32_t init;                     // the entry point's address (Thumb bit set), past the header
  char     name[20];                 // shown in the list
  char     info[40];                 // shown under the list
  char     id[4] GV_NONSTRING;       // four ASCII characters, no terminator, the same in every version ("DIPS")
  uint16_t version;                  // increases with each release of the module
  uint16_t flags;                    // GV_FLAG_*
} gv_hdr_t;

_Static_assert(sizeof(gv_hdr_t) == 96, "the module header is part of the file format (96 bytes)");

#endif
