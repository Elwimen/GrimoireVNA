/* GrimoireVNA: Generator, a module (owner, 2027-01-01). GPL v3 or later. */
// A signal out of PORT 1: a plain carrier, keyed on and off, FSK or FM, 10 kHz to 290 MHz.
//   The clock chip gives a square wave, so there are harmonics, and only four strengths. It cannot do AM but on
// and off. Modulating, the firmware asks every 250 us (api->tx_play) where the frequency should be; the time
// comes from the codec's samples, so the rate is as right as the crystal. The crystal's error, once known
// (Counter, REF 10M), is taken off the frequency.
#include "gv_mod.h"

#define F_MIN   10000u
#define F_MAX   290000000u
#define SLOTS   4000u                          // a second

static const gv_api_t *api;
enum { M_CARRIER, M_KEY, M_FSK, M_FM, M_N };
enum { R_FREQ, R_LEVEL, R_MOD, R_RATE, R_SHIFT };
static uint8_t state_on, mod_, drive, bad;
static uint32_t freq = 10000000, shift = 1000;   // Hz
static uint32_t rate_mhz;                      // whole turns a second: on and off, or up and down
static int32_t base;                           // mHz: the crystal's error, taken off
static uint32_t turn;                          // of 2^32 a slot
static char rv[5][26], note[150];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

// The modulation
// sin of a turn of 2^32, by a parabola put right once: within 0.1 %
static float sine(uint32_t phase) {
  float x = (float)(int32_t)phase * (1.0f / 2147483648.0f);   // -1 .. 1: half a turn either way
  float y = 4 * x * (1 - (x < 0 ? -x : x));
  return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}
static int32_t next(uint32_t slot) {
  uint32_t phase = slot * turn;
  if (mod_ == M_CARRIER) return slot ? GV_TX_END : base;
  if (mod_ == M_KEY) return phase >> 31 ? GV_TX_OFF : base;
  float s = mod_ == M_FSK ? (phase >> 31 ? -1 : 1) : sine(phase);
  return base + (int32_t)((float)shift * 1000 * s);
}
static uint32_t most_rate(void) { return mod_ == M_FM ? 400 : 1000; }

static void start(void) {
  base = -(int32_t)((int64_t)freq * api->clock_ppb(0) / 1000000);
  turn = (uint32_t)(((uint64_t)rate_mhz << 32) / (SLOTS * 1000));
  bad = !api->tx(freq, drive);
  state_on = !bad;
  api->set_tick(20);
}
// Off is silent: without the -1 the sweep would go on, and that comes out of PORT 1 too
static void stop(void) { state_on = 0; api->set_tick(0); api->tx(freq, -1); }
static void again(void) { if (state_on) start(); }
// Until a key or a touch comes; after it, it goes on from here. A plain carrier needs it once
static void tick(void) { if (!state_on) stop(); else if (api->tx_play(next)) api->set_tick(0); }

static char *grouped(char *p, uint32_t f) {    // 14.074 000 MHz
  p = api->fmt_uint(p, f / 1000000); *p++ = '.';
  for (uint32_t d = 100000, r = f % 1000000; d; d /= 10) { *p++ = (char)('0' + r / d % 10); if (d == 1000) *p++ = ' '; }
  return cat(p, " MHz");
}
static void build(gv_view_t *v) {
  static const char *const mods[M_N] = { "none", "on and off", "FSK", "FM" };
  v->title = "Generator";
  v->kind = GV_VIEW_LIST;
  v->action = state_on ? "OFF" : "ON";
  grouped(rv[0], freq);
  cat(api->fmt_uint(rv[1], 2 * (drive + 1u)), " mA");
  cat(api->fmt_fixed(rv[3], (float)rate_mhz / 1000, rate_mhz % 1000 ? 1 : 0), " Hz");
  cat(api->fmt_uint(cat(rv[4], "+-"), shift), " Hz");
  v->rows[R_FREQ] = (gv_row_t){ "Frequency", rv[0], state_on, 0, 0 };
  v->rows[R_LEVEL] = (gv_row_t){ "Drive", rv[1], 0, 0, 0 };
  v->rows[R_MOD] = (gv_row_t){ "Modulation", mods[mod_], 0, 0, 0 };
  v->rows[R_RATE] = (gv_row_t){ "Rate", rv[3], 0, 0, 0 };
  v->rows[R_SHIFT] = (gv_row_t){ mod_ == M_FM ? "Deviation" : "Shift", rv[4], 0, 0, 0 };
  v->n_rows = mod_ == M_CARRIER ? 3 : mod_ == M_KEY ? 4 : 5;
  cat(cat(note, bad ? "Out of range. " : state_on ? "ON: PORT 1 is giving a signal. " : ""),
      "A square wave, with harmonics: on an antenna only with a low-pass filter, and a licence. Push on a row to change it.");
  v->note = note;
}

static uint32_t most_shift(void) { uint32_t m = freq / 10; return m > 100000 ? 100000 : m; }
static void set_freq(uint32_t f) { freq = f; if (shift > most_shift()) shift = most_shift(); again(); }
static void set_rate(uint32_t r) { rate_mhz = r * 1000; again(); }
static void set_shift(uint32_t s) { shift = s; again(); }
static void pick(int r) {
  if (r == R_FREQ) api->keypad("Frequency", freq, F_MIN, F_MAX, "MHz", set_freq);
  else if (r == R_LEVEL) { drive = (drive + 1) & 3; again(); }
  else if (r == R_MOD) {
    mod_ = (uint8_t)((mod_ + 1) % M_N);
    if (rate_mhz > most_rate() * 1000) rate_mhz = most_rate() * 1000;
    if (shift > most_shift()) shift = most_shift();
    again();
  }
  else if (r == R_RATE) api->keypad("Times a second", rate_mhz / 1000, 1, most_rate(), "Hz", set_rate);
  else if (r == R_SHIFT) api->keypad(mod_ == M_FM ? "Deviation" : "Shift", shift, 1, most_shift(), "Hz", set_shift);
}
static void action(void) { if (state_on) stop(); else start(); }
static void leave(void) { api->tx(0, 0); }

static const gv_mod_t mod = { build, action, pick, tick, leave, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, tx_play)) return 0;       // an older firmware
  api = a; state_on = 0; bad = 0; mod_ = M_CARRIER; drive = 0; freq = 10000000; rate_mhz = 10000; shift = 1000;
  api->set_tick(20);                           // silent from the start (stop)
  return &mod;
}

GV_MODULE_HEADER(siggen_header, "Generator", "A signal out of PORT 1", "GENR", 1, init);
