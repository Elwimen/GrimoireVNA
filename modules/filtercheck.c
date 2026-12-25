/* GrimoireVNA: Filter Check, a module (FR-042, Story 5 scenario 3), from DipStick's overlay-poc dt_ui.c dt_filter_measure. GPL v3 or later. See CREDITS.md. */
// A filter between PORT 1 and PORT 2, over the range the tools share (RANGE): the range swept in parts
// of up to a decade (over a wide range one sweep's points lie too far apart for a narrow filter), its
// curve kept in a few points a part, which names the filter and finds its passband (port2.h
// port2_filter); a closer sweep around its edges places them. Then its least loss, and what it does at
// half, twice and three times its own frequency (a band-pass's middle, else the cut-off; the harmonics
// a low-pass is for), where the range reaches.
// With the firmware's PORT 2 analysis (analysis/port2.c), linked into the card file too.
#include "gv_mod.h"
#include "port2.h"

static const gv_api_t *api;
#define PER_PART 40
#define PARTS    6
static float cg[PER_PART * PARTS];             // the curve: |S21| at cf[] (its phase is never asked for)
static uint32_t cf[PER_PART * PARTS];
static port2_filter_t fl;
static float at[3];                            // at half, 2x and 3x the filter's frequency; 1: not in the range
static uint8_t busy, state;
static uint32_t lo, hi;                        // the range measured: RANGE may have changed since
enum { S_NONE, S_DONE, S_NOCAL, S_NOTHRU };
static char rv[6][24], note[96];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *mhz(char *p, uint32_t f) { return api->fmt_fixed(p, f / 1e6f, f >= 100000000u ? 1 : 2); }
static port2_sweep_t sweep(int points) { return (port2_sweep_t){ points, api->freq, api->s21 }; }
static uint32_t curve_f(int i) { return cf[i]; }
static void curve_s21(int i, float *re, float *im) { *re = cg[i]; *im = 0; }

static uint32_t part_end(uint32_t f, uint32_t hi) {
  uint32_t d = 1000;
  while (d <= f && d < 1000000000u) d *= 10;
  return d > hi || hi - d < d / 5 ? hi : d;
}

static void measure(void) {
  api->range(&lo, &hi);
  busy = 1;
  api->redraw();
  int n = 0, parts = 0, got = 0;
  for (uint32_t a = lo, b; a < hi && parts < PARTS; a = b, parts++) {
    b = parts == PARTS - 1 ? hi : part_end(a, hi);
    got = api->sweep(a, b, 201);
    if (!got) { busy = 0; state = S_NOCAL; return; }
    if (!(api->cal_steps() & 8)) { busy = 0; state = S_NOTHRU; return; }
    port2_sweep_t s = sweep(got);
    for (int k = 0; k < PER_PART; k++) {       // of each few points the one furthest from the last kept: no peak or notch lost
      int i0 = k * got / PER_PART, i1 = (k + 1) * got / PER_PART, best = i0;
      float last = n ? port2_db(&(port2_sweep_t){ n, curve_f, curve_s21 }, n - 1) : port2_db(&s, i0), far = -1;
      for (int i = i0; i < i1; i++) { float d = __builtin_fabsf(port2_db(&s, i) - last); if (d > far) { far = d; best = i; } }
      float re, im;
      api->s21(best, &re, &im);
      cg[n] = __builtin_sqrtf(re * re + im * im);
      cf[n++] = api->freq(best);
    }
  }
  port2_sweep_t c = { n, curve_f, curve_s21 };
  port2_filter(&c, -200.0f, &fl);
  if (fl.type >= PORT2_BAND) {                 // closer around the edges
    // A band-pass or notch may be narrower than the curve's points: its edges there are only a guess, so
    // the closer sweep reaches past them by those points' distance, and further when it does not show both
    const port2_filter_t g = fl;
    int i = 0;
    while (i < n - 2 && cf[i + 1] < g.f_hi) i++;
    uint32_t pad = (g.f_hi - g.f_lo) + (cf[i + 1] - cf[i]);
    for (int t = 0; t < 3; t++, pad = pad > 300000000u ? pad : pad * 3) {
      uint32_t zl, zh;
      if (g.type == PORT2_LOW)       { zl = g.f_hi - g.f_hi / 3; zh = g.f_hi + g.f_hi / 3; }
      else if (g.type == PORT2_HIGH) { zl = g.f_lo - g.f_lo / 3; zh = g.f_lo + g.f_lo / 3; }
      else                           { zl = g.f_lo > pad ? g.f_lo - pad : lo; zh = g.f_hi + pad; }
      if (zl < lo) zl = lo;
      if (zh > hi) zh = hi;
      if (zh <= zl + 10000 || (got = api->sweep(zl, zh, 201)) == 0) break;
      port2_sweep_t z = sweep(got);
      port2_filter_t r;
      // A low- or high-pass keeps the least loss of the whole range; the others' peak is in this sweep
      port2_filter(&z, g.type == PORT2_LOW || g.type == PORT2_HIGH ? g.peak_db : -200.0f, &r);
      if (r.type == g.type) { fl = r; break; }
    }
  }
  uint32_t f0 = fl.type == PORT2_LOW ? fl.f_hi : fl.type == PORT2_HIGH ? fl.f_lo : fl.f_lo / 2 + fl.f_hi / 2;
  for (int k = 0; k < 3; k++) {
    uint64_t f = k ? (uint64_t)f0 * (unsigned)(k + 1) : f0 / 2;
    at[k] = 1.0f;
    if (fl.type < PORT2_BAND || fl.type == PORT2_NOTCH || f < lo || f > hi) continue;
    int i = 0;                                 // the curve's point nearest it
    while (i < n - 1 && cf[i + 1] <= f) i++;
    if (i < n - 1 && cf[i + 1] - f < f - cf[i]) i++;
    at[k] = port2_db(&c, i);
  }
  busy = 0;
  state = S_DONE;
}

static uint8_t rate(float d) { return d <= -50 ? 5 : d <= -40 ? 4 : d <= -30 ? 3 : d <= -20 ? 2 : 1; }

static void build(gv_view_t *v) {
  v->kind = GV_VIEW_LIST;
  v->title = "Filter Check";
  v->action = busy ? 0 : "MEASURE";
  v->range = !busy;
  if (busy) { v->note = "Measuring..."; return; }
  if (state != S_DONE) {
    v->note = state == S_NOCAL ? "No calibration covers this range. Calibrate the full range, or set a smaller one with RANGE." :
              state == S_NOTHRU ? "PORT 2 needs a calibration with the THRU step: Calibrate again, with a cable from PORT 1 to PORT 2 at the last step." :
              "Connect the filter between PORT 1 and PORT 2, then MEASURE.";
    return;
  }
  static const char *const names[] = { "", "Nothing connected", "No filter (flat)", "Band-pass", "Low-pass", "High-pass", "Notch" };
  int r = 0;
  v->rows[r++] = (gv_row_t){ "Type", names[fl.type < 7 ? fl.type : 0], 0, fl.type == PORT2_NOSIG, 0 };
  if (fl.type >= PORT2_BAND) {
    char *p = rv[0];
    if (fl.type == PORT2_LOW) p = cat(p, "below ");
    if (fl.type == PORT2_HIGH) p = cat(p, "above ");
    if (fl.type != PORT2_HIGH && fl.type != PORT2_LOW) { p = mhz(p, fl.f_lo); p = cat(p, " - "); }
    p = mhz(p, fl.type == PORT2_HIGH ? fl.f_lo : fl.f_hi);
    cat(p, " MHz");
    v->rows[r++] = (gv_row_t){ fl.type == PORT2_NOTCH ? "Stops" : "Passes", rv[0], 0, 0, 0 };
  }
  if (fl.type != PORT2_NOSIG) {
    cat(api->fmt_fixed(rv[1], fl.peak_db, 1), " dB");
    v->rows[r++] = (gv_row_t){ "Least loss", rv[1], fl.peak_db > -1.0f, fl.peak_db < -3.0f, 0 };
  }
  if (fl.type == PORT2_NOTCH) {
    cat(api->fmt_fixed(rv[5], fl.notch_db, 0), " dB");
    v->rows[r++] = (gv_row_t){ "Deepest", rv[5], 0, 0, 0 };
  }
  static const char *const hl[3] = { "At half", "At 2x", "At 3x" };
  for (int k = 0; k < 3; k++) {
    if (at[k] > 0.5f) continue;              // not swept
    cat(api->fmt_fixed(rv[2 + k], at[k] > -0.5f ? 0.0f : at[k], 0), " dB");   // no "-0"
    if (k == 0) v->rows[r++] = (gv_row_t){ hl[k], rv[2 + k], 0, 0, 0 };     // half: for a high-pass, not rated
    else if (fl.type == PORT2_HIGH) continue;  // above a high-pass is its passband
    else v->rows[r++] = (gv_row_t){ hl[k], rv[2 + k], at[k] <= -40, at[k] > -20, rate(at[k]) };
  }
  v->n_rows = (uint8_t)r;
  char *p = mhz(cat(note, "Swept "), lo);
  p = cat(mhz(cat(p, " to "), hi), " MHz.");
  if (fl.type >= PORT2_BAND && fl.type != PORT2_NOTCH) cat(p, " At half, 2x and 3x its own frequency.");
  v->note = note;
}

static void action(void) { measure(); }

static const gv_mod_t mod = { build, action, 0, 0, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, range)) return 0;         // an older firmware
  api = a; busy = 0; state = S_NONE;
  return &mod;
}

GV_MODULE_HEADER(filter_header, "Filter Check", "A filter's passband and harmonics", "FILT", 2, init);
