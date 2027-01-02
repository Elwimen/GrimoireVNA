/* GrimoireVNA: Pictures, a module (owner, 2027-01-02): SSTV and weather fax heard on PORT 2. GPL v3 or later. */
// SSTV, over a dial frequency (USB) or as FM: Martin M1, Scottie S1, Robot 36, known by the header before each picture
// (N7CXI's paper, as modules/sstv.c). Fax: 120 lines a minute, IOC 576 (WMO-No. 386): 1500 Hz black, 2300 white, from the
// start tone on, or from START; the white of the phasing lines says where a line begins.
//   The stream's thread makes the tone's frequency out of what is heard, 12,000 values a second, into a buffer of a
// quarter of a second; tick() takes them from there, puts each on its point of the line, shows the line and writes it into
// a BMP on the card, PIC00001.BMP and on. Each line's sync puts the time right, so the sender's clock may be off.
#define FM_MOST 24
#include "setup.h"
#include "fm_rx.h"

#define VRATE   12000
#define IF_HZ   15250u
#define F_MIN   100000u
#define F_MAX   869900000u
#define F_H1    289800000u
#define W       320
#define FAX_W   904                            // points of a fax line kept: half of IOC 576's 1810, and every second line
#define FAX_ROWS 1200

static const gv_api_t *api;
enum { K_SSTV, K_SSTV_FM, K_FAX, K_N };
static const char *const kinds[K_N] = { "SSTV, dial + tone", "SSTV, FM", "weather fax" };
static uint8_t kind; static uint32_t freq[K_N], count;
static const kept_t kept[] = { KEEP(kind), KEEP(freq), KEEP(count) };
#define KEPT_AS "PICS.SET", 1, kept, sizeof kept / sizeof kept[0]
static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

//------------------------------------------------------------------------------
// In the stream's thread: the tone's frequency, 5 Hz a step from 1100
//------------------------------------------------------------------------------
#define RING 2688
static uint8_t ring[RING]; static volatile uint32_t put_; static uint32_t got_;
#define TONE(v) (1100 + 5 * (v))
static void value(float hz) { const int v = (int)((hz - 1100) * 0.2f + 0.5f); ring[put_ % RING] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); put_++; }
#define AT 31                                  // taps that take the tone out of an FM receiver's sound: 1900 Hz and 1 kHz either way
static float a_h[AT / 2 + 1][2], a_x[AT - 1 + 24], a_was[2];
static void block(float *iq, int n) {
  fm_block(iq, n);
  if (kind != K_SSTV_FM) { for (int i = 0; i < n; i++) value(fm_out[i] + 1900); return; }
  for (int i = 0; i < n; i++) a_x[AT - 1 + i] = fm_out[i];
  for (int i = 0; i < n; i += 2) {
    const float *m = a_x + i + AT / 2;
    float re = a_h[0][0] * m[0], im = 0;
    for (int k = 1; k <= AT / 2; k++) { re += a_h[k][0] * (m[-k] + m[k]); im += a_h[k][1] * (m[-k] - m[k]); }
    value(vna_atan2f(im * a_was[0] - re * a_was[1], re * a_was[0] + im * a_was[1]) * (VRATE / 6.2831853f));
    a_was[0] = re; a_was[1] = im;
  }
  for (int i = 0; i < AT - 1; i++) a_x[i] = a_x[n + i];
}

//------------------------------------------------------------------------------
// The file and the screen
//------------------------------------------------------------------------------
static char name[13]; static uint8_t logged, hearing, busy; static uint16_t rows, rows_all; static uint32_t lost, n_done;
// What is never wanted at the same time shares its room: a row for the screen is sent before the one for the file is made,
// that one in halves; a fax's line is where SSTV has its points
static union { uint8_t b[2 * W]; uint16_t px[W]; } o_;
#define out o_.b
static union { uint8_t pts[4][W]; uint8_t fax[FAX_W]; } p_;
#define pts p_.pts
static void le(uint8_t *p, uint32_t v, int n) { while (n--) { *p++ = (uint8_t)v; v >>= 8; } }
static void new_file(int w, int h, int grey) {
  char *p = cat(name, "PIC");
  count = count % 99999 + 1;
  for (uint32_t d = 10000; d; d /= 10) *p++ = (char)('0' + count / d % 10);
  cat(p, ".BMP");
  const uint32_t at = 54 + (grey ? 1024u : 0);
  for (int i = 0; i < 54; i++) out[i] = 0;
  out[0] = 'B'; out[1] = 'M'; le(out + 2, at + (uint32_t)(w * h * (grey ? 1 : 3)), 4); le(out + 10, at, 4); out[14] = 40;
  le(out + 18, (uint32_t)w, 4); le(out + 22, (uint32_t)-h, 4); out[26] = 1; out[28] = grey ? 8 : 24; le(out + 34, (uint32_t)(w * h * (grey ? 1 : 3)), 4);   // from the top down
  rows = 0; rows_all = (uint16_t)h;
  logged = api->file_open(name, 0) >= 0;
  if (!logged) return;
  logged = api->file_write(out, 54) == 54;
  if (grey) for (int i = 0; i < 256; i += 8) { for (int k = 0; k < 8; k++) { uint8_t *q = out + 4 * k; q[0] = q[1] = q[2] = (uint8_t)(i + k); q[3] = 0; } api->file_write(out, 32); }
  api->file_close();
}
static int open_row(void) { if (logged) logged = api->file_open(name, 1) >= 0; rows++; return logged; }
// What is missing below is filled, so that the file is a whole picture
static void finish(void) {
  if (busy) {
    if (rows < rows_all && open_row()) {
      for (int i = 0; i < (int)sizeof out; i++) out[i] = 0;
      for (rows--; rows < rows_all; rows++) for (int k = 0; k < 2; k++) api->file_write(out, busy == 2 ? FAX_W / 2 : 3 * W / 2);
      api->file_close();
    }
    n_done++; setup_save(api, KEPT_AS);
  }
  busy = 0;
}

//------------------------------------------------------------------------------
// SSTV
//------------------------------------------------------------------------------
enum { S_NONE, S_G, S_B, S_R, S_Y, S_C };      // what a part of a line scans; S_C: one of the two colours
typedef struct { float ms; uint8_t scan, sync; } part_t;
static const part_t martin[] = { { 4.862f, 0, 1 }, { 0.572f, 0, 0 }, { 146.432f, S_G, 0 }, { 0.572f, 0, 0 }, { 146.432f, S_B, 0 }, { 0.572f, 0, 0 }, { 146.432f, S_R, 0 }, { 0.572f, 0, 0 } };
static const part_t scottie[] = { { 1.5f, 0, 0 }, { 138.24f, S_G, 0 }, { 1.5f, 0, 0 }, { 138.24f, S_B, 0 }, { 9, 0, 1 }, { 1.5f, 0, 0 }, { 138.24f, S_R, 0 } };
static const part_t robot[] = { { 9, 0, 1 }, { 3, 0, 0 }, { 88, S_Y, 0 }, { 6, 0, 0 }, { 44, S_C, 0 } };
static const struct { const char *name; const part_t *parts; uint8_t n, vis; uint16_t rows; } modes[] = { { "Martin M1", martin, 8, 44, 256 }, { "Scottie S1", scottie, 7, 60, 256 }, { "Robot 36", robot, 5, 8, 240 } };
static uint8_t mode; static int16_t part, line;
static float part_at, part_len, stretch;       // where the part began, in values of the stream since `zero`, how long; the sender's clock against ours
static uint32_t zero;
static uint16_t sum_; static uint8_t n_sum; static int16_t x_was;   // three colours, or the brightness of two lines and the two colours
static float sync_sum; static uint16_t sync_n; static int16_t off_;   // off_: how far the sender's tones are off, in Hz
static uint8_t *row_of(int scan) { return scan == S_C ? pts[2 + (line & 1)] : scan == S_Y ? pts[line & 1] : pts[scan - S_G]; }

static int clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
// Red, green and blue of a point of line k of the two (Robot), or of the one there is
static void colour(int k, int i, int *c) {
  if (mode < 2) { c[0] = pts[2][i]; c[1] = pts[0][i]; c[2] = pts[1][i]; return; }
  const int y = 298 * (pts[k][i] - 16), ry = pts[2][i] - 128, by = pts[3][i] - 128;   // (the paper's sums, in 256ths)
  c[0] = clip((y + 409 * ry) / 256); c[1] = clip((y - 100 * by - 208 * ry) / 256); c[2] = clip((y + 516 * by) / 256);
}
static void line_done(void) {
  const int two = mode == 2;                   // Robot: two lines have the colours in common
  if (two && !(line & 1)) return;
  for (int k = 0; k <= two; k++) {
    int c[3];
    for (int i = 0; i < W; i++) { colour(k, i, c); o_.px[i] = GV_RGB(c[0], c[1], c[2]); }
    api->picture(line - two + k, o_.px);
    if (!open_row()) continue;
    for (int i = 0; i < W; i++) {
      colour(k, i, c);
      uint8_t *q = out + 3 * (i % (W / 2));
      q[0] = (uint8_t)c[2]; q[1] = (uint8_t)c[1]; q[2] = (uint8_t)c[0];
      if (i % (W / 2) == W / 2 - 1) api->file_write(out, 3 * W / 2);
    }
    api->file_close();
  }
}
static void begin_part(void) { part_len = modes[mode].parts[part].ms * (VRATE / 1000.0f) * stretch; x_was = -1; n_sum = 0; sum_ = 0; }
static void start_picture(int m, uint32_t at) {   // at: the value its first part begins with
  mode = (uint8_t)m; zero = at; part = 0; line = 0; stretch = 1; part_at = m == 1 ? 9 * VRATE / 1000 : 0;   // (Scottie's first sync)
  sync_sum = 0; sync_n = 0; busy = 1;
  new_file(W, modes[m].rows, 0);
  begin_part();
}
static void point(int x) { if (x_was >= 0 && n_sum) { uint8_t *p = row_of(modes[mode].parts[part].scan); const int v = clip((int)(((float)sum_ / n_sum * 5 + 1100 - (float)off_ - 1500) * (255.0f / 800) + 0.5f)); for (int i = x_was; i < x && i < W; i++) p[i] = (uint8_t)v; } sum_ = 0; n_sum = 0; }
static void sstv_value(uint32_t n, uint8_t v) {
  const part_t *p = &modes[mode].parts[part];
  const float t = (float)(int32_t)(n - zero);
  // The sync, from a little before to a little after it: where the middle of what is low lies
  if (p->sync || (part + 1 < modes[mode].n && p[1].sync) || (part > 0 && p[-1].sync) || (!part && mode != 1) || (part == modes[mode].n - 1 && modes[mode].parts[0].sync)) {
    if (TONE(v) < 1350 + off_ && sync_n < 400) { sync_sum += t - part_at; sync_n++; if (!p->sync) sync_sum += part && p[-1].sync ? part_len * 0 + p[-1].ms * (VRATE / 1000.0f) * stretch : -part_len; }
  }
  if (p->scan) {
    const int x = (int)((t - part_at) * W / part_len);
    if (x != x_was) { point(x); x_was = (int16_t)x; }
    sum_ += v; n_sum++;
  }
  if (t + 1 < part_at + part_len) return;
  if (p->scan) point(W);
  part_at += part_len;
  if (part > 0 && p[-1].sync) {                // the part after the sync: now its place is known
    const float want = p[-1].ms * (VRATE / 1000.0f);
    if (sync_n > 0.6f * want && sync_n < 1.5f * want) {
      const float e = sync_sum / sync_n - want / 2, g = line < 8 ? 0.5f : 0.15f;
      if (e < 30 && e > -30) { part_at += e * g; if (line > 2) stretch += e * g * 0.05f / (446 * VRATE / 1000.0f); }
    }
    sync_sum = 0; sync_n = 0;
  }
  if (++part >= modes[mode].n) {
    part = 0; line_done();
    if (++line >= modes[mode].rows) { finish(); return; }
  }
  begin_part();
}

// The header: 1900 Hz for 300 ms, 10 ms of 1200, 300 of 1900, then 1200 for 30 ms and the code's bits, 30 ms each
static uint32_t lead_n, low_at; static uint8_t step, code_, ones_;
static int mean_at(uint32_t at, int n) { uint32_t s = 0; for (int i = 0; i < n; i++) s += ring[(at + (uint32_t)i) % RING]; return (int)TONE((int)(s / (uint32_t)n)); }
#define MS(x) ((x) * VRATE / 1000)
static void look_for(uint32_t n) {             // n: the value just come
  if (n % 12) return;                          // once a millisecond
  const int f = mean_at(n - MS(5), MS(5));
  if (step == 0) {
    if (f > 1750 && f < 2050) { if (++lead_n > 200) { if (lead_n == 250) { const int m = mean_at(n - MS(100), MS(100)); off_ = (int16_t)(m - 1900); } } }
    else {
      if (lead_n > 250 && f < 1900 + off_ - 350) { step = 1; low_at = n - MS(2); }   // half way down: it began some 2 ms ago
      else if (lead_n && f < 1700) lead_n = lead_n > 250 ? lead_n : 0;
      else if (f >= 2050) lead_n = 0;
    }
    return;
  }
  const uint32_t t = (n - low_at) * 1000 / VRATE;
  if (step == 1) {
    if (t == 15 && f > 1400 + off_) { step = 0; return; }   // the break between the leaders
    if (t < 20) return;
    if (f > 1300 + off_) { step = 0; lead_n = 0; return; }
    step = 2; code_ = ones_ = 0;
    return;
  }
  if (t < 30u * step - 5) return;              // the middle 20 ms of a bit
  const int m = mean_at(n - MS(20), MS(20)) - off_;
  if (step < 10) { const int b = m < 1200; if (step < 9) code_ |= (uint8_t)(b << (step - 2)); ones_ ^= (uint8_t)b; step++; return; }
  step = 0; lead_n = 0;
  if (m < 1150 || m > 1250 || ones_) return;
  for (int i = 0; i < 3; i++) if (modes[i].vis == code_) start_picture(i, low_at + MS(300));
}

//------------------------------------------------------------------------------
// Fax
//------------------------------------------------------------------------------
#define FAX_LINE (VRATE / 2)
static uint16_t fax_sum; static uint8_t fax_n; static uint16_t fax_x; static uint32_t fax_zero; static uint8_t fold[100]; static uint8_t white, phased; static uint16_t edges, tone_s, half_line;
static uint32_t sec_at;
static void from_here(uint32_t n) { fax_zero = n; half_line = 0; fax_sum = fax_n = fax_x = 0; for (int i = 0; i < 100; i++) fold[i] = 0; }
static void fax_start(uint32_t n) { finish(); busy = 2; phased = 0; from_here(n); new_file(FAX_W, FAX_ROWS, 1); }
static void fax_value(uint32_t n, uint8_t v) {
  // How often it goes from black to white in a quarter of a second: 300 a second start a picture, 450 end it
  const int now = TONE(v) > 1900 + (white ? -150 : 150);
  if (now && !white) edges++;
  white = (uint8_t)now;
  if (n - sec_at >= VRATE / 4) {
    const int start = edges >= 70 && edges <= 80, stop = edges >= 107 && edges <= 118;
    sec_at = n; edges = 0;
    tone_s = start ? (tone_s & 0xFF) + 1 : stop ? ((tone_s >> 8) + 1) << 8 : 0;
    if ((tone_s & 0xFF) == 8) fax_start(n);
    if (tone_s >> 8 == 8 && busy) { finish(); return; }
    if (start && busy && !phased) from_here(n);   // the tone still goes on: the lines after it
  }
  if (!busy) return;
  uint32_t t = n - fax_zero;
  const uint32_t x = t % FAX_LINE;
  if (!phased) {                               // phasing lines are black but for 25 ms of white, where the lines begin
    if (now && fold[x / (FAX_LINE / 100)] < 255) { if (t / FAX_LINE < 20) { static uint8_t k; if (++k % 8 == 0) fold[x / (FAX_LINE / 100)]++; } }
    if (x == FAX_LINE - 1 && t / FAX_LINE == 19) {
      int all = 0, best = 0, top = 0;
      for (int i = 0; i < 100; i++) { all += fold[i]; int s = 0; for (int k = 0; k < 5; k++) s += fold[(i + k) % 100]; if (s > best) { best = s; top = i; } }
      phased = 1;
      if (best * 2 > all && best > 100) { fax_zero += (uint32_t)(top + 2) * (FAX_LINE / 100) + FAX_LINE / 200; phased = 2; half_line = 0; fax_sum = fax_n = fax_x = 0; return; }   // the middle of the pulse is the line's edge
    }
  }
  if ((int32_t)t < 0) return;
  const uint32_t i = x * FAX_W / FAX_LINE;
  // A point is over when the next begins; 6.6 values make one
  if (x == FAX_LINE - 1) { fax_sum += v; fax_n++; }
  if ((i != fax_x || x == FAX_LINE - 1) && fax_n) {
    const int g = clip((int)(((float)fax_sum / fax_n * 5 - 400) * (255.0f / 800)));
    p_.fax[fax_x] = (uint8_t)(half_line ? (p_.fax[fax_x] + g) / 2 : g);   // two lines make one
    fax_sum = fax_n = 0;
  }
  fax_x = x == FAX_LINE - 1 ? 0 : (uint16_t)i;
  if (x != FAX_LINE - 1) { fax_sum += v; fax_n++; }
  if (x == FAX_LINE - 1 && ++half_line == 2) {
    half_line = 0;
    for (int k = 0; k < W; k++) { const uint8_t *q = p_.fax + k * FAX_W / W; const int m = (q[0] + q[1]) / 2; o_.px[k] = GV_RGB(m, m, m); }
    api->picture(rows % 320, o_.px);
    if (open_row()) { api->file_write(p_.fax, FAX_W); api->file_close(); }
    if (rows >= rows_all) finish();
  }
}

//------------------------------------------------------------------------------
// The module
//------------------------------------------------------------------------------
enum { R_KIND, R_FREQ, R_N };
static char rv[R_N][24], note[150], title[28]; static float away; static uint8_t h3, want_start;
static void deaf(void) { if (hearing) { api->rx_stream(0, 0, 0); api->rx(0, 0, 0, 0); } hearing = 0; }
static void listen(void) {
  const uint32_t f = freq[kind] + (kind == K_SSTV_FM ? 0 : 1900);   // the middle of the tones
  uint32_t uhz, l, st;
  h3 = f > F_H1; st = h3 ? 3 : 1;
  l = api->rx((f - IF_HZ) / st, 2, RX_GAIN, &uhz);
  away = (float)(int32_t)(f - l * st) - (float)(uhz * st) * 1e-6f - (float)f * ((float)api->clock_ppb(0) * 1e-9f);
  fm_start(kind == K_SSTV_FM ? 24000 : VRATE, kind == K_SSTV_FM ? 6000 : 900);
  for (int k = 0; k <= AT / 2; k++) {          // the sound's filter; how strong it makes the tone does not matter
    const uint32_t t = (uint32_t)(1900.0 / 24000 * 4294967296.0) * (uint32_t)k;
    const float w = (0.54f + 0.46f * fm_sine((uint32_t)k * (uint32_t)(4294967296.0 / (AT + 1)) + 0x40000000u)) * (k ? fm_sine((uint32_t)k * (uint32_t)(4294967296.0 / 24)) / (3.14159265f * (float)k) : 2.0f / 24);
    a_h[k][0] = w * fm_sine(t + 0x40000000u); a_h[k][1] = w * fm_sine(t);
  }
  for (unsigned i = 0; i < sizeof a_x / sizeof a_x[0]; i++) a_x[i] = 0;
  a_was[0] = a_was[1] = 0;
  put_ = got_ = 0; lost = 0; step = 0; lead_n = 0; off_ = 0; busy = 0; rows = 0; n_done = 0; name[0] = 0;
  edges = tone_s = 0; white = 0; sec_at = 0; want_start = 0;
  hearing = l && api->rx_stream(kind == K_SSTV_FM ? 24000 : VRATE, away, block);
  api->set_tick(20);
}
static void tick(void) {
  if (!hearing) { api->set_tick(0); return; }
  const uint32_t t0 = api->ms();
  while (got_ != put_ && api->ms() - t0 < 200) {
    if (put_ - got_ > RING - 24) { lost++; got_ = put_ - RING / 2; }   // too far behind: a gap
    const uint32_t n = got_;
    if (n < 2400) { got_++; continue; }        // enough to look back on
    const uint8_t v = ring[n % RING];
    if (kind == K_FAX) { if (want_start) { want_start = 0; fax_start(n); phased = 1; } fax_value(n, v); }
    else { if (busy) sstv_value(n, v); else look_for(n); }
    got_++;
  }
}
static char *mhz(char *p, uint32_t f) {
  p = api->fmt_uint(p, f / 1000000); *p++ = '.';
  for (uint32_t d = 100000, r = f % 1000000; d >= 100; d /= 10) *p++ = (char)('0' + r / d % 10);
  return cat(p, " MHz");
}
static char *minus(char *p, int32_t v) { if (v < 0) { p = cat(p, "\xE2\x88\x92"); v = -v; } return api->fmt_uint(p, (uint32_t)v); }
static void build(gv_view_t *v) {
  v->kind = GV_VIEW_LIST; v->note = note; note[0] = 0;
  if (hearing) {
    mhz(cat(title, kind == K_FAX ? "Fax, " : "SSTV, "), freq[kind]); v->title = title; v->action = "STOP";
    if (kind == K_FAX) v->key2 = busy ? "END" : "START";
    v->pic_h = kind == K_FAX ? 320 : 256;
    char *p = note;
    // No count of lines: to draw this again takes up to 0.17 s, and the card now and then as long; both together are more
    // than the ring holds, and something of the picture was lost (measured on the unit, 2027-01-02)
    if (busy == 1) p = cat(p, modes[mode].name);
    else if (busy) p = cat(p, phased == 2 ? "Receiving, in phase" : "Receiving");
    else { p = cat(p, kind == K_FAX ? "Waiting for the start tone, or START" : "Waiting for a picture"); p = cat(minus(cat(p, ". "), (int32_t)(fm_dbm_of(fm_power, away, h3) - 0.5f)), " dBm"); }
    if (name[0]) p = cat(cat(cat(p, ". "), name), logged ? "" : ": no card, not kept");
    if (lost) p = cat(p, ". Gaps");
    cat(p, ".");
    return;
  }
  v->title = "Pictures"; v->action = "LISTEN";
  cat(rv[R_KIND], kinds[kind]); mhz(rv[R_FREQ], freq[kind]);
  v->rows[0] = (gv_row_t){ "Kind", rv[0], 0, 0, 0 };
  v->rows[1] = (gv_row_t){ kind == K_SSTV_FM ? "Frequency" : "Dial, USB", rv[1], 1, 0, 0 };
  v->n_rows = R_N;
  cat(note, kind == K_FAX ? "120 lines a minute, IOC 576. The dial is 1.9 kHz under the station's frequency. Kept as PIC and a number, a BMP in GRIMOIRE." :
      "Martin M1, Scottie S1, Robot 36, each from its header on. Kept as PIC and a number, a BMP in GRIMOIRE.");
}
static void set_freq(uint32_t f) { freq[kind] = f; }
static void pick(int i) {
  if (hearing) return;
  if (i == R_KIND) kind = (uint8_t)((kind + 1) % K_N);
  else if (i == R_FREQ) api->keypad(kind == K_SSTV_FM ? "Frequency" : "Dial frequency", freq[kind], F_MIN, F_MAX, "MHz", set_freq);
}
static void stop(void) { deaf(); finish(); }
static void action(void) { if (hearing) stop(); else { setup_save(api, KEPT_AS); listen(); } }
static void key2(void) { if (!hearing || kind != K_FAX) return; if (busy) finish(); else want_start = 1; }
static void leave(void) { stop(); setup_save(api, KEPT_AS); }
static const gv_mod_t mod = { build, action, pick, tick, leave, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, picture) || a->view_size < sizeof(gv_view_t)) return 0;   // an older firmware
  api = a; kind = hearing = busy = 0; count = 0;
  freq[K_SSTV] = 14230000; freq[K_SSTV_FM] = 144500000; freq[K_FAX] = 7878100;
  setup_load(api, KEPT_AS);
  return &mod;
}

GV_MODULE_HEADER(picrx_header, "Pictures", "SSTV and weather fax heard", "PICS", 1, init);
