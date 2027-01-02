/* GrimoireVNA: Generator, a module (owner, 2027-01-01). GPL v3 or later. */
// A signal out of PORT 1, 10 kHz to 290 MHz: a plain carrier, keyed on and off, FSK or FM; and Morse (owner,
// 2027-01-02), the carrier keyed (CW), or a tone on it that is keyed: as FM for an FM receiver, or on and off at
// the tone's rate for an AM one.
//   The clock chip gives a square wave, so there are harmonics, and only four strengths: no AM but on and off,
// and Morse with hard edges, which click. Modulating, the firmware asks every 250 us (api->tx_play) where the
// frequency should be; the time comes from the codec's samples, so the rate is as right as the crystal. The
// crystal's error, once known (Counter, REF 10M), is taken off the frequency.
#include "setup.h"

#define F_MIN   10000u
#define F_MAX   290000000u
#define SLOTS   4000u                          // a second

static const gv_api_t *api;
enum { M_CARRIER, M_KEY, M_FSK, M_FM, M_CW, M_CW_FM, M_CW_AM, M_N };
static const char *const mods[M_N] = { "none", "on and off", "FSK", "FM", "Morse, CW", "Morse, FM tone", "Morse, AM tone" };
#define MORSE(m) ((m) >= M_CW)
enum { R_FREQ, R_LEVEL, R_MOD, R_RATE, R_SHIFT, R_TEXT, R_WPM, R_TONE, R_LOOP, R_N };
static uint8_t state_on, mod_, drive, bad, choosing, loop, wpm;
static uint32_t freq, shift, rate_mhz, tone;   // Hz, Hz either way, turns a second in mHz, Hz
static int32_t base;                           // mHz: the crystal's error, taken off
static uint32_t turn;                          // of 2^32 a slot
static char words[37];
static uint8_t bits[104]; static uint16_t n_bits, unit;   // Morse: a bit a dot long, on or off; a dot's slots
static uint8_t row_at[R_N], n_rows;
static char rv[R_N][38], note[150];

static const kept_t kept[] = { KEEP(freq), KEEP(shift), KEEP(rate_mhz), KEEP(tone), KEEP(mod_), KEEP(drive), KEEP(loop), KEEP(wpm), KEEP(words) };
#define KEPT_AS "GENR.SET", 1, kept, sizeof kept / sizeof kept[0]

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

//------------------------------------------------------------------------------
// The modulation
//------------------------------------------------------------------------------
// A to Z, 0 to 9, then / ? . - : a 1 first, then 0 for a dot and 1 for a dash
static const uint8_t code[] = {
  0x05, 0x18, 0x1A, 0x0C, 0x02, 0x12, 0x0E, 0x10, 0x04, 0x17, 0x0D, 0x14, 0x07, 0x06, 0x0F, 0x16, 0x1D, 0x0A, 0x08, 0x03, 0x09, 0x11, 0x0B, 0x19, 0x1B, 0x1C,
  0x3F, 0x2F, 0x27, 0x23, 0x21, 0x20, 0x30, 0x38, 0x3C, 0x3E,
  0x32, 0x4C, 0x55, 0x61 };
static int code_of(char c) {
  if (c >= 'A' && c <= 'Z') return code[c - 'A'];
  if (c >= '0' && c <= '9') return code[26 + c - '0'];
  static const char more[] = "/?.-";
  for (int i = 0; more[i]; i++) if (c == more[i]) return code[36 + i];
  return 0;
}
static void put(int on, int n) {
  for (; n > 0 && n_bits < 8 * sizeof bits; n--, n_bits++)
    if (on) bits[n_bits / 8] |= (uint8_t)(1 << n_bits % 8);
}
// A dot 1, a dash 3, between them 1, between letters 3, between words 7
static void morse(void) {
  for (unsigned i = 0; i < sizeof bits; i++) bits[i] = 0;
  n_bits = 0;
  for (const char *p = words; *p; p++) {
    int c = code_of(*p), k = 7;
    if (!c) { put(0, 4); continue; }           // the space: 3 are there already
    while (!(c >> k)) k--;
    while (k-- > 0) { put(1, c >> k & 1 ? 3 : 1); put(0, 1); }
    put(0, 2);
  }
  put(0, 4);
}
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
  if (MORSE(mod_)) {
    uint32_t k = slot / unit;
    if (!n_bits || (!loop && k >= n_bits)) return GV_TX_END;
    k %= n_bits;
    int down = bits[k / 8] >> k % 8 & 1;
    if (mod_ == M_CW) return down ? base : GV_TX_OFF;
    if (!down) return base;                    // the carrier stays, without the tone
    if (mod_ == M_CW_AM) return phase >> 31 ? GV_TX_OFF : base;
  }
  float s = mod_ == M_FSK ? (phase >> 31 ? -1 : 1) : sine(phase);
  return base + (int32_t)((float)shift * 1000 * s);
}
static uint32_t most_rate(void) { return mod_ == M_FM ? 400 : 1000; }
static uint32_t most_shift(void) { uint32_t m = freq / 10; return m > 100000 ? 100000 : m; }

static void start(void) {
  base = -(int32_t)((int64_t)freq * api->clock_ppb(0) / 1000000);
  turn = (uint32_t)(((uint64_t)(MORSE(mod_) ? tone * 1000 : rate_mhz) << 32) / (SLOTS * 1000));
  unit = (uint16_t)(SLOTS * 6 / 5 / wpm);      // PARIS is 50 dots: 1.2 s / WPM each
  morse();
  bad = !api->tx(freq, drive);
  state_on = !bad;
  api->set_tick(20);
}
// Off is silent: without the -1 the sweep would go on, and that comes out of PORT 1 too
static void stop(void) { state_on = 0; api->set_tick(0); api->tx(freq, -1); }
static void again(void) { if (state_on) start(); }
// Until a key or a touch comes; after it, it goes on from here (Morse from its start). A plain carrier needs it
// once; Morse sent once is done then
static void tick(void) {
  if (!state_on) { stop(); return; }
  if (!api->tx_play(next)) return;
  if (MORSE(mod_)) stop(); else api->set_tick(0);
}

//------------------------------------------------------------------------------
// The view
//------------------------------------------------------------------------------
static char *grouped(char *p, uint32_t f) {    // 14.074 000 MHz
  p = api->fmt_uint(p, f / 1000000); *p++ = '.';
  for (uint32_t d = 100000, r = f % 1000000; d; d /= 10) { *p++ = (char)('0' + r / d % 10); if (d == 1000) *p++ = ' '; }
  return cat(p, " MHz");
}
// What the unit's own reference receiver read on the owner's unit at 1, 10, 50 and 144 MHz (2027-01-02), worked out for
// 50 ohm on PORT 1 through the bridge's resistors: docs/hardware/README.md
static float dbm(void) {
  static const float at[4] = { -10.1f, -4.3f, -1.1f, 0.9f };
  return at[drive] - (freq > 50000000 ? 2.2f / 94e6f * (float)(freq - 50000000) : 0);
}
static void build(gv_view_t *v) {
  v->title = choosing ? "Modulation" : "Generator";
  v->kind = GV_VIEW_LIST;
  if (choosing) {
    for (int i = 0; i < M_N; i++) v->rows[i] = (gv_row_t){ mods[i], i == mod_ ? "now" : 0, 1, 0, 0 };
    v->n_rows = M_N; v->action = "CANCEL";
    v->note = "FM tone: for an FM receiver. AM tone: for an AM one.";
    return;
  }
  v->action = state_on ? "OFF" : "ON";
  static const uint16_t shown[M_N] = { 0, 1 << R_RATE, 1 << R_RATE | 1 << R_SHIFT, 1 << R_RATE | 1 << R_SHIFT,
    1 << R_TEXT | 1 << R_WPM | 1 << R_LOOP, 1 << R_TEXT | 1 << R_WPM | 1 << R_TONE | 1 << R_SHIFT | 1 << R_LOOP, 1 << R_TEXT | 1 << R_WPM | 1 << R_TONE | 1 << R_LOOP };
  static const char *const names[R_N] = { "Frequency", "Level, about", "Modulation", "Rate", "Shift", "Text", "Speed", "Tone", "Repeat" };
  grouped(rv[R_FREQ], freq);
  float l = dbm();
  char *p = api->fmt_fixed(l < 0 ? cat(rv[R_LEVEL], "\xE2\x88\x92") : rv[R_LEVEL], l < 0 ? -l : l, 0);
  cat(api->fmt_uint(cat(p, " dBm, "), 2 * (drive + 1u)), " mA");
  cat(rv[R_MOD], mods[mod_]);
  cat(api->fmt_fixed(rv[R_RATE], (float)rate_mhz / 1000, rate_mhz % 1000 ? 1 : 0), " Hz");
  cat(api->fmt_uint(cat(rv[R_SHIFT], "+-"), shift), " Hz");
  cat(rv[R_TEXT], words[0] ? words : "type it");
  if (words[0] && words[22]) cat(rv[R_TEXT] + 20, "...");   // as much as fits beside the label
  cat(api->fmt_uint(rv[R_WPM], wpm), " WPM");
  cat(api->fmt_uint(rv[R_TONE], tone), " Hz");
  cat(rv[R_LOOP], loop ? "on and on" : "once");
  n_rows = 0;
  for (int r = 0; r < R_N; r++) {
    if (r > R_MOD && !(shown[mod_] >> r & 1)) continue;
    v->rows[n_rows] = (gv_row_t){ r == R_SHIFT && mod_ != M_FSK ? "Deviation" : names[r], rv[r], r == R_FREQ && state_on, 0, 0 };
    row_at[n_rows++] = (uint8_t)r;
  }
  v->n_rows = n_rows;
  cat(cat(note, bad ? "Out of range. " : state_on ? "ON: PORT 1 is giving a signal. " : ""),
      "A square wave, with harmonics: on an antenna only with a low-pass filter, and a licence.");
  v->note = note;
}

static void limits(void) {
  if (rate_mhz > most_rate() * 1000) rate_mhz = most_rate() * 1000;
  if (shift > most_shift()) shift = most_shift();
}
static void set_freq(uint32_t f) { freq = f; limits(); again(); }
static void set_rate(uint32_t r) { rate_mhz = r * 1000; again(); }
static void set_shift(uint32_t s) { shift = s; again(); }
static void set_wpm(uint32_t w) { wpm = (uint8_t)w; again(); }
static void set_tone(uint32_t t) { tone = t; again(); }
static void pick(int i) {
  if (choosing) {
    choosing = 0;
    if (i != mod_ && i < M_N) { mod_ = (uint8_t)i; limits(); again(); }
    return;
  }
  if (i < 0 || i >= n_rows) return;
  switch (row_at[i]) {
    case R_FREQ:  api->keypad("Frequency", freq, F_MIN, F_MAX, "MHz", set_freq); break;
    case R_LEVEL: drive = (drive + 1) & 3; again(); break;
    case R_MOD:   choosing = 1; break;
    case R_RATE:  api->keypad("Times a second", rate_mhz / 1000, 1, most_rate(), "Hz", set_rate); break;
    case R_SHIFT: api->keypad(mod_ == M_FSK ? "Shift" : "Deviation", shift, 1, most_shift(), "Hz", set_shift); break;
    case R_TEXT:  api->text("Morse text", words, sizeof words, again); break;
    case R_WPM:   api->keypad("Words a minute", wpm, 5, 60, "WPM", set_wpm); break;
    case R_TONE:  api->keypad("Tone", tone, 200, 1000, "Hz", set_tone); break;
    case R_LOOP:  loop = !loop; again(); break;
  }
}
static void action(void) { if (choosing) choosing = 0; else if (state_on) stop(); else { start(); setup_save(api, KEPT_AS); } }
static void leave(void) { api->tx(0, 0); setup_save(api, KEPT_AS); }

static const gv_mod_t mod = { build, action, pick, tick, leave, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, file_read)) return 0;          // an older firmware
  api = a; state_on = bad = choosing = loop = 0; mod_ = M_CARRIER; drive = 0;
  freq = 10000000; rate_mhz = 10000; shift = 1000; tone = 700; wpm = 15; words[0] = 0;
  setup_load(api, KEPT_AS);
  api->set_tick(20);                           // silent from the start (stop)
  return &mod;
}

GV_MODULE_HEADER(siggen_header, "Generator", "A signal out of PORT 1", "GENR", 3, init);
