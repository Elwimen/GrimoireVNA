/* GrimoireVNA: Loss/Gain, a built-in module (FR-042, Story 5), from DipStick's overlay-poc Loss / Gain chart (dt_ui.c dt_s21_setup). GPL v3 or later. See CREDITS.md. */
// What gets from PORT 1 to PORT 2 (an attenuator, an amplifier, a cable, a filter) over the band in
// use as Antenna Check sweeps it: the chart of S21 in dB, the marker's reading, and the mean on the
// band. It needs a calibration with the THRU step (FR-042) and says so when there is none.
// Built in only: it uses the firmware's PORT 2 analysis (analysis/port2.c) and band tables.
#include "gv_mod.h"
#include "port2.h"
#include "bands.h"

#define N 101                                  // chart points (of the 201 swept)

static const gv_api_t *api;
static float db[N];
static uint16_t n;
static uint32_t lo, hi, blo, bhi;
static float band_db;
static uint8_t busy, state;                    // state: S_*
enum { S_NONE, S_DONE, S_NOBAND, S_NOCAL, S_NOTHRU };
static char mk[48], note[96];
static const char *band;

static port2_sweep_t sweep(int points) { return (port2_sweep_t){ points, api->freq, api->s21 }; }
static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *mhz(char *p, uint32_t f) { return cat(api->fmt_fixed(p, f / 1e6f, f >= 100000000u ? 2 : 3), " MHz"); }

static void measure(void) {
  if (!api->band(&blo, &bhi, &band)) { state = S_NOBAND; return; }
  band_sweep_edges(blo, bhi, 600, 2700000000u, &lo, &hi);   // as Antenna Check sweeps it
  busy = 1;
  api->redraw();
  int got = api->sweep(lo, hi, 201);
  busy = 0;
  if (!got) { state = S_NOCAL; return; }
  if (!(api->cal_steps() & 8)) { state = S_NOTHRU; return; }
  port2_sweep_t s = sweep(got);
  for (int k = 0; k < N; k++) db[k] = port2_db(&s, k * (got - 1) / (N - 1));
  n = N;
  band_db = 0;
  for (int k = 0; k < 5; k++) band_db += port2_db_at(&s, blo + (uint32_t)((uint64_t)(bhi - blo) * (unsigned)k / 4)) / 5;
  state = S_DONE;
}

static void build(gv_view_t *v) {
  v->title = "Loss/Gain";
  v->action = busy ? 0 : "MEASURE";
  if (busy) { v->kind = GV_VIEW_LIST; v->note = "Measuring..."; return; }
  if (state != S_DONE) {
    v->kind = GV_VIEW_LIST;
    v->note = state == S_NOBAND ? "Pick a band in Antenna Check first." :
              state == S_NOCAL ? "No calibration covers this band. Calibrate it first." :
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
  char *p = mhz(mk, lo + (uint32_t)((uint64_t)(hi - lo) * (unsigned)m / (n - 1)));
  p = cat(p, "  ");
  cat(api->fmt_fixed(p, db[m], 2), " dB");
  v->marker_text = mk;
  p = cat(note, band_db <= 0 ? "Loss on " : "Gain on ");
  p = cat(p, band ? band : "the band");
  p = cat(p, ": ");
  cat(api->fmt_fixed(p, band_db <= 0 ? -band_db : band_db, 2), " dB (the mean over the band).");
  v->note = note;
}

static void action(void) { measure(); }

static const gv_mod_t mod = { build, action, 0, 0, 0 };
static const gv_mod_t *init(const gv_api_t *a) { api = a; busy = 0; state = S_NONE; n = 0; return &mod; }

GV_MODULE_HEADER(lossgain_header, "Loss/Gain", "What gets from PORT 1 to PORT 2", "LOSS", 1, init);
