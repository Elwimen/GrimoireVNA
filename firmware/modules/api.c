/* GrimoireVNA: the module API v1 table (T094), on DipStick's overlay-poc dt_mod_api.h. GPL v3 or later. See CREDITS.md. */
// contracts/module-api.md "The firmware's side". What a module may use of the firmware, each entry
// on the same functions the screens use: the sweep and its points (measure.h), the band in use
// (Antenna Check's, settings.last_band), the Z reference (Settings), the keypad, the clock, and
// one file at a time inside GRIMOIRE/ (storage/modfiles.c).
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "measure.h"
#include "receiver.h"
#include "tools.h"
#include "input_hw.h"
#include "settings.h"
#include "bands.h"
#include "text.h"
#include "../ui/screens/screens.h"   // screens_z0, keypad_number_text
#include "modrun.h"

static uint32_t tick_ms;
static uint8_t file_busy;
static uint32_t live_lo, live_hi;
static uint16_t live_points;                 // 0: off
static void (*keypad_done)(uint32_t v);
static char *text_buf;                       // text()'s, in the module's RAM: only while it runs

void gv_api_reset(void) {
  tick_ms = 0; live_points = 0;
  receiver_tune(0, 0, 0, NULL);
  keypad_done = NULL; text_buf = NULL;
  if (file_busy) { modfile_close(); file_busy = 0; }
}
uint32_t gv_api_tick_ms(void) { return tick_ms; }
int gv_api_file_busy(void) { return file_busy; }

// Only a range a calibration covers is swept (the readings are rated against it)
static int a_sweep(uint32_t lo, uint32_t hi, uint16_t points) {
  uint8_t kind;
  if (lo >= hi || measure_cal_for(lo, hi, &kind) == MEASURE_CAL_NONE) return 0;
  return measure_sweep(lo, hi, points);
}
static void a_s11(int i, float *re, float *im) { measure_s11(i, re, im); }
static void a_s21(int i, float *re, float *im) { measure_s21(i, re, im); }
static uint32_t a_freq(int i) { return measure_freq(i); }
static int a_cal_state(void) { return measure_cal_state(); }

static int a_band(uint32_t *lo, uint32_t *hi, const char **name) {
  int b = settings.last_band;
  uint32_t l, h;
  if (b < BAND_COUNT) { l = band_lo(b, settings.itu_region); h = band_hi(b, settings.itu_region); }
  else if (b == BAND_CUSTOM && settings.custom_hi > settings.custom_lo) { l = settings.custom_lo; h = settings.custom_hi; }
  else return 0;
  if (!l || h <= l) return 0;
  if (lo) *lo = l;
  if (hi) *hi = h;
  if (name) *name = text((text_id_t)band_name(b < BAND_COUNT ? b : -1));
  return 1;
}

static float a_z_ref(void) { return screens_z0(); }

static char *a_fmt_uint(char *p, uint32_t v) {
  char d[10];
  int n = 0;
  do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v);
  while (n) *p++ = d[--n];
  *p = 0;
  return p;
}

static char *a_fmt_fixed(char *p, float v, int decimals) {
  if (decimals < 0) decimals = 0;
  if (decimals > 6) decimals = 6;
  if (v != v) { memcpy(p, "--", 3); return p + 2; }   // NaN
  uint32_t scale = 1;
  for (int i = 0; i < decimals; i++) scale *= 10;
  if (v < 0) { v = -v; *p++ = '-'; }
  if (v > 4e9f / (float)scale) v = 4e9f / (float)scale;
  uint32_t n = (uint32_t)(v * (float)scale + 0.5f);   // rounded once (FR-047)
  p = a_fmt_uint(p, n / scale);
  if (decimals) {
    *p++ = '.';
    uint32_t f = n % scale;
    for (uint32_t s = scale / 10; s; s /= 10) { *p++ = (char)('0' + f / s); f %= s; }
    *p = 0;
  }
  return p;
}

// The screen is not drawn while a file is open: FatFs shares the LCD buffer
static void a_redraw(void) { if (!file_busy) modview_redraw(); }

static void keypad_relay(uint32_t v) { if (keypad_done && modrun_current()) keypad_done(v); }
static void a_keypad(const char *prompt, uint32_t now, uint32_t lo, uint32_t hi, const char *unit, void (*done)(uint32_t v)) {
  if (!done || lo > hi) return;
  keypad_done = done;
  now = now < lo ? lo : now > hi ? hi : now;
  if (unit && !strcmp(unit, "MHz")) keypad_freq_text(prompt, now, lo, hi, keypad_relay);   // a frequency, in Hz
  else keypad_number_text(prompt, now, lo, hi, unit, keypad_relay);
}

// A name inside GRIMOIRE/: letters, digits, '_', '-', one '.', no folders
static bool name_ok(const char *s) {
  int n = 0, dots = 0;
  for (; s[n]; n++) {
    char c = s[n];
    if (c == '.') { if (++dots > 1 || n == 0) return false; continue; }
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
  }
  return n > 0 && n <= 12 && s[n - 1] != '.';
}
static int a_file_open(const char *name, int append) {
  if (file_busy) { modfile_close(); file_busy = 0; }
  if (!name || !name_ok(name)) return -2;
  int r = modfile_open(name, append);
  file_busy = r >= 0;
  return r;
}
static int a_file_write(const void *p, uint32_t n) { return file_busy ? modfile_write(p, n) : -1; }
static void a_file_close(void) { if (file_busy) { modfile_close(); file_busy = 0; } }

static int a_now(gv_time_t *t) {
  uint32_t tr = rtc_get_tr_bin(), dr = rtc_get_dr_bin();
  if ((dr >> 16 & 0xFF) == 0) return 0;      // year 2000: the clock has not been set (datetime.c)
  t->year = (uint16_t)(2000 + (dr >> 16 & 0xFF)); t->month = dr >> 8 & 0xFF; t->day = dr & 0xFF;
  t->hour = tr >> 16 & 0xFF; t->minute = tr >> 8 & 0xFF; t->second = tr & 0xFF;
  return 1;
}

static uint32_t bcd(uint32_t v) { return v / 10 << 4 | v % 10; }
static void a_set_now(const gv_time_t *t) {
  // The day of the week, 1 Monday to 7 (Sakamoto), which the clock's registers want
  static const uint8_t of[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  const uint32_t y = t->year - (t->month < 3), d = (y + y / 4 - y / 100 + y / 400 + of[(t->month - 1) % 12] + t->day) % 7;
  rtc_set_time(bcd(t->year % 100u) << 16 | (d ? d : 7) << 13 | bcd(t->month) << 8 | bcd(t->day), bcd(t->hour) << 16 | bcd(t->minute) << 8 | bcd(t->second));
}
static void a_set_tick(uint32_t ms) { tick_ms = ms == 0 ? 0 : ms < 20 ? 20 : ms; }

static int a_copy_sweep(gv_point_t *dst, int max) {
  int n = measure_points();
  if (n > max) n = max;
  for (int i = 0; i < n; i++) { dst[i].f = measure_freq(i); measure_s11(i, &dst[i].re, &dst[i].im); }
  return n;
}

static int a_cal_steps(void) { return measure_cal_steps(); }
static void a_range(uint32_t *lo, uint32_t *hi) { freq_t l, h; tool_range(&l, &h); *lo = l; *hi = h; }

static int a_live(uint32_t lo, uint32_t hi, uint16_t points) {
  uint8_t kind;
  if (points && (lo >= hi || measure_cal_for(lo, hi, &kind) == MEASURE_CAL_NONE)) return 0;
  live_lo = lo; live_hi = hi; live_points = points;
  if (points) measure_set_range(lo, hi, points);
  return 1;
}
bool gv_api_live(void) { return live_points > 0; }
bool gv_api_live_done(void) {
  if (!live_points) return false;
  if (frequency0 != live_lo || frequency1 != live_hi || sweep_points != live_points) {   // another screen's, or api->sweep's
    measure_set_range(live_lo, live_hi, live_points);
    return false;
  }
  return measure_fresh();
}

static int a_units(void) { return settings.units; }
_Static_assert(GV_BANDS_HF == (int)BAND_GROUP_HF && GV_BANDS_OTHER == (int)BAND_GROUP_OTHER, "the groups, numbered as in bands.h");
static int a_bands(int group, int k, uint32_t *lo, uint32_t *hi, const char **name) {
  if (group < 0 || group >= BAND_GROUPS) return 0;
  int n = band_group_count(group), b = band_group_first(group) + k;
  if (k < 0 || k >= n) return n;
  if (lo) *lo = band_lo(b, settings.itu_region);
  if (hi) *hi = band_hi(b, settings.itu_region);
  if (name) *name = text((text_id_t)band_name(b));
  return n;
}

_Static_assert(sizeof measured >= 800 * sizeof(float), "rx_buffer: 800 floats");
static float *a_rx_buffer(void) { return &measured[0][0][0]; }   // no sweep while the receiver is on

static int32_t a_clock_ppb(const int32_t *set) {
  if (set) { settings.clock_ppb = *set; config_save(); }
  return settings.clock_ppb;
}

static uint8_t text_size;
static void (*text_done)(void);
static void text_relay(const char *s) {
  if (!text_buf || !modrun_current()) return;
  strncpy(text_buf, s, text_size);
  text_buf[text_size - 1] = 0;
  if (text_done) text_done();
}
static void a_text(const char *prompt, char *buf, int size, void (*done)(void)) {
  if (!buf || size < 2) return;
  text_buf = buf; text_size = (uint8_t)(size > TEXTPAD_MAX + 1 ? TEXTPAD_MAX + 1 : size); text_done = done;
  textpad_open(prompt, buf, text_size - 1, text_relay);
}

// What the modes that send need, kept in the settings: 0 the callsign, 1 the locator
static const char *a_station(int what, const char *set) {
  char *s = settings.station[what == 1];
  if (set && strncmp(s, set, sizeof settings.station[0])) {
    strncpy(s, set, sizeof settings.station[0]);
    s[sizeof settings.station[0] - 1] = 0;
    config_save();
  }
  return s;
}
static int a_file_read(const char *name, uint32_t offset, void *dst, uint32_t n) { return file_busy && !modfile_reading() ? -1 : modfile_read(name, offset, dst, n); }

static const gv_api_t table = {
  GV_MOD_API, sizeof(gv_api_t),
  a_sweep, a_s11, a_s21, a_freq, a_cal_state, a_band, a_z_ref, a_fmt_uint, a_fmt_fixed, a_redraw,
  a_keypad, a_file_open, a_file_write, a_file_close, a_now, a_set_tick, a_copy_sweep, a_cal_steps, a_range,
  sizeof(gv_view_t), a_live, a_units, a_bands,
  receiver_tune, receiver_samples, receiver_iq, a_clock_ppb, ui_now_ms, a_rx_buffer, receiver_demod, source_set, source_play, a_text, source_stream, a_station, a_file_read, receiver_stream, a_set_now, modview_picture,
  tool_turn, tool_fourier, tool_aes, tool_lora,
};

const gv_api_t *gv_api(void) { return &table; }
