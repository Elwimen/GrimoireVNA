/* GrimoireVNA: the band tables per ITU region (T056); the edges, region edges and MODE targets from DipStick's dt_analyzer.c, the groups from its dt_ui.c (DT-2.0 test 7). GPL v3 or later. See CREDITS.md. */
// See bands.h. The values are DipStick's, unchanged (constitution IV); its sources: the IARU
// Region 1, 2 and 3 HF band plans, the ARRL band plan (Region 2) and the Considerate Operator's
// guide.
#include "bands.h"
#include "text_table.h"

// Region 2 (US) edges
static const struct { freq_t lo, hi; uint16_t name; } bands[BAND_COUNT] = {
  {    1800000,    2000000, T_BAND_160M },
  {    3500000,    4000000, T_BAND_80M },
  {    5330500,    5406500, T_BAND_60M },
  {    7000000,    7300000, T_BAND_40M },
  {   10100000,   10150000, T_BAND_30M },
  {   14000000,   14350000, T_BAND_20M },
  {   18068000,   18168000, T_BAND_17M },
  {   21000000,   21450000, T_BAND_15M },
  {   24890000,   24990000, T_BAND_12M },
  {   28000000,   29700000, T_BAND_10M },
  {   50000000,   54000000, T_BAND_6M },
  {  144000000,  148000000, T_BAND_2M },
  {  222000000,  225000000, T_BAND_1_25M },
  {  420000000,  450000000, T_BAND_70CM },
  {  902000000,  928000000, T_BAND_33CM },
  { 1240000000, 1300000000, T_BAND_23CM },
  // LoRa / ISM (Meshtastic, sensors, gateways)
  {  433050000,  434790000, T_BAND_LORA433 },
  {  863000000,  870000000, T_BAND_LORA868 },
  {  902000000,  928000000, T_BAND_LORA915 },
  // Other services (antenna checks)
  {  118000000,  137000000, T_BAND_AIR },
  {  151820000,  154600000, T_BAND_MURS },
  {  156000000,  162025000, T_BAND_MARINE },
  {  462550000,  467725000, T_BAND_GMRS },
  {   26965000,   27405000, T_BAND_CB },
  // ADS-B receivers: wider than the signal, so the sweep shows an antenna's dip
  {  968000000,  988000000, T_BAND_ADSB978 },
  { 1080000000, 1100000000, T_BAND_ADSB1090 },
};

// Region 1 and 3 edges where they differ from Region 2
static const struct { uint8_t band, region; freq_t lo, hi; } region_edges[] = {
  {  0, ITU_R1,   1810000,   2000000 },        // 160m from 1.81
  {  1, ITU_R1,   3500000,   3800000 },        // 80m to 3.8
  {  2, ITU_R1,   5258500,   5406500 },        // 60m: the UK's 11 segments (covers WRC-15's 5.3515-5.3665)
  {  3, ITU_R1,   7000000,   7200000 },        // 40m to 7.2
  { 10, ITU_R1,  50000000,  52000000 },        // 6m to 52
  { 11, ITU_R1, 144000000, 146000000 },        // 2m to 146
  { 13, ITU_R1, 430000000, 440000000 },        // 70cm 430-440
  {  1, ITU_R3,   3500000,   3900000 },        // 80m to 3.9
  {  3, ITU_R3,   7000000,   7200000 },        // 40m to 7.2
  { 13, ITU_R3, 420000000, 440000000 },        // 70cm to 440
};

// MODE targets, Hz: [region 1, 2, 3][band][CW, DIGITAL, SSB, AM, FM]; 0: the band has no such mode
static const freq_t targets[3][BAND_COUNT][BAND_MODES - 1] = {
  { /* Region 1 (Europe, Africa) */
    /* 160m  */ {    1824000,    1839000,    1921500,    1855000,          0 },
    /* 80m   */ {    3535000,    3585000,    3700000,          0,          0 },
    /* 60m   */ {    5360500,    5360500,    5359000,          0,          0 },
    /* 40m   */ {    7020000,    7074000,    7125000,          0,          0 },
    /* 30m   */ {   10115000,   10140000,          0,          0,          0 },
    /* 20m   */ {   14035000,   14084500,   14231000,   14286000,          0 },
    /* 17m   */ {   18084000,   18105000,   18139000,          0,          0 },
    /* 15m   */ {   21035000,   21090000,   21300500,          0,          0 },
    /* 12m   */ {   24905000,   24925000,   24960000,          0,          0 },
    /* 10m   */ {   28035000,   28110000,   28660000,   29100000,   29600000 },
    /* 6m    */ {   50050000,   50300000,   50200000,          0,   51510000 },
    /* 2m    */ {  144075000,  144900000,  144300000,          0,  145500000 },
    /* 1.25m */ {  222075000,  223580000,  222100000,          0,  223500000 },
    /* 70cm  */ {  432085000,          0,  432200000,          0,  433500000 },
    /* 33cm  */ {  902100000,          0,  902100000,          0,  927500000 },
    /* 23cm  */ { 1296100000,          0, 1296100000,          0, 1294500000 },
    /* L433  */ {          0,  433920000,          0,          0,          0 },
    /* L868  */ {          0,  866500000,          0,          0,          0 },
    /* L915  */ {          0,  915000000,          0,          0,          0 },
    /* Air   */ {          0,          0,          0,  127500000,          0 },
    /* MURS  */ {          0,          0,          0,          0,  153210000 },
    /* Marine*/ {          0,          0,          0,          0,  159012500 },
    /* GMRS  */ {          0,          0,          0,          0,  465137500 },
    /* CB    */ {          0,          0,   27385000,   27185000,          0 },
    /* A978  */ {          0,  978000000,          0,          0,          0 },
    /* A1090 */ {          0, 1090000000,          0,          0,          0 },
  },
  { /* Region 2 (the Americas): ARRL, FCC Extra */
    /* 160m  */ {    1821500,    1805000,    1921500,    1885000,          0 },
    /* 80m   */ {    3535000,    3585000,    3800000,    3885000,          0 },
    /* 60m   */ {    5360500,    5360500,    5359000,          0,          0 },
    /* 40m   */ {    7035000,    7097500,    7212500,    7290000,          0 },
    /* 30m   */ {   10115000,   10140000,          0,          0,          0 },
    /* 20m   */ {   14035000,   14082500,   14250000,   14286000,          0 },
    /* 17m   */ {   18084000,   18105000,   18139000,          0,          0 },
    /* 15m   */ {   21035000,   21090000,   21325000,          0,          0 },
    /* 12m   */ {   24905000,   24925000,   24960000,          0,          0 },
    /* 10m   */ {   28035000,   28110000,   28650000,   29100000,   29600000 },
    /* 6m    */ {   50050000,   50700000,   50200000,          0,   52525000 },
    /* 2m    */ {  144050000,  145000000,  144200000,          0,  146520000 },
    /* 1.25m */ {  222075000,  223580000,  222100000,          0,  223500000 },
    /* 70cm  */ {  432085000,          0,  432100000,          0,  446000000 },
    /* 33cm  */ {  902100000,          0,  902100000,          0,  927500000 },
    /* 23cm  */ { 1296100000,          0, 1296100000,          0, 1294500000 },
    /* L433  */ {          0,  433920000,          0,          0,          0 },
    /* L868  */ {          0,  866500000,          0,          0,          0 },
    /* L915  */ {          0,  915000000,          0,          0,          0 },
    /* Air   */ {          0,          0,          0,  127500000,          0 },
    /* MURS  */ {          0,          0,          0,          0,  153210000 },
    /* Marine*/ {          0,          0,          0,          0,  159012500 },
    /* GMRS  */ {          0,          0,          0,          0,  465137500 },
    /* CB    */ {          0,          0,   27385000,   27185000,          0 },
    /* A978  */ {          0,  978000000,          0,          0,          0 },
    /* A1090 */ {          0, 1090000000,          0,          0,          0 },
  },
  { /* Region 3 (Asia-Pacific): IARU R3 2024 */
    /* 160m  */ {    1815000,    1835000,    1920000,    1855000,          0 },
    /* 80m   */ {    3517500,    3573000,    3750000,          0,          0 },
    /* 60m   */ {    5360500,    5360500,    5359000,          0,          0 },
    /* 40m   */ {    7015000,    7074000,    7130000,          0,          0 },
    /* 30m   */ {   10120000,   10140000,          0,          0,          0 },
    /* 20m   */ {   14035000,   14090000,   14231000,   14286000,          0 },
    /* 17m   */ {   18084000,   18105000,   18139000,          0,          0 },
    /* 15m   */ {   21035000,   21090000,   21300500,          0,          0 },
    /* 12m   */ {   24905000,   24925000,   24960000,          0,          0 },
    /* 10m   */ {   28035000,   28110000,   28660000,   29100000,   29600000 },
    /* 6m    */ {   50050000,   50300000,   50200000,          0,   52525000 },
    /* 2m    */ {  144050000,  144900000,  144200000,          0,  146500000 },
    /* 1.25m */ {  222075000,  223580000,  222100000,          0,  223500000 },
    /* 70cm  */ {  432085000,          0,  432100000,          0,  433500000 },
    /* 33cm  */ {  902100000,          0,  902100000,          0,  927500000 },
    /* 23cm  */ { 1296100000,          0, 1296100000,          0, 1294500000 },
    /* L433  */ {          0,  433920000,          0,          0,          0 },
    /* L868  */ {          0,  866500000,          0,          0,          0 },
    /* L915  */ {          0,  915000000,          0,          0,          0 },
    /* Air   */ {          0,          0,          0,  127500000,          0 },
    /* MURS  */ {          0,          0,          0,          0,  153210000 },
    /* Marine*/ {          0,          0,          0,          0,  159012500 },
    /* GMRS  */ {          0,          0,          0,          0,  465137500 },
    /* CB    */ {          0,          0,   27385000,   27185000,          0 },
    /* A978  */ {          0,  978000000,          0,          0,          0 },
    /* A1090 */ {          0, 1090000000,          0,          0,          0 },
  },
};

// The groups: runs of the table (DipStick's dt_groups)
static const struct { uint8_t first, count; uint16_t name; } groups[BAND_GROUPS] = {
  [BAND_GROUP_HF]      = {  0, 10, T_GROUP_HF },
  [BAND_GROUP_VHF_UHF] = { 10,  6, T_GROUP_VHF_UHF },
  [BAND_GROUP_LORA]    = { 16,  3, T_GROUP_LORA },
  [BAND_GROUP_OTHER]   = { 19,  7, T_GROUP_OTHER },
};

static const uint16_t mode_names[BAND_MODES] = { T_MODE_BAND, T_MODE_CW, T_MODE_DIGITAL, T_MODE_SSB, T_MODE_AM, T_MODE_FM };

static int ok(int b) { return b >= 0 && b < BAND_COUNT; }
static int region_of(int region) { return region == ITU_R1 || region == ITU_R3 ? region : ITU_R2; }

uint16_t band_name(int b) { return ok(b) ? bands[b].name : (uint16_t)T_BAND_CUSTOM; }

int band_group(int b) {
  for (int g = 0; ok(b) && g < BAND_GROUPS; g++)
    if (b >= groups[g].first && b < groups[g].first + groups[g].count) return g;
  return -1;
}
int band_group_first(int g) { return g >= 0 && g < BAND_GROUPS ? groups[g].first : 0; }
int band_group_count(int g) { return g >= 0 && g < BAND_GROUPS ? groups[g].count : 0; }
uint16_t band_group_name(int g) { return groups[g >= 0 && g < BAND_GROUPS ? g : 0].name; }
uint16_t band_mode_name(int m) { return mode_names[m >= 0 && m < BAND_MODES ? m : BAND_MODE_BAND]; }

static int edges(int b, int region) {          // the region_edges row, or -1 for the Region 2 edges
  region = region_of(region);
  for (unsigned i = 0; i < sizeof region_edges / sizeof region_edges[0]; i++)
    if (region_edges[i].band == b && region_edges[i].region == region) return (int)i;
  return -1;
}
freq_t band_lo(int b, int region) {
  if (!ok(b)) return 0;
  int e = edges(b, region);
  return e < 0 ? bands[b].lo : region_edges[e].lo;
}
freq_t band_hi(int b, int region) {
  if (!ok(b)) return 0;
  int e = edges(b, region);
  return e < 0 ? bands[b].hi : region_edges[e].hi;
}
freq_t band_center(int b, int region) {
  freq_t lo = band_lo(b, region), hi = band_hi(b, region);
  return lo + (hi - lo) / 2;
}

freq_t band_target(int b, int region, int m) {
  if (!ok(b)) return 0;
  if (m <= BAND_MODE_BAND || m >= BAND_MODES) return band_center(b, region);
  return targets[region_of(region) - 1][b][m - 1];
}

int band_mode_next(int b, int region, int m, int dir) {
  for (int i = 0; ok(b) && i < BAND_MODES; i++) {
    m += dir > 0 ? 1 : -1;
    if (m >= BAND_MODES) m = 0;
    if (m < 0) m = BAND_MODES - 1;
    if (band_target(b, region, m)) return m;
  }
  return BAND_MODE_BAND;
}

int band_at(freq_t f, int region) {
  for (int b = 0; b < BAND_COUNT; b++)
    if (f >= band_lo(b, region) && f <= band_hi(b, region)) return b;
  return -1;
}

void band_sweep_edges(freq_t lo, freq_t hi, freq_t fmin, freq_t fmax, freq_t *s_lo, freq_t *s_hi) {
  freq_t m = (hi - lo) / 2;                 // half a band each side (check.c, Antenna Check)
  *s_lo = lo > fmin + m ? lo - m : fmin;
  *s_hi = hi + m < fmax ? hi + m : fmax;
}
