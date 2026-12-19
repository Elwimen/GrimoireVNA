/* GrimoireVNA: what the screens share (T047). GPL v3 or later. */
// See screens.h.
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "screens.h"

int screens_vbat(void) {
  int v = adc_vbat_read();
  return v > 0 ? v / 10 * 10 : v;
}

void screens_flush(int y, int h, const uint16_t *buf) {
  (void)buf;
  lcd_bulk(0, y, gfx_width(), h);
}
