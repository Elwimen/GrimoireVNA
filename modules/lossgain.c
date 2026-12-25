/* GrimoireVNA: Loss/Gain, a module (FR-042, Story 5), from DipStick's overlay-poc Loss / Gain chart (dt_ui.c dt_s21_setup). GPL v3 or later. See CREDITS.md. */
// What gets from PORT 1 to PORT 2 (an attenuator, an amplifier, a cable, a filter) over the range the
// tools share (RANGE): the chart of S21 in dB, the marker's reading, and the highest and lowest. It
// needs a calibration with the THRU step (FR-042) and says so when there is none.
// With the firmware's PORT 2 analysis (analysis/port2.c), linked into the card file too.
#include "gv_mod.h"
#include "port2.h"

#define N 101                                  // chart points (of the 201 swept)

static const gv_api_t *api;
static float db[N];
static uint16_t n;
static uint32_t lo, hi;
static uint8_t k_max, k_min;                   // the chart's highest and lowest points
static uint8_t busy, state;                    // state: S_*
enum { S_NONE, S_DONE, S_NOCAL, S_NOTHRU };
static char mk[48], note[96];

static port2_sweep_t sweep(int points) { return (port2_sweep_t){ points, api->freq, api->s21 }; }
static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *mhz(char *p, uint32_t f) { return cat(api->fmt_fixed(p, f / 1e6f, f >= 100000000u ? 2 : 3), " MHz"); }

static void measure(void) {
  api->range(&lo, &hi);
  busy = 1;
  api->redraw();
  int got = api->sweep(lo, hi, 201);
  busy = 0;
  if (!got) { state = S_NOCAL; return; }
  if (!(api->cal_steps() & 8)) { state = S_NOTHRU; return; }
  port2_sweep_t s = sweep(got);
  k_max = k_min = 0;
  for (int k = 0; k < N; k++) {                // of the points between two drawn, the one furthest from the last: no peak lost
    int i = k * (got - 1) / (N - 1);
    db[k] = port2_db(&s, i);
    for (int j = k ? (k - 1) * (got - 1) / (N - 1) + 1 : 0; j < i; j++) {
      float d = port2_db(&s, j), l = db[k - 1];
      if (__builtin_fabsf(d - l) > __builtin_fabsf(db[k] - l)) db[k] = d;
    }
    if (db[k] > db[k_max]) k_max = (uint8_t)k;
    if (db[k] < db[k_min]) k_min = (uint8_t)k;
  }
  n = N;
  state = S_DONE;
}

static uint32_t at(int k) { return lo + (uint32_t)((uint64_t)(hi - lo) * (unsigned)k / (N - 1)); }

static void build(gv_view_t *v) {
  v->title = "Loss/Gain";
  v->action = busy ? 0 : "MEASURE";
  v->range = !busy;
  if (busy) { v->kind = GV_VIEW_LIST; v->note = "Measuring..."; return; }
  if (state != S_DONE) {
    v->kind = GV_VIEW_LIST;
    v->note = state == S_NOCAL ? "No calibration covers this range. Calibrate the full range, or set a smaller one with RANGE." :
              state == S_NOTHRU ? "PORT 2 needs a calibration with the THRU step: Calibrate again, with a cable from PORT 1 to PORT 2 at the last step." :
              "Connect what you measure between PORT 1 and PORT 2, then MEASURE.";
    return;
  }
  float ymin = db[0], ymax = db[0];
  for (int k = 1; k < n; k++) { if (db[k] < ymin) ymin = db[k]; if (db[k] > ymax) ymax = db[k]; }
  ymin = (float)(int)(ymin - 1.5f); ymax = (float)(int)(ymax + 1.5f);   // whole dB, a margin
  if (ymax - ymin < 4) ymin = ymax - 4;
  v->kind = GV_VIEW_CHART;
  v->series[0] = db; v->n_series = 1; v->points = n;
  v->ymin = ymin; v->ymax = ymax; v->ylabel = "S21 dB";
  v->x_lo = lo; v->x_hi = hi;
  int m = v->marker >= 0 && v->marker < n ? v->marker : n / 2;
  char *p = mhz(mk, at(m));
  p = cat(p, "  ");
  cat(api->fmt_fixed(p, db[m], 2), " dB");
  v->marker_text = mk;
  if (db[k_max] - db[k_min] < 0.05f) cat(note, "The same over the whole range.");
  else {
    p = cat(note, "Highest ");
    p = mhz(cat(api->fmt_fixed(p, db[k_max], 2), " dB at "), at(k_max));
    p = cat(p, ", lowest ");
    cat(mhz(cat(api->fmt_fixed(p, db[k_min], 2), " dB at "), at(k_min)), ".");
  }
  v->note = note;
}

static void action(void) { measure(); }

static const gv_mod_t mod = { build, action, 0, 0, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, range)) return 0;         // an older firmware
  api = a; busy = 0; state = S_NONE; n = 0;
  return &mod;
}

GV_MODULE_HEADER(lossgain_header, "Loss/Gain", "What gets from PORT 1 to PORT 2", "LOSS", 2, init);
