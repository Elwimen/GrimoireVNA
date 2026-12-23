/* GrimoireVNA: the sweep's calibration, from the files on the SD card (T043). GPL v3 or later. */
// See calstore.h.
#include <string.h>
#include "calstore.h"

//------------------------------------------------------------------------------
// The core: interpolated terms for the sweep points, reading the calibration through a window
//------------------------------------------------------------------------------
#define WINDOW 16
#ifdef CALSTORE_CORE_ONLY
static uint32_t scratch_mem[(WINDOW * sizeof(calfile_point_t) + 3) / 4];
#define scratch ((void *)scratch_mem)
#else
// The window, and the list choose() goes through, are needed only for a moment: they borrow the
// front of the LCD's buffer, which is free whenever nothing is being drawn (lcd_bulk() waits for
// the picture to be sent). FatFs has the end of it (fs_file, fs_volume).
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#define scratch ((void *)spi_buffer)
#define SCRATCH_SIZE (sizeof(pixel_t) * SPI_BUFFER_SIZE - sizeof(FATFS) - sizeof(FIL))
_Static_assert(WINDOW * sizeof(calfile_point_t) <= SCRATCH_SIZE, "the window fits before FatFs's part of the LCD buffer");
#endif

bool calstore_fill(const calfile_head_t *h, int n, uint32_t (*freq)(int i), calsel_level_fn level,
                   calstore_read_fn read, calstore_put_fn put, void *ctx) {
  calfile_point_t *win = scratch;
  int first = -1, count = 0;                 // the points in the window
  for (int i = 0; i < n; i++) {
    calsel_interp_t p = calsel_interp(h->lo, h->hi, h->points, freq(i), level);
    int lo = p.i0 < p.i1 ? p.i0 : p.i1, hi = p.i0 < p.i1 ? p.i1 : p.i0;
    if (first < 0 || lo < first || hi >= first + count) {
      first = lo;
      count = h->points - first < WINDOW ? h->points - first : WINDOW;
      if (read((uint16_t)first, (uint16_t)count, win, ctx) != 0) return false;
    }
    const float *a = &win[p.i0 - first][0][0], *b = &win[p.i1 - first][0][0];
    calfile_point_t v;
    float *o = &v[0][0];
    for (int k = 0; k < CALFILE_TERMS * 2; k++) o[k] = a[k] + p.t * (b[k] - a[k]);
    put(i, v, ctx);
  }
  return true;
}

#ifndef CALSTORE_CORE_ONLY
#include "si5351.h"
#include "settings.h"
#include "bands.h"
#include "calbulk.h"

uint8_t cal_steps;

static calfile_entry_t list[CALSTORE_MAX];
static int listed;                          // or CALFILES_NO_CARD
static bool changed = true, user_off, held, ram_made;
static uint8_t state = CALSEL_NONE;
static int in_use = -1;                     // index into list
static char forced[CALFILE_NAME_MAX];       // `recall n`: this file, until the settings change
// Band calibrations (bulk calibration, calbulk.h): which bands have a readable file of this unit for
// the band's range in the region set now, and the clock chip each was made with. Only these 36 bytes:
// the files themselves are read when one is chosen (fixed RAM has no room for list entries).
static uint32_t band_files;
static uint8_t band_chip[32];
static int8_t band_in_use = -1;             // the band whose file is in use, or -1

// Band b's range: what Antenna Check sweeps for it in the region set now
static bool band_range(int b, uint32_t *lo, uint32_t *hi) {
  freq_t l = band_lo(b, settings.itu_region), h = band_hi(b, settings.itu_region);
  if (!l || h <= l) return false;
  freq_t sl, sh;
  band_sweep_edges(l, h, FREQUENCY_MIN, FREQUENCY_MAX, &sl, &sh);
  *lo = sl; *hi = sh;
  return true;
}

static void band_seen(int b, const calfile_head_t *h, void *ctx) {
  (void)ctx;
  uint8_t id[12];
  uint32_t lo, hi;
  calfiles_unit_id(id);
  if (b < 0 || b >= 32 || b >= BAND_COUNT || !band_range(b, &lo, &hi)) return;
  if (h->lo != lo || h->hi != hi || h->kind != CAL_KIND_BAND || memcmp(h->unit_id, id, 12)) return;   // another region's, or unit's
  band_files |= 1u << b;
  band_chip[b] = h->clock_chip;
}

uint32_t calstore_bands(void) { return band_files; }
int calstore_band_in_use(void) { return (cal_status & CALSTAT_APPLY) ? band_in_use : -1; }

void calstore_scan(bool cleanup) {
  if (cleanup) calfiles_cleanup();
  listed = calfiles_list(list, CALSTORE_MAX);
  band_files = 0;
  if (listed >= 0) calfiles_bands(band_seen, NULL);
  in_use = -1;
  band_in_use = -1;
  changed = true;
}

void calstore_changed(void) { changed = true; forced[0] = 0; }
void calstore_user_off(bool off) { user_off = off; if (off) cal_status &= ~CALSTAT_APPLY; else changed = true; }
uint8_t calstore_state(void) { return (cal_status & CALSTAT_APPLY) ? state : CALSEL_NONE; }

int calstore_slot(void) {
  if (in_use < 0 || !(cal_status & CALSTAT_APPLY)) return -1;
  const char *n = list[in_use].name;
  return !strncmp(n, "SLOT", 4) && n[4] >= '0' && n[4] <= '9' && n[5] == '.' ? n[4] - '0' : -1;
}

void calstore_ram(void) {
  ram_made = true;
  user_off = false;
  state = CALSEL_OK;
  in_use = -1;
  changed = false;                          // it is for these settings; a change replaces it
}

static int read_points(uint16_t first, uint16_t n, calfile_point_t *out, void *ctx) {
  (void)ctx;                                // the file calfiles_points_open() opened
  return calfiles_points_get(first, n, out);
}
static void put_point(int i, const calfile_point_t v, void *ctx) {
  (void)ctx;
  for (int t = 0; t < CALFILE_TERMS; t++) { cal_data[t][i][0] = v[t][0]; cal_data[t][i][1] = v[t][1]; }
}
static uint32_t sweep_freq(int i) { return getFrequency((uint16_t)i); }
static uint32_t level(uint32_t f) { return si5351_get_harmonic_lvl(f); }

// The narrowest calibration of this unit on the card that covers lo..hi (with `forced`, only the
// file `recall n` asked for)
// The narrowest band file that covers lo..hi, or -1
static int band_for(freq_t lo, freq_t hi) {
  int best = -1;
  uint32_t best_w = 0;
  for (int b = 0; b < 32; b++) {
    uint32_t l, h;
    if (!(band_files & (1u << b)) || !band_range(b, &l, &h) || l > lo || h < hi) continue;
    if (best < 0 || h - l < best_w) { best = b; best_w = h - l; }
  }
  return best;
}

// The narrowest calibration of this unit that covers lo..hi, from the list and the band files
// (index listed: the band file *band_out); with `forced`, only the file `recall n` asked for
static calsel_choice_t choose(freq_t lo, freq_t hi, bool use_forced, int *band_out) {
  calsel_cal_t *c = scratch;
  _Static_assert((CALSTORE_MAX + 1) * sizeof *c <= SCRATCH_SIZE, "the choice fits before FatFs's part of the LCD buffer");
  calsel_unit_t u;
  memset(&u, 0, sizeof u);
  u.card = listed >= 0;
  calfiles_unit_id(u.unit_id);
  u.clock_chip = config._band_mode;
  int n = listed > 0 ? listed : 0;
  for (int i = 0; i < n; i++) {
    const calfile_head_t *h = &list[i].head;
    c[i].lo = h->lo; c[i].hi = h->hi; c[i].points = h->points; c[i].steps = h->steps; c[i].kind = h->kind;
    c[i].clock_chip = h->clock_chip; memcpy(c[i].unit_id, h->unit_id, 12); c[i].readable = list[i].readable;
    if (use_forced && forced[0] && strcmp(list[i].name, forced)) c[i].readable = false;
  }
  int b = use_forced && forced[0] ? -1 : band_for(lo, hi);
  if (band_out) *band_out = b;
  if (b >= 0) {                             // the band file, as one more calibration of this unit
    calsel_cal_t *x = &c[n];
    band_range(b, &x->lo, &x->hi);
    x->points = SWEEP_POINTS_MAX; x->steps = CAL_STEPS_NEEDED; x->kind = CAL_KIND_BAND;
    x->clock_chip = band_chip[b]; memcpy(x->unit_id, u.unit_id, 12); x->readable = true;
    n++;
  }
  calsel_choice_t r = calsel_choose(c, n, lo, hi, &u);
  if (band_out && (b < 0 || r.index != n - 1)) *band_out = -1;   // a file of the list won
  return r;
}

uint8_t calstore_cover(freq_t lo, freq_t hi, uint8_t *kind) {
  int b;
  calsel_choice_t r = choose(lo, hi, false, &b);
  if (kind) *kind = b >= 0 ? CAL_KIND_BAND : r.index >= 0 ? list[r.index].head.kind : 0;
  return r.index >= 0 ? r.state : CALSEL_NONE;
}

static char band_name_buf[16];

void calstore_prepare(void) {
  if (!changed || held) return;
  changed = false;
  freq_t lo = getFrequency(0), hi = getFrequency(sweep_points - 1);
  in_use = -1;
  band_in_use = -1;
  state = CALSEL_NONE;
  // Choose: the file `recall n` asked for, or the narrowest of this unit that covers the sweep
  int b;
  calsel_choice_t r = choose(lo, hi, true, &b);
  forced[0] = 0;                            // used once
  // Its head and name: a file of the list, or a band file (its head read now)
  const calfile_head_t *h = NULL;
  const char *name = NULL;
  static calfile_head_t bh;
  if (b >= 0) {
    calfiles_band_name(b, band_name_buf);
    if (calfiles_read_head(band_name_buf, &bh) == CALFILES_OK && bh.lo <= lo && bh.hi >= hi) { h = &bh; name = band_name_buf; }
  } else if (r.index >= 0) { h = &list[r.index].head; name = list[r.index].name; }
  // Read it in, or sweep uncalibrated
  bool filled = false;
  if (h && calfiles_points_open(name) == CALFILES_OK) {   // opened once: a wide sweep reads a full-range file in many places
    filled = calstore_fill(h, sweep_points, sweep_freq, level, read_points, put_point, NULL);
    calfiles_points_close();
  }
  if (filled) {
    if (b >= 0) band_in_use = (int8_t)b;
    else in_use = r.index;
    state = r.state;
    cal_frequency0 = lo;
    cal_frequency1 = hi;
    cal_sweep_points = sweep_points;
    cal_steps = h->steps;
    cal_status = (cal_status & CALSTAT_ENHANCED_RESPONSE) | CALSTAT_ED | CALSTAT_ES | CALSTAT_ER |
                 ((cal_steps & CAL_STEP_THRU) ? CALSTAT_ET : 0) | (user_off ? 0 : CALSTAT_APPLY);
  } else {                                  // uncalibrated: no term of an earlier calibration stays flagged
    cal_status &= CALSTAT_ENHANCED_RESPONSE;
    cal_steps = 0;
  }
  request_to_redraw(REDRAW_CAL_STATUS);
}

static void put_ram(uint16_t k, calfile_point_t out, void *ctx) {
  (void)ctx;
  for (int t = 0; t < CALFILE_TERMS; t++) { out[t][0] = cal_data[t][k][0]; out[t][1] = cal_data[t][k][1]; }
}

static int save(int slot, uint8_t kind, const char *replace) {
  calfile_head_t h;
  memset(&h, 0, sizeof h);
  h.lo = cal_frequency0; h.hi = cal_frequency1; h.points = cal_sweep_points;
  h.steps = cal_steps;
  h.kind = kind;
  calfiles_unit_id(h.unit_id);
  h.clock_chip = config._band_mode;
  h.made_at = get_fattime();
  char name[CALFILE_NAME_MAX];
  int r = calfiles_save(&h, put_ram, NULL, replace, slot, name);
  calstore_scan(false);
  changed = false;                          // the RAM calibration stays in use
  if (r == CALFILES_OK) for (int i = 0; i < listed; i++) if (!strcmp(list[i].name, name)) in_use = i;
  return r;
}

int calstore_save_slot(int slot) {
  return save(slot, cal_frequency0 <= 1500000 && cal_frequency1 >= 1000000000 ? CAL_KIND_WIDE : CAL_KIND_BAND, NULL);
}

int calstore_save_kind(uint8_t kind) {
  uint8_t id[12];
  calfiles_unit_id(id);
  const char *replace = NULL;
  for (int i = 0; i < listed; i++) {
    const calfile_head_t *h = &list[i].head;
    if (list[i].readable && h->kind == kind && h->lo == cal_frequency0 && h->hi == cal_frequency1 &&
        !memcmp(h->unit_id, id, 12) && strncmp(list[i].name, "SLOT", 4)) replace = list[i].name;
  }
  char keep[CALFILE_NAME_MAX];
  if (replace) { strcpy(keep, replace); replace = keep; }
  return save(-1, kind, replace);
}

void calstore_hold(bool on) {
  held = on;
  if (on) ram_made = false;
  else if (!ram_made) changed = true;       // nothing new: the calibration from the card again
}

int calstore_list(const calfile_entry_t **l) { *l = list; return listed; }
int calstore_in_use(void) { return (cal_status & CALSTAT_APPLY) ? in_use : -1; }

int calstore_delete(int index) {
  if (index < 0 || index >= listed) return CALFILES_BAD;
  char name[CALFILE_NAME_MAX];
  strcpy(name, list[index].name);
  int r = calfiles_delete(name);
  calstore_scan(false);
  return r;
}

//------------------------------------------------------------------------------
// The wizard on this unit: NanoVNA-D's collection and error terms, the card through the store
//------------------------------------------------------------------------------
static const uint8_t cal_type_of[] = { [CALW_OPEN] = CAL_OPEN, [CALW_SHORT] = CAL_SHORT, [CALW_LOAD] = CAL_LOAD, [CALW_THRU] = CAL_THRU };
static void w_set_range(uint32_t lo, uint32_t hi) {
  set_sweep_points(SWEEP_POINTS_MAX);
  set_sweep_frequency(ST_START, lo);
  set_sweep_frequency(ST_STOP, hi);
}
static void w_reset(void) { cal_status = 0; cal_steps = 0; }
static void w_collect(uint8_t step) { cal_collect(cal_type_of[step]); }
static const float (*w_raw(uint8_t step))[2] { return (const float (*)[2])cal_data[cal_type_of[step]]; }
static int w_points(void) { return sweep_points; }
static void w_compute(void) { cal_done(); }
static int w_save(uint8_t kind) { return calstore_save_kind(kind); }
const calw_ops_t calw_unit_ops = { w_set_range, w_reset, w_collect, w_raw, w_points, w_compute, w_save, calstore_hold };

int calstore_bands_delete(void) {
  int r = calfiles_bands_delete();
  calstore_scan(false);
  return r;
}

//------------------------------------------------------------------------------
// Bulk calibration on this unit (calbulk.h): the wizard's collection, the readings spooled on the
// card between the steps, each band's terms computed by NanoVNA-D's cal_done and saved as its file
//------------------------------------------------------------------------------
void (*calb_unit_progress)(void);
static uint32_t spool_at(int k, uint8_t step) { return ((uint32_t)k * 4u + step) * SWEEP_POINTS_MAX * sizeof cal_data[0][0]; }
static float (*b_raw(uint8_t step))[2] { return cal_data[cal_type_of[step]]; }
static int b_spool_put(int k, uint8_t step) {
  return calfiles_spool(true, spool_at(k, step), cal_data[cal_type_of[step]], sweep_points * sizeof cal_data[0][0]);
}
static int b_spool_get(int k, uint8_t step) {
  return calfiles_spool(false, spool_at(k, step), cal_data[cal_type_of[step]], sweep_points * sizeof cal_data[0][0]);
}
// The terms of lo..hi from raw() of the steps measured
static void compute(uint32_t lo, uint32_t hi, uint8_t steps) {
  cal_frequency0 = lo; cal_frequency1 = hi; cal_sweep_points = sweep_points;
  cal_status = ((steps & CAL_STEP_OPEN) ? CALSTAT_OPEN : 0) | ((steps & CAL_STEP_SHORT) ? CALSTAT_SHORT : 0) |
               ((steps & CAL_STEP_LOAD) ? CALSTAT_LOAD : 0) | ((steps & CAL_STEP_THRU) ? CALSTAT_THRU : 0);
  cal_steps = steps;
  cal_done();
}
static int b_compute_save(uint8_t b, uint32_t lo, uint32_t hi, uint8_t steps) {
  compute(lo, hi, steps);
  calfile_head_t h;
  memset(&h, 0, sizeof h);
  h.lo = lo; h.hi = hi; h.points = cal_sweep_points; h.steps = steps; h.kind = CAL_KIND_BAND;
  calfiles_unit_id(h.unit_id);
  h.clock_chip = config._band_mode;
  h.made_at = get_fattime();
  return calfiles_save_band(b, &h, put_ram, NULL);
}
static void b_hold(bool on) {
  calstore_hold(on);
  if (!on) calstore_scan(false);            // the new band files, and the choice made again
}
static void b_progress(void) { if (calb_unit_progress) calb_unit_progress(); }
const calb_ops_t calb_unit_ops = { band_range, w_set_range, w_collect, b_raw, w_points, b_spool_put, b_spool_get, calfiles_spool_drop,
                                   b_compute_save, b_hold, b_progress };

// The full range (CALW_FULL): its parts in place of bulk calibration's bands, one file at the end
static bool f_range(int k, uint32_t *lo, uint32_t *hi) {
  if (k >= CALW_PARTS) return false;
  const calw_range_t *r = &calw_ranges[CALW_FULL];
  *lo = calsel_point_freq(r->lo, r->hi, CALW_FULL_POINTS, (uint16_t)(k * CALW_PART));
  *hi = calsel_point_freq(r->lo, r->hi, CALW_FULL_POINTS, (uint16_t)((k + 1) * CALW_PART));
  return true;
}
static void f_point(uint16_t k, calfile_point_t out, void *ctx) { put_ram((uint16_t)(k - *(const uint16_t *)ctx), out, NULL); }
static int f_compute_save(uint8_t k, uint32_t lo, uint32_t hi, uint8_t steps) {
  compute(lo, hi, steps);
  calfile_head_t h;
  memset(&h, 0, sizeof h);
  h.lo = calw_ranges[CALW_FULL].lo; h.hi = calw_ranges[CALW_FULL].hi; h.points = CALW_FULL_POINTS; h.steps = steps; h.kind = CAL_KIND_FULL;
  calfiles_unit_id(h.unit_id);
  h.clock_chip = config._band_mode;
  static uint32_t made_at;                  // the same in every part: it is in the head the CRC covers
  if (!k) made_at = get_fattime();
  h.made_at = made_at;
  uint16_t first = (uint16_t)(k * CALW_PART), n = k == CALW_PARTS - 1 ? CALW_PART + 1 : CALW_PART;   // its last point is the next part's first
  return calfiles_save_part(&h, first, n, f_point, &first);
}
const calb_ops_t calb_full_ops = { f_range, w_set_range, w_collect, b_raw, w_points, b_spool_put, b_spool_get, calfiles_spool_drop,
                                   f_compute_save, b_hold, b_progress };

int calstore_recall_slot(int slot) {
  char name[CALFILE_NAME_MAX];
  plot_printf(name, sizeof name, "SLOT%d.GVC", slot);
  for (int i = 0; i < listed; i++)
    if (!strcmp(list[i].name, name) && list[i].readable) {
      const calfile_head_t *h = &list[i].head;
      uint16_t pts = h->points > SWEEP_POINTS_MAX ? SWEEP_POINTS_MAX : h->points;
      user_off = false;
      set_sweep_points(pts);
      set_sweep_frequency(ST_START, h->lo);
      set_sweep_frequency(ST_STOP, h->hi);
      strcpy(forced, name);
      changed = true;
      return CALFILES_OK;
    }
  return listed < 0 ? CALFILES_NO_CARD : CALFILES_BAD;
}
#endif
