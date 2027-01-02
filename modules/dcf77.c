/* GrimoireVNA: Radio Clock, a module (owner, 2027-01-02): DCF77 on PORT 2 sets the unit's clock. GPL v3 or later. */
// 77.5 kHz from Mainflingen. Every second but the 59th begins with the carrier down to some 15 %, for 0.1 s (a 0) or
// 0.2 s (a 1); the bits of a minute say the next one: minute, hour, day, day of the week, month, year in BCD, with three
// parities, and whether it is summer time (PTB's description of the code).
//   The carrier is as exact as can be, so its phase, averaged over two seconds, tells it from the noise: what is heard
// is turned by it and only the part along it counts. Folded over the seconds it shows where they begin. A minute is
// believed when its parities, its fixed bits and its day of the week are right, and the minute before said one less.
#include "setup.h"
#include "fm_rx.h"                             // fm_sine, levels

#define F_DCF   77500u
#define IF_HZ   15250u                         // the LO above: under it there is its own sum, and at 12,000 a tone of the unit's
#define RATE    6000u

static const gv_api_t *api;
static uint8_t german;                         // what the clock gets: UTC, or the German time
static const kept_t kept[] = { KEEP(german) };
#define KEPT_AS "DCFC.SET", 1, kept, 1

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

//------------------------------------------------------------------------------
// In the stream's thread
//------------------------------------------------------------------------------
static float zr, zi, cr, ci;                   // ten milliseconds; the carrier
static uint8_t zn;
static float fold[100], last_[100];            // the seconds laid over each other; the last one
static uint8_t at;                             // the hundredth
static volatile uint32_t cents;                // hundredths since the start
static uint8_t edge, steady, bits[60], n_bits, marked; static float clear_;   // where a second begins; whether it is known
static volatile uint8_t full; static uint8_t minute[59]; static volatile uint32_t minute_at;   // a minute's bits, and when the next began

static void second_(void) {                    // one is over (but for its last hundredths)
  float a = 0, b = 0, c = 0;
  for (int i = 0; i < 10; i++) { a += last_[(edge + i) % 100] / 10; b += last_[(edge + 10 + i) % 100] / 10; }
  for (int i = 25; i < 90; i++) c += last_[(edge + i) % 100] / 65;
  const float mid = 0.575f * c;
  if (a > mid) {                               // no dip: the 59th
    if (marked && n_bits == 59 && !full) { for (int i = 0; i < 59; i++) minute[i] = bits[i]; minute_at = cents + 10; full = 1; }
    marked = 1; n_bits = 0;
    return;
  }
  if (n_bits < 59) bits[n_bits++] = b < mid; else { marked = 0; n_bits = 0; }
}
static void hundredth(float re, float im) {
  cr += (re - cr) * 0.005f; ci += (im - ci) * 0.005f;
  const float size = __builtin_sqrtf(cr * cr + ci * ci) + 1e-3f, v = (re * cr + im * ci) / size;
  last_[at] = v; fold[at] += (v - fold[at]) * 0.06f;
  if (at == (edge + 90) % 100) {
    // Where the ten lowest in a row are; a new place only when it is clearly better
    float all = 0, sum = 0, low = 1e30f, here = 0; int best = 0;
    for (int i = 0; i < 100; i++) all += fold[i] / 100;
    for (int i = 0; i < 10; i++) sum += fold[i] / 10;
    for (int i = 0; i < 100; i++) { if (sum < low) { low = sum; best = i; } if (i == edge) here = sum; sum += (fold[(i + 10) % 100] - fold[i]) / 10; }
    clear_ = (all - low) / (all > 1e-3f ? all : 1e-3f);
    const int known = clear_ > 0.35f && clear_ < 1.3f;
    if (best != edge && here - low > 0.06f * all) { edge = (uint8_t)best; steady = 0; marked = 0; n_bits = 0; }
    else if (!known) { steady = 0; marked = 0; n_bits = 0; }
    else if (steady < 5) steady++;
    else second_();
  }
  if (++at == 100) at = 0;
  cents++;
}
static void block(float *iq, int n) {
  for (int i = 0; i < n; i++) { zr += iq[2 * i]; zi += iq[2 * i + 1]; if (++zn == 60) { hundredth(zr / 60, zi / 60); zn = 0; zr = zi = 0; } }
}

//------------------------------------------------------------------------------
// The minute
//------------------------------------------------------------------------------
static uint8_t hearing, sure, wrong_, summer, set_; static uint32_t base_at, base_min, n_good;   // base_min: minutes since 2000, German time, that began at base_at
static int bcd(int from, int n) { static const uint8_t w[] = { 1, 2, 4, 8, 10, 20, 40, 80 }; int v = 0; for (int i = 0; i < n; i++) if (minute[from + i]) v += w[i]; return v; }
static int odd(int from, int to) { int p = 0; for (; from <= to; from++) p ^= minute[from]; return p; }
static uint32_t days(int y, int m, int d) {    // since 2000-01-01
  static const uint16_t before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
  return (uint32_t)(y * 365 + (y + 3) / 4 + before[m - 1] + (m > 2 && y % 4 == 0) + d - 1);
}
static int judge(uint32_t *min) {
  const int mi = bcd(21, 7), h = bcd(29, 6), d = bcd(36, 6), wd = bcd(42, 3), mo = bcd(45, 5), y = bcd(50, 8);
  if (minute[0] || !minute[20] || minute[17] == minute[18] || odd(21, 28) || odd(29, 35) || odd(36, 58)) return 0;
  if (mi > 59 || h > 23 || d < 1 || d > 31 || mo < 1 || mo > 12 || y > 99) return 0;
  const uint32_t day = days(y, mo, d);
  if ((day + 5) % 7 + 1 != (uint32_t)wd) return 0;   // 2000-01-01 was a Saturday, 6
  *min = day * 1440 + (uint32_t)(h * 60 + mi);
  return 1;
}
static void take_minute(void) {
  uint32_t m;
  if (!judge(&m)) { wrong_ = 1; full = 0; return; }
  wrong_ = 0; n_good++;
  const uint32_t passed = (minute_at - base_at + 3000) / 6000;
  sure = (uint8_t)(n_good > 1 && m == base_min + passed ? 1 : 0);
  base_min = m; base_at = minute_at; summer = minute[17];
  full = 0;
}
// The time now, as it is shown or set; *cs: hundredths into the second
static void time_now(gv_time_t *t, uint32_t *cs, int local) {
  // A minute is known a tenth of a second before it begins: counted from the one before
  const uint32_t c = cents - base_at + 6000, s = c / 100;
  uint32_t m = base_min + s / 60 - 1 - (local ? 0 : summer ? 120 : 60), d = m / 1440, y = 0, k = 0;
  static const uint8_t len[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  *cs = c % 100; t->second = (uint8_t)(s % 60); t->minute = (uint8_t)(m % 60); t->hour = (uint8_t)(m / 60 % 24);
  while (d >= (y % 4 ? 365u : 366u)) { d -= y % 4 ? 365 : 366; y++; }
  for (;; k++) { uint32_t l = len[k] + (k == 1 && y % 4 == 0); if (d < l) break; d -= l; }
  t->year = (uint16_t)(2000 + y); t->month = (uint8_t)(k + 1); t->day = (uint8_t)(d + 1);
}

//------------------------------------------------------------------------------
// The module
//------------------------------------------------------------------------------
static uint8_t want_set; static uint8_t last_s;
static char big[12], rv[4][28], note[170]; static float away;
static void deaf(void) { if (hearing) { api->rx_stream(0, 0, 0); api->rx(0, 0, 0, 0); } hearing = 0; }
static void listen(void) {
  uint32_t uhz, lo = api->rx(F_DCF + IF_HZ, 2, RX_GAIN, &uhz);
  away = (float)(int32_t)(F_DCF - lo) - (float)uhz * 1e-6f - (float)F_DCF * ((float)api->clock_ppb(0) * 1e-9f);
  for (int i = 0; i < 100; i++) fold[i] = last_[i] = 0;
  zr = zi = cr = ci = clear_ = 0; zn = at = edge = steady = n_bits = marked = full = 0; cents = 0;
  sure = wrong_ = set_ = want_set = 0; n_good = 0; base_at = base_min = 0;
  hearing = lo && api->rx_stream(RATE, away, block);
  api->set_tick(20);
}
static void tick(void) {
  if (!hearing) { listen(); return; }
  if (full) take_minute();
  if (!sure) return;
  gv_time_t t; uint32_t cs;
  time_now(&t, &cs, german);
  if (want_set && t.second != last_s && cs < 6) { api->set_now(&t); want_set = 0; set_ = 1; }
  last_s = t.second;
}
static char *two(char *p, uint32_t v) { *p++ = (char)('0' + v / 10 % 10); *p++ = (char)('0' + v % 10); *p = 0; return p; }
static void build(gv_view_t *v) {
  static const char *const wd[] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
  gv_time_t t, u; uint32_t cs;
  v->title = "Radio Clock"; v->kind = GV_VIEW_BIG; v->note = note;
  v->key2 = german ? "UTC" : "GERMAN"; v->action = sure ? "SET CLOCK" : 0;
  time_now(&t, &cs, german);
  v->big_label = german ? (summer ? "GERMAN TIME, SUMMER" : "GERMAN TIME") : "UTC";
  char *p = big;
  if (sure) { p = two(p, t.hour); *p++ = ':'; p = two(p, t.minute); *p++ = ':'; two(p, t.second); } else cat(big, "--:--:--");
  v->big_value = big;
  if (sure) { p = cat(cat(rv[0], wd[(days(t.year - 2000, t.month, t.day) + 5) % 7]), " "); p = api->fmt_uint(p, t.year); *p++ = '-'; p = two(p, t.month); *p++ = '-'; two(p, t.day); }
  else cat(rv[0], "--");
  // (Averaged over its dips it is 1.2 dB less than the full carrier)
  const int32_t db = (int32_t)(fm_dbm_of(1.3f * (cr * cr + ci * ci), -away, 0) - 0.5f);
  cat(api->fmt_uint(cat(rv[1], "\xE2\x88\x92"), (uint32_t)-db), " dBm");
  if (steady < 5) cat(rv[2], "looking for them"); else if (!marked) cat(rv[2], "found"); else cat(api->fmt_uint(rv[2], n_bits), " of 59");
  if (!api->now(&u)) cat(rv[3], "not set");
  else if (!sure) { p = two(rv[3], u.hour); *p++ = ':'; p = two(p, u.minute); *p++ = ':'; two(p, u.second); }
  else {
    int32_t a = (int32_t)(days(u.year - 2000, u.month, u.day) - days(t.year - 2000, t.month, t.day)), b = (u.hour - t.hour) * 3600 + (u.minute - t.minute) * 60 + u.second - t.second;
    if (a > 1 || a < -1) cat(rv[3], "another day");
    else { b += a * 86400; p = rv[3]; if (b < 0) { p = cat(p, "\xE2\x88\x92"); b = -b; } else *p++ = '+'; cat(api->fmt_uint(p, (uint32_t)b), " s off"); }
  }
  v->rows[0] = (gv_row_t){ "Date", rv[0], 0, 0, 0 };
  v->rows[1] = (gv_row_t){ "Signal, about", rv[1], 0, 0, 0 };
  v->rows[2] = (gv_row_t){ "Seconds", rv[2], steady >= 5, 0, 0 };
  v->rows[3] = (gv_row_t){ "Unit's clock", rv[3], set_, 0, 0 };
  v->n_rows = 4;
  // The second as it is heard: for turning the antenna
  float most = 1e-3f;
  for (int i = 0; i < 100; i++) if (fold[i] > most) most = fold[i];
  v->series[0] = fold; v->points = 100; v->ymin = 0; v->ymax = most * 1.1f; v->ylabel = "the second, as it is heard";
  cat(note, set_ ? "Set." : sure ? "SET CLOCK: to the second, when the next one begins." :
      wrong_ ? "A minute was not read right. The next one." :
      n_good ? "One minute read. The next has to agree." :
      steady < 5 ? "DCF77, 77.5 kHz: a ferrite antenna on PORT 2, across the way to Frankfurt, away from screens and chargers." : "The whole minute is needed, twice: two to three minutes.");
}
static void action(void) { if (sure) { want_set = 1; set_ = 0; } }
static void key2(void) { german = !german; set_ = 0; }
static void leave(void) { deaf(); setup_save(api, KEPT_AS); }
static const gv_mod_t mod = { build, action, 0, tick, leave, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, set_now)) return 0;       // an older firmware
  api = a; german = 0; hearing = 0; summer = 0;
  setup_load(api, KEPT_AS);
  sure = set_ = steady = n_bits = marked = wrong_ = 0; n_good = 0; cents = base_at = base_min = 0;
  api->set_tick(20);
  return &mod;
}

GV_MODULE_HEADER(dcf77_header, "Radio Clock", "DCF77 sets the unit's clock", "DCFC", 1, init);
