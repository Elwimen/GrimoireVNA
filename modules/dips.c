/* Modified for GrimoireVNA: moved from DipStick modules/dips.c (ae8c9b8); ported to Module API v1 (gv_, the list view, id DIPS) for T101. See CREDITS.md. */
/*
 * Dip Finder: every dip in the range the tools share (RANGE), deepest first, as a list. For antennas
 * with more than one resonance (multiband, traps), and with a small loop on PORT 1 as a
 * dip meter for coils, traps and tuned circuits.
 * GPL v3 or later, same as NanoVNA-D.
 */
#include "gv_mod.h"

#define POINTS  201
#define MAX_DIP 6
#define MIN_RL  0.5f        // |gamma| under this (return loss over 6 dB) counts as a dip

static const gv_api_t *api;
static struct { uint32_t f; float g, re, im; } dip[MAX_DIP];
static uint8_t n_dip, busy, scanned;
static const char *why;     // why there is nothing to show
static char row_l[MAX_DIP][14], row_v[MAX_DIP][10], note[64];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *mhz(char *p, uint32_t f) { return api->fmt_fixed(p, f / 1e6f, f >= 100000000 ? 2 : 3); }
static float swr(float g) { return g >= 0.999f ? 999.0f : (1 + g) / (1 - g); }

// Keep the MAX_DIP deepest local minima of |gamma|
static void add_dip(uint32_t f, float g, float re, float im) {
  int i;
  if (n_dip < MAX_DIP) i = n_dip++;
  else if (dip[MAX_DIP - 1].g <= g) return;        // full, and shallower than all of them
  else i = MAX_DIP - 1;
  for (; i > 0 && dip[i - 1].g > g; i--) dip[i] = dip[i - 1];
  dip[i].f = f; dip[i].g = g; dip[i].re = re; dip[i].im = im;
}

// The range in parts of up to a decade, each swept with all the points: over a wide range one sweep's
// points lie too far apart for a narrow dip
static uint32_t part_end(uint32_t f, uint32_t hi) {
  uint32_t d = 1000;
  while (d <= f && d < 1000000000u) d *= 10;
  return d > hi || hi - d < d / 5 ? hi : d;
}

static void scan(void) {
  uint32_t lo, hi;
  n_dip = 0; scanned = 0; why = 0;
  api->range(&lo, &hi);
  busy = 1;
  api->redraw();                                   // "Measuring..."
  for (uint32_t a = lo, b; a < hi; a = b) {
    b = part_end(a, hi);
    int n = api->sweep(a, b, POINTS);
    if (!n) { busy = 0; n_dip = 0; why = "No calibration covers this range. Calibrate the full range, or set a smaller one with RANGE."; return; }
    float prev = 2.0f, cur = 2.0f, cre = 0, cim = 0;
    for (int i = 0; i <= n; i++) {
      float re = 0, im = 0, g = 2.0f;              // past the end: higher than any real point
      if (i < n) { api->s11(i, &re, &im); g = __builtin_sqrtf(re * re + im * im); }
      // A part's first and last points count only at the range's own ends: between parts the curve goes on
      int seam = (i == 1 && a > lo) || (i == n && b < hi);
      if (i >= 1 && !seam && cur < prev && cur <= g && cur < MIN_RL) add_dip(api->freq(i - 1), cur, cre, cim);
      prev = cur; cur = g; cre = re; cim = im;
    }
  }
  busy = 0;
  scanned = 1;
  if (!n_dip) why = "No dip: nothing resonates in this range.";
}

static void build(gv_view_t *v) {
  v->kind = GV_VIEW_LIST;
  v->title = "Dip Finder";
  v->action = busy ? 0 : "SCAN";
  v->range = !busy;
  for (int i = 0; i < n_dip; i++) {
    cat(mhz(row_l[i], dip[i].f), " MHz");
    float s = swr(dip[i].g);
    api->fmt_fixed(row_v[i], s, s < 10 ? 2 : 1);
    v->rows[i].label = row_l[i];
    v->rows[i].value = row_v[i];
    v->rows[i].good = s <= 1.5f;
    v->rows[i].warn = s > 3.0f;
    v->rows[i].rating = s <= 1.2f ? 5 : s <= 1.5f ? 4 : s <= 2.0f ? 3 : s <= 3.0f ? 2 : 1;
  }
  v->n_rows = n_dip;
  if (busy) { v->note = "Measuring..."; return; }
  if (why) { v->note = why; return; }
  if (!scanned) {
    uint32_t lo, hi;
    api->range(&lo, &hi);
    char *p = mhz(cat(note, "Press SCAN to find the dips from "), lo);
    cat(mhz(cat(p, " to "), hi), " MHz.");
    v->note = note;
    return;
  }
  // The highlighted dip: its impedance, Z = 50 (1 + gamma) / (1 - gamma)
  const int k = v->sel < n_dip ? v->sel : 0;
  const float re = dip[k].re, im = dip[k].im, d = (1 - re) * (1 - re) + im * im;
  float r = d > 1e-9f ? 50 * (1 - re * re - im * im) / d : 9999, x = d > 1e-9f ? 100 * im / d : 0;
  if (x > -0.5f && x < 0.5f) x = 0;                // no "-j0"
  char *p = cat(mhz(note, dip[k].f), " MHz: Z ");
  p = api->fmt_fixed(p, r, 0);
  p = cat(p, x < 0 ? " -j" : " +j");
  p = cat(api->fmt_fixed(p, x < 0 ? -x : x, 0), " " GV_OHM);
  cat(p, ".");
  v->note = note;
}

static void action(void) { scan(); }

static const gv_mod_t mod = { build, action, 0, 0, 0, 0 };

static const gv_mod_t *init(const gv_api_t *a) {
  api = a;
  if (!GV_API_HAS(a, range)) return 0;               // a firmware without range()
  n_dip = busy = scanned = 0; why = 0;
  return &mod;
}

GV_MODULE_HEADER(dips_header, "Dip Finder", "Every dip in the range", "DIPS", 2, init);
