/* GrimoireVNA: host test of the settings record, firmware/storage/settings.c (T042). GPL v3 or later. */
// data-model.md "Settings" in one GVC1 record at SAVE_CONFIG_ADDR, on the strict flash model:
//   - the defaults (MS5351 and its threshold, ...);
//   - config_save() then config_recall() gives back every setting, data-model's and NanoVNA-D's;
//   - first start over DipStick's config: the five settings carried over (touch calibration,
//     clock chip, brightness, flip, jog), the rest defaults, and a record written;
//   - DipStick's config with a bad checksum, or an erased page: the defaults, nothing written;
//   - a shorter (older) body: the fields past it take their defaults;
//   - the flag byte's other bits are kept;
//   - a power cut while the carried-over settings are written leaves no wrong record;
//   - clearconfig erases the settings page.
#include <stdio.h>
#include <string.h>
#include "ch.h"
#include "nanovna.h"
config_t config;
bool i2c_transfer(uint8_t addr, const uint8_t *w, size_t wn) { (void)addr; (void)w; (void)wn; return true; }
bool i2c_receive(uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn) {
  (void)addr; (void)w; (void)wn; memset(r, 0, rn); return true;
}
void tlv320aic3204_set_gain(uint8_t lgain, uint8_t rgain) { (void)lgain; (void)rgain; }
void generate_DSP_Table(int offset) { (void)offset; }
#define chThdSleepMicroseconds(us) ((void)(us))
#define US2ST(us) (us)
#include "si5351.c"
#include "gvc1.c"
#include "crc32.c"
#include "flash_model.h"
#define SETTINGS_NO_FLASH
#define SETTINGS_FLASH (&fl)
#include "settings.c"

static int fails, checks;
#define CHECK(cond, ...) do { int ok_ = (cond); checks++; printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

static uint8_t *page(void) { return &mem[SAVE_CONFIG_ADDR - BASE]; }
static void fresh_config(void) { memset(&config, 0x5A, sizeof config); memset(&settings, 0x5A, sizeof settings); }

// A DipStick DT-2.0 config as it would be in the page, with its checksum
static void dipstick_page(bool good) {
  config_t c;
  memset(&c, 0, sizeof c);
  c.magic = CONFIG_MAGIC;
  c._touch_cal[0] = 414; c._touch_cal[1] = 703; c._touch_cal[2] = 3492; c._touch_cal[3] = 3422;
  c._band_mode = SETTINGS_CHIP_SWC5351;
  c._brightness = 55;
  c._reserved[1] = UI_FLAG_ROT_ALT | UI_FLAG_JOG_REV | UI_FLAG_Z75;
  c._harmonic_freq_threshold = 298000000;      // as the owner's unit had it
  c._xtal_freq = 26000500;
  c._vbat_offset = 333;
  c.checksum = dipstick_sum((const uint32_t *)&c, (sizeof c - sizeof c.checksum) / 4) + (good ? 0 : 1);
  wipe();
  memcpy(page(), &c, sizeof c);
}

static void defaults(void) {
  printf("defaults\n");
  settings_t s;
  settings_defaults(&s);
  static const int16_t touch[4] = DEFAULT_TOUCH_CONFIG;
  CHECK(s.clock_chip == SETTINGS_CHIP_MS5351 && s.harmonic_threshold == 290000110u, "MS5351, with its 290.00011 MHz threshold");
  CHECK(!memcmp(s.touch_cal, touch, sizeof touch) && s.brightness == DEFAULT_BRIGHTNESS && !s.flipped && !s.jog_reverse,
        "the touch calibration and brightness of NanoVNA-D, ports on top, jog normal");
  CHECK(s.itu_region == 1 && s.z_ref == 0 && s.units == 0 && s.menu_style == 0 && s.language[0] == 0 && s.last_band == 0xFF &&
        s.custom_lo == 0 && s.custom_hi == 0, "region 1, 50 ohm, metres, icons, English, no band, no custom range");
  wipe(); fresh_config();
  CHECK(config_recall() == -1 && config._band_mode == SETTINGS_CHIP_MS5351 && config._xtal_freq == XTALFREQ,
        "an erased page: the defaults are in use");
  CHECK(steps == 0 || page()[0] == 0xFF, "and nothing is written");
}

static void round_trip(void) {
  printf("save and recall\n");
  wipe();
  config_recall();
  config._touch_cal[0] = 111; config._band_mode = SETTINGS_CHIP_SI5351; config._brightness = 42;
  config._harmonic_freq_threshold = 280000000; config._xtal_freq = 25999000; config._vbat_offset = 400;
  config._bandwidth = 3; config._IF_freq = 12000; config._vna_mode = 0x21; config._lever_mode = 2;
  UI_FLAGS = UI_FLAG_JOG_REV | UI_FLAG_Z75 | 0x80;
  settings.itu_region = 2; settings.units = 1; settings.menu_style = 1; strcpy(settings.language, "DE");
  settings.last_band = 7; settings.custom_lo = 7000000; settings.custom_hi = 7300000; settings.coax_type = 0xFF; settings.coax_vf = 820;
  CHECK(config_save() == 0 && faults == 0, "config_save writes the record (%d faults)", faults);
  fresh_config();
  UI_FLAGS = 0x80;
  CHECK(config_recall() == 0, "config_recall reads it");
  CHECK(config._touch_cal[0] == 111 && config._band_mode == SETTINGS_CHIP_SI5351 && config._brightness == 42 &&
        config._harmonic_freq_threshold == 280000000 && config._xtal_freq == 25999000 && config._vbat_offset == 400 &&
        config._bandwidth == 3 && config._IF_freq == 12000 && config._vna_mode == 0x21 && config._lever_mode == 2,
        "NanoVNA-D's values come back");
  CHECK((UI_FLAGS & (UI_FLAG_ROT_ALT | UI_FLAG_JOG_REV | UI_FLAG_Z75)) == (UI_FLAG_JOG_REV | UI_FLAG_Z75) && (UI_FLAGS & 0x80),
        "flip, jog and 75 ohm come back; the flag byte's other bits are kept (%02x)", UI_FLAGS);
  CHECK(settings.itu_region == 2 && settings.units == 1 && settings.menu_style == 1 && !strcmp(settings.language, "DE") &&
        settings.last_band == 7 && settings.custom_lo == 7000000 && settings.custom_hi == 7300000 &&
        settings.coax_type == 0xFF && settings.coax_vf == 820 && settings.z_ref == 1, "data-model's settings come back");
}

static void dipstick(void) {
  printf("first start over DipStick\n");
  dipstick_page(true);
  fresh_config();
  CHECK(config_recall() == 1, "DipStick's config is recognised");
  CHECK(config._touch_cal[0] == 414 && config._touch_cal[3] == 3422 && config._band_mode == SETTINGS_CHIP_SWC5351 &&
        config._brightness == 55 && (UI_FLAGS & UI_FLAG_ROT_ALT) && (UI_FLAGS & UI_FLAG_JOG_REV),
        "touch calibration, clock chip, brightness, flip and jog carried over");
  CHECK(config._harmonic_freq_threshold == 300000110u && config._xtal_freq == XTALFREQ && config._vbat_offset == 420 &&
        !(UI_FLAGS & UI_FLAG_Z75), "the rest are defaults: the chip's threshold (not 298 MHz), tcxo, battery offset, 50 ohm");
  fresh_config();
  CHECK(config_recall() == 0 && config._brightness == 55, "and saved as a record: the next start reads it");
  dipstick_page(false);
  fresh_config();
  CHECK(config_recall() == -1 && config._brightness == DEFAULT_BRIGHTNESS, "a DipStick config with a bad checksum: defaults");

  // A power cut at every step of writing the carried-over settings
  int wrong = 0, total = 0;
  dipstick_page(true); steps = 0; fresh_config(); config_recall(); total = (int)steps;
  for (int cut = 0; cut <= total; cut++) {
    dipstick_page(true);
    budget = cut;
    fresh_config(); config_recall();
    budget = -1;
    fresh_config();
    int r = config_recall();
    if (r == 0 && config._brightness != 55) wrong++;
    if (r == 1 && config._brightness != 55) wrong++;
  }
  CHECK(wrong == 0 && total > 10, "a cut at each of %d steps of the first save: never wrong settings", total);
}

static void clearing(void) {
  printf("clearconfig\n");
  wipe(); config_recall(); config._brightness = 42; config_save();
  clear_all_config_prop_data();
  fresh_config();
  CHECK(config_recall() == -1 && config._brightness == DEFAULT_BRIGHTNESS && faults == 0, "the settings page erased: the defaults at the next start");
}

static void older_body(void) {
  printf("a shorter (older) body\n");
  settings_t s, t;
  settings_defaults(&s);
  s.brightness = 33; s.itu_region = 3; s.xtal_freq = 1;
  settings_from_body(&s, offsetof(settings_t, harmonic_threshold), &t);
  CHECK(t.brightness == 33 && t.itu_region == 3 && t.xtal_freq == XTALFREQ && t.harmonic_threshold == 290000110u,
        "fields within it are read, fields past it take their defaults");
  s.keys_delay = 25; s.hold_time = 99;
  settings_from_body(&s, 108, &t);           // as stored by the firmware before 2026-12-25
  CHECK(t.hold_time == 5 && t.keys_delay == 25 && t.brightness == 33 && !memcmp(t.tools, s.tools, sizeof t.tools), "a record from before the hold time: 0.5 s, all else kept");
}

int main(void) {
  defaults();
  round_trip();
  dipstick();
  clearing();
  older_body();
  printf("%s: %d of %d checks failed\n", fails ? "FAILED" : "ALL PASSED", fails, checks);
  return fails != 0;
}
