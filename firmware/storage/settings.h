/* GrimoireVNA: the settings record (T042). GPL v3 or later. */
// data-model.md "Settings", kept as one GVC1 record (storage/gvc1.h) in the settings page of flash
// (SAVE_CONFIG_ADDR, 0x0803F800), where DipStick DT-2.0 kept its config.
//
// The body has two parts: the settings of data-model.md, and the NanoVNA-D values its kept shell
// commands change and save (threshold, tcxo, vbat_offset, bandwidth, ...), which DipStick kept in
// the same page; without them a value set over USB would not survive a power cycle.
//
// At run time NanoVNA-D's code reads `config` (nanovna.h) and the screens read UI_FLAGS in it
// (ui/uiflags.h); the settings that config has no place for are in `settings`. config_save() and
// config_recall() (nanovna.h) go through this record.
//
// First start (no valid record): a valid DipStick config in the page gives five settings, once:
// touch calibration, clock chip, brightness, screen flip and jog direction (owner's decision,
// 2026-12-20); the rest are defaults. Calibrations are never carried over (FR-007).
//
// A later firmware may make the body longer: fields past a stored body's length take their
// defaults (FR-005, newer firmware migrates).
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

#define SETTINGS_CHIP_SI5351   0
#define SETTINGS_CHIP_MS5351   1
#define SETTINGS_CHIP_SWC5351  2
#define SETTINGS_KEYS_OFF        0    // the chart's keys always shown
#define SETTINGS_KEYS_LANDSCAPE  1    // hidden after a moment in the landscape view (the default)
#define SETTINGS_KEYS_PORTRAIT   2
#define SETTINGS_KEYS_BOTH       3

#define SETTINGS_TOOLS           6    // the main menu's TOOLS: two rows of tiles
#define TOOLS_DEFAULT "CABL" "COAX" "LOSS" "FILT" "CHOK" "DIPS"
#define TOOL_CABLE    "CABL"          // Cable Check, a screen and not a module

typedef struct {
  // data-model.md Settings
  uint8_t  clock_chip;             // SETTINGS_CHIP_*
  uint8_t  flipped;                // orientation: 0 ports on top, 1 the other way up
  uint8_t  brightness;             // 10..100 %
  uint8_t  jog_reverse;
  int16_t  touch_cal[4];           // all 0: not calibrated
  uint8_t  itu_region;             // 1..3
  uint8_t  z_ref;                  // 0: 50 ohm, 1: 75 ohm
  uint8_t  units;                  // 0: metres, 1: feet
  uint8_t  menu_style;             // 0: icons and labels, 1: labels only
  char     language[8];            // a language file's code; "" English
  uint8_t  last_band;              // band id, 0xFF none
  uint8_t  coax_type;              // index, 0xFF custom
  uint16_t coax_vf;                // custom velocity factor x1000 (300..990)
  uint32_t custom_lo, custom_hi;   // the custom range, both 0: none
  // NanoVNA-D's saved values (its shell commands)
  uint32_t harmonic_threshold;     // threshold
  int32_t  if_freq;
  uint32_t xtal_freq;              // tcxo
  uint32_t serial_speed;
  float    measure_r;
  uint16_t vna_mode;
  uint16_t dac_value;
  uint16_t vbat_offset;
  uint16_t bandwidth;
  uint8_t  lever;
  uint8_t  reserved[3];
  uint32_t bulk_bands;             // bulk calibration's bands, bit b: band b (owner, 2026-12-21)
  uint8_t  keys_hide;              // chart keys hide after a moment: SETTINGS_KEYS_* (owner, 2026-12-22)
  uint8_t  keys_delay;             // ... after this many tenths of a second (5..100)
  uint16_t chart_traces;           // the Traces chart's four, 4 bits each, the first lowest (chart.c); 0: the default
  uint32_t range_lo, range_hi;     // the measuring tools' range (owner, 2026-12-23), both 0: 100 kHz to 900 MHz (tool_range)
  char     tools[SETTINGS_TOOLS][4];   // the menu's TOOLS, in order: module ids, or TOOL_CABLE; the first zero ends them (owner, 2026-12-23)
  uint8_t  hold_time;              // a finger held this many tenths of a second opens a key's menu (2..20; owner, 2026-12-25)
  uint8_t  reserved2[3];
  int32_t  clock_ppb;              // the 26 MHz crystal against a reference, parts in 10^9 (Counter; owner, 2026-12-29); 0: not known
  char     station[2][12];         // the callsign, with an SSID (SP9ABC-9), and the locator (JO90XB, 4 to 10), for the modes that send them (2027-01-02)
} settings_t;
_Static_assert(sizeof(settings_t) == 140, "settings_t: a new field goes at the end (and the size here changes)");

extern settings_t settings;

void settings_defaults(settings_t *s);
// A DipStick DT-2.0 config image (its config_t, magic and checksum) to settings: the five carried
// over, the rest defaults; false if it is not a valid DipStick config
bool settings_from_dipstick(const void *image, uint32_t size, settings_t *s);
// A stored body (length bytes) to settings: fields past length take their defaults
void settings_from_body(const void *body, uint32_t length, settings_t *s);
void settings_apply(const settings_t *s);       // into config and UI_FLAGS (and `settings`)
void settings_capture(settings_t *s);           // from config, UI_FLAGS and `settings`

#endif
