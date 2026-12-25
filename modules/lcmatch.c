/* GrimoireVNA: LC Match, a module (T105, Story 7 scenario 2). GPL v3 or later. */
// Every network of one coil or capacitor in series and one to ground that matches the load on PORT 1
// at one frequency to Settings' reference (50 or 75 ohm). MEASURE reads the load, FREQ sets the
// frequency; it opens on the middle of Antenna Check's band. The first row is the load, the others the networks, named
// from the radio to the antenna; the highlighted one is told in full, with standard (E12) parts and
// the SWR those give.
//   All is worked out against the reference: r + jx the load, g + jb = 1/(r + jx).
//   - The part to ground at the antenna: it makes b into B with g / (g^2 + B^2) = 1, B = +-sqrt(g - g^2),
//     there is one when g <= 1; the series part then takes away the reactance left, -B / g.
//   - The part to ground at the radio: the series part makes x into X = +-sqrt(r - r^2), there is one
//     when r <= 1; the part to ground then takes away the susceptance left, -X / r.
//   So two to four networks. A part the match holds without is left out; what is then the same
//   network twice is given once.
//   - Standard parts: of the E12 values on either side of each part, the two with the lowest SWR together.
// The highlighted network is drawn too, with the standard parts, on a firmware that has gv_view_t.circuit.
// The parts are taken as ideal: real coils lose a little and both have leads.
#include "gv_mod.h"

#define POINTS   21
#define F_MIN    100000u
#define F_MAX    900000000u
#define F_FIRST  14200000u
#define G_MAX    0.98f                         // |gamma| over this (SWR 99): R is too small or large to be read
#define G_DONE   0.0476f                       // under this (SWR 1.1) nothing is to be gained
#define G_SAME   0.01f                         // a part is left out when |gamma| without it stays under this (SWR 1.02)
#define TWO_PI   6.2831853f
#define MAX_NET  4

static const gv_api_t *api;
typedef struct { float xs, bp; uint8_t at_load; } net_t;   // series reactance, susceptance to ground (0: no such part)
static net_t net[MAX_NET];
static uint8_t n_net;
enum { S_NONE, S_BUSY, S_NOCAL, S_BAD, S_MATCHED, S_DONE };
static uint8_t state;
static uint32_t f;                             // Hz
static float z0, r, x, load_swr;               // the reference; the load against it
static char row_l[14], load_v[28], row_v[MAX_NET][28], note[200], cir_v[2][12];
static gv_part_t cir[2];

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static float absf(float v) { return v < 0 ? -v : v; }
static float omega(void) { return TWO_PI * (float)f; }
static float swr(float g) { return g >= 0.998f ? 999.0f : (1 + g) / (1 - g); }

//------------------------------------------------------------------------------
// The networks
//------------------------------------------------------------------------------
// |gamma| the radio sees through a series part xs and one to ground bp
static float through(float xs, float bp, uint8_t at_load) {
  float zr = r, zx = x;
  for (int k = 0; k < 2; k++) {
    if (k == at_load) { zx += xs; continue; }  // the part to ground comes first when it is at the load
    float m = zr * zr + zx * zx, g = zr / m, b = bp - zx / m;
    m = g * g + b * b;
    zr = g / m; zx = -b / m;
  }
  float a = (zr - 1) * (zr - 1) + zx * zx, c = (zr + 1) * (zr + 1) + zx * zx;
  return __builtin_sqrtf(a / c);
}

static void add(float xs, float bp, uint8_t at_load) {
  if (through(0, bp, at_load) < G_SAME) xs = 0;
  else if (through(xs, 0, at_load) < G_SAME) bp = 0;
  if (n_net >= MAX_NET) return;
  // One part alone is the same from either side: only once
  for (int i = 0; i < n_net; i++)
    if ((xs == 0 && net[i].xs == 0) || (bp == 0 && net[i].bp == 0)) return;
  net[n_net++] = (net_t){ xs, bp, at_load };
}

static void solve(void) {
  n_net = 0;
  float m = r * r + x * x, g = r / m, b = -x / m;
  if (g <= 1) {
    float s = __builtin_sqrtf(g - g * g);
    add(s / g, s - b, 1);
    add(-s / g, -s - b, 1);
  }
  if (r <= 1) {
    float s = __builtin_sqrtf(r - r * r);
    add(s - x, s / r, 0);
    add(-s - x, -s / r, 0);
  }
}

//------------------------------------------------------------------------------
// The parts
//------------------------------------------------------------------------------
// A part's value, coils in nH and capacitors in pF, from its reactance or susceptance against the reference, and back
static int is_coil(float v, int ground) { return ground ? v < 0 : v > 0; }
static float value(float v, int ground) {
  float a = absf(v), w = omega();
  if (is_coil(v, ground)) return (ground ? z0 / a : a * z0) / w * 1e9f;
  return (ground ? a / z0 : 1 / (a * z0)) / w * 1e12f;
}
static float back(float val, int coil, int ground) {
  float w = omega();
  if (coil) { float xl = val * 1e-9f * w / z0; return ground ? -1 / xl : xl; }
  float bc = val * 1e-12f * w * z0;
  return ground ? bc : -1 / bc;
}

// The E12 values on either side
static void e12(float v, float out[2]) {
  static const uint8_t e[13] = { 10, 12, 15, 18, 22, 27, 33, 39, 47, 56, 68, 82, 100 };
  float d = 1;
  while (v >= 100 * d && d < 1e9f) d *= 10;
  while (v < 10 * d && d > 1e-4f) d /= 10;
  int i = 0;
  while (i < 11 && v >= e[i + 1] * d) i++;
  out[0] = e[i] * d; out[1] = e[i + 1] * d;
}

typedef struct { float s, p, g; } std_t;       // the series part, the one to ground, |gamma|
static std_t standard(const net_t *t) {
  float s[2] = { 0, 0 }, p[2] = { 0, 0 };
  std_t best = { 0, 0, 2 };
  if (t->xs != 0) e12(value(t->xs, 0), s);
  if (t->bp != 0) e12(value(t->bp, 1), p);
  for (int i = 0; i < 4; i++) {
    float a = s[i & 1], b = p[i >> 1];
    float g = through(t->xs != 0 ? back(a, is_coil(t->xs, 0), 0) : 0, t->bp != 0 ? back(b, is_coil(t->bp, 1), 1) : 0, t->at_load);
    if (g < best.g) best = (std_t){ a, b, g };
  }
  return best;
}

//------------------------------------------------------------------------------
// Measuring
//------------------------------------------------------------------------------
static void measure(void) {
  state = S_BUSY; n_net = 0;
  api->redraw();                               // "Measuring..."
  z0 = api->z_ref();
  // A short sweep around the frequency, averaged
  uint32_t d = f / 10000 + 10, lo = f - d < F_MIN ? F_MIN : f - d, hi = f + d > F_MAX ? F_MAX : f + d;
  int n = api->sweep(lo, hi, POINTS);
  if (!n) { state = S_NOCAL; return; }
  float gr = 0, gi = 0;
  for (int i = 0; i < n; i++) { float re, im; api->s11(i, &re, &im); gr += re; gi += im; }
  gr /= (float)n; gi /= (float)n;
  float m = (1 - gr) * (1 - gr) + gi * gi;
  if (m < 1e-9f) m = 1e-9f;
  r = 50 * (1 - gr * gr - gi * gi) / m / z0;   // S11 is against 50 ohm
  x = 100 * gi / m / z0;
  float a = (r - 1) * (r - 1) + x * x, c = (r + 1) * (r + 1) + x * x, g = __builtin_sqrtf(a / c);
  load_swr = swr(g);
  if (r <= 0 || !(g < G_MAX)) { state = S_BAD; return; }
  if (g < G_DONE) { state = S_MATCHED; return; }
  solve();
  state = S_DONE;
}

//------------------------------------------------------------------------------
// The view
//------------------------------------------------------------------------------
static char *part_text(char *p, float v, int coil, int std) {
  static const char *const unit[2][3] = { { " pF", " nF", " \xC2\xB5" "F" }, { " nH", " \xC2\xB5H", " mH" } };
  int u = 0;
  while (u < 2 && v >= 999.5f) { v /= 1000; u++; }
  int dec = std ? (v < 0.995f ? 2 : v < 9.95f ? 1 : 0) : v < 9.995f ? 2 : v < 99.95f ? 1 : 0;   // E12 has two figures
  return cat(api->fmt_fixed(p, v, dec), unit[coil][u]);
}

// Both parts, from the radio to the antenna, with `between` and, told in full, where each goes
static char *net_text(char *p, const net_t *t, float s, float g, int std, const char *between, int full) {
  int any = 0;
  for (int k = 0; k < 2; k++) {
    int ground = k == t->at_load;              // at the antenna: second
    if ((ground ? t->bp : t->xs) == 0) continue;
    if (any) p = cat(p, between);
    p = part_text(p, ground ? g : s, is_coil(ground ? t->bp : t->xs, ground), std);
    if (full) p = cat(p, ground ? " to ground" : " in series");
    any = 1;
  }
  return p;
}

static const char *name(const net_t *t) {
  static const char *const two[2][2][2] = {    // at_load, series coil, ground coil
    { { "C ground, C series", "L ground, C series" }, { "C ground, L series", "L ground, L series" } },
    { { "C series, C ground", "C series, L ground" }, { "L series, C ground", "L series, L ground" } } };
  int s = is_coil(t->xs, 0), g = is_coil(t->bp, 1);
  if (t->bp == 0) return s ? "L series" : "C series";
  if (t->xs == 0) return g ? "L ground" : "C ground";
  return two[t->at_load][s][g];
}

// The network as a circuit, with the parts s: L1, L2, C1 in the order from the radio
static void draw(gv_view_t *v, const net_t *t, const std_t *s) {
  static const char *const names[2][2] = { { "C1", "C2" }, { "L1", "L2" } };
  int n = 0, count[2] = { 0, 0 };
  for (int k = 0; k < 2; k++) {
    int ground = k == t->at_load;
    float part = ground ? t->bp : t->xs;
    if (part == 0) continue;
    int coil = is_coil(part, ground);
    part_text(cir_v[n], ground ? s->p : s->s, coil, 1);
    cir[n] = (gv_part_t){ coil ? GV_COIL : GV_CAPACITOR, (uint8_t)ground, names[coil][count[coil]++], cir_v[n] };
    n++;
  }
  v->circuit = cir; v->n_circuit = (uint8_t)n;
  v->from = "RADIO"; v->to = "ANTENNA";
}

static void build(gv_view_t *v) {
  v->kind = GV_VIEW_LIST;
  v->title = "LC Match";
  if (state == S_BUSY) { v->note = "Measuring..."; return; }
  v->action = "MEASURE";
  v->key2 = "FREQ";
  char *p = api->fmt_fixed(row_l, (float)(f / 1000) / 1000.0f, f >= 100000000u ? 2 : 3);
  cat(p, " MHz");
  v->rows[0].label = row_l;
  v->n_rows = 1;
  if (state == S_NONE) { v->note = "Connect the antenna to PORT 1 and press MEASURE: every coil and capacitor pair that matches it at this frequency."; return; }
  if (state == S_NOCAL) { v->note = "No calibration covers this frequency. Calibrate for it, or set another one with FREQ."; return; }
  if (state == S_BAD) { v->note = "Cannot be matched: nothing connected, a short, or a part that takes no power."; return; }
  float ro = r * z0, xo = x * z0;
  p = api->fmt_fixed(load_v, ro, ro < 999.5f ? 1 : 0);
  p = cat(p, xo < 0 ? " -j" : " +j");
  cat(api->fmt_fixed(p, absf(xo), absf(xo) < 999.5f ? 1 : 0), " " GV_OHM);
  v->rows[0].value = load_v;
  for (int i = 0; i < n_net; i++) {
    const net_t *t = &net[i];
    net_text(row_v[i], t, t->xs != 0 ? value(t->xs, 0) : 0, t->bp != 0 ? value(t->bp, 1) : 0, 0, "  ", 0);
    v->rows[i + 1].label = name(t);
    v->rows[i + 1].value = row_v[i];
  }
  v->n_rows = (uint8_t)(n_net + 1);
  v->note = note;
  int k = v->sel;
  if (k < 1 || k > n_net) {
    p = api->fmt_fixed(cat(note, "SWR "), load_swr, load_swr < 10 ? 2 : 1);
    cat(p, state == S_MATCHED ? ": already matched, nothing to add." : " without a match. L: coil, C: capacitor. The names go from the radio to the antenna. Turn to one for its circuit.");
    return;
  }
  const net_t *t = &net[k - 1];
  std_t s = standard(t);
  if (api->view_size >= sizeof(gv_view_t)) {
    draw(v, t, &s);
    float g = swr(s.g);
    cat(api->fmt_fixed(cat(note, "Drawn with standard parts, SWR "), g, g < 10 ? 2 : 1), ". The row has the exact values.");
    return;
  }
  p = net_text(cat(note, "From the radio: "), t, t->xs != 0 ? value(t->xs, 0) : 0, t->bp != 0 ? value(t->bp, 1) : 0, 0, ", then ", 1);
  p = net_text(cat(p, ". Standard parts: "), t, s.s, s.p, 1, " and ", 0);
  float sw = swr(s.g);
  p = api->fmt_fixed(cat(p, ", SWR "), sw, sw < 10 ? 2 : 1);
  cat(p, ".");
}

static void typed(uint32_t khz) { f = khz * 1000; state = S_NONE; n_net = 0; }
static void key2(void) { api->keypad("Match at", f / 1000, F_MIN / 1000, F_MAX / 1000, "kHz", typed); }

static const gv_mod_t mod = { build, measure, 0, 0, 0, key2 };
static const gv_mod_t *init(const gv_api_t *a) {
  api = a;
  if (!GV_API_HAS(a, view_size) || a->view_size < offsetof(gv_view_t, circuit)) return 0;   // an older firmware
  uint32_t lo, hi;
  f = a->band(&lo, &hi, 0) ? (lo + (hi - lo) / 2) / 1000 * 1000 : F_FIRST;
  if (f < F_MIN || f > F_MAX) f = F_FIRST;
  state = S_NONE; n_net = 0;
  return &mod;
}

GV_MODULE_HEADER(lcmatch_header, "LC Match", "Coil and capacitor pairs for a match", "LCMA", 2, init);
