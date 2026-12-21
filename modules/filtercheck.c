/* GrimoireVNA: Filter Check, a built-in module (FR-042, Story 5 scenario 3), from DipStick's overlay-poc dt_ui.c dt_filter_measure. GPL v3 or later. See CREDITS.md. */
// A filter between PORT 1 and PORT 2, for the band in use: one wide sweep (a third of the band's
// middle up to three and a half times it) names the filter and finds its passband, a closer one
// around its edges places them (port2.h port2_filter), then the loss on the band and what it does
// at half, twice and three times the band's frequency (the harmonics a low-pass is for). Without a
// calibration that covers the wide sweep, the band alone is swept and the harmonics are not given.
// Built in only: it uses the firmware's PORT 2 analysis (analysis/port2.c).
#include "gv_mod.h"
#include "port2.h"

static const gv_api_t *api;
static port2_filter_t fl;
static float band_db, at[3];                   // at half, 2x and 3x the band's middle; 1: not swept
static uint32_t blo, bhi;
static uint8_t busy, state, narrow, inside;
enum { S_NONE, S_DONE, S_NOBAND, S_NOCAL, S_NOTHRU };
static const char *band;
static char rv[6][24], note[96];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *mhz(char *p, uint32_t f) { return api->fmt_fixed(p, f / 1e6f, f >= 100000000u ? 1 : 2); }
static port2_sweep_t sweep(int points) { return (port2_sweep_t){ points, api->freq, api->s21 }; }
static float band_mean(const port2_sweep_t *s) {
  float m = 0;
  for (int k = 0; k < 5; k++) m += port2_db_at(s, blo + (uint32_t)((uint64_t)(bhi - blo) * (unsigned)k / 4)) / 5;
  return m;
}

static void measure(void) {
  if (!api->band(&blo, &bhi, &band)) { state = S_NOBAND; return; }
  uint32_t c = blo / 2 + bhi / 2, wl = c / 3, wh = 0;
  busy = 1;
  api->redraw();
  // As wide as a calibration reaches: up to 3.5, 2.5, then 1.5 times the band's middle, else the band
  static const uint8_t up[3] = { 7, 5, 3 };    // halves
  int got = 0;
  for (int k = 0; k < 3 && !got; k++) {
    uint64_t h = (uint64_t)c * up[k] / 2;
    wh = h > 2700000000u ? 2700000000u : (uint32_t)h;
    got = api->sweep(wl, wh, 201);
  }
  narrow = !got;
  if (narrow) { wl = blo - (bhi - blo) / 2; wh = bhi + (bhi - blo) / 2; got = api->sweep(wl, wh, 201); }
  if (!got) { busy = 0; state = S_NOCAL; return; }
  if (!(api->cal_steps() & 8)) { busy = 0; state = S_NOTHRU; return; }
  port2_sweep_t s = sweep(got);
  port2_filter(&s, -200.0f, &fl);
  band_db = band_mean(&s);
  for (int k = 0; k < 3; k++) {
    uint32_t f = k ? c * (uint32_t)(k + 1) : c / 2;
    at[k] = !narrow && f >= wl && f <= wh ? port2_db_at(&s, f) : 1.0f;
  }
  if (fl.type >= PORT2_BAND && fl.type <= PORT2_HIGH) {      // closer around the edges
    uint32_t zl, zh, w = fl.f_hi - fl.f_lo;
    if (fl.type == PORT2_LOW)       { zl = fl.f_hi - fl.f_hi / 3; zh = fl.f_hi + fl.f_hi / 3; }
    else if (fl.type == PORT2_HIGH) { zl = fl.f_lo - fl.f_lo / 3; zh = fl.f_lo + fl.f_lo / 3; }
    else                            { zl = fl.f_lo > w ? fl.f_lo - w : wl; zh = fl.f_hi + w; }
    if (zl < wl) zl = wl;
    if (zh > wh) zh = wh;
    if (zh > zl + 10000 && (got = api->sweep(zl, zh, 201)) != 0) {
      port2_sweep_t z = sweep(got);
      port2_filter_t r;
      port2_filter(&z, fl.peak_db, &r);
      if (r.type == fl.type) fl = r;
      if (blo >= zl && bhi <= zh) band_db = band_mean(&z);
    }
  }
  busy = 0;
  inside = fl.type == PORT2_LOW ? bhi <= fl.f_hi : fl.type == PORT2_HIGH ? blo >= fl.f_lo :
           fl.type == PORT2_NOTCH ? bhi >= fl.f_lo && blo <= fl.f_hi :
           fl.type == PORT2_BAND ? blo >= fl.f_lo && bhi <= fl.f_hi : 1;
  state = S_DONE;
}

static uint8_t rate(float d) { return d <= -50 ? 5 : d <= -40 ? 4 : d <= -30 ? 3 : d <= -20 ? 2 : 1; }

static void build(gv_view_t *v) {
  v->kind = GV_VIEW_LIST;
  v->title = "Filter Check";
  v->action = busy ? 0 : "MEASURE";
  if (busy) { v->note = "Measuring..."; return; }
  if (state != S_DONE) {
    v->note = state == S_NOBAND ? "Pick the band the filter is for in Antenna Check first." :
              state == S_NOCAL ? "No calibration covers this band. Calibrate it first." :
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
  cat(api->fmt_fixed(rv[1], band_db, 1), " dB");
  v->rows[r++] = (gv_row_t){ band ? band : "Band", rv[1], band_db > -1.0f, band_db < -3.0f, 0 };
  static const char *const hl[3] = { "Half", "2nd harmonic", "3rd harmonic" };
  for (int k = 0; k < 3; k++) {
    if (at[k] > 0.5f) continue;              // not swept
    cat(api->fmt_fixed(rv[2 + k], at[k] > -0.5f ? 0.0f : at[k], 0), " dB");   // no "-0"
    if (k == 0) v->rows[r++] = (gv_row_t){ hl[k], rv[2 + k], 0, 0, 0 };     // half: for a high-pass, not rated
    else v->rows[r++] = (gv_row_t){ hl[k], rv[2 + k], at[k] <= -40, at[k] > -20, rate(at[k]) };
  }
  v->n_rows = (uint8_t)r;
  char *p = cat(note, band ? band : "The band");
  p = cat(p, fl.type == PORT2_NOTCH ? (inside ? " is inside the notch." : " is outside the notch.") :
             fl.type <= PORT2_FLAT ? "." : inside ? " is inside the passband." : " is outside the passband!");
  if (narrow) cat(p, " Only the band was swept: calibrate a wider range to see the filter.");
  else if (at[1] > 0.5f || at[2] > 0.5f) cat(p, " The harmonics need a calibration that reaches them (Wide).");
  v->note = note;
}

static void action(void) { measure(); }

static const gv_mod_t mod = { build, action, 0, 0, 0 };
static const gv_mod_t *init(const gv_api_t *a) { api = a; busy = 0; state = S_NONE; return &mod; }

GV_MODULE_HEADER(filter_header, "Filter Check", "A filter's passband and harmonics", "FILT", 1, init);
