/* GrimoireVNA: host test of Generator, modules/siggen.c (owner, 2027-01-01). GPL v3 or later. */
// What the module asks of the firmware, slot by slot of 250 us: the rate, the shift, the shape, the key, and
// the crystal's error taken off. The registers the firmware makes of it: test_si5351.c.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/siggen.c"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static int silent; static uint32_t on_f, ticks_ms; static int on_drive; static int32_t ppb;
static void (*typed)(uint32_t); static uint32_t k_lo, k_hi;
static uint32_t t_tx(uint32_t f, int d) { CHECK(!f || (d >= -1 && d < 4), "drive"); on_f = d < 0 ? 0 : f; silent = f && d < 0; on_drive = d; return f; }
#define PLAYED 40000
static int32_t out[PLAYED]; static int n_out;
static int t_play(int32_t (*nx)(uint32_t)) { for (n_out = 0; n_out < PLAYED; n_out++) if ((out[n_out] = nx((uint32_t)n_out)) == GV_TX_END) return 1; return 0; }
static void t_tick(uint32_t ms) { ticks_ms = ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static char *t_fixed(char *p, float v, int d) { return p + sprintf(p, "%.*f", d, v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return ppb; }
static void t_pad(const char *q, uint32_t now, uint32_t lo, uint32_t hi, const char *u, void (*done)(uint32_t)) { (void)q; (void)u; CHECK(now >= lo && now <= hi, "%s: %u in %u..%u", q, now, lo, hi); typed = done; k_lo = lo; k_hi = hi; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .fmt_fixed = t_fixed, .keypad = t_pad, .clock_ppb = t_ppb, .tx = t_tx, .tx_play = t_play };
static void enter(int row, uint32_t v) { pick(row); CHECK(v >= k_lo && v <= k_hi, "row %d: %u in %u..%u", row, v, k_lo, k_hi); typed(v); }
static int turns(void) { int n = 0; for (int i = 1; i < n_out; i++) n += (out[i] > out[i - 1]) && (i < 2 || out[i - 1] <= out[i - 2]); return n; }

int main(void) {
  CHECK(siggen_header_init(&t_api) != 0, "starts");
  CHECK(ticks_ms, "asks for a tick"); tick(); CHECK(silent && !on_f && !ticks_ms, "silent from the start, no sweep either");
  enter(R_FREQ, 14074000); CHECK(on_f == 0, "nothing goes out before ON");
  action(); tick(); CHECK(on_f == 14074000 && n_out == 1 && out[0] == 0 && ticks_ms == 0, "a carrier: set once");
  ppb = 1370; action(); CHECK(on_f == 0 && silent, "OFF: silent"); action(); tick(); CHECK(out[0] == -19281, "a crystal 1.37 ppm fast: %d mHz", out[0]);
  ppb = 0; pick(R_LEVEL); CHECK(on_drive == 1 && on_f, "the drive, while on");
  pick(R_MOD); enter(R_RATE, 10); tick();
  int off = 0, edges = 0; for (int i = 0; i < n_out; i++) { off += out[i] == GV_TX_OFF; edges += i && (out[i] == GV_TX_OFF) != (out[i - 1] == GV_TX_OFF); }
  CHECK(abs(off - PLAYED / 2) < 3 && edges == 199, "on and off 10 times a second: %d off, %d edges", off, edges);
  pick(R_MOD); enter(R_SHIFT, 85); enter(R_RATE, 45); tick();
  int up = 0; for (int i = 0; i < n_out; i++) { CHECK(out[i] == 85000 || out[i] == -85000, "FSK: %d", out[i]); up += out[i] > 0; }
  CHECK(turns() >= 448 && turns() <= 451 && abs(up - PLAYED / 2) < 60, "FSK at 45 Hz for 10 s: %d, %d up", turns(), up);
  pick(R_MOD); enter(R_SHIFT, 5000); enter(R_RATE, 100); tick();
  double worst = 0; for (int i = 0; i < n_out; i++) { double e = fabs(out[i] - 5e6 * sin(2 * M_PI * i * 100 / 4000)); if (e > worst) worst = e; }
  CHECK(worst < 5e6 * 0.002, "FM: a sine, %.0f mHz off at most", worst); printf("  FM 5 kHz: at most %.1f Hz from a true sine\n", worst / 1000);
  pick(R_MOD); enter(R_FREQ, 10000); CHECK(shift == 1000, "low down: a smaller shift");
  gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(strlen(note) < sizeof note && !strcmp(rv[0], "0.010 000 MHz"), "view: %s", rv[0]);
  mod.leave(); CHECK(on_f == 0 && !silent, "left: as it was");
  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
