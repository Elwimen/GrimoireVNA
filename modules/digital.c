/* GrimoireVNA: Digital, a module (owner, 2027-01-02): FT8 and FT4 out of PORT 1. GPL v3 or later. */
// A message of FT8 (79 tones of 160 ms, one of 8, 6.25 Hz apart) or FT4 (105 of 48 ms, one of 4, 20.83 Hz apart) from
// the clock chip, on an SSB dial frequency plus an audio offset, as a station with WSJT-X sends it. The code and
// the packing: third_party/ft8_lib. From one tone to the next the frequency glides as the modes ask for (GFSK, a
// bandwidth-time product of 2 and of 1), a thousand steps a second.
//   It has to start with the slot: every 15 s, 7.5 s. The time comes from the unit's clock (tools/set_time.py), or
// SYNC, pushed just as another clock shows :00, :15, :30 or :45. Which time zone does not matter.
//   Nothing goes out before SEND; on and on, it takes every other slot, until STOP or BACK.
#include "setup.h"
#include "ft8_tx.h"

#define RATE    1000u                          // steps a second
#define DIAL_MIN 100000u
#define DIAL_MAX 289000000u
#define START   500                            // ms into the slot

static const gv_api_t *api;
enum { R_MODE, R_BAND, R_DIAL, R_OFFSET, R_DRIVE, R_CALL, R_LOC, R_MSG, R_TEXT, R_SEND, R_N };
static const struct { const char *name; uint32_t khz10[2]; } bands[] = {   // the usual dial frequencies, FT8 and FT4, in 100 Hz
  { "160 m", { 18400, 0 } }, { "80 m", { 35730, 35750 } }, { "40 m", { 70740, 70475 } }, { "30 m", { 101360, 101400 } }, { "20 m", { 140740, 140800 } },
  { "17 m", { 181000, 181040 } }, { "15 m", { 210740, 211400 } }, { "12 m", { 249150, 249190 } }, { "10 m", { 280740, 281800 } },
  { "6 m", { 503130, 503180 } }, { "2 m", { 1441740, 1441700 } } };
#define BANDS (sizeof bands / sizeof bands[0])

static uint8_t ft4, band, own, drive, typed_, loop;   // own: a dial frequency typed; typed_: the text, not CQ
static uint8_t armed, sending;
static const char *wrong;
static uint32_t dial, offset, sent, late;
static char text_[37], msg[40], edit[12];
static uint8_t tones[FT4_SYMBOLS];
static float pulse[3 * 160];                   // how much of a tone there is, from a symbol before it to one after
static int32_t zero; static uint8_t timed;     // ms() at the start of some slot; how it is known: 0 not, 1 the clock, 2 SYNC
static uint32_t slot_at;                       // ms() at the start of the slot it sends in
static int32_t from;                           // the first step's ms into the slot: a little before it, or after a key
static int32_t base;
static uint8_t row_at[R_N], n_rows;
static char rv[R_N][38], note[150];

static const kept_t kept[] = { KEEP(dial), KEEP(offset), KEEP(ft4), KEEP(band), KEEP(own), KEEP(drive), KEEP(typed_), KEEP(loop), KEEP(text_) };
#define KEPT_AS "DIGI.SET", 1, kept, sizeof kept / sizeof kept[0]

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static uint32_t slot_ms(void) { return ft4 ? 7500 : 15000; }
static int symbol(void) { return ft4 ? 48 : 160; }
static int symbols(void) { return ft4 ? FT4_SYMBOLS : FT8_SYMBOLS; }

//------------------------------------------------------------------------------
// The signal
//------------------------------------------------------------------------------
static float exp_(float x) {                   // for x <= 0
  if (x < -40) return 0;
  int k = 0;
  while (x < -0.5f) { x += 0.69314718f; k++; }
  float y = 1 + x * (1 + x / 2 * (1 + x / 3 * (1 + x / 4 * (1 + x / 5 * (1 + x / 6)))));
  while (k--) y /= 2;
  return y;
}
static float erf_(float x) {                   // Abramowitz and Stegun 7.1.26: within 1.5e-7
  float a = x < 0 ? -x : x, t = 1 / (1 + 0.3275911f * a);
  float y = 1 - t * (0.254829592f + t * (-0.284496736f + t * (1.421413741f + t * (-1.453152027f + t * 1.061405429f)))) * exp_(-a * a);
  return x < 0 ? -y : y;
}
static void make_pulse(void) {
  const float k = 5.336446f * (ft4 ? 1 : 2);   // pi sqrt(2 / ln 2) BT
  const int n = symbol();
  for (int i = 0; i < 3 * n; i++) {
    float t = ((float)i + 0.5f) / (float)n - 1.5f;
    pulse[i] = (erf_(k * (t + 0.5f)) - erf_(k * (t - 0.5f))) / 2;
  }
}
static int tone(int i) { return tones[i < 0 ? 0 : i >= symbols() ? symbols() - 1 : i]; }   // the first and the last go on outwards
static int32_t next(uint32_t k) {
  int32_t n = (int32_t)k + from;
  if (n < START) return GV_TX_OFF;             // waiting for the slot's start, silent
  n -= START;
  const int len = symbol(), s = n / len, i = n % len;
  if (s >= symbols()) return GV_TX_END;
  float f = (float)tone(s - 1) * pulse[2 * len + i] + (float)tone(s) * pulse[len + i] + (float)tone(s + 1) * pulse[i];
  return base + (int32_t)(f * (ft4 ? 20833.333f : 6250));
}

//------------------------------------------------------------------------------
// The message and the time
//------------------------------------------------------------------------------
static const char *make(void) {
  uint8_t p[10];
  char *q = msg;
  if (typed_) cat(msg, text_);
  else {
    // CQ, the callsign without an SSID, the first four of the locator
    const char *call = api->station(0, 0), *loc = api->station(1, 0);
    if (!*call) return "Your callsign first: push its row.";
    q = cat(msg, "CQ ");
    char *c = q;
    while (*call && *call != '-') *q++ = *call++;
    *q = 0;
    if (!ft8_call_ok(c)) return "This callsign does not fit a standard message.";
    if (!loc[0] || !loc[1] || !loc[2] || !loc[3]) return "Your locator first: push its row.";
    *q++ = ' ';
    for (int i = 0; i < 4; i++) *q++ = loc[i];
    *q = 0;
  }
  int kind = ft8_pack(msg, p);
  if (!msg[0] || kind == FT8_NOT) return typed_ ? "A standard message, or up to 13 characters." : "The locator: as JO90.";
  if (!typed_ && kind != FT8_STANDARD) return "The locator: as JO90.";
  if (ft4) ft4_tones(p, tones); else ft8_tones(p, tones);
  return 0;
}
// The clock has whole seconds: its change, caught within 20 ms, is the time
static void catch_clock(void) {
  static uint8_t last = 255;
  gv_time_t t;
  if (timed == 2 || !api->now(&t)) return;
  if (last != 255 && t.second != last) { zero = (int32_t)(api->ms() - (uint32_t)(t.minute * 60 + t.second) * 1000); timed = 1; }
  last = t.second;
}
static uint32_t into_slot(void) { return (uint32_t)((int32_t)(api->ms() - (uint32_t)zero)) % slot_ms(); }

static void quiet(void) { api->tx(dial, -1); }
static void stop(void) { armed = sending = 0; quiet(); api->set_tick(20); }
static void start(void) {
  wrong = make();
  if (!wrong && !timed) wrong = "The time: set the clock from a PC, or push SYNC at :00, :15, :30 or :45.";
  if (wrong) return;
  make_pulse();
  uint32_t in = into_slot();
  slot_at = api->ms() - in + (in > START - 100 ? slot_ms() : 0);   // this slot, if there is time yet
  armed = 1;
}
static void tick(void) {
  if (!armed && !sending) { quiet(); catch_clock(); if (timed) api->set_tick(200); else api->set_tick(20); return; }
  int32_t wait = (int32_t)(slot_at - api->ms());
  if (wait > 150) { api->set_tick(wait > 1200 ? 500 : 20); return; }
  sending = 1;
  uint32_t f = dial + offset, l = 0;
  base = -(int32_t)((int64_t)f * api->clock_ppb(0) / 1000000);
  api->tx(f, drive);
  from = -(int32_t)(slot_at - api->ms());
  int whole = api->tx_stream(next, RATE, &l);
  quiet();
  late += l;
  if (!whole) return;                          // a key: it goes on where the time is by then, if that was not STOP
  sent++; sending = 0;
  if (loop) { slot_at += 2 * slot_ms(); api->set_tick(20); } else { armed = 0; api->set_tick(200); }
}

//------------------------------------------------------------------------------
// The view
//------------------------------------------------------------------------------
static char *mhz(char *p, uint32_t f) {
  p = api->fmt_uint(p, f / 1000000); *p++ = '.';
  uint32_t r = f % 1000000;
  for (uint32_t d = 100000; d >= 100; d /= 10) *p++ = (char)('0' + r / d % 10);
  return cat(p, " MHz");
}
static void build(gv_view_t *v) {
  static const char *const names[R_N] = { "Mode", "Band", "Dial", "Audio offset", "Drive", "Callsign", "Locator", "Message", "Text", "Send" };
  v->title = ft4 ? "Digital: FT4" : "Digital: FT8";
  v->kind = GV_VIEW_LIST;
  v->action = armed || sending ? "STOP" : "SEND";
  v->key2 = armed || sending ? 0 : "SYNC";
  const char *call = api->station(0, 0), *loc = api->station(1, 0);
  cat(rv[R_MODE], ft4 ? "FT4" : "FT8"); cat(rv[R_BAND], own ? "own" : bands[band].name);
  mhz(rv[R_DIAL], dial); cat(api->fmt_uint(rv[R_OFFSET], offset), " Hz"); cat(api->fmt_uint(rv[R_DRIVE], 2 * (drive + 1u)), " mA");
  cat(rv[R_CALL], *call ? call : "type it"); cat(rv[R_LOC], *loc ? loc : "type it");
  cat(rv[R_MSG], typed_ ? "typed" : "CQ"); cat(rv[R_TEXT], text_[0] ? text_ : "type it"); cat(rv[R_SEND], loop ? "every other slot" : "once");
  n_rows = 0;
  for (int r = 0; r < R_N; r++) {
    if (r == R_TEXT ? !typed_ : typed_ && (r == R_CALL || r == R_LOC)) continue;
    int missing = (r == R_CALL && !*call) || (r == R_LOC && !*loc) || (r == R_TEXT && !text_[0]);
    v->rows[n_rows] = (gv_row_t){ names[r], rv[r], r == R_DIAL && sending, (uint8_t)missing, 0 };
    row_at[n_rows++] = (uint8_t)r;
  }
  v->n_rows = n_rows;
  v->note = note;
  char *p = note;
  if (wrong) { cat(note, wrong); return; }
  if (sending) p = cat(cat(p, "Sending: "), msg);
  else if (armed) {
    int32_t w = (int32_t)(slot_at - api->ms());
    p = cat(cat(p, msg), ", in ");
    p = cat(api->fmt_uint(p, w > 0 ? (uint32_t)(w + 999) / 1000 : 0), " s");
  }
  else if (!timed) p = cat(p, "No time yet: set the clock from a PC, or push SYNC at :00, :15, :30 or :45");
  else { p = cat(api->fmt_uint(cat(p, "Slot: "), into_slot() / 1000), timed == 2 ? " s (SYNC)" : " s"); }
  if (sent) { p = cat(p, ". Sent "); p = api->fmt_uint(p, sent); }
  if (late) { p = cat(p, ", steps skipped "); p = api->fmt_uint(p, late); }
  cat(p, sent || sending || armed ? "." : ". On an antenna: a low-pass filter, and a licence.");
}

static void to_band(void) { own = 0; if (!bands[band].khz10[ft4]) band = 1; dial = bands[band].khz10[ft4] * 100; }
static void set_dial(uint32_t f) { dial = f; own = 1; }
static void set_offset(uint32_t f) { offset = f; }
static void set_call(void) { api->station(0, edit); wrong = 0; }
static void set_loc(void) { api->station(1, edit); wrong = 0; }
static void edited(void) { wrong = 0; }
static void take(const char *s) { int i = 0; for (; s[i] && i < (int)sizeof edit - 1; i++) edit[i] = s[i]; edit[i] = 0; }
static void pick(int i) {
  if (i < 0 || i >= n_rows) return;
  if (armed || sending) stop();                // changed: SEND again
  wrong = 0;
  switch (row_at[i]) {
    case R_MODE:   ft4 = !ft4; if (!own) to_band(); break;
    case R_BAND:   if (!own) band = (uint8_t)((band + 1) % BANDS); to_band(); break;
    case R_DIAL:   api->keypad("Dial frequency", dial, DIAL_MIN, DIAL_MAX, "MHz", set_dial); break;
    case R_OFFSET: api->keypad("Audio offset", offset, 200, 2800, "Hz", set_offset); break;
    case R_DRIVE:  drive = (drive + 1) & 3; break;
    case R_CALL:   take(api->station(0, 0)); api->text("Your callsign", edit, 10, set_call); break;
    case R_LOC:    take(api->station(1, 0)); api->text("Your locator", edit, 11, set_loc); break;
    case R_MSG:    typed_ = !typed_; break;
    case R_TEXT:   api->text("Message", text_, sizeof text_, edited); break;
    case R_SEND:   loop = !loop; break;
  }
}
static void action(void) { if (armed || sending) stop(); else { setup_save(api, KEPT_AS); start(); } }
static void key2(void) { zero = (int32_t)api->ms(); timed = 2; wrong = 0; }
static void leave(void) { api->tx(0, 0); setup_save(api, KEPT_AS); }

static const gv_mod_t mod = { build, action, pick, tick, leave, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, file_read)) return 0;     // an older firmware
  api = a; ft4 = own = drive = typed_ = loop = armed = sending = timed = 0; wrong = 0; sent = late = 0;
  band = 4; offset = 1500; text_[0] = 0; to_band();
  setup_load(api, KEPT_AS);
  api->set_tick(20);                           // silent from the start
  return &mod;
}

GV_MODULE_HEADER(digital_header, "Digital", "FT8 and FT4, sending", "DIGI", 2, init);
