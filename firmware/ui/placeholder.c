/* GrimoireVNA: the portrait panel and the display list memory the screens share (T034). GPL v3 or later. */
// See placeholder.h. (Its M0 screen, shown as About, gave way to screens/about.c, T074.)
// Portrait 320 x 480 with the ports on top (LCD rotation 3), or the other portrait way up when Settings chose it (rotation 1, the same stored bit DipStick used, so the
// setting survives). The stock touch-calibration and update-mode screens are laid out for
// landscape: placeholder_landscape() turns the panel for them and back.
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "gfx.h"
#include "placeholder.h"
#include "uiflags.h"

#define ROT_PORTRAIT      3                 // MADCTL MX: ports on top
#define ROT_PORTRAIT_ALT  1                 // the other portrait way up

static uint32_t GFX_CCM gfx_mem[(GFX_MEMORY + (sizeof(void *) - 4) * 2 * GFX_MAX_PRIMS) / 4];

static void rotate_portrait(void) {
  lcd_set_rotation((UI_FLAGS & UI_FLAG_ROT_ALT) ? ROT_PORTRAIT_ALT : ROT_PORTRAIT);
}

void placeholder_init(void) {
  gfx_set_memory(gfx_mem, sizeof gfx_mem);
  gfx_set_orientation(GFX_PORTRAIT);
  rotate_portrait();
}

void placeholder_landscape(bool on) {
  if (on) {
#ifdef __FLIP_DISPLAY__
    lcd_set_flip(VNA_MODE(VNA_MODE_FLIP_DISPLAY));
#else
    lcd_set_rotation(0);
#endif
    return;
  }
  rotate_portrait();
}
