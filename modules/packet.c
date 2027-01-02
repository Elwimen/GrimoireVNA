/* GrimoireVNA: Packet, a module (owner, 2027-01-02): APRS out of PORT 1. GPL v3 or later. */
// A position, a status or a message as an AX.25 UI frame, 1200 baud, tones of 1200 and 2200 Hz as FM (Bell 202),
// from the clock chip stepped 13,200 times a second. Written from AX.25 2.2 (frame, bit stuffing, FCS) and the
// APRS Protocol Reference 1.0.1 (formats, chapters 5, 6, 8, 14, 16).
//   The callsign and the locator are the unit's (api->station), the same for every mode that sends. The position is
// the middle of the locator's square: 10 characters (JO90XB12CD) are some 20 m, 6 some 3 km.
//   Nothing goes out before SEND; repeated, it goes on until STOP or BACK.
#include "setup.h"

#define F_MIN   27000000u
#define F_MAX   290000000u
#define RATE    13200u                         // steps a second: 11 a bit, 6 in a turn of 2200 Hz
#define BAUD    1200u
#define LEAD    45                             // flags before the frame: 300 ms, for the other side's squelch

static const gv_api_t *api;
enum { W_POSITION, W_STATUS, W_MESSAGE, W_N };
enum { R_FREQ, R_LEVEL, R_CALL, R_LOC, R_WHAT, R_TO, R_TEXT, R_SYMBOL, R_PATH, R_REPEAT, R_N };
static const char *const whats[W_N] = { "position", "status", "message" };
static const struct { const char *name; char table, code; } symbols[] = {
  { "house", '/', '-' }, { "person", '/', '[' }, { "car", '/', '>' }, { "bicycle", '/', 'b' }, { "boat", '/', 's' }, { "antenna", '/', 'r' }, { "balloon", '/', 'O' } };
static const char *const paths[] = { "", "WIDE1-1", "WIDE1-1,WIDE2-1" };
static const uint8_t minutes[] = { 0, 2, 5, 10, 30 };
#define COUNT(a) (sizeof a / sizeof a[0])

static uint8_t sending, waiting, drive, what, symbol, path, every;
static const char *wrong;                      // why it does not send
static uint32_t freq, dev, sent, sent_at, late;
static char text_[37], to[10];
static uint8_t frame[160]; static int n_frame;
static uint8_t tones[260]; static uint32_t n_bits;   // a bit each, in the order sent: 1: 1200 Hz
static uint32_t phase, was_n;
static int32_t base;
static uint8_t row_at[R_N], n_rows;
static char rv[R_N][38], note[150];

static const kept_t kept[] = { KEEP(freq), KEEP(drive), KEEP(what), KEEP(symbol), KEEP(path), KEEP(every), KEEP(text_), KEEP(to) };
#define KEPT_AS "PACK.SET", 1, kept, COUNT(kept)

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static int len(const char *s) { int n = 0; while (s[n]) n++; return n; }

//------------------------------------------------------------------------------
// The frame
//------------------------------------------------------------------------------
static uint16_t fcs(const uint8_t *p, int n) {
  uint16_t c = 0xFFFF;
  while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (uint16_t)(c & 1 ? c >> 1 ^ 0x8408 : c >> 1); }
  return (uint16_t)~c;
}
static void byte(uint8_t b) { if (n_frame < (int)sizeof frame - 2) frame[n_frame++] = b; }
static void put(const char *s) { while (*s) byte((uint8_t)*s++); }
// An address, "SP9ABC-9" up to the end or a comma: six characters, a bit to the left, and the SSID. 0: not one
static const char *address(const char *s, uint8_t flags) {
  int k = 0, ssid = 0;
  for (; (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9'); s++, k++) { if (k >= 6) return 0; byte((uint8_t)(*s << 1)); }
  if (!k) return 0;
  for (; k < 6; k++) byte(' ' << 1);
  if (*s == '-') {
    s++;
    if (*s < '0' || *s > '9') return 0;
    for (; *s >= '0' && *s <= '9'; s++) ssid = ssid * 10 + *s - '0';
    if (ssid > 15) return 0;
  }
  if (*s && *s != ',') return 0;
  byte((uint8_t)(flags | ssid << 1));
  return *s ? s + 1 : s;
}
// The middle of a locator's square in hundredths of a minute from 90 S, 180 W; 0: not a locator
static int locate(const char *s, uint32_t *lat, uint32_t *lon) {
  // field 10 degrees, square 1, subsquare 2.5 minutes, then 15 and 0.625 seconds; twice that in longitude. In
  // 1/400 of a minute, so the last, 0.625 s, is 4 1/6: 1/2400 of a minute is a whole number everywhere
  static const uint32_t size[5] = { 600u * 2400, 60u * 2400, 6000, 600, 25 };
  int n = len(s);
  if (n < 4 || n > 10 || n & 1) return 0;
  uint32_t v[2] = { 0, 0 };
  for (int i = 0; i < n; i++) {
    int k = i / 2, most = k == 0 ? 18 : k & 1 ? 10 : 24, d = s[i] - (k & 1 ? '0' : 'A');
    if (d < 0 || d >= most) return 0;
    v[i & 1] += (uint32_t)d * size[k];
  }
  uint32_t half = size[n / 2 - 1];             // half a square: in longitude, twice as wide, the whole of it
  *lat = (v[1] + half / 2) / 24;
  *lon = (v[0] * 2 + half) / 24;
  return 1;
}
static char *two(char *p, uint32_t v) { *p++ = (char)('0' + v / 10 % 10); *p++ = (char)('0' + v % 10); return p; }
static void angle(uint32_t v, uint32_t zero, int digits, const char *signs) {   // DDMM.hhN
  char s[10], *p = s;
  uint32_t a = v >= zero ? v - zero : zero - v, d = a / 6000;
  if (digits == 3) *p++ = (char)('0' + d / 100);
  p = two(p, d % 100); p = two(p, a / 100 % 60); *p++ = '.'; p = two(p, a % 100);
  *p++ = v >= zero ? signs[0] : signs[1]; *p = 0;
  put(s);
}
static const char *make_frame(void) {          // what is wrong, or 0
  n_frame = 0;
  address("APZGRM", 0xE0);                     // the destination says which program: APZ..., experimental
  const char *call = api->station(0, 0);
  if (!*call) return "Your callsign first: push its row.";
  if (!address(call, 0x60)) return "The callsign: up to 6 letters and digits, then -0 to -15.";
  for (const char *p = paths[path]; p && *p;) p = address(p, 0x60);
  frame[n_frame - 1] |= 1;                     // the last address
  byte(0x03); byte(0xF0);                      // UI, no layer 3
  if (what == W_POSITION) {
    uint32_t lat, lon;
    if (!locate(api->station(1, 0), &lat, &lon)) return "The locator: 4, 6, 8 or 10 characters, as JO90XB.";
    put("!"); angle(lat, 90 * 6000, 2, "NS"); byte((uint8_t)symbols[symbol].table);
    angle(lon, 180 * 6000, 3, "EW"); byte((uint8_t)symbols[symbol].code);
  }
  else if (what == W_STATUS) put(">");
  else {
    if (!to[0]) return "Who the message is for: push To.";
    put(":"); put(to);
    for (int i = len(to); i < 9; i++) byte(' ');
    put(":");
  }
  if (what != W_POSITION && !text_[0]) return "The text first: push its row.";
  put(text_);
  uint16_t c = fcs(frame, n_frame);
  frame[n_frame++] = (uint8_t)c; frame[n_frame++] = (uint8_t)(c >> 8);
  return 0;
}
// The bits as tones: a 0 changes the tone, a 1 keeps it (NRZI); after five 1s in the frame a 0 is put in
static uint8_t tone_, ones;
static void bit(int b) {
  if (!b) tone_ ^= 1;
  if (n_bits < 8 * sizeof tones) { if (tone_) tones[n_bits / 8] |= (uint8_t)(1 << n_bits % 8); n_bits++; }
}
static void flag(void) { for (int i = 0; i < 8; i++) bit(0x7E >> i & 1); ones = 0; }
static void make_tones(void) {
  for (unsigned i = 0; i < sizeof tones; i++) tones[i] = 0;
  n_bits = 0; tone_ = 1;
  for (int i = 0; i < LEAD; i++) flag();
  for (int i = 0; i < n_frame; i++) for (int k = 0; k < 8; k++) {
    int b = frame[i] >> k & 1;
    bit(b);
    if (!b) ones = 0; else if (++ones == 5) { bit(0); ones = 0; }
  }
  for (int i = 0; i < 3; i++) flag();
}

//------------------------------------------------------------------------------
// Sending
//------------------------------------------------------------------------------
static float sine(uint32_t p) {                // of a turn of 2^32, within 0.1 %
  float x = (float)(int32_t)p * (1.0f / 2147483648.0f), y = 4 * x * (1 - (x < 0 ? -x : x));
  return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}
static int32_t next(uint32_t n) {
  uint32_t k = n / (RATE / BAUD);
  if (k >= n_bits) return GV_TX_END;
  uint32_t inc = (uint32_t)(((uint64_t)(tones[k / 8] >> k % 8 & 1 ? 1200 : 2200) << 32) / RATE);
  phase += (n - was_n) * inc;                  // the phase goes on over a change of tone
  was_n = n;
  return base + (int32_t)((float)dev * 1000 * sine(phase));
}
static void quiet(void) { api->tx(freq, -1); }
static void stop(void) { sending = waiting = 0; api->set_tick(0); quiet(); }
static void start(void) {
  wrong = make_frame();
  if (wrong) { stop(); return; }
  make_tones();
  sending = 1; waiting = 0;
  api->set_tick(20);
}
static void tick(void) {
  if (waiting) {
    if (api->ms() - sent_at >= minutes[every] * 60000u) start();
    return;
  }
  if (!sending) { stop(); return; }
  base = -(int32_t)((int64_t)freq * api->clock_ppb(0) / 1000000);
  phase = was_n = 0; late = 0;
  api->tx(freq, drive);
  int whole = api->tx_stream(next, RATE, &late);
  quiet();
  if (!whole) return;                          // a key came: the same again, from its start
  sent++; sent_at = api->ms(); sending = 0;
  if (minutes[every]) { waiting = 1; api->set_tick(1000); } else api->set_tick(0);
}

//------------------------------------------------------------------------------
// The view
//------------------------------------------------------------------------------
static void build(gv_view_t *v) {
  static const char *const names[R_N] = { "Frequency", "Drive", "Callsign", "Locator", "Send", "To", "Text", "Symbol", "By way of", "Repeat" };
  v->title = "Packet: APRS";
  v->kind = GV_VIEW_LIST;
  v->action = sending || waiting ? "STOP" : "SEND";
  char *p = api->fmt_uint(rv[R_FREQ], freq / 1000000); *p++ = '.';
  for (uint32_t d = 100000, r = freq % 1000000; d >= 100; d /= 10) *p++ = (char)('0' + r / d % 10);
  cat(p, " MHz");
  cat(api->fmt_uint(rv[R_LEVEL], 2 * (drive + 1u)), " mA");
  const char *call = api->station(0, 0), *loc = api->station(1, 0);
  cat(rv[R_CALL], *call ? call : "type it"); cat(rv[R_LOC], *loc ? loc : "type it");
  cat(rv[R_WHAT], whats[what]); cat(rv[R_TO], to[0] ? to : "type it");
  cat(rv[R_TEXT], text_[0] ? text_ : "type it");
  if (len(text_) > 24) cat(rv[R_TEXT] + 22, "...");
  cat(rv[R_SYMBOL], symbols[symbol].name);
  cat(rv[R_PATH], path ? paths[path] : "nobody");
  if (minutes[every]) cat(api->fmt_uint(cat(rv[R_REPEAT], "every "), minutes[every]), " min"); else cat(rv[R_REPEAT], "once");
  n_rows = 0;
  for (int r = 0; r < R_N; r++) {
    if ((r == R_TO && what != W_MESSAGE) || ((r == R_SYMBOL || r == R_LOC) && what != W_POSITION)) continue;
    int missing = (r == R_CALL && !*call) || (r == R_LOC && !*loc) || (r == R_TO && !to[0]) || (r == R_TEXT && !text_[0] && what != W_POSITION);
    v->rows[n_rows] = (gv_row_t){ r == R_TEXT && what == W_POSITION ? "Comment" : names[r], rv[r], r == R_FREQ && sending, (uint8_t)missing, 0 };
    row_at[n_rows++] = (uint8_t)r;
  }
  v->n_rows = n_rows;
  v->note = note;
  if (wrong) cat(note, wrong);
  else if (sending) cat(note, "Sending...");
  else if (sent) {
    p = cat(api->fmt_uint(cat(note, "Sent "), sent), sent == 1 ? " time." : " times.");
    if (waiting) p = cat(api->fmt_uint(cat(p, " The next in "), minutes[every] - (api->ms() - sent_at) / 60000u), " min.");
    if (late) cat(api->fmt_uint(cat(p, " Steps skipped: "), late), ".");
  }
  else cat(note, "FM, 1200 baud. On an antenna: a low-pass filter, and a licence.");
}

static void edited(void) { wrong = 0; }
static char edit[12];
static void set_call(void) { api->station(0, edit); wrong = 0; }
static void set_loc(void) { api->station(1, edit); wrong = 0; }
static void set_freq(uint32_t f) { freq = f; quiet(); }
static void take(const char *s) { int i = 0; for (; s[i] && i < (int)sizeof edit - 1; i++) edit[i] = s[i]; edit[i] = 0; }
static void pick(int i) {
  if (i < 0 || i >= n_rows) return;
  if (sending || waiting) stop();              // changed: SEND again
  wrong = 0;
  switch (row_at[i]) {
    case R_FREQ:   api->keypad("Frequency", freq, F_MIN, F_MAX, "MHz", set_freq); break;
    case R_LEVEL:  drive = (drive + 1) & 3; break;
    case R_CALL:   take(api->station(0, 0)); api->text("Your callsign, as SP9ABC-9", edit, 10, set_call); break;
    case R_LOC:    take(api->station(1, 0)); api->text("Your locator", edit, 11, set_loc); break;
    case R_WHAT:   what = (uint8_t)((what + 1) % W_N); break;
    case R_TO:     api->text("To whom", to, sizeof to, edited); break;
    case R_TEXT:   api->text("Text", text_, sizeof text_, edited); break;
    case R_SYMBOL: symbol = (uint8_t)((symbol + 1) % COUNT(symbols)); break;
    case R_PATH:   path = (uint8_t)((path + 1) % COUNT(paths)); break;
    case R_REPEAT: every = (uint8_t)((every + 1) % COUNT(minutes)); break;
  }
}
static void action(void) { if (sending || waiting) stop(); else { start(); setup_save(api, KEPT_AS); } }
static void leave(void) { api->tx(0, 0); setup_save(api, KEPT_AS); }

static const gv_mod_t mod = { build, action, pick, tick, leave, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, file_read)) return 0;     // an older firmware
  api = a; sending = waiting = drive = what = symbol = path = every = 0; wrong = 0; sent = late = 0;
  freq = 144800000; dev = 3000; text_[0] = to[0] = 0;
  setup_load(api, KEPT_AS);
  api->set_tick(20);                           // silent from the start
  return &mod;
}

GV_MODULE_HEADER(packet_header, "Packet", "APRS: position, status, message", "PACK", 2, init);
