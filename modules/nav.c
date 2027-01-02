/* GrimoireVNA: Nav, a module (owner, 2027-01-02): VOR and ILS heard on PORT 2. To receive only. GPL v3 or later. */
// VOR, 108 to 118 MHz: the carrier's strength carries 30 Hz that turns with the direction, and a tone of 9960 Hz whose
// frequency swings by 480 Hz, 30 times a second, the same everywhere. How far the first is behind the second is the
// bearing from the station, from magnetic north (ICAO Annex 10, volume I, 3.3).
// ILS: 90 Hz on one side of the course, 150 Hz on the other; the difference of their depths says how far off it one is:
// the localizer, 108 to 112 MHz, 150 to the right; the glide path, 329 to 335 MHz, 150 below (3.1).
//   48,000 values a second of the stream; a third of a second at a time, ten turns of 30 Hz, so that what is looked for
// does not get into each other; then averaged over some seconds.
//   An instrument for the bench and for curiosity, not for finding one's way.
#include "setup.h"
#include "fm_rx.h"

#define IF_HZ   30000u
#define RATE    48000u
#define SPAN    1000                           // values of 3,000 a second in a look
#define F_MIN   30000000u
#define F_MAX   400000000u
#define F_H1    289800000u

static const gv_api_t *api;
enum { K_VOR, K_LOC, K_GLIDE, K_N };
static const char *const kinds[K_N] = { "VOR", "ILS localizer", "ILS glide path" };
static uint8_t kind; static uint32_t freq[K_N];
static const kept_t kept[] = { KEEP(kind), KEEP(freq) };
#define KEPT_AS "NAVI.SET", 1, kept, sizeof kept / sizeof kept[0]
static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

//------------------------------------------------------------------------------
// In the stream's thread
//------------------------------------------------------------------------------
enum { Q_30, Q_90, Q_150, Q_FM, Q_N };
static float sum[Q_N][2], all, mean_, dev2, e_, sr, si, wr, wi, f_mean; static uint16_t n_; static uint8_t k_; static uint32_t sub, tri;
static float look[Q_N][2], look_all, look_dev; static volatile uint8_t ready;   // what one look gave
static void slow(void) {                       // 3,000 a second: the strength, and the 9960 Hz tone turned to 0
  const float e = e_ / 16;
  e_ = 0;
  const float f = vna_atan2f(si * wr - sr * wi, sr * wr + si * wi) * (3000 / 6.2831853f);
  wr = sr; wi = si; sr = si = 0;
  f_mean += (f - f_mean) * 0.002f;
  static const uint8_t times[3] = { 1, 3, 5 };
  for (int q = 0; q < 3; q++) { const uint32_t p = tri * times[q]; sum[q][0] += e * fm_sine(p + 0x40000000u); sum[q][1] += e * fm_sine(p); }
  sum[Q_FM][0] += (f - f_mean) * fm_sine(tri + 0x40000000u); sum[Q_FM][1] += (f - f_mean) * fm_sine(tri);
  dev2 += (f - f_mean) * (f - f_mean);
  all += e;
  tri += 42949673u;                            // 30 Hz
  if (++n_ < SPAN) return;
  if (!ready) { for (int q = 0; q < Q_N; q++) for (int i = 0; i < 2; i++) look[q][i] = sum[q][i] / SPAN; look_all = all / SPAN; look_dev = dev2 / SPAN; ready = 1; }
  for (int q = 0; q < Q_N; q++) sum[q][0] = sum[q][1] = 0;
  all = dev2 = 0; n_ = 0;
}
static void block(float *iq, int n) {
  for (int i = 0; i < n; i++, iq += 2) {
    const float e = __builtin_sqrtf(iq[0] * iq[0] + iq[1] * iq[1]), v = e - mean_;
    mean_ += v * 0.001f;
    e_ += e;
    sub += (uint32_t)(9960.0 / RATE * 4294967296.0);
    sr += v * fm_sine(sub + 0x40000000u); si -= v * fm_sine(sub);
    if (++k_ == 16) { k_ = 0; slow(); }
  }
}

//------------------------------------------------------------------------------
// What it says
//------------------------------------------------------------------------------
static float ref_[2], strength, dev_; static uint16_t n_looks; static uint8_t hearing; static float away; static uint8_t h3;
static float turns(float y, float x) { float a = vna_atan2f(y, x) * (360 / 6.2831853f); return a < 0 ? a + 360 : a; }
static float size(const float *v) { return 2 * __builtin_sqrtf(v[0] * v[0] + v[1] * v[1]); }
static float bearing, m30, m90, m150, swing; static uint8_t good;
static void take(void) {
  // Each look against the phase of its own reference, so that the unit's own clock does not matter
  const float g = n_looks < 9 ? 1.0f / (float)(n_looks + 1) : 0.1f, all_ = look_all + 1e-3f;
  const float s = __builtin_sqrtf(look[Q_FM][0] * look[Q_FM][0] + look[Q_FM][1] * look[Q_FM][1]) + 1e-6f, c = look[Q_FM][0] / s, d = look[Q_FM][1] / s;
  const float x = (look[Q_30][0] * c + look[Q_30][1] * d) / all_, y = (look[Q_30][1] * c - look[Q_30][0] * d) / all_;
  ref_[0] += (x - ref_[0]) * g; ref_[1] += (y - ref_[1]) * g;
  strength += (look_all - strength) * g; dev_ += (2 * s - dev_) * g;
  m90 += (size(look[Q_90]) / all_ - m90) * g; m150 += (size(look[Q_150]) / all_ - m150) * g;
  if (n_looks < 9999) n_looks++;
  m30 = 2 * __builtin_sqrtf(ref_[0] * ref_[0] + ref_[1] * ref_[1]); swing = dev_;
  // (The tone's path is a sixth of a millisecond longer, 1.8 degrees; taking its mean off turns it back by as much)
  bearing = turns(ref_[1], ref_[0]);
  good = kind == K_VOR ? m30 > 0.1f && m30 < 0.6f && swing > 300 && swing < 650 : m90 + m150 > 0.15f && m90 + m150 < 1.2f;
  ready = 0;
}

static char rv[4][28], big[12], note[150], title[28];
static void deaf(void) { if (hearing) { api->rx_stream(0, 0, 0); api->rx(0, 0, 0, 0); } hearing = 0; }
static void listen(void) {
  const uint32_t f = freq[kind]; uint32_t uhz, l, st;
  h3 = f > F_H1; st = h3 ? 3 : 1;
  l = api->rx((f - IF_HZ) / st, 2, RX_GAIN, &uhz);
  away = (float)(int32_t)(f - l * st) - (float)(uhz * st) * 1e-6f - (float)f * ((float)api->clock_ppb(0) * 1e-9f);
  for (int q = 0; q < Q_N; q++) sum[q][0] = sum[q][1] = 0;
  all = mean_ = dev2 = e_ = sr = si = wr = wi = f_mean = strength = dev_ = m90 = m150 = ref_[0] = ref_[1] = 0; n_ = 0; k_ = 0; sub = tri = 0; n_looks = 0; ready = good = 0;
  hearing = l && api->rx_stream(RATE, away, block);
  api->set_tick(100);
}
static void tick(void) { if (!hearing) api->set_tick(0); else if (ready) { static uint8_t skip; if (!n_looks && !skip) { skip = 1; ready = 0; return; } skip = 0; take(); } }   // the first has the start in it

static char *mhz(char *p, uint32_t f) {
  p = api->fmt_uint(p, f / 1000000); *p++ = '.';
  for (uint32_t d = 100000, r = f % 1000000; d >= 1000; d /= 10) *p++ = (char)('0' + r / d % 10);
  return cat(p, " MHz");
}
static char *fixed(char *p, float v, int d) { if (v < 0) { p = cat(p, "\xE2\x88\x92"); v = -v; } return api->fmt_fixed(p, v, d); }
static void build(gv_view_t *v) {
  v->note = note;
  if (!hearing) {
    v->title = "Nav"; v->kind = GV_VIEW_LIST; v->action = "LISTEN";
    cat(rv[0], kinds[kind]); mhz(rv[1], freq[kind]);
    v->rows[0] = (gv_row_t){ "Station", rv[0], 0, 0, 0 }; v->rows[1] = (gv_row_t){ "Frequency", rv[1], 1, 0, 0 }; v->n_rows = 2;
    cat(note, kind == K_VOR ? "The bearing from a VOR, 108 to 118 MHz. An antenna with a view of it on PORT 2. Not for navigation." :
        kind == K_LOC ? "How far left or right of the runway's line, 108 to 112 MHz. Not for navigation." : "How far above or below the glide path, 329 to 335 MHz. Not for navigation.");
    return;
  }
  v->kind = GV_VIEW_BIG; v->action = "STOP";
  mhz(cat(title, kind == K_VOR ? "VOR, " : kind == K_LOC ? "Localizer, " : "Glide path, "), freq[kind]); v->title = title;
  char *p;
  cat(fixed(rv[3], n_looks ? 2 * vna_log10f_x_10(strength + 1e-3f) + 2 * vna_log10f_x_10(rx_gain(away)) + FULL_DBM - 15 * 6.0206f + (h3 ? 9.5f : 0) : -99, 0), " dBm");
  v->rows[3] = (gv_row_t){ "Signal, about", rv[3], 0, 0, 0 };
  v->n_rows = 4;
  if (kind == K_VOR) {
    float to = bearing + 180;
    if (to >= 360) to -= 360;
    v->big_label = "BEARING FROM THE STATION, DEGREES";
    if (good) fixed(big, bearing > 359.95f ? 0 : bearing, 1); else cat(big, "--");
    if (good) fixed(rv[0], to > 359.95f ? 0 : to, 1); else cat(rv[0], "--");
    cat(fixed(rv[1], 100 * m30, 1), " %"); cat(fixed(rv[2], swing, 0), " Hz");
    v->rows[0] = (gv_row_t){ "To the station", rv[0], 0, 0, 0 };
    v->rows[1] = (gv_row_t){ "30 Hz AM (30 %)", rv[1], 0, 0, 0 };
    v->rows[2] = (gv_row_t){ "9960 Hz swing (480 Hz)", rv[2], 0, 0, 0 };
  } else {
    const float ddm = m90 - m150, most = kind == K_LOC ? 0.155f : 0.175f, part = ddm / most;
    v->big_label = "DIFFERENCE OF THE DEPTHS, DDM";
    if (good) { p = ddm < 0 ? cat(big, "-") : big; api->fmt_fixed(p, ddm < 0 ? -ddm : ddm, 3); } else cat(big, "--");
    if (!good) cat(rv[0], "--");
    else if (part < 0.02f && part > -0.02f) cat(rv[0], "on it");
    else {
      p = fixed(rv[0], 100 * (part < 0 ? -part : part), 0);
      cat(p, kind == K_LOC ? (part > 0 ? " % left of it" : " % right of it") : part > 0 ? " % above it" : " % below it");
    }
    cat(fixed(rv[1], 100 * m90, 1), " %"); cat(fixed(rv[2], 100 * m150, 1), " %");
    v->rows[0] = (gv_row_t){ "Of full scale", rv[0], 0, 0, 0 };
    v->rows[1] = (gv_row_t){ "90 Hz", rv[1], 0, 0, 0 };
    v->rows[2] = (gv_row_t){ "150 Hz", rv[2], 0, 0, 0 };
  }
  v->big_value = big;
  cat(note, good ? "Not for navigation." : n_looks < 3 ? "Listening..." : "Not heard, or something else than that.");
}
static void set_freq(uint32_t f) { freq[kind] = f; }
static void pick(int i) {
  if (hearing) return;
  if (i == 0) kind = (uint8_t)((kind + 1) % K_N);
  else if (i == 1) api->keypad("Frequency", freq[kind], F_MIN, F_MAX, "MHz", set_freq);
}
static void action(void) { if (hearing) deaf(); else { setup_save(api, KEPT_AS); listen(); } }
static void leave(void) { deaf(); setup_save(api, KEPT_AS); }
static const gv_mod_t mod = { build, action, pick, tick, leave, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, rx_stream)) return 0;     // an older firmware
  api = a; kind = hearing = 0; freq[K_VOR] = 113000000; freq[K_LOC] = 110300000; freq[K_GLIDE] = 335000000;
  setup_load(api, KEPT_AS);
  return &mod;
}

GV_MODULE_HEADER(nav_header, "Nav", "VOR and ILS heard", "NAVI", 1, init);
