/* GrimoireVNA: Meshtastic, a module (owner, 2027-01-02): its packets heard on PORT 2. To receive only. GPL v3 or later. */
// Channels of 250 kHz, more than the codec hears: fold_rx.h says how they are read all the same. Who sends to whom, and
// through how many others, is open. The rest is encrypted with the channel's key; that of the public channel is known to
// everybody ("AQ==", in Meshtastic's firmware), and what is readable with it is shown: messages, places, names, batteries.
// Other channels' packets, and private messages, stay closed. Formats: meshtastic.org's docs and protobufs, 2027-01-02.
// Everything heard goes into GRIMOIRE/MESHTAST.TXT, messages whole.
#include "setup.h"
#include "fold_rx.h"

#define ONCE __attribute__((noinline))          // in one place only: the room is short
#define F_MIN   400000000u
#define F_MAX   930000000u                     // through the LO's 3rd harmonic, all of it
#define LOST_DB 7.5f                           // what of the channel is beyond the codec's band or near its edge (simulated with the fall measured on the unit)
#define HEARD   5
#define KNOWN   5
#define KEEPS   48                             // characters of a message

static const gv_api_t *api;
static uint32_t freq; static uint8_t preset;
static const kept_t kept[] = { KEEP(freq), KEEP(preset) };
#define KEPT_AS "MTAS.SET", 1, kept, 2
// As Meshtastic's firmware has them (MeshRadio.h, 2027-01-02); the place is where they are in Europe, by the hash of the
// name. Not here: both Turbos, 500 kHz wide, more than Europe's band and the processor take; LongSlow, SF 12, more than the room
static const struct { char name[11]; uint8_t sf; } presets[6] = { { "LongFast", 11 }, { "LongMod", 11 }, { "MediumSlow", 10 }, { "MediumFast", 9 }, { "ShortSlow", 8 }, { "ShortFast", 7 } };
#define NARROW  (preset == 1)                  // 125 kHz, the others 250
enum { CLOSED, TEXT, PLACE, NODE, VALUES, OTHER };
static const char *const kinds[6] = { "encrypted", "message", "position", "node", "telemetry", "other" };
static struct { uint32_t from, to; uint8_t kind, hops, of, h, m, timed; int8_t dbm, ppm; char what[KEEPS + 1]; } heard[HEARD];   // the newest first
static struct { uint32_t id; char name[16]; } known[KNOWN]; static uint8_t n_known;
static uint8_t hearing, n_heard, detail, logged; static uint32_t n_all; static float off_ppm;
static char rv[8][24], lab[HEARD][18], note[126], title[32];

ONCE static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
ONCE static char *two(char *p, uint32_t v) { *p++ = (char)('0' + v / 10 % 10); *p++ = (char)('0' + v % 10); *p = 0; return p; }
ONCE static char *hex(char *p, uint32_t v, int digits) { for (int i = 4 * digits - 4; i >= 0; i -= 4) *p++ = "0123456789abcdef"[v >> i & 15]; *p = 0; return p; }
ONCE static char *minus(char *p, int32_t v) { if (v < 0) { p = cat(p, "\xE2\x88\x92"); v = -v; } return api->fmt_uint(p, (uint32_t)v); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
// 1e-7 degrees
ONCE static char *degrees(char *p, int32_t v, const char *signs) { const uint32_t a = (uint32_t)(v < 0 ? -v : v) / 1000; p = api->fmt_uint(p, a / 10000); *p++ = '.'; p = two(p, a / 100 % 100); p = two(p, a % 100); *p++ = v < 0 ? signs[1] : signs[0]; *p = 0; return p; }
ONCE static char *who(char *p, uint32_t id) {
  if (id == 0xFFFFFFFFu) return cat(p, "everybody");
  for (int i = 0; i < n_known; i++) if (known[i].id == id) return cat(p, known[i].name);
  *p++ = '!'; return hex(p, id, 8);
}

static const uint8_t public_key[16] = { 0xd4,0xf1,0xbb,0x3a,0x20,0x29,0x07,0x59,0xf0,0xbc,0xff,0xab,0xcf,0x4e,0x69,0x01 };
// A protobuf message from p to e: the field `want`, its number in *v, or, BYTES + want, its bytes and how many in *v; 0:
// not there, or of the other sort.
// want 0: e when the whole of it makes sense
#define BYTES 256
ONCE static const uint8_t *field(const uint8_t *p, const uint8_t *e, uint32_t want, uint32_t *v) {
  while (p < e) {
    uint32_t n[2] = { 0, 0 }, size = 0; int type = 0;
    for (int k = 0; k < 2; k++) {              // what it is; its value, or how many bytes
      int at = 0;
      do { if (p >= e || at > 63) return 0; if (at < 32) n[k] |= (uint32_t)(*p & 127) << at; at += 7; } while (*p++ & 128);
      type = n[0] & 7;
      if (type == 1 || type == 5) break;
    }
    if (type == 1 || type == 5) size = type == 5 ? 4 : 8; else if (type == 2) size = n[1]; else if (type) return 0;
    if (size > (uint32_t)(e - p)) return 0;
    if (type & 1) n[1] = le32(p);
    if (!(n[0] >> 3)) return 0;
    if (n[0] >> 3 == (want & 255)) { if ((type == 2) != (want > 255)) return 0; *v = n[1]; return p; }   // (never a number for a length)
    p += size;
  }
  return want ? 0 : e;
}
static float real(uint32_t v) { union { uint32_t u; float f; } x = { v }; return x.f > -1e6f && x.f < 1e6f ? x.f : 0; }
// Text as it can be shown: a letter that is not plain, or a little picture, is a star
ONCE static int plain(char *to, int most, const uint8_t *p, int n) { int j = 0; for (int i = 0; i < n && j < most; i++) { const uint8_t c = p[i]; if (c >= ' ' && c <= '~') to[j++] = (char)c; else if (c >= 0xC0) to[j++] = '*'; else if (c == '\n') to[j++] = ' '; } to[j] = 0; return j; }

ONCE static void put_file(const char *s) { int n = 0; while (s[n]) n++; api->file_write(s, (uint32_t)n); }
// What is in it: heard[0].kind and .what
static void read(uint8_t *d, int n, const uint8_t *head) {
  __typeof__(heard[0]) *h = &heard[0];
  uint8_t s[16]; uint32_t v, w; char *p = h->what;
  for (int i = 0; i < n; i++) {                // the counter: the packet's number, who sent it, which sixteen bytes
    if (!(i & 15)) { for (int k = 0; k < 16; k++) s[k] = k < 4 ? head[8 + k] : k >= 8 && k < 12 ? head[k - 4] : k == 15 ? (uint8_t)(i >> 4) : 0; api->aes(public_key, s); }
    d[i] ^= s[i & 15];
  }
  const uint8_t *e = d + n, *q = field(d, e, BYTES + 2, &w);
  if (n < 2 || d[0] != 8 || !field(d, e, 0, &v) || !field(d, e, 1, &v) || !v) { h->kind = CLOSED; cat(p, "another key"); return; }
  const uint8_t *const qe = q ? q + w : 0;
  h->kind = OTHER;
  const uint32_t port = v;
  if (q && port == 1) { h->kind = TEXT; plain(p, KEEPS, q, (int)w); }
  else if (q && port == 3 && field(q, qe, 1, &v) && field(q, qe, 2, &w)) {
    h->kind = PLACE; p = degrees(cat(degrees(p, (int32_t)v, "NS"), " "), (int32_t)w, "EW");
    if (field(q, qe, 3, &v)) cat(minus(cat(p, ", "), (int32_t)v), " m");
  } else if (q && port == 4 && (d = (uint8_t *)field(q, qe, BYTES + 2, &v)) != 0) {
    h->kind = NODE; plain(p, KEEPS, d, (int)v);
    int i = 0;
    while (i < n_known && known[i].id != h->from) i++;
    if (i == n_known) { if (n_known < KNOWN) n_known++; else i = (int)(n_all % KNOWN); }
    known[i].id = h->from; plain(known[i].name, sizeof known[i].name - 1, d, (int)v);
  } else if (q && port == 67) {
    h->kind = VALUES;
    const uint8_t *a = field(q, qe, BYTES + 2, &w), *b = a ? 0 : field(q, qe, BYTES + 3, &w);
    if (a) {
      if (field(a, a + w, 1, &v)) p = v > 100 ? cat(p, "plugged in") : cat(api->fmt_uint(cat(p, "battery "), v), " %");
      if (field(a, a + w, 2, &v)) cat(api->fmt_fixed(cat(p, ", "), real(v), 2), " V");
    } else if (b) {
      if (field(b, b + w, 1, &v)) { const float t = real(v); p = cat(api->fmt_fixed(cat(p, t < 0 ? "\xE2\x88\x92" : ""), t < 0 ? -t : t, 1), " \xC2\xB0" "C"); }
      if (field(b, b + w, 2, &v)) p = cat(api->fmt_fixed(cat(p, ", "), real(v), 0), " %");
      if (field(b, b + w, 3, &v)) cat(api->fmt_fixed(cat(p, ", "), real(v), 0), " hPa");
    } else cat(p, "figures");
  } else api->fmt_uint(cat(p, "kind "), port);
}
static void take(void) {
  uint8_t *d = lo.buf; const int n = lo.len;
  gv_time_t t; char s[40], *p;
  if (n < 16) { fold_full = 0; return; }
  n_all++;
  if (n_heard < HEARD) n_heard++;
  for (int i = n_heard - 1; i > 0; i--) heard[i] = heard[i - 1];
  if (detail) detail = (uint8_t)(detail < HEARD ? detail + 1 : 0);
  // to, from, number: four bytes each; hops left, flags, hops at the start; channel; two bytes for the way
  __typeof__(heard[0]) *h = &heard[0];
  *h = (__typeof__(heard[0])){ .to = le32(d), .from = le32(d + 4), .of = d[12] >> 5 };
  h->hops = (uint8_t)(h->of > (d[12] & 7) ? h->of - (d[12] & 7) : 0);
  const float ppm = fold_p.ppm - off_ppm;
  h->ppm = (int8_t)(ppm < 0 ? ppm - 0.5f : ppm + 0.5f);
  const int32_t db = (int32_t)(vna_log10f_x_10(fold_p.size * fold_p.size + 1e-3f) + FULL_DBM - 14 * 6.0206f + 9.5f + (NARROW ? 3 : LOST_DB) - 0.5f);
  h->dbm = (int8_t)(db < -127 ? -127 : db);
  read(d + 16, n - 16, d);
  h->timed = (uint8_t)api->now(&t); h->h = t.hour; h->m = t.minute;
  logged = api->file_open("MESHTAST.TXT", 1) >= 0;
  if (logged) {
    p = s; *p = 0;
    if (h->timed) { p = api->fmt_uint(p, t.year); *p++ = '-'; p = two(p, t.month); *p++ = '-'; p = two(p, t.day); *p++ = ' '; p = two(p, t.hour); *p++ = ':'; p = two(p, t.minute); *p++ = ':'; p = two(p, t.second); *p++ = ' '; }
    *p++ = '!'; cat(hex(p, h->from, 8), " to "); put_file(s);
    who(s, h->to); put_file(s);
    p = api->fmt_uint(cat(s, ", hops "), h->hops); p = api->fmt_uint(cat(p, " of "), h->of); cat(api->fmt_uint(cat(p, ", -"), (uint32_t)-h->dbm), " dBm, "); put_file(s);
    put_file(kinds[h->kind]); put_file(": ");
    const uint8_t *q; uint32_t w;
    if (h->kind == TEXT && (q = field(d + 16, d + n, BYTES + 2, &w)) != 0) api->file_write(q, w); else put_file(h->what);
    put_file("\r\n");
    api->file_close();
  }
  fold_full = 0;
}

static void deaf(void) { if (hearing) { api->rx_stream(0, 0, 0); api->rx(0, 0, 0, 0); } hearing = 0; }
static void listen(void) {
  uint32_t uhz;
  const uint32_t l = api->rx(freq / 3, 2, RX_GAIN, &uhz);
  off_ppm = ((float)(int32_t)(freq - l * 3) - (float)(uhz * 3) * 1e-6f) / (float)freq * 1e6f - (float)api->clock_ppb(0) * 1e-3f;
  fold_start(api, presets[preset].sf, NARROW ? 125000 : 250000, (float)freq);
  n_heard = detail = n_known = 0; n_all = 0;
  hearing = l && api->rx_stream(192000, 0, fold_block);
  api->set_tick(50);
}
static void tick(void) { if (!hearing) api->set_tick(0); else if (fold_full) take(); }

ONCE static char *mhz(char *p, uint32_t f) { p = api->fmt_uint(p, f / 1000000); *p++ = '.'; for (uint32_t d = 100000, r = f % 1000000; d >= 1000; d /= 10) *p++ = (char)('0' + r / d % 10); return cat(p, " MHz"); }
static void build(gv_view_t *v) {
  char *p;
  v->kind = GV_VIEW_LIST; v->note = note; v->title = "Meshtastic"; note[0] = 0;
  if (!hearing) {
    v->action = "LISTEN";
    mhz(rv[0], freq); v->rows[0] = (gv_row_t){ "Frequency", rv[0], 1, 0, 0 };
    v->rows[1] = (gv_row_t){ "Preset", presets[preset].name, 1, 0, 0 }; v->n_rows = 2;
    cat(note, "A preset brings its frequency in Europe. The public channel is read; other channels and private messages stay closed.");
    return;
  }
  if (detail) {
    const __typeof__(heard[0]) *h = &heard[detail - 1];
    int n = 0;
    v->action = "LIST";
    who(rv[0], h->from); rv[1][0] = '!'; hex(rv[1] + 1, h->from, 8); who(rv[2], h->to);
    if (h->timed) two(cat(two(rv[3], h->h), ":"), h->m); else cat(rv[3], "no clock");
    p = api->fmt_uint(rv[4], h->hops); api->fmt_uint(cat(p, " of "), h->of);
    cat(minus(rv[5], h->dbm), " dBm"); cat(minus(rv[6], h->ppm), " ppm");
    v->rows[n++] = (gv_row_t){ "Packet", kinds[h->kind], 1, 0, 0 };
    if (rv[0][0] != '!') v->rows[n++] = (gv_row_t){ "From", rv[0], 1, 0, 0 };
    v->rows[n++] = (gv_row_t){ "Its number", rv[1], 0, 0, 0 }; v->rows[n++] = (gv_row_t){ "To", rv[2], 0, 0, 0 };
    v->rows[n++] = (gv_row_t){ "Heard at", rv[3], 0, 0, 0 }; v->rows[n++] = (gv_row_t){ "Hops", rv[4], 0, 0, 0 };
    v->rows[n++] = (gv_row_t){ "Level, about", rv[5], 0, 0, 0 }; v->rows[n++] = (gv_row_t){ "Its crystal", rv[6], 0, 0, 0 };
    v->n_rows = (uint8_t)n; cat(note, h->what);
    return;
  }
  v->action = "STOP";
  mhz(cat(cat(title, presets[preset].name), ", "), freq); v->title = title;
  for (int i = 0; i < n_heard; i++) {
    who(lab[i], heard[i].from);
    const char *w = heard[i].kind == NODE ? kinds[NODE] : heard[i].what;   // (its name is beside it)
    int j = 0;
    for (; j < 21 && w[j]; j++) rv[i][j] = w[j];
    while (j && (w[j] & 0xC0) == 0x80) j--;   // (not in the middle of a letter)
    rv[i][j] = 0;
    v->rows[i] = (gv_row_t){ lab[i], rv[i], heard[i].kind == TEXT, 0, 0 };
  }
  v->n_rows = n_heard;
  p = cat(note, n_all ? "" : "Listening. ");
  if (n_all) { p = cat(api->fmt_uint(p, n_all), " heard"); p = cat(p, logged ? ", kept in MESHTAST.TXT. " : ". No card: not kept. "); }
  if (fold_bad) p = cat(api->fmt_uint(p, fold_bad), " damaged. ");
  if (fold_long) cat(api->fmt_uint(p, fold_long), " in a coding not known here. ");
}
static void set_freq(uint32_t f) { freq = f; }
static void pick(int i) {
  if (!hearing) { if (i == 1) { preset = preset < 5 ? preset + 1 : 0; freq = NARROW ? 869587500 : 869525000; } else api->keypad("Frequency", freq, F_MIN, F_MAX, "MHz", set_freq); return; }
  if (detail) detail = 0; else if (i >= 0 && i < n_heard) detail = (uint8_t)(i + 1);
}
static void action(void) { if (detail) detail = 0; else if (hearing) deaf(); else { setup_save(api, KEPT_AS); listen(); } }
static void leave(void) { deaf(); setup_save(api, KEPT_AS); }
static const gv_mod_t mod = { build, action, pick, tick, leave, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, lora)) return 0;     // an older firmware
  api = a; hearing = detail = n_heard = logged = 0; n_all = 0; freq = 869525000; preset = 0;
  setup_load(api, KEPT_AS); if (preset > 5) preset = 0;
  return &mod;
}

GV_MODULE_HEADER(meshtas_header, "Meshtastic", "Its packets heard, 250 kHz wide", "MTAS", 1, init);
