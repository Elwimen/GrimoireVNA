/* GrimoireVNA simulator: a module that uses every part of the module view (T093). GPL v3 or later. */
// Built for the PC like the kit's modules (GV_MOD_HOST), listed as built in: three rows whose values
// the keypad sets (select), and an action key that steps through the views, list, big number and
// chart, so the coverage walk reaches every function of ui/screens/module_view.c.
#include "gv_mod.h"

static const gv_api_t *api;
static uint8_t kind, picked;
static uint32_t val[3] = { 10, 220, 47 };
static char vs[3][12], big[12], mk_text[40];
static float series[2][51];

static void done(uint32_t v) { val[picked] = v; }

static void build(gv_view_t *v) {
  static const char *const labels[3] = { "C", "L", "R" };
  v->kind = kind;
  v->title = "Test module";
  v->action = kind == GV_VIEW_LIST ? "BIG" : kind == GV_VIEW_BIG ? "CHART" : "LIST";
  for (int i = 0; i < 3; i++) {
    api->fmt_uint(vs[i], val[i]);
    v->rows[i] = (gv_row_t){ labels[i], vs[i], i == 0, i == 2, (uint8_t)(i + 2) };
  }
  v->n_rows = 3;
  v->note = "Push on a row to type its value.";
  static const gv_part_t parts[] = { { GV_RESISTOR, 0, "R1", "47 " GV_OHM }, { GV_CAPACITOR, 1, "C1", "220 pF" },
                                     { GV_COIL, 0, "L1", "10 nH" }, { GV_RESISTOR, 1, "R2", "4700 " GV_OHM } };
  v->circuit = parts; v->n_circuit = 4; v->from = "IN"; v->to = "OUT";
  if (kind == GV_VIEW_BIG) {
    api->fmt_fixed(big, (float)val[2] + 0.3f, 1);
    v->big_label = "R"; v->big_value = big; v->big_unit = GV_OHM; v->big_rating = 4;
    v->note = "The big view, with its detail rows.";
  } else if (kind == GV_VIEW_CHART) {
    for (int i = 0; i < 51; i++) {
      float x = (float)(i - 25) / 25.0f;
      series[0][i] = 1.0f + 4.0f * x * x;
      series[1][i] = 2.0f + 2.0f * x * x;
    }
    v->series[0] = series[0]; v->series[1] = series[1]; v->n_series = 2; v->points = 51;
    v->ymin = 1; v->ymax = 5; v->ylabel = "SWR"; v->x_lo = 14000000; v->x_hi = 14350000;
    int m = v->marker >= 0 && v->marker < 51 ? v->marker : 25;
    char *p = api->fmt_fixed(mk_text, (14000000 + 7000.0f * (float)m) / 1e6f, 3);
    *p++ = ' '; p = api->fmt_fixed(p, series[0][m], 2);
    v->marker_text = mk_text;
    v->note = "The chart view: the marker follows the jog.";
  }
}

static void action(void) { kind = (uint8_t)((kind + 1) % 3); }
static void select(int row) { picked = (uint8_t)row; api->keypad("Value", val[row], 0, 9999, "", done); }

static const gv_mod_t mod = { build, action, select, 0, 0 };
static const gv_mod_t *init(const gv_api_t *a) { api = a; kind = 0; return &mod; }

GV_MODULE_HEADER(testmod_header, "Test module", "Every view of the module screen", "TEST", 1, init);
