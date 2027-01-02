/* GrimoireVNA: host test of Digital, modules/digital.c, and of third_party/ft8_lib (owner, 2027-01-02). GPL v3 or later. */
// The tones read back: sync patterns, the code's 83 parity checks (a table of their own, ft8_check.h), the CRC, the 77
// bits to text by an unpacker written for this test; then the module: its steps give these tones, it starts half a
// second into a slot, and waits for the right one. FT8 as SDRangel reads it: tools/sdr/check.py.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/digital.c"
#include "card.h"
#include "ft8_check.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static unsigned long long take_(const uint8_t *b, int at, int n) { unsigned long long v = 0; while (n--) v = v << 1 | b[at++]; return v; }
static void call_(char *o, uint32_t v, int kind) {
  uint32_t n = v >> 1; if (n == 2) { strcpy(o, "CQ"); return; }
  if (n >= 1003 && n < 1003 + 532000) { char t[5] = ""; int k = 4; for (n -= 1003; n; n /= 27) t[--k] = (char)('A' - 1 + n % 27); sprintf(o, "CQ %s", t + k); return; }
  n -= 2063592u + 4194304u; if (n >= 37u * 36 * 10 * 27 * 27 * 27) { strcpy(o, "?"); return; }   // random bits: no call
  static const char A[] = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"; char c[7]; c[6] = 0;
  for (int i = 5; i > 2; i--) { c[i] = n % 27 ? (char)('A' - 1 + n % 27) : ' '; n /= 27; } c[2] = (char)('0' + n % 10); n /= 10; c[1] = A[1 + n % 36]; c[0] = A[n / 36];
  char *q = c; while (*q == ' ') q++; int e = (int)strlen(q); while (e && q[e - 1] == ' ') q[--e] = 0; sprintf(o, "%s%s", q, v & 1 ? kind == 2 ? "/P" : "/R" : ""); }
// What the tones say; 0 when a check fails
static int read_(const uint8_t *t, int four, char *out) {
  static const char *const s4[4] = { "0132", "1023", "2310", "3201" }; uint8_t b[174]; int at = 0;
  for (int i = 0; i < (four ? 105 : 79); i++) {
    if (four) { if (i == 0 || i == 104) continue; if ((i - 1) % 33 < 4) { if (t[i] != s4[(i - 1) / 33][(i - 1) % 33] - '0') return 0; continue; } int g = t[i] == 2 ? 3 : t[i] == 3 ? 2 : t[i]; b[at++] = g >> 1; b[at++] = g & 1; }
    else { if (i % 36 < 7) { if (t[i] != "3140652"[i % 36] - '0') return 0; continue; } static const uint8_t un[8] = { 0, 1, 3, 2, 6, 4, 5, 7 }; int g = un[t[i]]; b[at++] = g >> 2; b[at++] = g >> 1 & 1; b[at++] = g & 1; } }
  if (at != 174) return 0;
  for (int r = 0; r < 83; r++) { int x = 0; for (int k = 0; k < 7; k++) if (ft8_check[r][k]) x ^= b[ft8_check[r][k] - 1]; if (x) return 0; }
  uint32_t c = 0; for (int i = 0; i < 96; i++) { int in = i < 77 ? b[i] : 0; c = c << 1 | (uint32_t)in; if (c & 0x4000) c ^= 0x6757; } if (c != take_(b, 77, 14)) return 0;   // long division: 82 bits and 14 zeros
  if (four) { static const uint8_t m[10] = { 0x4A, 0x5E, 0x89, 0xB4, 0xB0, 0x8A, 0x79, 0x55, 0xBE, 0x28 }; for (int i = 0; i < 77; i++) b[i] ^= m[i / 8] >> (7 - i % 8) & 1; }
  int kind = (int)take_(b, 74, 3);
  if (!kind) { uint8_t n[9] = { 0 }; for (int i = 0; i < 71; i++) n[(i + 1) / 8] |= (uint8_t)(b[i] << (7 - (i + 1) % 8)); char s[14]; s[13] = 0;
    for (int k = 12; k >= 0; k--) { unsigned r = 0; for (int i = 0; i < 9; i++) { r = r << 8 | n[i]; n[i] = (uint8_t)(r / 42); r %= 42; } s[k] = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?"[r]; } int e = 13; while (e && s[e - 1] == ' ') s[--e] = 0; strcpy(out, s); return 1; }
  char x[16], y[16], g[16] = ""; call_(x, (uint32_t)take_(b, 0, 29), kind); call_(y, (uint32_t)take_(b, 29, 29), kind); int R = b[58], v = (int)take_(b, 59, 15);
  if (v < 32400) sprintf(g, " %c%c%d%d", 'A' + v / 1800, 'A' + v / 100 % 18, v / 10 % 10, v % 10); else if (v == 32402) strcpy(g, " RRR"); else if (v == 32403) strcpy(g, " RR73"); else if (v == 32404) strcpy(g, " 73"); else if (v > 32404) sprintf(g, " %s%+03d", R ? "R" : "", v - 32435);
  sprintf(out, "%s %s%s", x, y, g); return 1;
}

static uint32_t now_ms = 5000, on_f; static int on_d = -1; static char station_[2][12]; static const char *to_type; static uint32_t key_at;
static int32_t air[20000]; static uint32_t n_air, began; static int plays;
static uint32_t t_tx(uint32_t f, int d) { on_f = f; on_d = d; return f; }
static int t_stream(int32_t (*nx)(uint32_t), uint32_t rate, uint32_t *l) { CHECK(rate == 1000 && on_d >= 0, "on"); *l = 0; began = now_ms; plays++;
  for (n_air = 0; n_air < 20000; n_air++) { int32_t v = nx(n_air); if (v == GV_TX_END) return 1; air[n_air] = v; now_ms++; if (key_at && n_air == key_at) { key_at = 0; now_ms += 300; return 0; } } return 1; }
static void t_tick(uint32_t ms) { (void)ms; }
static uint32_t t_ms(void) { static int k; if (++k % 3 == 0) now_ms++; return now_ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static int32_t t_ppb(const int32_t *s) { (void)s; return 0; }
static const char *t_station(int w, const char *s) { if (s) snprintf(station_[w], 12, "%s", s); return station_[w]; }
static void t_text(const char *q, char *b, int n, void (*done)(void)) { (void)q; snprintf(b, (size_t)n, "%s", to_type); done(); }
static int clock_on; static int t_now(gv_time_t *t) { uint32_t s = now_ms / 1000; *t = (gv_time_t){ 2027, 1, 2, 0, (uint8_t)(s / 60 % 60), (uint8_t)(s % 60) }; return clock_on; }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .clock_ppb = t_ppb, .ms = t_ms, .tx = t_tx, .tx_stream = t_stream, .text = t_text, .station = t_station, CARD_API, .now = t_now };
static void look(void) { gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(v.n_rows <= GV_ROWS && strlen(note) < sizeof note, "view: %s", note); }
static void push(int r) { look(); for (int i = 0; i < n_rows; i++) if (row_at[i] == r) { pick(i); return; } CHECK(0, "no row %d", r); }
static void sends(const char *want) {   // the steps in the middle of each tone say which it is
  action(); CHECK(!wrong, "%s: %s", want, wrong ? wrong : ""); int p = plays; for (int i = 0; i < 400000 && plays == p; i++) { look(); tick(); }
  uint8_t t[105]; double sp = ft4 ? 20833.333 : 6250; int len = ft4 ? 48 : 160, lead = 0; while (air[lead] == GV_TX_OFF) lead++;
  uint32_t start = (began + (uint32_t)lead - (uint32_t)zero) % slot_ms(); CHECK(start >= 498 && start <= 503, "starts %u ms into the slot", start);
  CHECK((int)n_air == lead + symbols() * len, "length %u", n_air - (uint32_t)lead);
  for (int i = 0; i < symbols(); i++) t[i] = (uint8_t)lrint(air[lead + i * len + len / 2] / sp);
  char got[40] = ""; CHECK(read_(t, ft4, got) && !strcmp(got, want), "%s: read '%s', not '%s'", ft4 ? "FT4" : "FT8", got, want);
  int step = 0; for (int i = lead + 1; i < (int)n_air; i++) if (abs(air[i] - air[i - 1]) > step) step = abs(air[i] - air[i - 1]);
  CHECK(step < (ft4 ? 7000 : 2600), "glides: %d mHz at once", step); CHECK(on_d == -1, "silent after it");
  printf("  %s: %-22s %.2f s\n", ft4 ? "FT4" : "FT8", got, (n_air - (uint32_t)lead) / 1000.);
}
int main(void) {
  static const char *const std_[][2] = { { "CQ SP9ABC JO90", 0 }, { "CQ DX K1ABC FN42", 0 }, { "K1ABC SP9ABC -10", 0 }, { "SP9ABC K1ABC R-05", 0 }, { "K1ABC SP9ABC 7", "K1ABC SP9ABC +07" }, { "K1ABC SP9ABC RR73", 0 }, { "K1ABC SP9ABC 73", 0 },
    { "K1ABC SP9ABC RRR", 0 }, { "CQ SP9ABC/P JO90", 0 }, { "CQ 9A1A JN75", 0 }, { "G4ABC/P PA9XYZ JO22", 0 }, { "K1ABC SP9ABC", 0 }, { "CQ W1A", 0 }, { "TNX BOB 73 GL", 0 }, { "0", 0 }, { "GRIMOIRE ?/.-", 0 } };
  for (unsigned i = 0; i < sizeof std_ / sizeof std_[0]; i++) for (int f = 0; f < 2; f++) { uint8_t p[10], t[105]; char got[40] = ""; const char *w = std_[i][1] ? std_[i][1] : std_[i][0];
    CHECK(ft8_pack(std_[i][0], p), "packs '%s'", w); if (f) ft4_tones(p, t); else ft8_tones(p, t); CHECK(read_(t, f, got) && !strcmp(got, w), "'%s' read as '%s'", w, got); if (!f) { t[20] ^= 1; CHECK(!read_(t, 0, got), "a wrong tone is noticed"); } }
  uint8_t p[10]; CHECK(!ft8_pack("FOURTEEN CHARS", p) && !ft8_pack("", p) && !ft8_pack("K1ABC SP9ABC -99 X", p) && !ft8_pack("A_B", p), "what does not fit");
  srand(1); for (int k = 0; k < 3000; k++) { uint8_t t[105]; char got[40]; for (int i = 0; i < 10; i++) p[i] = (uint8_t)rand(); p[9] &= 0xF8; p[9] = (uint8_t)((p[9] & 0xC0) | 8); ft8_tones(p, t); CHECK(read_(t, 0, got), "parity, random"); ft4_tones(p, t); CHECK(read_(t, 1, got), "parity, random, FT4"); }

  CHECK(digital_header_init(&t_api) != 0, "starts"); tick(); CHECK(on_d == -1, "silent"); action(); CHECK(wrong && !armed, "no callsign: %s", wrong); to_type = "SP9ABC-9"; push(R_CALL); action(); CHECK(wrong && !armed, "no locator"); to_type = "JO90XB"; push(R_LOC);
  action(); CHECK(wrong && !armed, "no time: %s", wrong); now_ms = 123456; key2(); sends("CQ SP9ABC JO90");
  clock_on = 1; timed = 0; for (int i = 0; i < 9000 && !timed; i++) { now_ms += 10; tick(); } CHECK(timed == 1 && abs((int)((now_ms - (uint32_t)zero) % 15000) - (int)(now_ms % 15000)) < 25, "the clock's second caught");
  push(R_MSG); to_type = "K1ABC SP9ABC -10"; push(R_TEXT); sends("K1ABC SP9ABC -10"); push(R_MODE); CHECK(dial == 14080000, "FT4's dial"); sends("K1ABC SP9ABC -10"); to_type = "TNX 73 GL"; push(R_TEXT); sends("TNX 73 GL");
  push(R_MODE); push(R_SEND); action(); int p0 = plays; uint32_t t0 = 0, t1 = 0; for (int i = 0; i < 900000 && plays < p0 + 2; i++) { tick(); if (plays == p0 + 1 && !t0) t0 = began; if (plays == p0 + 2) t1 = began; } CHECK(t1 - t0 > 29800 && t1 - t0 < 30200, "every other slot: %u ms", t1 - t0);
  key_at = 5000; p0 = plays; for (int i = 0; i < 900000 && plays < p0 + 2; i++) tick(); { int i0 = (int)((began - slot_at + 60000) % 30000); CHECK(i0 > 5000 && i0 < 5600 && air[0] != GV_TX_OFF, "a key in between: on from where the time is (%d)", i0); }
  action(); CHECK(!armed && on_d == -1, "STOP"); mod.leave(); CHECK(!on_f, "left");
  mod.leave(); typed_ = 1; ft4 = 1; strcpy(text_, "KEPT"); dial = 7047500; own = 1;
  CARD_TEST(mod, digital_header_init, &t_api, typed_ && ft4 && own && dial == 7047500 && !strcmp(text_, "KEPT") && !armed && !sending, (dial = 1, text_[0] = 0));
  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED"); return fails != 0;
}
