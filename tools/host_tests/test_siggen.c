/* GrimoireVNA: host test of Generator, modules/siggen.c (owner, 2027-01-01). GPL v3 or later. */
// What the module asks of the firmware, slot by slot of 250 us: the rate, the shift, the shape, the key, and
// the crystal's error taken off. The registers the firmware makes of it: test_si5351.c.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/siggen.c"
#include "card.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static int silent; static uint32_t on_f, ticks_ms; static int on_drive; static int32_t ppb;
static void (*typed)(uint32_t); static uint32_t k_lo, k_hi;
static uint32_t t_tx(uint32_t f, int d) { CHECK(!f || (d >= -1 && d < 4), "drive"); on_f = d < 0 ? 0 : f; silent = f && d < 0; on_drive = d; return f; }
#define PLAYED 40000
static int32_t out[PLAYED]; static int n_out;
static int t_play(int32_t (*nx)(uint32_t)) { for (n_out = 0; n_out < PLAYED; n_out++) if ((out[n_out] = nx((uint32_t)n_out)) == GV_TX_END) return 1; return 0; }
#define LONG 2000000
static int32_t longo[LONG]; static int n_long;
static int t_play_long(int32_t (*nx)(uint32_t)) { for (n_long = 0; n_long < LONG; n_long++) if ((longo[n_long] = nx((uint32_t)n_long)) == GV_TX_END) return 1; return 0; }
static void t_tick(uint32_t ms) { ticks_ms = ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return ppb; }
static void t_pad(const char *q, uint32_t now, uint32_t lo, uint32_t hi, const char *u, void (*done)(uint32_t)) { (void)q; (void)u; CHECK(now >= lo && now <= hi, "%s: %u in %u..%u", q, now, lo, hi); typed = done; k_lo = lo; k_hi = hi; }
static const char *to_type = ""; static void t_text(const char *q, char *b, int n, void (*done)(void)) { (void)q; snprintf(b, (size_t)n, "%s", to_type); done(); }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .fmt_fixed = t_fixed, .keypad = t_pad, .clock_ppb = t_ppb, .text = t_text, .tx = t_tx, .tx_play = t_play, CARD_API };
static void look(void) { gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(v.n_rows <= GV_ROWS && strlen(note) < sizeof note, "the view"); for (int i = 0; i < R_N; i++) CHECK(strlen(rv[i]) < sizeof rv[i], "row %d", i); }
static void push(int r) { look(); for (int i = 0; i < n_rows; i++) if (row_at[i] == r) { pick(i); return; } CHECK(0, "no row %d", r); }
static void choose(int m) { push(R_MOD); look(); CHECK(choosing, "a list of them"); pick(m); CHECK(!choosing && mod_ == m, "chosen"); }
static void enter(int row, uint32_t v) { push(row); CHECK(v >= k_lo && v <= k_hi, "row %d: %u in %u..%u", row, v, k_lo, k_hi); typed(v); }
static int turns(void) { int n = 0; for (int i = 1; i < n_out; i++) n += (out[i] > out[i - 1]) && (i < 2 || out[i - 1] <= out[i - 2]); return n; }

int main(void) {
  CHECK(siggen_header_init(&t_api) != 0, "starts");
  CHECK(ticks_ms, "asks for a tick"); tick(); CHECK(silent && !on_f && !ticks_ms, "silent from the start, no sweep either");
  enter(R_FREQ, 14074000); CHECK(on_f == 0, "nothing goes out before ON");
  action(); tick(); CHECK(on_f == 14074000 && n_out == 1 && out[0] == 0 && ticks_ms == 0, "a carrier: set once");
  ppb = 1370; action(); CHECK(on_f == 0 && silent, "OFF: silent"); action(); tick(); CHECK(out[0] == -19281, "a crystal 1.37 ppm fast: %d mHz", out[0]);
  ppb = 0; push(R_LEVEL); CHECK(on_drive == 1 && on_f, "the drive, while on");
  choose(M_KEY); enter(R_RATE, 10); tick();
  int off = 0, edges = 0; for (int i = 0; i < n_out; i++) { off += out[i] == GV_TX_OFF; edges += i && (out[i] == GV_TX_OFF) != (out[i - 1] == GV_TX_OFF); }
  CHECK(abs(off - PLAYED / 2) < 3 && edges == 199, "on and off 10 times a second: %d off, %d edges", off, edges);
  choose(M_FSK); enter(R_SHIFT, 85); enter(R_RATE, 45); tick();
  int up = 0; for (int i = 0; i < n_out; i++) { CHECK(out[i] == 85000 || out[i] == -85000, "FSK: %d", out[i]); up += out[i] > 0; }
  CHECK(turns() >= 448 && turns() <= 451 && abs(up - PLAYED / 2) < 60, "FSK at 45 Hz for 10 s: %d, %d up", turns(), up);
  choose(M_FM); enter(R_SHIFT, 5000); enter(R_RATE, 100); tick();
  double worst = 0; for (int i = 0; i < n_out; i++) { double e = fabs(out[i] - 5e6 * sin(2 * M_PI * i * 100 / 4000)); if (e > worst) worst = e; }
  CHECK(worst < 5e6 * 0.002, "FM: a sine, %.0f mHz off at most", worst); printf("  FM 5 kHz: at most %.1f Hz from a true sine\n", worst / 1000);
  // Morse: what is sent, read back; key down: the tone or the carrier, as the mode says
  static const char *const say[] = { "CQ CQ DE SP9ABC/P K", "THE QUICK BROWN FOX JUMPS OVER 13", "1234567890 /?.-", "E", "000000000000000000000000000000000000" };
  for (int m = M_CW; m <= M_CW_AM; m++) for (int s = 0; s < 5; s++) for (int w = 12; w <= 60; w += 24) {
    choose(m); if (loop) push(R_LOOP);
    to_type = say[s]; push(R_TEXT); enter(R_WPM, (uint32_t)w);
    if (m != M_CW) enter(R_TONE, 800);
    if (m == M_CW_FM) enter(R_SHIFT, 3000);
    if (!state_on) action();
    static char got[80]; int gn = 0, c = 1, dot = 4800 / w, run = 0, was = -1, ends = 0; n_long = 0;
    ends = t_play_long(next); CHECK(ends, "sent once: it ends");
    for (int i = 0; i <= n_long; i++) {
      // the key from what goes out: over 3 ms anything but the plain carrier (CW: the carrier)
      int down = 0; if (i < n_long) { if (m == M_CW) down = longo[i] != GV_TX_OFF; else for (int k = i - 2; k <= i + 2; k++) if (k >= 0 && k < n_long && longo[k] != 0) down = 1; }
      if (i == n_long) down = !was;
      if (down == was) { run++; continue; }
      double u = (double)run / dot;
      if (was == 1) c = c << 1 | (u > 2);
      if (was == 0 && u > 2) { for (int k = 0; k < 40; k++) if (c == code[k]) got[gn++] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?.-"[k]; c = 1; if (u > 5) got[gn++] = ' '; }
      if (was == 1) CHECK(fabs(u - 1) < 0.08 || fabs(u - 3) < 0.08, "a dot or a dash: %.2f", u);
      was = down; run = 1;
    }
    while (gn && got[gn - 1] == ' ') gn--;
    got[gn] = 0; CHECK(!strcmp(got, say[s]), "%s at %d WPM: read '%s', not '%s'", mods[m], w, got, say[s]);
    if (m == M_CW && s == 0 && w == 12) printf("  Morse: '%s' at %d WPM, %.1f s\n", got, w, n_long / 4000.);
    if (m == M_CW_FM) { int hi = 0; for (int i = 0; i < n_long; i++) { CHECK(longo[i] != GV_TX_OFF, "the carrier stays"); if (longo[i] > hi) hi = longo[i]; } CHECK(hi > 2840000 && hi <= 3003000, "3 kHz of FM, five points a turn: %d", hi); }
    if (n_long < PLAYED) { tick(); CHECK(!state_on && silent, "sent: silent again"); }
  }
  to_type = "PARIS"; choose(M_CW); push(R_TEXT); enter(R_WPM, 20); CHECK(n_bits == 50, "PARIS is 50 dots: %d", n_bits);
  push(R_LOOP); CHECK(!t_play_long(next), "on and on");
  choose(M_FSK); enter(R_FREQ, 10000); CHECK(shift == 1000, "low down: a smaller shift");
  gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(strlen(note) < sizeof note && !strcmp(rv[0], "0.010 000 MHz"), "view: %s", rv[0]);
  mod.leave(); CHECK(on_f == 0 && !silent, "left: as it was");
  mod.leave(); freq = 7030000; mod_ = M_CW; strcpy(words, "KEPT"); wpm = 22;
  CARD_TEST(mod, siggen_header_init, &t_api, freq == 7030000 && mod_ == M_CW && !strcmp(words, "KEPT") && wpm == 22 && !state_on, (freq = 1, words[0] = 0));
  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
