/* GrimoireVNA: Mesh, a module (owner, 2027-01-02): MeshCore packets heard on PORT 2. To receive only. GPL v3 or later. */
// 869.618 MHz, 62.5 kHz, spreading factor 8, as MeshCore's firmware has it for Europe; the LO's 3rd harmonic listens.
// The radio part is lora_rx.h. What a packet is, which way it goes and through how many others, and what a node says of
// itself (name, kind, place) is open; messages are encrypted and stay so (MeshCore's docs: packet_format.md,
// payloads.md, 2027-01-02). Everything heard goes into GRIMOIRE/MESH.TXT, the bytes too.
#include "setup.h"
#include "lora_rx.h"

#define IF_HZ   48000u
#define F_MIN   863000000u
#define F_MAX   870000000u
#define HEARD   9

static const gv_api_t *api;
static uint32_t freq;
static const kept_t kept[] = { KEEP(freq) };
#define KEPT_AS "MESH.SET", 1, kept, 1
static struct { uint8_t type, route, hops, from, to, flags; int8_t dbm, ppm; char name[21]; uint8_t h, m, timed; int32_t lat, lon; } heard[HEARD];   // the newest first
static uint8_t hearing, n_heard, detail, logged; static uint32_t n_all; static float away;
static char rv[10][26], lab[HEARD][24], note[150], title[28];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static int len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static const char *const types[16] = { "request", "response", "message", "receipt", "advert", "group message", "group data", "first request", "path", "trace", "part", "control", "?", "?", "?", "custom" };
static const char *const kinds[5] = { "node", "chat node", "repeater", "room server", "sensor" };
static char *two(char *p, uint32_t v) { *p++ = (char)('0' + v / 10 % 10); *p++ = (char)('0' + v % 10); *p = 0; return p; }
static char *hex(char *p, uint8_t v) { for (int i = 4; i >= 0; i -= 4) { const int d = v >> i & 15; *p++ = (char)(d < 10 ? '0' + d : 'A' + d - 10); } *p = 0; return p; }
static char *minus(char *p, int32_t v) { if (v < 0) { p = cat(p, "\xE2\x88\x92"); v = -v; } return api->fmt_uint(p, (uint32_t)v); }
static char *degrees(char *p, int32_t v, const char *signs) { const uint32_t a = (uint32_t)(v < 0 ? -v : v) + 50; p = api->fmt_uint(p, a / 1000000); *p++ = '.'; for (uint32_t d = 100000, r = a % 1000000; d >= 100; d /= 10) *p++ = (char)('0' + r / d % 10); *p++ = v < 0 ? signs[1] : signs[0]; *p = 0; return p; }
static int32_t le32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }

static void put_file(const char *s) { api->file_write(s, (uint32_t)len(s)); }
static void take(void) {
  const uint8_t *d = lora_p.data; const int n = lora_p.len;
  gv_time_t t; char s[40], *p;
  // header: 2 bits the route, 4 the type, 2 the version; 4 bytes more for a transport route; the path's length and the path
  int at = 1;
  if ((d[0] & 3) == 0 || (d[0] & 3) == 3) at += 4;
  const int hops = at < n ? d[at] & 63 : 0, size = at < n ? (d[at] >> 6) + 1 : 1;
  at += 1 + hops * size;
  n_all++;
  if (n_heard < HEARD) n_heard++;
  for (int i = n_heard - 1; i > 0; i--) heard[i] = heard[i - 1];
  if (detail) detail = (uint8_t)(detail < HEARD ? detail + 1 : 0);
  __typeof__(heard[0]) *h = &heard[0];
  *h = (__typeof__(heard[0])){ .type = d[0] >> 2 & 15, .route = d[0] & 3, .hops = (uint8_t)hops, .ppm = (int8_t)lora_p.off };
  const int32_t db = (int32_t)(fm_dbm_of(lora_p.power, away, 1) - 0.5f);
  h->dbm = (int8_t)(db < -127 ? -127 : db);
  if (at <= n && !(d[0] >> 6)) {
    const uint8_t *q = d + at; const int left = n - at;
    if (h->type == 4 && left >= 101) {         // key 32, time 4, signature 64, then what it says of itself
      int k = 101;
      h->flags = q[100]; h->from = q[0];
      if (h->flags & 0x10 && left >= k + 8) { h->lat = le32(q + k); h->lon = le32(q + k + 4); k += 8; } else h->flags &= (uint8_t)~0x10;
      if (h->flags & 0x20) k += 2;
      if (h->flags & 0x40) k += 2;
      int j = 0;
      if (h->flags & 0x80) for (; k < left && j < (int)sizeof h->name - 1; k++) { const uint8_t c = q[k]; if (c >= ' ' && c <= '~') h->name[j++] = (char)c; else if (c >= 0xC0) h->name[j++] = '*'; }   // (a little picture: a star)
      h->name[j] = 0;
    } else if ((h->type <= 2 || h->type == 7 || h->type == 8) && left >= 2) { h->to = q[0]; h->from = q[1]; }
  }
  h->timed = (uint8_t)api->now(&t); h->h = t.hour; h->m = t.minute;
  logged = api->file_open("MESH.TXT", 1) >= 0;
  if (!logged) { lora_full = 0; return; }
  if (h->timed) { p = api->fmt_uint(s, t.year); *p++ = '-'; p = two(p, t.month); *p++ = '-'; p = two(p, t.day); *p++ = ' '; p = two(p, t.hour); *p++ = ':'; p = two(p, t.minute); *p++ = ':'; p = two(p, t.second); *p++ = ' '; *p = 0; put_file(s); }
  put_file(types[h->type]); p = api->fmt_uint(cat(s, ", hops "), (uint32_t)hops); cat(api->fmt_uint(cat(p, ", -"), (uint32_t)-h->dbm), " dBm"); put_file(s);
  if (h->name[0]) { put_file(", "); put_file(h->name); }
  if (h->flags & 0x10) { degrees(cat(degrees(cat(s, ", "), h->lat, "NS"), " "), h->lon, "EW"); put_file(s); }
  put_file(": ");
  for (int i = 0; i < n; i += 16) { p = s; for (int k = i; k < n && k < i + 16; k++) p = hex(p, d[k]); put_file(s); }
  put_file("\r\n");
  api->file_close();
  lora_full = 0;
}

static void deaf(void) { if (hearing) { api->rx_stream(0, 0, 0); api->rx(0, 0, 0, 0); } hearing = 0; }
static void listen(void) {
  uint32_t uhz;
  const uint32_t l = api->rx((freq - IF_HZ) / 3, 2, RX_GAIN, &uhz);
  away = (float)(int32_t)(freq - l * 3) - (float)(uhz * 3) * 1e-6f - (float)freq * ((float)api->clock_ppb(0) * 1e-9f);
  lora_start((float)freq);
  n_heard = detail = 0; n_all = 0;
  hearing = l && api->rx_stream(96000, away, lora_block);
  api->set_tick(50);
}
static void tick(void) { if (!hearing) api->set_tick(0); else if (lora_full) take(); }

static char *mhz(char *p, uint32_t f) { p = api->fmt_uint(p, f / 1000000); *p++ = '.'; for (uint32_t d = 100000, r = f % 1000000; d >= 1000; d /= 10) *p++ = (char)('0' + r / d % 10); return cat(p, " MHz"); }
static void build(gv_view_t *v) {
  char *p;
  v->kind = GV_VIEW_LIST; v->note = note;
  if (!hearing) {
    v->title = "Mesh"; v->action = "LISTEN";
    mhz(rv[0], freq); v->rows[0] = (gv_row_t){ "Frequency", rv[0], 1, 0, 0 }; v->n_rows = 1;
    cat(note, "MeshCore in Europe: 869.618 MHz, 62.5 kHz, SF 8. Who is there and what goes by; messages are encrypted and stay so.");
    return;
  }
  mhz(cat(title, "Mesh, "), freq); v->title = title;
  if (detail) {
    const __typeof__(heard[0]) *h = &heard[detail - 1];
    int n = 0;
    v->action = "LIST";
    cat(rv[0], types[h->type]); if (h->timed) two(cat(two(rv[1], h->h), ":"), h->m); else cat(rv[1], "no clock");
    cat(api->fmt_uint(rv[2], h->hops), h->route & 1 && h->route != 3 ? ", flooded" : h->route ? ", on its path" : ", flooded");
    cat(minus(rv[3], h->dbm), " dBm"); cat(minus(rv[4], h->ppm), " ppm");
    v->rows[n++] = (gv_row_t){ "Packet", rv[0], 1, 0, 0 }; v->rows[n++] = (gv_row_t){ "Heard at", rv[1], 0, 0, 0 };
    v->rows[n++] = (gv_row_t){ "Hops", rv[2], 0, 0, 0 }; v->rows[n++] = (gv_row_t){ "Level, about", rv[3], 0, 0, 0 }; v->rows[n++] = (gv_row_t){ "Its crystal", rv[4], 0, 0, 0 };
    if (h->type == 4) {
      const int k = h->flags & 15;
      cat(rv[5], h->name[0] ? h->name : "--"); cat(rv[6], kinds[k < 5 ? k : 0]);
      v->rows[n++] = (gv_row_t){ "Name", rv[5], 1, 0, 0 }; v->rows[n++] = (gv_row_t){ "Kind", rv[6], 0, 0, 0 };
      if (h->flags & 0x10) { degrees(rv[7], h->lat, "NS"); degrees(rv[8], h->lon, "EW"); v->rows[n++] = (gv_row_t){ "Latitude", rv[7], 0, 0, 0 }; v->rows[n++] = (gv_row_t){ "Longitude", rv[8], 0, 0, 0 }; }
    } else if (h->type <= 2 || h->type == 8 || h->type == 7) { p = hex(rv[5], h->from); hex(cat(p, " to "), h->to); v->rows[n++] = (gv_row_t){ "From", rv[5], 0, 0, 0 }; }
    v->n_rows = (uint8_t)n; note[0] = 0;
    return;
  }
  v->action = "STOP";
  for (int i = 0; i < n_heard; i++) {
    cat(lab[i], heard[i].name[0] ? heard[i].name : types[heard[i].type]);
    p = cat(minus(rv[i], heard[i].dbm), " dBm, "); cat(api->fmt_uint(p, heard[i].hops), heard[i].hops == 1 ? " hop" : " hops");
    v->rows[i] = (gv_row_t){ lab[i], rv[i], i == 0, 0, 0 };
  }
  v->n_rows = n_heard;
  p = cat(note, n_all ? "" : "Listening. ");
  if (n_all) { p = cat(api->fmt_uint(p, n_all), " heard"); p = cat(p, logged ? ", kept in MESH.TXT. " : ". No card: not kept. "); }
  if (lora_bad) p = cat(api->fmt_uint(p, lora_bad), " damaged. ");
}
static void set_freq(uint32_t f) { freq = f; }
static void pick(int i) {
  if (!hearing) { api->keypad("Frequency", freq, F_MIN, F_MAX, "MHz", set_freq); return; }
  if (detail) detail = 0; else if (i >= 0 && i < n_heard) detail = (uint8_t)(i + 1);
}
static void action(void) { if (detail) detail = 0; else if (hearing) deaf(); else { setup_save(api, KEPT_AS); listen(); } }
static void leave(void) { deaf(); setup_save(api, KEPT_AS); }
static const gv_mod_t mod = { build, action, pick, tick, leave, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, rx_stream)) return 0;     // an older firmware
  api = a; hearing = detail = n_heard = logged = 0; n_all = 0; freq = 869618000;
  setup_load(api, KEPT_AS);
  return &mod;
}

GV_MODULE_HEADER(mesh_header, "Mesh", "MeshCore packets heard", "MESH", 1, init);
