/* GrimoireVNA: the PC simulator's screens (constitution III), the seed of T034. GPL v3 or later. */
// Builds the firmware's own screen code for the PC: ui/placeholder.c with the drawing layer, the
// theme, the text table and the fallback fonts, against stand-ins for the LCD, the sweep settings,
// the calibration state and the battery. Each state is drawn, written to out/<name>.ppm for
// people, and its pixels hashed (FNV-1a) against golden.txt.
//
//   screens --check golden.txt     compare (prints ALL PASSED or the screens that changed)
//   screens --update golden.txt    rewrite golden.txt (only when a screen is meant to change)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "ch.h"
#include "nanovna.h"

// Stand-ins for the firmware around the screen
RTC_TypeDef fake_rtc;
config_t config;
properties_t current_props;
pixel_t spi_buffer[SPI_BUFFER_SIZE];
static int sim_cal = 0, sim_vbat = 4120, sim_rotation = -1;
int16_t adc_vbat_read(void) { return sim_vbat; }
void lcd_set_rotation(uint8_t r) { sim_rotation = r; }
void lcd_set_flip(bool flip) { sim_rotation = flip ? 2 : 0; }
int plot_printf(char *str, int size, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  int n = vsnprintf(str, size, fmt, ap);
  va_end(ap);
  return n;
}

// The "LCD": lcd_bulk copies the band out of spi_buffer
static uint16_t frame[480 * 480];
static int frame_w;
void lcd_bulk(int x, int y, int w, int h) {
  (void)x;
  frame_w = w;
  for (int i = 0; i < w * h; i++) {
    uint16_t v = ((uint16_t *)spi_buffer)[i];
    frame[y * w + i] = (uint16_t)((v >> 8) | (v << 8));        // the band is byte-swapped for the LCD
  }
}

#include "placeholder.c"
#include "gfx.c"
#include "theme.c"
#include "text.c"
#include "text_table.c"
#include "fonts/fallback.c"

measure_cal_t measure_cal_state(void) { return (measure_cal_t)sim_cal; }

static uint32_t hash(int w, int h) {
  uint32_t v = 2166136261u;
  for (int i = 0; i < w * h; i++) { v = (v ^ (frame[i] & 0xFF)) * 16777619u; v = (v ^ (frame[i] >> 8)) * 16777619u; }
  return v;
}

static void save_ppm(const char *name, int w, int h) {
  char path[128];
  snprintf(path, sizeof path, "out/%s.ppm", name);
  FILE *f = fopen(path, "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", w, h);
  for (int i = 0; i < w * h; i++) {
    uint16_t c = frame[i];
    unsigned char rgb[3] = { (unsigned char)((c >> 11) << 3), (unsigned char)(((c >> 5) & 63) << 2), (unsigned char)((c & 31) << 3) };
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

typedef struct { const char *name; uint32_t hash; } shot_t;
static shot_t shots[16];
static int n_shots;

static void shoot(const char *name) {
  memset(frame, 0, sizeof frame);
  placeholder_draw(REDRAW_CLRSCR);
  shots[n_shots].name = name;
  shots[n_shots].hash = hash(frame_w, 480);
  save_ppm(name, frame_w, 480);
  n_shots++;
}

int main(int argc, char **argv) {
  int fails = 0;
  // A unit as it starts: the default sweep, no calibration
  frequency0 = 50000; frequency1 = 900000000; sweep_points = 201;
  placeholder_init();
  if (sim_rotation != 3) { printf("FAIL the placeholder must turn the panel to portrait, ports on top (rotation %d)\n", sim_rotation); fails++; }
  shoot("placeholder_uncalibrated");
  // Calibrated on HF, 21 points, a lower battery
  frequency0 = 1000000; frequency1 = 30000000; sweep_points = 21; sim_cal = 2; sim_vbat = 3870;
  shoot("placeholder_calibrated");
  // Rough calibration (Wide, or a chip changed), no battery reading
  sim_cal = 1; sim_vbat = -1;
  shoot("placeholder_rough");
  // The other portrait way up, as Settings stores it
  config._reserved[1] |= 1;
  placeholder_landscape(false);
  if (sim_rotation != 1) { printf("FAIL the flipped setting must turn the panel the other portrait way (rotation %d)\n", sim_rotation); fails++; }

  if (argc == 3 && strcmp(argv[1], "--update") == 0) {
    FILE *f = fopen(argv[2], "w");
    if (!f) { perror(argv[2]); return 1; }
    for (int i = 0; i < n_shots; i++) fprintf(f, "%s %08x\n", shots[i].name, shots[i].hash);
    fclose(f);
    printf("golden: %d screenshots written\n", n_shots);
    return fails != 0;
  }
  if (argc == 3 && strcmp(argv[1], "--check") == 0) {
    FILE *f = fopen(argv[2], "r");
    if (!f) { perror(argv[2]); return 1; }
    char name[64]; unsigned h; int found = 0;
    while (fscanf(f, "%63s %x", name, &h) == 2) {
      for (int i = 0; i < n_shots; i++)
        if (strcmp(shots[i].name, name) == 0) {
          found++;
          if (shots[i].hash != h) { printf("  FAIL screen changed: %s\n", name); fails++; }
        }
    }
    fclose(f);
    if (found != n_shots) { printf("  FAIL golden.txt has %d of the %d screens\n", found, n_shots); fails++; }
    printf("golden: %d screenshots compared\n", n_shots);
  }
  printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
