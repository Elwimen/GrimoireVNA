/* GrimoireVNA: Choke Check, a built-in module (FR-042, Story 5 scenario 4), from DipStick's overlay-poc dt_ui.c dt_choke_measure. GPL v3 or later. See CREDITS.md. */
// How much a common-mode choke blocks on every HF band: the choke between the two centre pins is an
// impedance Z in series in a 100 ohm loop, so S21 = 100 / (100 + Z) (port2.h port2_choke_z). One
// sweep over HF, 160m to 10m, whatever band is in use; each band's row at its middle: the blocking
// in dB and in ohms, with a rating (30 dB is about 3 k ohm, a good choke).
// Built in only: it uses the firmware's PORT 2 analysis and band tables (text ids, the region).
#include "gv_mod.h"
#include "port2.h"
#include "bands.h"
#include "settings.h"
#include "text.h"

static const gv_api_t *api;
static float blk[GV_ROWS], zo[GV_ROWS];
static uint8_t nb, busy, state;
enum { S_NONE, S_DONE, S_NOCAL, S_NOTHRU };
static char rv[GV_ROWS][20];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static int first(void) { return band_group_first(BAND_GROUP_HF); }
static int count(void) { int n = band_group_count(BAND_GROUP_HF); return n < GV_ROWS ? n : GV_ROWS; }
static uint32_t mid(int b) { return band_lo(b, settings.itu_region) / 2 + band_hi(b, settings.itu_region) / 2; }

static void measure(void) {
  uint32_t lo = band_lo(first(), settings.itu_region), hi = band_hi(first() + count() - 1, settings.itu_region);
  busy = 1;
  api->redraw();
  int got = api->sweep(lo, hi, 201);
  busy = 0;
  if (!got) { state = S_NOCAL; return; }
  if (!(api->cal_steps() & 8)) { state = S_NOTHRU; return; }
  port2_sweep_t s = { got, api->freq, api->s21 };
  nb = (uint8_t)count();
  for (int k = 0; k < nb; k++) {
    uint32_t c = mid(first() + k);
    blk[k] = -port2_db_at(&s, c);
    int i = (int)((uint64_t)(c - lo) * (unsigned)(got - 1) / (hi - lo));
    float re, im;
    api->s21(i, &re, &im);
    zo[k] = port2_choke_z(re, im);
  }
  state = S_DONE;
}

static uint8_t rate(float z) { return z >= 5000 ? 5 : z >= 3000 ? 4 : z >= 1000 ? 3 : z >= 500 ? 2 : 1; }

static void build(gv_view_t *v) {
  v->kind = GV_VIEW_LIST;
  v->title = "Choke Check";
  v->action = busy ? 0 : "MEASURE";
  if (busy) { v->note = "Measuring..."; return; }
  if (state != S_DONE) {
    v->note = state == S_NOCAL ? "No calibration covers HF (160m to 10m). Calibrate HF first." :
              state == S_NOTHRU ? "PORT 2 needs a calibration with the THRU step: Calibrate HF again, with a cable from PORT 1 to PORT 2 at the last step." :
              "Connect the choke between the centre pins of PORT 1 and PORT 2, then MEASURE.";
    return;
  }
  for (int k = 0; k < nb; k++) {
    char *p = api->fmt_fixed(rv[k], blk[k], 0);
    p = cat(p, " dB ");
    if (zo[k] >= 1000) p = cat(api->fmt_fixed(p, zo[k] / 1000, 1), " k");
    else p = cat(api->fmt_fixed(p, zo[k], 0), " ");
    cat(p, GV_OHM);
    v->rows[k] = (gv_row_t){ text((text_id_t)band_name(first() + k)), rv[k], zo[k] >= 3000, zo[k] < 1000, rate(zo[k]) };
  }
  v->n_rows = nb;
  v->note = "More is better: 30 dB down is about 3 k" GV_OHM ", a good choke.";
}

static void action(void) { measure(); }

static const gv_mod_t mod = { build, action, 0, 0, 0 };
static const gv_mod_t *init(const gv_api_t *a) { api = a; busy = 0; state = S_NONE; return &mod; }

GV_MODULE_HEADER(choke_header, "Choke Check", "A choke's blocking on every HF band", "CHOK", 1, init);
