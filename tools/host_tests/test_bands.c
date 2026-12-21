/* GrimoireVNA: host test of the band tables, firmware/analysis/bands.c (T056). GPL v3 or later. */
// FR-011, FR-012, data-model.md "Band":
//   - every band FR-011 names is there, by its name in the text table;
//   - in every region each band's edges rise, and the groups cover the table in order, once;
//   - every MODE target lies inside its band's edges in that region (the tables were ported
//     from DipStick by hand: a digit wrong would put one outside);
//   - the region edges and targets where the band plans differ (40m to 7.2 MHz in Regions 1 and 3,
//     FT8 on 20m at 14.0845 / 14.0825 / 14.090 MHz);
//   - the MODE cycle skips the modes a band does not have, and BAND is always there;
//   - a frequency in no band is found as such (the custom range, Story 2 scenario 3).
#include <stdio.h>
#include <string.h>
#include "bands.h"
#include "bands.c"
#include "text.h"
#include "text.c"
#include "text_table.c"
#include "text_keys.c"
#include "text_help.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
#define MHZ(x) ((freq_t)((x) * 1000000.0 + 0.5))

static int by_name(const char *name) {
  for (int b = 0; b < BAND_COUNT; b++) if (!strcmp(text((text_id_t)band_name(b)), name)) return b;
  return -1;
}

static void names(void) {
  printf("FR-011's bands\n");
  static const char *const want[] = { "160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m", "2m",
                                      "1.25m", "70cm", "33cm", "23cm", "LoRa 433", "LoRa 868", "LoRa 915", "Airband",
                                      "Marine", "MURS", "GMRS/FRS", "CB" };
  int missing = 0;
  for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++)
    if (by_name(want[i]) < 0) { printf("    missing %s\n", want[i]); missing++; }
  CHECK(!missing, "all %u present, from 160m to 23cm, LoRa, Airband, Marine, MURS, GMRS/FRS, CB", (unsigned)(sizeof want / sizeof want[0]));
  CHECK(by_name("ADS-B 978") == 24 && by_name("ADS-B 1090") == 25, "DipStick's ADS-B bands at the end (the index is kept)");
  CHECK(!strcmp(text((text_id_t)band_name(-1)), "Custom"), "no band: the custom range's name");
}

static void edges_and_groups(void) {
  printf("edges and groups\n");
  int bad = 0;
  for (int r = 1; r <= 3; r++)
    for (int b = 0; b < BAND_COUNT; b++)
      if (!(band_lo(b, r) < band_hi(b, r)) || band_center(b, r) <= band_lo(b, r) || band_center(b, r) >= band_hi(b, r)) bad++;
  CHECK(!bad, "in every region each band rises, its centre inside");
  int next = 0, ok = 1;
  for (int g = 0; g < BAND_GROUPS; g++) {
    if (band_group_first(g) != next || band_group_count(g) < 1) ok = 0;
    for (int b = band_group_first(g); b < band_group_first(g) + band_group_count(g); b++) if (band_group(b) != g) ok = 0;
    next += band_group_count(g);
  }
  CHECK(ok && next == BAND_COUNT, "the four groups cover the table in order, each band once");
  CHECK(band_group(by_name("10m")) == BAND_GROUP_HF && band_group(by_name("6m")) == BAND_GROUP_VHF_UHF &&
        band_group(by_name("LoRa 868")) == BAND_GROUP_LORA && band_group(by_name("CB")) == BAND_GROUP_OTHER,
        "10m HF, 6m VHF/UHF, LoRa 868 LoRa/ISM, CB other services");
  CHECK(!strcmp(text((text_id_t)band_group_name(BAND_GROUP_VHF_UHF)), "VHF / UHF") &&
        !strcmp(text((text_id_t)band_mode_name(BAND_MODE_DIGITAL)), "DIGITAL"), "group and MODE names from the text table");
  int b40 = by_name("40m");
  CHECK(band_hi(b40, ITU_R2) == MHZ(7.3) && band_hi(b40, ITU_R1) == MHZ(7.2) && band_hi(b40, ITU_R3) == MHZ(7.2),
        "40m: to 7.3 MHz in Region 2, 7.2 in Regions 1 and 3");
  CHECK(band_lo(by_name("160m"), ITU_R1) == MHZ(1.81) && band_lo(by_name("160m"), ITU_R2) == MHZ(1.8), "160m from 1.81 MHz in Region 1");
  CHECK(band_hi(b40, 0) == MHZ(7.3) && band_hi(b40, 9) == MHZ(7.3), "an unknown region is taken as Region 2");
  CHECK(band_lo(-1, 2) == 0 && band_lo(BAND_COUNT, 2) == 0, "no band: no edges");
}

static void targets_inside(void) {
  printf("MODE targets\n");
  int bad = 0, n = 0;
  for (int r = 1; r <= 3; r++)
    for (int b = 0; b < BAND_COUNT; b++)
      for (int m = BAND_MODE_CW; m < BAND_MODES; m++) {
        freq_t t = band_target(b, r, m);
        if (!t) continue;
        n++;
        if (t < band_lo(b, r) || t > band_hi(b, r)) {
          bad++;
          printf("    region %d %s %s: %u outside %u..%u\n", r, text((text_id_t)band_name(b)), text((text_id_t)band_mode_name(m)),
                 (unsigned)t, (unsigned)band_lo(b, r), (unsigned)band_hi(b, r));
        }
      }
  CHECK(!bad, "all %d targets inside their band in their region", n);
  int b20 = by_name("20m");
  CHECK(band_target(b20, ITU_R1, BAND_MODE_DIGITAL) == 14084500 && band_target(b20, ITU_R2, BAND_MODE_DIGITAL) == 14082500 &&
        band_target(b20, ITU_R3, BAND_MODE_DIGITAL) == 14090000, "20m digital per region: 14.0845, 14.0825, 14.090 MHz");
  CHECK(band_target(b20, ITU_R2, BAND_MODE_BAND) == MHZ(14.175), "BAND: the centre, 14.175 MHz");
  CHECK(band_target(by_name("30m"), ITU_R2, BAND_MODE_SSB) == 0, "30m has no SSB");
}

static void mode_cycle(void) {
  printf("the MODE cycle\n");
  int b30 = by_name("30m"), m = BAND_MODE_BAND;
  m = band_mode_next(b30, ITU_R2, m, +1); int m1 = m;
  m = band_mode_next(b30, ITU_R2, m, +1); int m2 = m;
  m = band_mode_next(b30, ITU_R2, m, +1);
  CHECK(m1 == BAND_MODE_CW && m2 == BAND_MODE_DIGITAL && m == BAND_MODE_BAND, "30m: BAND, CW, DIGITAL, BAND again");
  CHECK(band_mode_next(b30, ITU_R2, BAND_MODE_BAND, -1) == BAND_MODE_DIGITAL, "backwards from BAND: DIGITAL");
  int b10 = by_name("10m"), seen = 0;
  for (m = BAND_MODE_BAND, seen = 0; seen < 6; seen++) m = band_mode_next(b10, ITU_R1, m, +1);
  CHECK(m == BAND_MODE_BAND, "10m has all five: six steps come back to BAND");
  CHECK(band_mode_next(by_name("Airband"), ITU_R2, BAND_MODE_BAND, +1) == BAND_MODE_AM, "Airband: AM only");
}

static void finding(void) {
  printf("the band of a frequency\n");
  CHECK(band_at(MHZ(14.074), ITU_R1) == by_name("20m"), "14.074 MHz: 20m");
  CHECK(band_at(MHZ(7.25), ITU_R2) == by_name("40m") && band_at(MHZ(7.25), ITU_R1) == -1, "7.25 MHz: 40m in Region 2, no band in Region 1");
  CHECK(band_at(MHZ(915), ITU_R2) == by_name("33cm"), "915 MHz: 33cm first (LoRa 915 shares its edges)");
  CHECK(band_at(MHZ(38), ITU_R2) == -1 && band_at(MHZ(1500), ITU_R2) == -1, "38 MHz and 1500 MHz: no band (a custom range)");
  CHECK(band_at(MHZ(50), ITU_R2) == by_name("6m") && band_at(MHZ(54), ITU_R2) == by_name("6m"), "both edges belong to the band");
}

static void sweep_edges(void) {
  printf("Antenna Check's sweep (and a band calibration's range)\n");
  freq_t lo, hi;
  band_sweep_edges(MHZ(14.0), MHZ(14.35), 600, 2700000000u, &lo, &hi);
  CHECK(lo == MHZ(13.825) && hi == MHZ(14.525), "20m: half the band again on each side, 13.825 - 14.525 MHz");
  band_sweep_edges(MHZ(1.8), MHZ(2.0), MHZ(1.75), 2700000000u, &lo, &hi);
  CHECK(lo == MHZ(1.75) && hi == MHZ(2.1), "kept above the unit's lowest frequency");
  band_sweep_edges(MHZ(2300), MHZ(2450), 600, MHZ(2500), &lo, &hi);
  CHECK(lo == MHZ(2225) && hi == MHZ(2500), "kept below its highest");
}

int main(void) {
  names();
  edges_and_groups();
  targets_inside();
  mode_cycle();
  finding();
  sweep_edges();
  printf("%d checks, %d failed\n%s\n", checks, fails, fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
