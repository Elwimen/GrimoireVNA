/* GrimoireVNA: simulator scenario, Meshtastic (owner, 2027-01-02). GPL v3 or later. */
// In the module view: a node's name, a message from it, a battery, a packet with another key come into the list; the
// message's page. The decoder: tools/host_tests/test_meshtas.c.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "settings.h"
#include "placeholder.h"
#include "modrun.h"
#include "receiver.h"
#include "tools.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void loops(int n) { for (int i = 0; i < n; i++) { sim_advance(20); sim_loop(0); } }
// A packet, encrypted as Meshtastic does it with the public channel's key
static void heard(uint32_t from, int left, int port, const void *d, int n, int other, double counts, double ppm) {
  static const uint8_t pub[16] = { 0xd4, 0xf1, 0xbb, 0x3a, 0x20, 0x29, 0x07, 0x59, 0xf0, 0xbc, 0xff, 0xab, 0xcf, 0x4e, 0x69, 0x01 };
  static uint32_t id = 0x1000;
  uint8_t p[120], key[16]; const uint32_t to = 0xFFFFFFFF; id++;
  memcpy(key, pub, 16); key[0] ^= (uint8_t)other;
  memcpy(p, &to, 4); memcpy(p + 4, &from, 4); memcpy(p + 8, &id, 4); p[12] = (uint8_t)(left | 3 << 5); p[13] = 8; p[14] = p[15] = 0;
  p[16] = 8; p[17] = (uint8_t)port; p[18] = 0x12; p[19] = (uint8_t)n; memcpy(p + 20, d, (size_t)n); n += 4;
  for (int i = 0; i < n; i += 16) { uint8_t s[16] = { 0 }; memcpy(s, &id, 4); memcpy(s + 8, &from, 4); s[15] = (uint8_t)(i / 16); tool_aes(key, s); for (int k = i; k < n && k < i + 16; k++) p[16 + k] ^= s[k - i]; }
  sim_radio_meshtastic(869525000, counts, p, 16 + n, ppm); loops(90);
}

void scenario_meshtas(void) {
  printf("meshtas\n");
  static font_t full[F_COUNT];
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  sim_world_reset(); placeholder_init();
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
  sim_card_modules = true;
  memset(settings.station, 0, sizeof settings.station);
  screen_reset(&screen_menu);
  modules_open_id("MTAS"); loops(2);
  SIM_CHECK(sim_text_shown("869.525 MHz") && sim_text_shown("LongFast") && sim_text_contains("stay closed"), "opened");
  shot("meshtas_setup");
  sim_radio(0, 1); sim_tap(270, 455); loops(5);
  SIM_CHECK(receiver_on() && sim_text_contains("Listening"), "LISTEN");
  heard(0x0B5C1234, 3, 4, "\x0A\x09!0b5c1234\x12\x0BKRAKOW HILL\x1A\x02KH", 28, 0, 100, 3);
  SIM_CHECK(sim_text_shown("KRAKOW HILL") && sim_text_contains("1 heard, kept"), "a node's name");
  static const uint8_t bat[] = { 0x0D, 1, 2, 3, 4, 0x12, 7, 0x08, 87, 0x15, 0x9A, 0x99, 0x81, 0x40 };
  heard(0x2F00A5C7, 1, 67, bat, sizeof bat, 0, 20, -6);
  SIM_CHECK(sim_text_shown("battery 87 %, 4.05 V") && sim_text_shown("!2f00a5c7"), "a battery");
  heard(0x77E1A0B2, 3, 1, "private", 7, 0x55, 40, 1);
  SIM_CHECK(sim_text_shown("another key"), "another channel's");
  heard(0x0B5C1234, 2, 1, "Anyone on the summit this afternoon?", 36, 0, 100, 3);
  SIM_CHECK(sim_text_contains("Anyone on the summit") && sim_text_contains("4 heard"), "a message, under the node's name");
  shot("meshtas");
  for (int k = 0; k < 2 && !sim_text_shown("everybody"); k++) { sim_tap(160, 48); loops(2); }
  SIM_CHECK(sim_text_shown("everybody") && sim_text_shown("1 of 3") && sim_text_contains("summit this afternoon?"), "the message's page");
  shot("meshtas_message");
  sim_tap(270, 455); loops(2); sim_tap(270, 455); loops(2); SIM_CHECK(!receiver_on(), "LIST, STOP");
  for (int k = 0; k < 2 && !sim_text_shown("LongMod"); k++) { sim_tap(160, 48 + 34); loops(2); }
  SIM_CHECK(sim_text_shown("LongMod") && sim_text_contains("869.587"), "the next preset, and where it is");
  for (int k = 0; k < 5; k++) { sim_tap(160, 48 + 34); loops(2); }
  SIM_CHECK(sim_text_shown("LongFast"), "and round again");
  sim_radio(0, 0); sim_tap(40, 455); loops(2);
  SIM_CHECK(modrun_current() == NULL, "BACK");
  sim_card_modules = false;
}
