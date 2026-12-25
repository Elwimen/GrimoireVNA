/* GrimoireVNA: the settings record (T042). GPL v3 or later. */
// See settings.h. config_save() and config_recall() replace DipStick's in data_storage.c.
#include <stddef.h>
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "si5351.h"
#include "gvc1.h"
#include "uiflags.h"
#include "settings.h"

settings_t settings;

void settings_defaults(settings_t *s) {
  memset(s, 0, sizeof *s);
  static const int16_t touch[4] = DEFAULT_TOUCH_CONFIG;
  s->clock_chip = SETTINGS_CHIP_MS5351;          // most current units (data-model.md)
  s->brightness = DEFAULT_BRIGHTNESS;
  memcpy(s->touch_cal, touch, sizeof touch);
  s->itu_region = 1;
  s->last_band = 0xFF;
  s->coax_type = 0;
  s->coax_vf = 660;
  s->harmonic_threshold = si5351_default_threshold(SETTINGS_CHIP_MS5351);
  s->if_freq = FREQUENCY_OFFSET;
  s->xtal_freq = XTALFREQ;
  s->serial_speed = SERIAL_DEFAULT_BITRATE;
  s->measure_r = MEASURE_DEFAULT_R;
  s->dac_value = 1922;
  s->vbat_offset = 420;
  s->bandwidth = BANDWIDTH_1000;
  s->lever = LM_MARKER;
  s->keys_hide = SETTINGS_KEYS_BOTH;  // owner, 2026-12-23: in portrait too
  s->keys_delay = 10;                 // 1 s
  s->hold_time = 5;                   // 0.5 s
  memcpy(s->tools, TOOLS_DEFAULT, sizeof s->tools);
}

// DipStick's checksum (data_storage.c), over the config without its last word
static uint32_t dipstick_sum(const uint32_t *p, uint32_t words) {
  uint32_t v = 0;
  while (words--) v = __ROR(v, 31) + *p++;
  return v;
}

bool settings_from_dipstick(const void *image, uint32_t size, settings_t *s) {
  config_t c;
  if (size < sizeof c) return false;
  memcpy(&c, image, sizeof c);
  if (c.magic != CONFIG_MAGIC || dipstick_sum((const uint32_t *)&c, (sizeof c - sizeof c.checksum) / 4) != c.checksum)
    return false;
  settings_defaults(s);
  memcpy(s->touch_cal, c._touch_cal, sizeof s->touch_cal);
  if (c._band_mode <= SETTINGS_CHIP_SWC5351) {
    s->clock_chip = c._band_mode;
    s->harmonic_threshold = si5351_default_threshold(c._band_mode);
  }
  if (c._brightness >= 10 && c._brightness <= 100) s->brightness = c._brightness;
  s->flipped = (c._reserved[1] & UI_FLAG_ROT_ALT) != 0;     // DipStick's bits (uiflags.h)
  s->jog_reverse = (c._reserved[1] & UI_FLAG_JOG_REV) != 0;
  return true;
}

void settings_from_body(const void *body, uint32_t length, settings_t *s) {
  settings_defaults(s);
  memcpy(s, body, length < sizeof *s ? length : sizeof *s);
  // A record from before the TOOLS were chosen: its landscape-only keys were the default then
  if (length <= offsetof(settings_t, tools) && s->keys_hide == SETTINGS_KEYS_LANDSCAPE) s->keys_hide = SETTINGS_KEYS_BOTH;
}

void settings_apply(const settings_t *s) {
  if (s != &settings) settings = *s;
  memcpy(config._touch_cal, s->touch_cal, sizeof config._touch_cal);
  config._band_mode = s->clock_chip;
  config._brightness = s->brightness;
  config._harmonic_freq_threshold = s->harmonic_threshold;
  config._IF_freq = s->if_freq;
  config._xtal_freq = s->xtal_freq;
  config._serial_speed = s->serial_speed;
  config._measure_r = s->measure_r;
  config._vna_mode = s->vna_mode;
  config._dac_value = s->dac_value;
  config._vbat_offset = s->vbat_offset;
  config._bandwidth = s->bandwidth;
  config._lever_mode = s->lever;
  // The flag byte DipStick shared: the screens' bits (uiflags.h) and the analyzer's 75 ohm bit
  UI_FLAGS = (uint8_t)((UI_FLAGS & ~(UI_FLAG_ROT_ALT | UI_FLAG_JOG_REV | UI_FLAG_Z75)) |
                       (s->flipped ? UI_FLAG_ROT_ALT : 0) | (s->jog_reverse ? UI_FLAG_JOG_REV : 0) | (s->z_ref ? UI_FLAG_Z75 : 0));
}

void settings_capture(settings_t *s) {
  if (s != &settings) *s = settings;
  memcpy(s->touch_cal, config._touch_cal, sizeof s->touch_cal);
  s->clock_chip = config._band_mode;
  s->brightness = config._brightness;
  s->harmonic_threshold = config._harmonic_freq_threshold;
  s->if_freq = config._IF_freq;
  s->xtal_freq = config._xtal_freq;
  s->serial_speed = config._serial_speed;
  s->measure_r = config._measure_r;
  s->vna_mode = config._vna_mode;
  s->dac_value = config._dac_value;
  s->vbat_offset = config._vbat_offset;
  s->bandwidth = config._bandwidth;
  s->lever = config._lever_mode;
  s->flipped = (UI_FLAGS & UI_FLAG_ROT_ALT) != 0;
  s->jog_reverse = (UI_FLAGS & UI_FLAG_JOG_REV) != 0;
  s->z_ref = (UI_FLAGS & UI_FLAG_Z75) != 0;
}

#ifndef SETTINGS_NO_FLASH
// The unit's flash (drivers/flash.c)
static void fl_erase(uint32_t addr, uint32_t size) { flash_erase_pages(addr, size); }
static void fl_program(uint32_t addr, const uint16_t *data, uint32_t n) { flash_program_half_words(addr, data, n); }
static const uint8_t *fl_map(uint32_t addr) { return (const uint8_t *)addr; }
static const gvc1_flash_t unit_flash = { fl_erase, fl_program, fl_map, battery_save_ok };
#define SETTINGS_FLASH (&unit_flash)
#endif

int config_save(void) {
  settings_capture(&settings);              // in place: main()'s small stack saves them too
  return gvc1_flash_save(SETTINGS_FLASH, SAVE_CONFIG_ADDR, SAVE_CONFIG_SIZE, GVC1_KIND_SETTINGS, &settings, sizeof settings) ? 0 : -1;
}

// `clearconfig`: the settings page erased; the defaults at the next start. Calibrations are files
// on the card and stay.
void clear_all_config_prop_data(void) {
  SETTINGS_FLASH->erase(SAVE_CONFIG_ADDR, SAVE_CONFIG_SIZE);
}

// 0: the settings record was read; 1: DipStick's settings were carried over (and saved as a
// record); -1: neither, the defaults are in use
int config_recall(void) {
  settings_t s;
  uint32_t len;
  const uint8_t *page = SETTINGS_FLASH->map(SAVE_CONFIG_ADDR);
  const void *body = gvc1_check(page, SAVE_CONFIG_SIZE, GVC1_KIND_SETTINGS, &len);
  if (body) { settings_from_body(body, len, &s); settings_apply(&s); return 0; }
  if (settings_from_dipstick(page, SAVE_CONFIG_SIZE, &s)) {
    settings_apply(&s);
    gvc1_flash_save(SETTINGS_FLASH, SAVE_CONFIG_ADDR, SAVE_CONFIG_SIZE, GVC1_KIND_SETTINGS, &s, sizeof s);
    return 1;
  }
  settings_defaults(&s);
  settings_apply(&s);
  return -1;
}
