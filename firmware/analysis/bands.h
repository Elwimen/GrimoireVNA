/* GrimoireVNA: the band tables per ITU region (T056), from DipStick's dt_analyzer.c and dt_ui.c (DT-2.0 test 7). GPL v3 or later. See CREDITS.md. */
//
// data-model.md "Band", FR-011, FR-012. Constant tables in flash:
//   - 26 bands: 160m to 23cm, LoRa 433/868/915, Airband, MURS, Marine, GMRS/FRS, CB and DipStick's
//     ADS-B 978 and 1090. The index is stable (saved results and settings will name bands by it):
//     new bands go at the end;
//   - their edges in ITU Region 2 (the US), with Region 1 and 3 edges where those differ;
//   - the MODE targets per region: the middle of the band plan's segment for CW, digital and SSB,
//     a calling or centre-of-activity frequency for AM and FM; a band has only some modes;
//   - four groups for Multi-band Scan and the band list: HF, VHF/UHF, LoRa/ISM, other services.
// The custom range (data-model.md Settings.custom_range) is the settings' and the screens' (T059).
// Pure: the region is an argument, nothing is kept here.
//
#ifndef BANDS_H
#define BANDS_H

#include <stdint.h>
#include "measure.h"

#define BAND_COUNT   26
#define BAND_CUSTOM  BAND_COUNT                 // Settings.last_band for the custom range

enum { BAND_GROUP_HF, BAND_GROUP_VHF_UHF, BAND_GROUP_LORA, BAND_GROUP_OTHER, BAND_GROUPS };
enum { BAND_MODE_BAND, BAND_MODE_CW, BAND_MODE_DIGITAL, BAND_MODE_SSB, BAND_MODE_AM, BAND_MODE_FM, BAND_MODES };
#define ITU_R1  1
#define ITU_R2  2
#define ITU_R3  3                            // any other value is taken as Region 2

uint16_t band_name(int b);                   // text id (text_table.h); T_BAND_CUSTOM for no band
int      band_group(int b);                  // BAND_GROUP_*, or -1
int      band_group_first(int g);            // the group's bands are first .. first + count - 1
int      band_group_count(int g);
uint16_t band_group_name(int g);             // text id
uint16_t band_mode_name(int m);              // text id

freq_t   band_lo(int b, int region);         // the band's edges in that region; 0 for no band
freq_t   band_hi(int b, int region);
freq_t   band_center(int b, int region);
// The target for MODE m: BAND_MODE_BAND the band's centre; another mode its target in that
// region, or 0 when the band has no such mode there
freq_t   band_target(int b, int region, int m);
// The next MODE after m in direction dir (+1, -1) that the band has in that region, BAND always
int      band_mode_next(int b, int region, int m, int dir);
// The first band whose edges in that region hold f, or -1 (a frequency in no band: FR-011's
// custom range, Story 2 scenario 3)
int      band_at(freq_t f, int region);
// What Antenna Check sweeps for edges lo..hi: half the band again on each side, kept within
// fmin..fmax (the unit's range); a band calibration covers exactly this (owner, 2026-12-21)
void     band_sweep_edges(freq_t lo, freq_t hi, freq_t fmin, freq_t fmax, freq_t *s_lo, freq_t *s_hi);

#endif
