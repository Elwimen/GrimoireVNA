/* GrimoireVNA: host test of Packet, modules/packet.c (owner, 2027-01-02). GPL v3 or later. */
// What the module sends, as the deviation of the carrier step by step, goes into a receiver of its own
// (afsk_rx.h), with noise, and has to come out as the frame meant: addresses, path, position, status, message.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GV_MOD_HOST
#include "../../modules/packet.c"
#include "afsk_rx.h"
#include "card.h"
#include "../sim/radio.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static char station[2][12]; static uint32_t now_ms, on_f; static int on_d, skip; static const char *to_type;
static uint32_t t_tx(uint32_t f, int d) { on_f = f; on_d = d; return f; }
static float air[200000]; static int n_air, plays;
static int t_stream(int32_t (*nx)(uint32_t), uint32_t rate, uint32_t *l) {
  CHECK(on_f && on_d >= 0, "the carrier is on"); CHECK(rate == RATE, "rate"); plays++; *l = 0;
  for (n_air = 0; n_air < 200000; n_air++) {
    if (skip && n_air && n_air % skip == 0) { air[n_air] = air[n_air - 1]; ++*l; continue; }   // one that did not go out in time
    int32_t v = nx((uint32_t)n_air); if (v == GV_TX_END) break; air[n_air] = (float)v / 1000; }
  now_ms += (uint32_t)(n_air * 1000ull / rate); return 1;
}
static void t_tick(uint32_t ms) { (void)ms; }
static uint32_t t_ms(void) { return now_ms; }
static char *t_uint(char *p, uint32_t v) { return p + sprintf(p, "%u", v); }
static int32_t ppb; static int32_t t_ppb(const int32_t *s) { (void)s; return ppb; }
static const char *t_station(int w, const char *s) { if (s) snprintf(station[w], 12, "%s", s); return station[w]; }
static void t_text(const char *q, char *b, int n, void (*done)(void)) { (void)q; snprintf(b, (size_t)n, "%s", to_type); done(); }
static int t_now(gv_time_t *t) { *t = (gv_time_t){ 2027, 1, 2, 12, 34, 56 }; return 1; }
static uint32_t t_rx(uint32_t lo, int port, int gain, uint32_t *uhz) { CHECK(!lo || port == 2, "port"); radio.gain = gain; return radio_tune(lo, uhz); }
static const gv_api_t t_api = { .version = 1, .size = sizeof(gv_api_t), .view_size = sizeof(gv_view_t), .set_tick = t_tick, .fmt_uint = t_uint, .clock_ppb = t_ppb, .ms = t_ms, .tx = t_tx, .tx_stream = t_stream, .text = t_text, .station = t_station, CARD_API, .now = t_now, .rx = t_rx, .rx_stream = radio_stream };

static void look(void) { gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(v.n_rows <= GV_ROWS && strlen(note) < sizeof note, "view"); for (int i = 0; i < R_N; i++) CHECK(strlen(rv[i]) < sizeof rv[i], "row %d", i); }
static void push(int r) { look(); for (int i = 0; i < n_rows; i++) if (row_at[i] == r) { pick(i); return; } CHECK(0, "no row %d", r); }
static void type(int r, const char *s) { to_type = s; push(r); }

// A frame as TNCs write it: FROM>TO,PATH:text
static char got_[500]; static int n_got;
static char *addr(char *p, const uint8_t *a) { for (int i = 0; i < 6; i++) if (a[i] >> 1 != ' ') *p++ = (char)(a[i] >> 1); int s = a[6] >> 1 & 15; if (s) p += sprintf(p, "-%d", s); *p = 0; return p; }
static void got(const uint8_t *f, int n) {
  char *p = addr(got_, f + 7); *p++ = '>'; p = addr(p, f); int i = 7;
  CHECK((f[6] & 0xE0) == 0xE0 && (f[13] & 0xE0) == 0x60, "a command frame: %02x %02x", f[6], f[13]);
  while (!(f[i + 6] & 1) && i < 70) { i += 7; *p++ = ','; p = addr(p, f + i); }
  CHECK(f[i + 7] == 0x03 && f[i + 8] == 0xF0, "UI, no layer 3"); *p++ = ':';
  memcpy(p, f + i + 9, (size_t)(n - i - 9)); p[n - i - 9] = 0; n_got++;
}
static float rx[200000];
static int receive(double noise) { n_got = 0; got_[0] = 0; for (int i = 0; i < n_air; i++) rx[i] = air[i] + (float)(noise * ((double)rand() / RAND_MAX + (double)rand() / RAND_MAX - 1)); return afsk_receive(rx, n_air, RATE, got); }
static void sends(const char *want) {
  action(); CHECK(!wrong, "%s: %s", want, wrong ? wrong : ""); tick();
  CHECK(receive(0) == 1 && !strcmp(got_, want), "heard '%s', not '%s'", got_, want);
  CHECK(receive(2500) == 1 && !strcmp(got_, want), "in noise: '%s'", got_);
  CHECK(on_d == -1, "silent after it");
  printf("  %-76s %.0f ms\n", got_, n_air * 1000. / RATE);
}

int main(void) {
  CHECK(packet_header_init(&t_api) != 0, "starts"); tick(); CHECK(on_d == -1, "silent");
  CHECK(fcs((const uint8_t *)"123456789", 9) == 0x906E, "the FCS's own check value");
  action(); CHECK(wrong && !plays, "no callsign: nothing goes out"); tick(); CHECK(!plays, "nothing");
  type(R_CALL, "SP9ABC-9"); action(); CHECK(wrong && !plays, "no locator"); type(R_LOC, "JO90XB");
  sends("SP9ABC-9>APZGRM:!5003.75N/01957.50E-");
  type(R_TEXT, "GRIMOIREVNA TEST"); push(R_SYMBOL); push(R_PATH);
  sends("SP9ABC-9>APZGRM,WIDE1-1:!5003.75N/01957.50E[GRIMOIREVNA TEST");
  type(R_LOC, "FN31PR"); push(R_PATH); sends("SP9ABC-9>APZGRM,WIDE1-1,WIDE2-1:!4143.75N/07242.50W[GRIMOIREVNA TEST");
  type(R_LOC, "QF56OD12AB"); sends("SP9ABC-9>APZGRM,WIDE1-1,WIDE2-1:!3351.99S/15110.51E[GRIMOIREVNA TEST");
  push(R_WHAT); type(R_TEXT, "QRV 145.500 73 ?/.-"); sends("SP9ABC-9>APZGRM,WIDE1-1,WIDE2-1:>QRV 145.500 73 ?/.-");
  push(R_WHAT); type(R_TO, "SP9XYZ"); type(R_TEXT, "HELLO"); push(R_PATH); type(R_CALL, "N0CALL"); sends("N0CALL>APZGRM::SP9XYZ   :HELLO");
  // All ones and the longest: the stuffing
  type(R_TEXT, "????????????????????????????????????"); sends("N0CALL>APZGRM::SP9XYZ   :????????????????????????????????????");
  static const char *const bad[] = { "SP9ABCDE", "SP9-16", "-1", "SP9 ABC", "SP9-" };
  for (int i = 0; i < 5; i++) { type(R_CALL, bad[i]); int p = plays; action(); tick(); CHECK(plays == p && wrong, "'%s' is no callsign", bad[i]); }
  type(R_CALL, "N0CALL"); static const char *const badl[] = { "JO9", "ZZ90XB", "JO90YY", "9O90XB" }; push(R_WHAT);
  for (int i = 0; i < 4; i++) { type(R_LOC, badl[i]); int p = plays; action(); tick(); CHECK(plays == p && wrong, "'%s' is no locator", badl[i]); }
  // Steps lost, every fiftieth or every tenth: still read
  type(R_LOC, "JO90XB"); type(R_TEXT, "LATE");
  for (skip = 50; skip >= 10; skip -= 40) { action(); tick(); CHECK(receive(1000) == 1, "one step of %d lost: %d frames", skip, n_got); } skip = 0;
  // Again every two minutes, until STOP
  push(R_REPEAT); action(); int p0 = plays; for (int i = 0; i < 600; i++) { now_ms += 1000; tick(); look(); } CHECK(plays - p0 >= 4 && plays - p0 <= 6, "every two minutes, in ten: %d", plays - p0);
  action(); p0 = plays; for (int i = 0; i < 600; i++) { now_ms += 1000; tick(); } CHECK(plays == p0 && on_d == -1, "STOP: no more");
  ppb = 1000; push(R_REPEAT); push(R_REPEAT); push(R_REPEAT); push(R_REPEAT); action(); tick(); double m = 0; for (int i = 0; i < n_air; i++) m += air[i]; CHECK(fabs(m / n_air + 144.8) < 40, "the crystal's error taken off: %.1f", m / n_air);
  // Heard: what the module itself sends, on PORT 2, `counts` strong, `off` Hz from where it should be
  printf("listening\n"); ppb = 0; now_ms = 0;
  static float wave[200000]; static const struct { double counts, off, noise; int must; } h[] = { { 3000, 0, 2, 1 }, { 300, 1500, 2, 1 }, { 300, -1500, 2, 1 }, { 8000, 0, 2, 1 }, { 2.6, 0, 2, 1 }, { 0.5, 0, 2, 0 }, { 0, 0, 2, 0 } };
  type(R_CALL, "SP9ABC-9"); type(R_LOC, "JO90XB"); type(R_TEXT, "GRIMOIREVNA TEST"); action(); tick(); double turn = 0;
  for (int i = 0; i < n_air; i++) { turn += air[i] / RATE; wave[i] = (float)turn; }
  for (unsigned k = 0; k < sizeof h / sizeof h[0]; k++) {
    memset(&radio, 0, sizeof radio); radio.noise = h[k].noise; radio.sig[0].f = freq + h[k].off; radio.sig[0].a = h[k].counts; radio.n = 1; radio.turn = wave; radio.n_wave = n_air; radio.wave_rate = RATE;
    memset(&card, 0, sizeof card); card.in = 1; card.size = -1; n_all = n_heard = 0;
    key2(); CHECK(hearing && on_d == -1, "LISTEN: PORT 1 silent"); for (int i = 0; i < 6; i++) { radio_run(200); tick(); gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(strlen(note) < sizeof note && strlen(title) < sizeof title, "view"); }
    printf("  %.1f dBm, %+.0f Hz off: %u heard, %s at %d dBm, %+d Hz\n", h[k].counts ? 20 * log10(h[k].counts / 32768) + 11.8 : -999, h[k].off, n_all, n_heard ? heard[0].from : "-", n_heard ? heard[0].dbm : 0, n_heard ? heard[0].off : 0);
    CHECK((int)n_all == h[k].must, "heard %u times, not %d", n_all, h[k].must);
    if (n_all) {
      card.data[card.size] = 0; CHECK(!strncmp((char *)card.data, "2027-01-02 12:34:56 SP9ABC-9>APZGRM", 35) && strstr((char *)card.data, ":!5003.75N/01957.50E") && strstr((char *)card.data, "GRIMOIREVNA TEST\r\n"), "the card: %s", card.data);
      CHECK(!strcmp(heard[0].from, "SP9ABC-9") && abs(heard[0].off - (int)h[k].off) < 200, "from %s, %d Hz off", heard[0].from, heard[0].off);
      if (h[k].counts > 200) CHECK(fabs(heard[0].dbm - (20 * log10(h[k].counts / 32768) + 11.8)) < (h[k].counts > 8000 ? 3 : 1.5), "level %d", heard[0].dbm);
      pick(0); gv_view_t v; memset(&v, 0, sizeof v); build(&v); CHECK(detail && v.n_rows == 3 && strstr(v.note, "GRIMOIREVNA TEST"), "one of them: %s", v.note); action(); CHECK(!detail && hearing, "back to the list");
    }
    action(); CHECK(!hearing && on_d == -1, "STOP");
  }
  // Six seconds of noise alone: nothing made up; and every frame of 30 one after another, other texts
  radio.sig[0].a = 0; key2(); for (int i = 0; i < 30; i++) { radio_run(200); tick(); } CHECK(!n_all, "noise: %u", n_all); action();
  n_all = 0; for (int k = 0; k < 30; k++) { char s[37]; snprintf(s, sizeof s, "NUMBER %d ABCDEFGHIJ", k * 977); type(R_TEXT, s); action(); tick(); turn = 0; for (int i = 0; i < n_air; i++) { turn += air[i] / RATE; wave[i] = (float)turn; }
    memset(&radio, 0, sizeof radio); radio.noise = 2; radio.sig[0].f = freq; radio.sig[0].a = 20; radio.n = 1; radio.turn = wave; radio.n_wave = n_air; radio.wave_rate = RATE; radio.at = 0; key2(); for (int i = 0; i < 6; i++) { radio_run(200); tick(); } CHECK(strstr(heard[0].text, s), "%s, not %s", heard[0].text, s); action(); }
  CHECK(n_all == 30 && n_heard == HEARD, "%u of 30", n_all);
  card.size = -1;
  mod.leave(); CHECK(on_f == 0, "left");
  freq = 145825000; strcpy(text_, "KEPT"); path = 2;
  CARD_TEST(mod, packet_header_init, &t_api, freq == 145825000 && !strcmp(text_, "KEPT") && path == 2, (freq = 1, text_[0] = 0, path = 0));
  { int p = plays; for (int i = 0; i < 400; i++) { now_ms += 1000; tick(); } CHECK(plays == p && on_d == -1, "a setup with a repeat: nothing goes out by itself"); }
  printf("%d checks\n%s\n", checks, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
