/* GrimoireVNA: Sstv, a module (owner, 2027-01-02): a picture out of PORT 1. GPL v3 or later. */
// Martin M1, Scottie S1 and Robot 36: brightness as a tone of 1500 to 2300 Hz, 1200 Hz for the sync, after a header that
// says which mode it is. Every figure from "Proposal for SSTV Mode Specifications" (JL Barber N7CXI, Dayton 2000).
//   HF: the tone over the dial frequency, as an SSB transmitter sends it. FM: the carrier swung by the tone.
//   The picture is a BMP of 24 or 32 bits in GRIMOIRE/, up to 640 wide, stretched to the mode's 320 by 256 (Robot: 240),
// or one of its own, with bars and ramps. It does not fit in the RAM: a line is read while the one sync tone stands still.
// The callsign goes into the lower left corner. Nothing goes out before SEND.
#include "setup.h"

#define F_MIN   1000000u
#define F_MAX   290000000u
#define RATE    13200u                         // steps a second
#define STRIDE  1920                           // bytes of a line at the most
#define W       320

static const gv_api_t *api;
enum { S_NONE, S_G, S_B, S_R, S_Y, S_RY, S_BY };   // what a part of a line scans
typedef struct { uint32_t us; uint16_t hz; uint8_t scan; } part_t;
static const part_t martin[] = { { 4862, 1200, 0 }, { 572, 1500, 0 }, { 146432, 0, S_G }, { 572, 1500, 0 }, { 146432, 0, S_B }, { 572, 1500, 0 }, { 146432, 0, S_R }, { 572, 1500, 0 } };
static const part_t scottie[] = { { 1500, 1500, 0 }, { 138240, 0, S_G }, { 1500, 1500, 0 }, { 138240, 0, S_B }, { 9000, 1200, 0 }, { 1500, 1500, 0 }, { 138240, 0, S_R } };
static const part_t robot[] = { { 9000, 1200, 0 }, { 3000, 1500, 0 }, { 88000, 0, S_Y }, { 4500, 1500, 0 }, { 1500, 1900, 0 }, { 44000, 0, S_RY },
                                { 9000, 1200, 0 }, { 3000, 1500, 0 }, { 88000, 0, S_Y }, { 4500, 2300, 0 }, { 1500, 1900, 0 }, { 44000, 0, S_BY } };
enum { M_MARTIN, M_SCOTTIE, M_ROBOT, M_N };
static const struct { const char *name; const part_t *parts; uint8_t n, lines, vis; uint16_t rows, secs; } modes[M_N] = {   // lines: in a turn of the parts
  { "Martin M1", martin, 8, 1, 44, 256, 115 }, { "Scottie S1", scottie, 7, 1, 60, 256, 111 }, { "Robot 36", robot, 12, 2, 8, 240, 37 } };

enum { R_MODE, R_AS, R_FREQ, R_DRIVE, R_PIC, R_CALL, R_N };
static uint8_t mode, fm, drive, sending, own;   // own: the module's own picture goes out
static uint32_t freq[2], began, sent, late;    // HF, FM
static char name[9], file[13], edit[12];
static const char *wrong;
static uint8_t line[2][STRIDE]; static int16_t has[2];   // two of the picture's lines, and which
static uint32_t data_at, stride; static int pic_w, pic_h, bytes; static uint8_t upside;
static char rv[R_N][24], note[150];
static const kept_t kept[] = { KEEP(mode), KEEP(fm), KEEP(drive), KEEP(freq), KEEP(name) };
#define KEPT_AS "SSTV.SET", 1, kept, sizeof kept / sizeof kept[0]

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

//------------------------------------------------------------------------------
// The picture
//------------------------------------------------------------------------------
static uint32_t le(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | p[n]; return v; }
static const char *look_at(void) {             // what is wrong with the file, or 0; own: there is none of that name
  uint8_t h[54];
  own = 1;
  if (!name[0]) return 0;
  cat(cat(file, name), ".BMP");
  if (api->file_read(file, 0, h, sizeof h) != sizeof h) return "No such BMP in the GRIMOIRE folder.";
  const int32_t rows = (int32_t)le(h + 22, 4);
  const uint32_t w = le(h + 18, 4), hi = (uint32_t)(rows < 0 ? -rows : rows);
  data_at = le(h + 10, 4); bytes = (int)le(h + 28, 2) / 8;
  stride = (w * (uint32_t)bytes + 3) & ~3u;
  if (h[0] != 'B' || h[1] != 'M' || (bytes != 3 && bytes != 4) || (le(h + 30, 4) != 0 && le(h + 30, 4) != 3) || !w || w > 640 || !hi || hi > 4096 || stride > STRIDE)
    return "A BMP of 24 bits, up to 640 wide, or of 32, up to 480.";
  pic_w = (int)w; pic_h = (int)hi; upside = rows > 0; own = 0;
  return 0;
}
static void load(int y) {                      // the mode's line y, into its half
  if (y >= modes[mode].rows || has[y & 1] == y) return;
  has[y & 1] = (int16_t)y;
  if (own) return;
  int r = y * pic_h / modes[mode].rows;
  if (upside) r = pic_h - 1 - r;
  api->file_read(file, data_at + (uint32_t)r * stride, line[y & 1], (uint32_t)(pic_w * bytes));
}
// A to Z, 0 to 9, / and -, five columns each, the top the lowest bit
static const uint8_t font[38][5] = {
  { 0x7E,0x11,0x11,0x11,0x7E }, { 0x7F,0x49,0x49,0x49,0x36 }, { 0x3E,0x41,0x41,0x41,0x22 }, { 0x7F,0x41,0x41,0x22,0x1C }, { 0x7F,0x49,0x49,0x49,0x41 }, { 0x7F,0x09,0x09,0x09,0x01 },
  { 0x3E,0x41,0x49,0x49,0x7A }, { 0x7F,0x08,0x08,0x08,0x7F }, { 0x00,0x41,0x7F,0x41,0x00 }, { 0x20,0x40,0x41,0x3F,0x01 }, { 0x7F,0x08,0x14,0x22,0x41 }, { 0x7F,0x40,0x40,0x40,0x40 },
  { 0x7F,0x02,0x0C,0x02,0x7F }, { 0x7F,0x04,0x08,0x10,0x7F }, { 0x3E,0x41,0x41,0x41,0x3E }, { 0x7F,0x09,0x09,0x09,0x06 }, { 0x3E,0x41,0x51,0x21,0x5E }, { 0x7F,0x09,0x19,0x29,0x46 },
  { 0x46,0x49,0x49,0x49,0x31 }, { 0x01,0x01,0x7F,0x01,0x01 }, { 0x3F,0x40,0x40,0x40,0x3F }, { 0x1F,0x20,0x40,0x20,0x1F }, { 0x3F,0x40,0x38,0x40,0x3F }, { 0x63,0x14,0x08,0x14,0x63 },
  { 0x07,0x08,0x70,0x08,0x07 }, { 0x61,0x51,0x49,0x45,0x43 }, { 0x3E,0x51,0x49,0x45,0x3E }, { 0x00,0x42,0x7F,0x40,0x00 }, { 0x42,0x61,0x51,0x49,0x46 }, { 0x21,0x41,0x45,0x4B,0x31 },
  { 0x18,0x14,0x12,0x7F,0x10 }, { 0x27,0x45,0x45,0x45,0x39 }, { 0x3C,0x4A,0x49,0x49,0x30 }, { 0x01,0x71,0x09,0x05,0x03 }, { 0x36,0x49,0x49,0x49,0x36 }, { 0x06,0x49,0x49,0x29,0x1E },
  { 0x20,0x10,0x08,0x04,0x02 }, { 0x08,0x08,0x08,0x08,0x08 } };
#define BIG 3                                  // times as large
#define BOX 27                                 // high
static char call[12]; static int call_w;
// Red, green and blue of a point
static void point(int x, int y, int *c) {
  const int down = y - (modes[mode].rows - BOX);
  if (down >= 0 && x < call_w) {
    int cx = x / BIG - 1, cy = down / BIG - 1, on = 0;
    if (cx >= 0 && cx % 6 < 5 && cy >= 0 && cy < 7 && cx / 6 < (int)sizeof call && call[cx / 6]) {
      char k = call[cx / 6];
      on = font[k >= 'A' ? k - 'A' : k >= '0' ? k - '0' + 26 : k == '/' ? 36 : 37][cx % 6] >> cy & 1;
    }
    c[0] = c[1] = c[2] = on ? 255 : 0;
  } else if (own) {
    if (y < 128) { int k = 7 - x / 40; c[0] = k & 2 ? 255 : 0; c[1] = k & 4 ? 255 : 0; c[2] = k & 1 ? 255 : 0; }   // bars, the brightest first
    else if (y < 180) c[0] = c[1] = c[2] = x * 255 / (W - 1);
    else { c[0] = x * 255 / (W - 1); c[1] = 255 - c[0]; c[2] = (y - 180) * 3; }
  } else {
    const uint8_t *p = line[y & 1] + x * pic_w / W * bytes;
    c[0] = p[2]; c[1] = p[1]; c[2] = p[0];
  }
}
static int scanned(int what, int x, int y) {   // 0 .. 255
  int c[3], d[3], v;
  point(x, y, c);
  if (what == S_G) return c[1];
  if (what == S_B) return c[2];
  if (what == S_R) return c[0];
  if (what == S_Y) v = 16 * 256000 + 65738 * c[0] + 129057 * c[1] + 25064 * c[2];   // (the paper's 0.003906 is 1 / 256)
  else {                                       // the colour: the mean of two lines
    point(x, y ^ 1, d);
    for (int i = 0; i < 3; i++) c[i] = (c[i] + d[i]) / 2;
    v = 128 * 256000 + (what == S_RY ? 112439 * c[0] - 94154 * c[1] - 18285 * c[2] : -37945 * c[0] - 74494 * c[1] + 112439 * c[2]);
  }
  v = (v + 128000) / 256000;
  return v < 0 ? 0 : v > 255 ? 255 : v;
}

//------------------------------------------------------------------------------
// The signal
//------------------------------------------------------------------------------
static int32_t base; static uint32_t from, was_n, phase;
static uint32_t part_at, part_us; static int part, turn_, last_x; static uint32_t tone_mhz; static int16_t due, due2;   // lines to read, once the sync is out; -1: none. The part under way: from when, how long
#define HEAD 13                                // parts of the header, before the picture's
static uint32_t head(int i, uint32_t *us) {    // its tone
  *us = i == 1 ? 10000 : i < 3 ? 300000 : 30000;
  if (i == 0 || i == 2) return 1900;
  if (i == 1 || i == 3 || i == 12) return 1200;
  int vis = modes[mode].vis;
  return (i == 11 ? __builtin_popcount((unsigned)vis) & 1 : vis >> (i - 4) & 1) ? 1100 : 1300;
}
// The part that begins where the last one ended; 0: that was all. What is to be read goes to the step after the sync's
// first, so that the sync begins on time
static int enter_part(uint32_t t) {
  part_at += part_us; part++; last_x = -1;
  if (part < HEAD) { tone_mhz = 1000 * head(part, &part_us); return 1; }
  int k = part - HEAD;
  if (mode == M_SCOTTIE) { if (!k) { part_us = 9000; tone_mhz = 1200000; due = 0; return 1; } k--; }   // one sync before all
  const int n = modes[mode].n, in = k % n;
  turn_ = k / n * modes[mode].lines;
  if (turn_ >= modes[mode].rows) return 0;
  const part_t *p = &modes[mode].parts[in];
  part_us = p->us; tone_mhz = 1000u * p->hz;
  if (p->hz == 1200 && t < part_at + part_us) {
    if (mode == M_SCOTTIE) due = (int16_t)(turn_ + 1);   // the red of this one is still to come
    else if (!in) { due = (int16_t)turn_; if (mode == M_ROBOT) due2 = (int16_t)(turn_ + 1); }
  }
  return 1;
}
static float sine(uint32_t p) {                // of a turn of 2^32, within 0.1 %
  float x = (float)(int32_t)p * (1.0f / 2147483648.0f), y = 4 * x * (1 - (x < 0 ? -x : x));
  return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}
static int32_t next(uint32_t n) {
  const uint32_t t = (n + from) * 2500u / 33u;   // us: 13,200 a second
  if (due >= 0) { load(due); due = due2; due2 = -1; }
  while (t - part_at >= part_us) if (!enter_part(t)) return GV_TX_END;
  int k = part - HEAD - (mode == M_SCOTTIE);
  if (k >= 0) {
    const int in = k % modes[mode].n, what = modes[mode].parts[in].scan;
    if (what) {
      int x = (int)((t - part_at) * W / part_us);
      if (x != last_x) {
        last_x = x;
        int y = turn_ + (mode == M_ROBOT && in >= 6);
        if (has[y & 1] != y) load(y);          // (after a key: in the middle of a line)
        tone_mhz = 1500000 + (uint32_t)scanned(what, x, y) * 800000u / 255;
      }
    }
  }
  if (!fm) return base + (int32_t)tone_mhz;
  phase += (n - was_n) * (uint32_t)(((uint64_t)tone_mhz << 32) / (RATE * 1000u));
  was_n = n;
  return base + (int32_t)(3000000 * sine(phase));
}

static void quiet(void) { api->tx(freq[fm], -1); }
static void stop(void) { sending = 0; api->set_tick(0); quiet(); }
static void start(void) {
  const char *c = api->station(0, 0);
  call_w = 0;
  wrong = look_at();
  if (!wrong && !*c) wrong = "Your callsign first: it goes into the picture.";
  if (wrong) { stop(); return; }
  int n = 0;
  while (c[n]) { call[n] = c[n]; n++; }
  call[n] = 0; call_w = (6 * n + 1) * BIG;
  sending = 1; began = 0; late = 0;
  api->set_tick(20);
}
static void tick(void) {
  if (!sending) { stop(); return; }
  uint32_t l = 0;
  const uint32_t now = api->ms();
  if (!began) began = now ? now : 1;
  from = (now - began) * 66 / 5;               // after a key it goes on where the time is
  part = -1; part_at = part_us = 0; was_n = phase = 0; has[0] = has[1] = due = due2 = -1;
  base = -(int32_t)((int64_t)freq[fm] * api->clock_ppb(0) / 1000000);
  if (!own && api->file_open(file, 2) < 0) { wrong = "The card: no picture."; stop(); return; }
  api->tx(freq[fm], drive);
  int whole = api->tx_stream(next, RATE, &l);
  if (!own) api->file_close();
  quiet();
  late += l;
  if (!whole) return;
  sent++; sending = 0; api->set_tick(0);
}

//------------------------------------------------------------------------------
// The view
//------------------------------------------------------------------------------
static void build(gv_view_t *v) {
  static const char *const names[R_N] = { "Mode", "Sent as", "Frequency", "Drive", "Picture", "Callsign" };
  const char *c = api->station(0, 0);
  const uint32_t f = freq[fm];
  v->title = "SSTV"; v->kind = GV_VIEW_LIST; v->note = note;
  v->action = sending ? "STOP" : "SEND";
  cat(rv[R_MODE], modes[mode].name); cat(rv[R_AS], fm ? "FM, +-3 kHz" : "dial + tone (USB)");
  char *p = api->fmt_uint(rv[R_FREQ], f / 1000000); *p++ = '.';
  for (uint32_t d = 100000, r = f % 1000000; d >= 100; d /= 10) *p++ = (char)('0' + r / d % 10);
  cat(p, " MHz");
  cat(api->fmt_uint(rv[R_DRIVE], 2 * (drive + 1u)), " mA");
  if (name[0]) cat(cat(rv[R_PIC], name), ".BMP"); else cat(rv[R_PIC], "test picture");
  cat(rv[R_CALL], *c ? c : "type it");
  for (int r = 0; r < R_N; r++) v->rows[r] = (gv_row_t){ names[r], rv[r], r == R_FREQ && sending, (uint8_t)(r == R_CALL && !*c), 0 };
  v->n_rows = R_N;
  if (wrong) { cat(note, wrong); return; }
  p = note; *p = 0;
  if (sending) p = cat(api->fmt_uint(cat(p, "Sending, "), modes[mode].secs), " s. The screen stands still meanwhile.");
  else if (sent) {
    p = cat(api->fmt_uint(cat(p, "Sent "), sent), sent == 1 ? " time." : " times.");
    // The reading takes some 30 a line (2.3 ms, measured on the unit), in the sync, where they are not missed
    if (late > 60u * modes[mode].rows) cat(api->fmt_uint(cat(p, " Steps skipped: "), late), ".");
  }
  else cat(p, "The picture: a BMP in GRIMOIRE, no name for the test picture. On an antenna: a low-pass filter, and a licence.");
}
static void set_freq(uint32_t f) { freq[fm] = f; quiet(); }
static void set_call(void) { api->station(0, edit); }
static void set_name(void) { int i = 0; for (; i < 8 && edit[i] && edit[i] != '.'; i++) name[i] = edit[i]; name[i] = 0; }
static void take(const char *s) { int i = 0; for (; s[i] && i < (int)sizeof edit - 1; i++) edit[i] = s[i]; edit[i] = 0; }
static void pick(int i) {
  if (i < 0 || i >= R_N) return;
  if (sending) stop();
  wrong = 0;
  switch (i) {
    case R_MODE:  mode = (uint8_t)((mode + 1) % M_N); break;
    case R_AS:    fm = !fm; quiet(); break;
    case R_FREQ:  api->keypad(fm ? "Frequency" : "Dial frequency", freq[fm], F_MIN, F_MAX, "MHz", set_freq); break;
    case R_DRIVE: drive = (drive + 1) & 3; break;
    case R_PIC:   take(name); api->text("Name of the BMP", edit, 9, set_name); break;
    case R_CALL:  take(api->station(0, 0)); api->text("Your callsign", edit, 10, set_call); break;
  }
}
static void action(void) { if (sending) stop(); else { setup_save(api, KEPT_AS); start(); } }
static void leave(void) { api->tx(0, 0); setup_save(api, KEPT_AS); }
static const gv_mod_t mod = { build, action, pick, tick, leave, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, rx_stream)) return 0;     // an older firmware
  api = a; mode = fm = drive = sending = 0; wrong = 0; sent = late = 0; name[0] = 0;
  freq[0] = 14230000; freq[1] = 144500000;
  setup_load(api, KEPT_AS);
  api->set_tick(20);                           // silent from the start
  return &mod;
}

GV_MODULE_HEADER(sstv_header, "SSTV", "A picture out of PORT 1", "SSTV", 1, init);
