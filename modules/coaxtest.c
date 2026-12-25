/* GrimoireVNA: Coax Test, a module (FR-041, Story 5 scenario 2), from DipStick's dt_ui.c Coax Test (dt_cx_open, dt_cx_short) and dt_analyzer.c dt_coaxtest_z0. GPL v3 or later. See CREDITS.md. */
// An unmarked cable's impedance (Z0) and, when its real length is typed in, its velocity factor.
// The cable on PORT 1 is measured with its far end open, then shorted (analysis/cable.h: the
// product of the two impedances is Z0 squared); the open measurement gives the delay, and with the
// real length the velocity factor. Over HF (1.5 to 30 MHz), or the band in use when no calibration
// covers HF.
// With the firmware's cable analysis (analysis/cable.c), linked into the card file too.
#include "gv_mod.h"
#include "cable.h"

#define PTS 201

static const gv_api_t *api;
static float open_g[PTS][2];                   // the open measurement, kept for Z0
static int n_open;
static uint32_t lo, hi;
static cable_result_t cx;
static float z0, len_m;
static uint8_t busy, step, err;                // step: 0 open next, 1 short next, 2 done
enum { E_NONE, E_NOCAL, E_LOADED, E_LONG, E_SHORTED, E_NOSHORT };
static char rv[4][24], note[96];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static void open_s11(int i, float *re, float *im) { *re = open_g[i][0]; *im = open_g[i][1]; }

static int sweep(void) {
  lo = 1500000; hi = 30000000;
  int got = api->sweep(lo, hi, PTS);
  if (!got && api->band(&lo, &hi, 0)) got = api->sweep(lo, hi, PTS);
  return got;
}

static void measure_open(void) {
  busy = 1; err = E_NONE;
  api->redraw();
  int got = sweep();
  busy = 0;
  if (!got) { err = E_NOCAL; return; }
  antenna_sweep_t s = { got, api->freq, api->s11, 0 };
  cable_analyze(&s, lo, hi, &cx);
  if (!(cx.flags & CABLE_VALID)) { err = E_NOCAL; return; }
  if (cx.flags & CABLE_LOADED) { err = E_LOADED; return; }
  if (cx.flags & CABLE_ALIAS) { err = E_LONG; return; }
  if (cx.flags & CABLE_SHORT) { err = E_SHORTED; return; }
  for (int i = 0; i < got; i++) api->s11(i, &open_g[i][0], &open_g[i][1]);
  n_open = got;
  step = 1;
}

static void measure_short(void) {
  busy = 1; err = E_NONE;
  api->redraw();
  int got = api->sweep(lo, hi, PTS);
  busy = 0;
  if (got != n_open) { err = E_NOCAL; return; }
  antenna_sweep_t o = { n_open, api->freq, open_s11, 0 }, s = { got, api->freq, api->s11, 0 };
  cable_result_t c;
  cable_analyze(&s, lo, hi, &c);
  float z = cable_z0(&o, &s);
  if (!(c.flags & CABLE_SHORT) || z <= 0) { err = E_NOSHORT; return; }
  z0 = z;
  step = 2;
}

static bool feet(void) { return api->units() == 1; }
static void typed(uint32_t v) { len_m = feet() ? v * 0.0254f : v / 100.0f; }   // inches or centimetres

static void build(gv_view_t *v) {
  v->kind = GV_VIEW_LIST;
  v->title = "Coax Test";
  v->action = busy ? 0 : step == 0 ? "OPEN" : step == 1 ? "SHORT" : "LENGTH";
  if (busy) { v->note = "Measuring..."; return; }
  int r = 0;
  if (step == 2) {
    cat(api->fmt_fixed(rv[0], z0, 1), " " GV_OHM);
    v->rows[r++] = (gv_row_t){ "Z0", rv[0], 0, 0, 0 };
  }
  if (step >= 1) {
    cat(api->fmt_fixed(rv[1], cx.delay * 1e9f / 2, 2), " ns");
    v->rows[r++] = (gv_row_t){ "Delay, one way", rv[1], 0, 0, 0 };
  }
  if (step == 2 && len_m > 0) {
    float vf = cable_vf(&cx, len_m);
    api->fmt_fixed(rv[2], vf, 2);
    v->rows[r++] = (gv_row_t){ "Velocity factor", rv[2], vf >= 0.5f && vf <= 0.99f, vf < 0.3f || vf > 1.0f, 0 };
    cat(api->fmt_fixed(rv[3], feet() ? len_m / 0.3048f : len_m, 2), feet() ? " ft" : " m");
    v->rows[r++] = (gv_row_t){ "Real length", rv[3], 0, 0, 0 };
  }
  v->n_rows = (uint8_t)r;
  static const char *const why[] = { "", "No calibration covers HF or the band in use. Calibrate first.",
    "Most of the signal is absorbed: is the far end really open?", "The cable is too long for this sweep.",
    "The far end reads shorted: open it, then OPEN again.", "The far end does not read shorted: short it, then SHORT again." };
  if (err) { v->note = why[err]; return; }
  v->note = step == 0 ? "Connect the cable to PORT 1 with its far end open, then OPEN." :
            step == 1 ? "Now short the far end, then SHORT." :
            len_m > 0 ? "LENGTH to type another length. Another cable: BACK, then Coax Test again." :
                        "Type the cable's real length (LENGTH) for its velocity factor.";
  (void)note;
}

static void action(void) {
  if (step == 0) measure_open();
  else if (step == 1) measure_short();
  else api->keypad(feet() ? "Length, inches" : "Length, cm", 0, 1, 99999, feet() ? "in" : "cm", typed);
}

static const gv_mod_t mod = { build, action, 0, 0, 0 };
static const gv_mod_t *init(const gv_api_t *a) {
  if (!GV_API_HAS(a, units)) return 0;         // an older firmware
  api = a; busy = 0; step = 0; err = 0; len_m = 0;
  return &mod;
}

GV_MODULE_HEADER(coax_header, "Coax Test", "A cable's Z0 and velocity factor", "COAX", 1, init);
