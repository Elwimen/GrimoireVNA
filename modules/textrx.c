/* GrimoireVNA: Text, a module (owner, 2027-01-02): Morse, RTTY and Navtex heard on PORT 2, as text. GPL v3 or later. */
// On the firmware's stream, 6,000 complex values a second around the frequency asked for:
//   It finds the signal within 1 kHz either way: the spectrum of 85 ms at a time, added up; the strongest (Morse), or the
// two that are the shift apart (RTTY, Navtex). Then a tone turned to 0 Hz, or two, a thousand values a second.
//   Morse: the strength over 16 ms against a threshold between the mark's and the space's; dots and dashes told apart
// by the lengths of the last marks.
//   RTTY: each tone's strength over one bit, the difference is the bit. ITA2: a start bit, 5 bits, a stop bit.
//   Navtex: SITOR-B (ITU-R M.625): 100 baud, 170 Hz, characters of 7 bits with four 1s, each sent twice, the second time
// 5 characters later. The bits of both are added before they are judged. The code's table is fldigi's (GPL v3).
//   What comes is shown, and kept in GRIMOIRE/TEXT.TXT.
#include "setup.h"
#include "fm_rx.h"                             // fm_sine; (its FM receiver stays out of the file)

#define IF_HZ   15250u                         // not 12,000: the unit has a weak tone of its own there (measured, 2027-01-02)
#define RATE    6000u
#define F_MIN   20000u
#define F_MAX   869900000u
#define F_H1    289800000u                     // above it the LO's 3rd harmonic listens
#define N       512                            // of a spectrum: 11.7 Hz a point
#define REACH   86                             // points either way: 1 kHz

static const gv_api_t *api;
enum { M_MORSE, M_RTTY, M_NAVTEX, M_N };
static const char *const modes[M_N] = { "Morse", "RTTY", "Navtex" };
enum { R_MODE, R_FREQ, R_BAUD, R_SHIFT, R_MARK, R_N };
static const uint16_t bauds[] = { 4545, 5000, 7500 }, shifts[] = { 170, 450, 850 };   // hundredths; Hz
static uint8_t mode, baud, shift_, low, hearing, row_at[R_N], n_rows;   // low: the mark is the lower tone
static uint32_t freq[M_N];
static const kept_t kept[] = { KEEP(mode), KEEP(baud), KEEP(shift_), KEEP(low), KEEP(freq) };
#define KEPT_AS "TEXT.SET", 1, kept, sizeof kept / sizeof kept[0]

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

//------------------------------------------------------------------------------
// In the stream's thread: the letters go into a queue
//------------------------------------------------------------------------------
static volatile uint8_t q_put, q_got; static char q[64];
static uint8_t found;                          // there is a signal: without one noise would be made into letters
static void say(char c) { if (found && (uint8_t)(q_put - q_got) < sizeof q) { q[q_put % sizeof q] = c; q_put++; } }

static volatile uint32_t turn;                 // of 2^32 a value: where the signal is
static uint32_t phase;
static int16_t grab[2 * N]; static volatile int16_t n_grab;   // for the spectrum: N, being looked at
static float power;                            // of all the 6 kHz, smoothed, in counts^2
static float zr, zi; static uint8_t zn;        // six values become one

static int bad_shift;                          // (ITA2: figures)
static char ita(int v) {
  static const char l[] = "\0E\nA SIU\rDRJNFCKTZLWHYPQOBG\0MXV\0", f[] = "\0" "3\n- '87\r\0" "4\0,!:(5+)2#6019?&\0./=\0";
  if (v == 27) { bad_shift = 1; return 0; }
  if (v == 31) { bad_shift = 0; return 0; }
  if (v == 4) bad_shift = 0;                   // after a space letters again, as most receivers do
  return (bad_shift ? f : l)[v];
}

// Morse
#define MA 16
static float mr[MA], mi[MA], sr, si, hi, lo; static uint8_t m_at, down; static uint16_t run, marks[8]; static uint8_t n_marks; static uint16_t code; static uint16_t unit;
static void judge_lengths(uint16_t len) {
  marks[n_marks++ % 8] = len < 2000 ? len : 2000;
  int n = n_marks < 8 ? n_marks : 8;
  uint32_t a = 65535, b = 0;
  for (int i = 0; i < n; i++) { if (marks[i] < a) a = marks[i]; if (marks[i] > b) b = marks[i]; }
  if (b > 2 * a) {                             // both kinds among them: the shorter half's mean, and a third of the longer's
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) sum += marks[i] * marks[i] > a * b ? marks[i] / 3 : marks[i];
    unit = (uint16_t)(sum / (uint32_t)n);
  } else if (b < 2u * unit) unit = (uint16_t)((unit + a) / 2);   // only dots, by what was known
  else unit = (uint16_t)((unit + b / 3) / 2);
  if (unit < 20) unit = 20;                    // 60 WPM
  if (unit > 240) unit = 240;                  // 5
  if (n_marks >= 16) n_marks -= 8;
}
static void letter(void) {
  static const char of[] = "**ETIANMSURWDKGOHVF*L*PJBXCYZQ**54*3***2**+****16=/***(*7***8*90";
  if (code > 1) say(code < 64 ? of[code] : code == 0x4C ? '?' : code == 0x55 ? '.' : code == 0x73 ? ',' : code == 0x61 ? '-' : code == 0x6D ? ')' : '*');
  code = 1;
}
static void morse(float re, float im) {
  sr += re - mr[m_at]; si += im - mi[m_at]; mr[m_at] = re; mi[m_at] = im;
  if (++m_at == MA) { m_at = 0; sr = si = 0; for (int i = 0; i < MA; i++) { sr += mr[i]; si += mi[i]; } }   // what rounding left goes
  const float e = __builtin_sqrtf(sr * sr + si * si), mid = lo + (hi - lo) * (down ? 0.42f : 0.55f);
  if (e > hi) hi += (e - hi) * 0.1f;
  if (e > mid) { if (down) hi += (e - hi) * 0.01f; } else lo += (e - lo) * (e < lo ? 0.05f : 0.01f);
  hi -= (hi - lo) * 0.0002f;                   // forgets a strong one in some 5 s
  const int now = e > mid && hi > 4 * lo;
  if (run < 60000) run++;
  if (now != down) {
    if (down) {
      if (run > unit / 3) { judge_lengths(run); code = (uint16_t)(code << 1 | (run > 2 * unit)); if (code > 255) code = 255; }
    }
    down = (uint8_t)now; run = 0;
  }
  else if (!down) {
    if (run == 2u * unit) letter();
    if (run == 5u * unit) say(' ');
  }
}

// Two tones: how much of each in the last bit's time
#define BIT_MOST 22
// clear_: how much more there is of one than of the other, 0 .. 1; in noise some 0.4
static float fr[BIT_MOST][4], fsum[4], level, clear_; static uint8_t f_at, bit_n; static uint32_t f_phase, f_turn;
static float tones(float re, float im) {       // above 0: the upper one
  f_phase += f_turn;
  const float c = fm_sine(f_phase + 0x40000000u), s = fm_sine(f_phase);
  const float v[4] = { re * c + im * s, im * c - re * s, re * c - im * s, im * c + re * s };   // turned down, turned up
  for (int k = 0; k < 4; k++) { fsum[k] += v[k] - fr[f_at][k]; fr[f_at][k] = v[k]; }
  if (++f_at >= bit_n) { f_at = 0; for (int k = 0; k < 4; k++) { fsum[k] = 0; for (int i = 0; i < bit_n; i++) fsum[k] += fr[i][k]; } }
  const float a = __builtin_sqrtf(fsum[0] * fsum[0] + fsum[1] * fsum[1]), b = __builtin_sqrtf(fsum[2] * fsum[2] + fsum[3] * fsum[3]);
  clear_ += ((a > b ? a - b : b - a) / (a + b + 1e-3f) - clear_) * 0.004f;
  return a - b;
}
static int32_t due; static uint8_t busy, got;
static void rtty(float d) {
  if (low) d = -d;
  level += ((d < 0 ? -d : d) - level) * 0.005f;
  const int32_t bit = 100000000 / bauds[baud];  // thousandths of a value
  if (!busy) {                                 // a space after a mark: half a bit into the start bit
    if (d < 0) { busy = 1; due = bit / 2; got = 0; }
    return;
  }
  due -= 1000;
  if (due > 0) return;
  due += bit;
  if (busy == 1) { if (d > -level * 0.3f) busy = 0; else busy = 2; return; }
  if (busy < 7) { if (d > 0) got |= (uint8_t)(1 << (busy - 2)); busy++; return; }
  if (d > level * 0.3f && clear_ > 0.5f) { char c = ita(got); if (c) say(c); }   // the stop bit, or nothing was meant
  busy = 0;
}

// Navtex. s: the last 42 bits as they were heard; the bit's middle is where the strength is the greatest
static float s_[42], by_phase[10], fit[14], bias; static uint8_t s_at, tick10, best10, at14, figs; static int8_t locked;
static float *bit_at(int back) { return &s_[(s_at + 41 - back) % 42]; }   // 0: the newest
static void sitor(const float *v) {            // the four highest of seven are its 1s: the first bit is the lowest
  static const char l[] = { 0x17,'J',0x1B,'F',0x1D,'C',0x1E,'K',0x27,'W',0x2B,'Y',0x2D,'P',0x2E,'Q',0x35,'G',0x39,'M',0x3A,'X',0x3C,'V',0x47,'A',0x4B,'S',0x4D,'I',0x4E,'U',
    0x53,'D',0x55,'R',0x56,'E',0x59,'N',0x5C,' ',0x63,'Z',0x65,'L',0x69,'H',0x6C,'\n',0x71,'O',0x72,'B',0x74,'T',0x78,'\r' };
  static const char f[] = "'!:(2601&./;-\a87$43, \")#\n9?5\r";   // the same places
  int c = 0;
  for (int k = 0; k < 4; k++) {
    int b = -1;
    for (int i = 0; i < 7; i++) if (!(c >> i & 1) && (b < 0 || v[i] > v[b])) b = i;
    c |= 1 << b;
  }
  if (c == 0x5A) { figs = 0; return; }
  if (c == 0x36) { figs = 1; return; }
  for (unsigned i = 0; i < sizeof l; i += 2) if (l[i] == c) { char k = figs ? f[i / 2] : l[i + 1]; if (k != '\a') say(k); return; }
}
static void navtex(float d) {
  // Ten values a bit: the phase where they are the strongest
  float *p = &by_phase[tick10];
  *p += ((d < 0 ? -d : d) - *p) * 0.02f;
  if (++tick10 == 10) { tick10 = 0; for (int i = 0; i < 10; i++) if (by_phase[i] > 1.1f * by_phase[best10]) best10 = (uint8_t)i; }
  if (tick10 != (best10 + 1) % 10) return;
  s_[s_at] = d; s_at = (uint8_t)((s_at + 1) % 42);
  // Where the characters are: 14 places; in the right one seven bits are those of 35 before
  float same = 0, all = 1e-3f, sum = 0, v[7];
  for (int i = 0; i < 7; i++) { float a = *bit_at(i), b = *bit_at(i + 35); same += a * b; all += (a * a + b * b) / 2; sum += a + b; }
  at14 = (uint8_t)((at14 + 1) % 14);
  fit[at14] += (same / all - fit[at14]) * 0.15f;
  int top = 0;
  for (int i = 1; i < 14; i++) if (fit[i] > fit[top]) top = i;
  if (fit[top] > 0.55f && (locked < 0 || fit[top] > fit[locked] + 0.25f)) { locked = (int8_t)top; figs = 0; bias = 0; }
  if (locked >= 0 && fit[locked] < 0.25f) locked = -1;
  if (at14 != locked || same <= 0) return;      // (nothing like the first time: it is over)
  bias += (sum / __builtin_sqrtf(all) - bias) * 0.2f;   // four 1s and three 0s: the other way round, the tones are
  for (int i = 0; i < 7; i++) { v[i] = *bit_at(6 - i) + *bit_at(41 - i); if (bias < 0) v[i] = -v[i]; }
  sitor(v);
}

static int16_t some(float v) { v *= 16; return (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v); }   // the noise is one count
static void block(float *iq, int n) {
  for (int i = 0; i < n; i++, iq += 2) {
    const float re = iq[0], im = iq[1];
    if (n_grab < N) { grab[2 * n_grab] = some(re); grab[2 * n_grab + 1] = some(im); n_grab++; }
    power += (re * re + im * im - power) * 0.001f;
    phase += turn;
    const float c = fm_sine(phase + 0x40000000u), s = fm_sine(phase);
    zr += re * c + im * s; zi += im * c - re * s;
    if (++zn < 6) continue;
    if (mode == M_MORSE) morse(zr, zi);
    else { const float d = tones(zr, zi); if (mode == M_RTTY) rtty(d); else navtex(d); }
    zn = 0; zr = zi = 0;
  }
}

//------------------------------------------------------------------------------
// Finding it
//------------------------------------------------------------------------------
static float spec[2 * REACH + 1]; static uint8_t n_spec; static float off_hz; static int shift_hz;
static void spectrum(void) {
  if (n_grab < N) return;
  for (int b = 0; b <= 2 * REACH; b++) {
    const float a = (float)(b - REACH) / N, cw = fm_sine((uint32_t)(int32_t)(a * 4294967296.0f) + 0x40000000u), sw = fm_sine((uint32_t)(int32_t)(a * 4294967296.0f));
    float c = 1, s = 0, re = 0, im = 0;
    for (int i = 0; i < N; i++) {
      const float w = (float)(i < N / 2 ? i : N - i), x = w * grab[2 * i], y = w * grab[2 * i + 1];   // a triangle
      re += x * c + y * s; im += y * c - x * s;
      const float t = c * cw - s * sw; s = c * sw + s * cw; c = t;
    }
    spec[b] = spec[b] * 0.85f + (re * re + im * im) * 1e-6f;
  }
  n_grab = 0;
  if (n_spec < 200) n_spec++;
}
static void centre(void) {
  const float per = (float)RATE / N;
  const int half = mode == M_MORSE ? 0 : (int)((float)shift_hz / per / 2 + 0.5f);
  float mean = 0, most = 0;
  int at = -1;
  for (int b = 0; b <= 2 * REACH; b++) mean += spec[b] / (2 * REACH + 1);
  for (int b = half + 1; b < 2 * REACH - half; b++) {
    float p = spec[b - half] < spec[b + half] ? spec[b - half] : spec[b + half];   // the weaker of the two counts
    if (p > most) { most = p; at = b; }
  }
  if (at < 0 || n_spec < (mode == M_MORSE ? 4 : 10) || most < (half ? 2.0f : 5.0f) * mean) return;
  // Between two points: the middle of what is around it
  float w = 0, x = 0;
  for (int k = -1; k <= 1; k++) for (int side = -1; side <= 1; side += 2) { float p = spec[at + side * half + k]; w += p; x += p * (float)k; }
  const float hz = ((float)(at - REACH) + x / w) * per;
  if (found && hz - off_hz < 9 && hz - off_hz > -9) return;
  off_hz = hz; found = 1;
  turn = (uint32_t)(int32_t)(hz / RATE * 4294967296.0f);
}

//------------------------------------------------------------------------------
// The module
//------------------------------------------------------------------------------
static char text_[GV_LINES][GV_LINE + 1]; static const char *lines[GV_LINES]; static uint8_t n_lines, first, col;
static char pend[128]; static uint8_t n_pend, logged; static uint32_t pend_at;
static char rv[R_N][24], note[150], title[28];
static float away; static uint8_t h3;

static void deaf(void) { if (hearing) { api->rx_stream(0, 0, 0); api->rx(0, 0, 0, 0); } hearing = 0; }
static void flush(void) {
  if (!n_pend) return;
  logged = api->file_open("TEXT.TXT", 1) >= 0;
  if (logged) { api->file_write(pend, n_pend); api->file_close(); }
  n_pend = 0;
}
static void new_line(void) {
  if (n_lines < GV_LINES) n_lines++; else first = (uint8_t)((first + 1) % GV_LINES);
  text_[(first + n_lines - 1) % GV_LINES][0] = 0; col = 0;
}
static void show(char c) {
  if (n_pend == sizeof pend) flush();
  if (!n_pend) pend_at = api->ms();
  if (c != '\r') pend[n_pend++] = c;
  if (c == '\r') return;
  if (c == '\n') { if (col) new_line(); return; }
  if (!n_lines || col >= GV_LINE) {            // a word goes along to the next line
    char w[GV_LINE + 1]; int k = 0, from = col;
    char *l = n_lines ? text_[(first + n_lines - 1) % GV_LINES] : 0;
    if (l && c != ' ') { while (from > 0 && l[from - 1] != ' ') from--; if (from > GV_LINE / 2) { cat(w, l + from); l[from] = 0; for (; w[k]; k++) {} } }
    new_line();
    if (k) { cat(text_[(first + n_lines - 1) % GV_LINES], w); col = (uint8_t)k; }
    if (c == ' ') return;
  }
  char *l = text_[(first + n_lines - 1) % GV_LINES];
  l[col++] = c; l[col] = 0;
}
static void listen(void) {
  const uint32_t f = freq[mode];
  uint32_t uhz, l;
  h3 = f > F_H1;
  const uint32_t step = h3 ? 3 : 1;
  // Low down the LO goes above: under it there is no room
  const int above = f < 60000;
  l = api->rx((above ? f + IF_HZ : f - IF_HZ) / step, 2, RX_GAIN, &uhz);
  away = (float)(int32_t)(f - l * step) - (float)(uhz * step) * 1e-6f - (float)f * ((float)api->clock_ppb(0) * 1e-9f);
  n_grab = 0; n_spec = found = 0; off_hz = 0; turn = phase = 0; power = 0; zr = zi = 0; zn = 0; q_put = q_got = 0;
  for (int i = 0; i <= 2 * REACH; i++) spec[i] = 0;
  for (int i = 0; i < MA; i++) mr[i] = mi[i] = 0;
  sr = si = hi = lo = 0; m_at = down = n_marks = 0; run = 0; code = 1; unit = 80;
  for (int i = 0; i < BIT_MOST; i++) for (int k = 0; k < 4; k++) fr[i][k] = 0;
  for (int k = 0; k < 4; k++) fsum[k] = 0;
  clear_ = 0;
  shift_hz = mode == M_NAVTEX ? 170 : shifts[shift_];
  bit_n = mode == M_NAVTEX ? 10 : (uint8_t)((100000 + bauds[baud] / 2) / bauds[baud]);
  f_turn = (uint32_t)shift_hz * 2147484u; f_at = 0; f_phase = 0; level = 0; busy = 0; bad_shift = 0;   // half the shift, at 1,000 a second
  for (int i = 0; i < 42; i++) s_[i] = 0;
  for (int i = 0; i < 14; i++) fit[i] = 0;
  for (int i = 0; i < 10; i++) by_phase[i] = 0;
  s_at = tick10 = best10 = at14 = 0; locked = -1;
  n_lines = first = col = 0;
  hearing = l && api->rx_stream(RATE, away, block);
  api->set_tick(50);
}
static void tick(void) {
  if (!hearing) { api->set_tick(0); return; }
  for (; q_got != q_put; q_got++) show(q[q_got % sizeof q]);
  if (n_pend && api->ms() - pend_at > 10000) flush();
  spectrum();
  centre();
}

static char *mhz(char *p, uint32_t f) {
  p = api->fmt_uint(p, f / 1000000); *p++ = '.';
  for (uint32_t d = 100000, r = f % 1000000; d; d /= 10) { *p++ = (char)('0' + r / d % 10); if (d == 1000) *p++ = ' '; }
  return cat(p, " MHz");
}
static char *minus(char *p, int32_t v) { if (v < 0) { p = cat(p, "\xE2\x88\x92"); v = -v; } return api->fmt_uint(p, (uint32_t)v); }
static void build(gv_view_t *v) {
  v->kind = GV_VIEW_LIST; v->note = note;
  if (hearing) {
    char *p = cat(cat(title, modes[mode]), ", ");
    mhz(p, freq[mode]);
    v->title = title; v->action = "STOP"; v->key2 = "AGAIN";
    for (int i = 0; i < n_lines; i++) lines[i] = text_[(first + i) % GV_LINES];
    v->lines = lines; v->n_lines = n_lines;
    p = cat(minus(note, (int32_t)(fm_dbm_of(power, away, h3) - 0.5f)), " dBm in 6 kHz. ");
    if (!found) p = cat(p, "Looking for a signal within 1 kHz.");
    else {
      p = cat(minus(cat(p, "On it, "), (int32_t)off_hz), " Hz off. ");
      if (mode == M_MORSE) p = cat(api->fmt_uint(p, 1200u / unit), " WPM. ");
      if (mode == M_NAVTEX) p = cat(p, locked >= 0 ? "In step. " : "Not in step. ");
    }
    if (n_lines) cat(p, logged || n_pend ? "Kept in TEXT.TXT." : "No card: not kept.");
    return;
  }
  static const char *const names[R_N] = { "Mode", "Frequency", "Speed", "Shift", "Mark" };
  v->title = "Text"; v->action = "LISTEN";
  cat(rv[R_MODE], modes[mode]); mhz(rv[R_FREQ], freq[mode]);
  cat(api->fmt_fixed(rv[R_BAUD], (float)bauds[baud] / 100, baud ? 0 : 2), " baud");
  cat(api->fmt_uint(rv[R_SHIFT], shifts[shift_]), " Hz"); cat(rv[R_MARK], low ? "the lower tone" : "the upper tone");
  n_rows = 0;
  for (int r = 0; r < R_N; r++) {
    if (r > R_FREQ && mode != M_RTTY) continue;
    v->rows[n_rows] = (gv_row_t){ names[r], rv[r], r == R_FREQ, 0, 0 };
    row_at[n_rows++] = (uint8_t)r;
  }
  v->n_rows = n_rows;
  cat(note, mode == M_MORSE ? "Morse, 5 to 60 words a minute, within 1 kHz of the frequency, on PORT 2." :
      mode == M_RTTY ? "RTTY: two tones on PORT 2, the frequency in the middle of them." : "Navtex: 518 kHz in English, 490 kHz in the country's language, 4.2095 MHz. Ships' warnings, every four hours.");
}
static void set_freq(uint32_t f) { freq[mode] = f; }
static void pick(int i) {
  if (hearing || i < 0 || i >= n_rows) return;
  switch (row_at[i]) {
    case R_MODE:  mode = (uint8_t)((mode + 1) % M_N); break;
    case R_FREQ:  api->keypad("Frequency", freq[mode], F_MIN, F_MAX, "MHz", set_freq); break;
    case R_BAUD:  baud = (uint8_t)((baud + 1) % 3); break;
    case R_SHIFT: shift_ = (uint8_t)((shift_ + 1) % 3); break;
    case R_MARK:  low = !low; break;
  }
}
static void stop(void) { deaf(); flush(); }
static void action(void) { if (hearing) stop(); else { setup_save(api, KEPT_AS); listen(); } }
static void key2(void) { if (hearing) { stop(); listen(); } }
static void leave(void) { stop(); setup_save(api, KEPT_AS); }
static const gv_mod_t mod = { build, action, pick, tick, leave, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, rx_stream) || a->view_size < sizeof(gv_view_t)) return 0;   // an older firmware
  api = a; mode = baud = shift_ = low = hearing = 0; n_pend = logged = 0;
  freq[M_MORSE] = 7030000; freq[M_RTTY] = 14085000; freq[M_NAVTEX] = 518000;
  setup_load(api, KEPT_AS);
  return &mod;
}

GV_MODULE_HEADER(textrx_header, "Text", "Morse, RTTY, Navtex heard", "TEXT", 1, init);
