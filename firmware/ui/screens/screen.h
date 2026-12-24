/* GrimoireVNA: the shared screen layouts (T033). GPL v3 or later. */
// What every screen is built from, as the approved designs draw it (contracts/ui-screens.md, the
// design canvas): the status bar, the key bar, a list, the big number, a chart. A screen fills in
// these models and calls the scr_ functions between gfx_begin() and gfx_render(); taps are hit-
// tested against the same models. Sizes are portrait pixels.
#ifndef SCREEN_H
#define SCREEN_H

#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"

#define SCR_W        320
#define SCR_H        480
#define SCR_STATUS_H 26
#define SCR_KEYS_H   48
#define SCR_KEYS_Y   (SCR_H - SCR_KEYS_H)

//------------------------------------------------------------------------------
// Status bar: title (with the help mark), then band, calibration state and battery on the right
//------------------------------------------------------------------------------
typedef struct {
  const char *title;
  bool help;               // the title has a help page (FR-024): draw the mark, a tap opens it
  const char *band;        // NULL: not shown
  int8_t cal;              // -1 not shown; else measure_cal_t: none, rough, calibrated
  const char *cal_text;    // what to show for it (CAL HF, NO CAL, ...)
  int16_t vbat_mv;         // <= 0: not shown
} scr_status_t;

void scr_status(const scr_status_t *s);
bool scr_title_at(int x, int y);           // a tap on the title (help)
const char *scr_status_title(void);        // the title the status bar last drew (for help)

//------------------------------------------------------------------------------
// Key bar: up to 5 keys along the bottom (the contract's 4, plus Antenna Check's band arrows)
//------------------------------------------------------------------------------
typedef enum { KEY_NORMAL, KEY_MAIN, KEY_OFF } key_kind_t;

typedef struct {
  const char *label;       // the key's text (or its value, under `small`)
  const char *small;       // a small label above it (BAND over 20m), or NULL
  uint8_t weight;          // share of the free width; 0: a fixed `width`
  uint8_t width;           // pixels, when weight is 0 (the arrow keys: 36)
  key_kind_t kind;         // KEY_MAIN: the gold main action (rightmost); KEY_OFF: shown, not usable
  bool menu;               // holding it opens a menu (flyout.h): a corner mark
} scr_key_t;

#define SCR_KEYS_MAX 5
typedef struct { scr_key_t key[SCR_KEYS_MAX]; uint8_t n; } scr_keys_t;

void scr_keys(const scr_keys_t *k);
int  scr_key_at(const scr_keys_t *k, int x, int y);   // the key under a tap, or -1 (KEY_OFF too)
void scr_key_box(const scr_keys_t *k, int i, int *x, int *w);   // key i's left edge and width
// The jog's frame on the key bar (contracts/ui-screens.md "Jog to the key bar"): on key sel, or
// with sel == k->n on the status bar's help mark, the walk's last place (owner, 2026-12-21)
void scr_jog_frame(const scr_keys_t *k, int sel);

//------------------------------------------------------------------------------
// List: rows of one line (Settings: name and value) or two (Calibrate: name and a detail, a
// state and a note on the right). The selected row has the gold edge.
//------------------------------------------------------------------------------
typedef enum { TONE_DIM, TONE_ACCENT, TONE_DEEP, TONE_TEXT } tone_t;

typedef struct {
  const char *name;
  const char *value;       // right, one-line rows; NULL none
  const char *sub;         // under the name, two-line rows
  const char *state;       // right top, two-line rows
  const char *note;        // right bottom, two-line rows
  uint8_t state_tone;      // tone_t
} scr_row_t;

typedef struct {
  const scr_row_t *rows;
  uint8_t n, sel, first;   // first: the row at the top (scrolling)
  uint8_t row_h;           // 30 one-line, 50 two-line
  bool dim;                // all rows greyed (no SD card, ...)
} scr_list_t;

void scr_list(int y0, int y1, const scr_list_t *l);
int  scr_row_at(const scr_list_t *l, int y0, int y1, int x, int y);   // row index, or -1
int  scr_list_visible(const scr_list_t *l, int y0, int y1);           // rows that fit

//------------------------------------------------------------------------------
// The big number: a label, the value in the 72 px digits, and on the right the rating (five
// squares and a word, colour never alone) or the uncalibrated mark (FR-007: no verdict)
//------------------------------------------------------------------------------
typedef struct {
  const char *label;       // SWR
  const char *value;       // 1.44
  int8_t rating;           // 1..5; 0 none
  const char *word;        // the rating's word (GOOD), or with uncal the mark (UNCALIBRATED), from the text table
  bool uncal;              // marked uncalibrated, no rating
} scr_big_t;

int scr_big(int y, const scr_big_t *b);    // draws at y, returns its height

//------------------------------------------------------------------------------
// Chart: a frame on ink, a grid, the band shaded, traces, markers
//------------------------------------------------------------------------------
typedef struct {
  int16_t x, y, w, h;      // the plot area inside the frame
  float ymin, ymax;        // the value at the bottom and the top
  uint8_t grid;            // grid lines (with labels), evenly from ymin to ymax
  const char *const *grid_label;   // grid+1 labels, bottom to top, or NULL
  int16_t band_x0, band_x1;        // shaded band, plot pixels; band_x1 <= band_x0: none
} scr_chart_t;

void scr_chart_frame(const scr_chart_t *c);
// n values, evenly across the width; values beyond ymin..ymax are drawn at the edge
void scr_chart_trace(const scr_chart_t *c, const float *v, int n, gfx_color_t color, int thick);
// A marker at plot pixel px: a line, and a badge with its name (primary: gold, else paper)
void scr_chart_marker(const scr_chart_t *c, int px, const char *name, bool primary);
// The same, its tag one row down (two markers close together: the tags would overlap)
void scr_chart_marker_row(const scr_chart_t *c, int px, const char *name, bool primary, int row);

#endif
