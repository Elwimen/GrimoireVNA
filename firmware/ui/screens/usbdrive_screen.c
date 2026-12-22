/* GrimoireVNA: the USB drive screen (T099), on DipStick's overlay-poc drive screen (dt_mods.c). GPL v3 or later. See CREDITS.md. */
// FR-053, contracts/usb-drive.md, contracts/ui-screens.md "USB drive": the SD card as a USB drive on
// the PC, from when this screen opens until DONE. The PC is served by the main loop
// (usbdrive_poll, main.c); this screen shows how far it is, the card's size and what the PC read
// and wrote. Without a card it says so, and USB stays the serial port.
// Jog: a push (or a long push) is DONE, a turn does nothing. Touch: DONE.
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "screen.h"
#include "screens.h"
#include "usbdrive.h"

#define LIST_Y0  (SCR_STATUS_H + 5)
#define ROW_H    30
#define ROWS     4
#define COUNT_MS 500                         // the counts on the screen change at most this often: drawing takes time from the PC

static void enter(void) { usbdrive_start(); }

static const scr_keys_t *keys(void) {
  static scr_keys_t k;
  k = (scr_keys_t){ { { text(T_KEY_DONE), NULL, 1, 0, KEY_MAIN } }, 1 };
  return &k;
}

static const char *kb(uint32_t v) {
  char s[16];
  if (v < 10000) plot_printf(s, sizeof s, "%u KB", (unsigned)v);
  else plot_printf(s, sizeof s, "%u MB", (unsigned)(v / 1024));
  return gfx_strdup(s);
}
static const char *size(uint32_t sectors) {      // as a PC counts it: 1 GB = 1024 MB
  char s[16];
  uint32_t mb = sectors / 2048, tenths = (mb * 10 + 512) / 1024;
  if (mb < 1024) plot_printf(s, sizeof s, "%u MB", (unsigned)mb);
  else plot_printf(s, sizeof s, "%u.%u GB", (unsigned)(tenths / 10), (unsigned)(tenths % 10));
  return gfx_strdup(s);
}

static usbdrive_t shown;
static int16_t shown_vbat;
static systime_t shown_at;

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  usbdrive_t v = *usbdrive_status();
  int16_t vbat = (int16_t)screens_vbat();
  if (!fresh && v.state == shown.state && vbat == shown_vbat &&
      ((v.kb_read == shown.kb_read && v.kb_written == shown.kb_written) || chVTGetSystemTimeX() - shown_at < MS2ST(COUNT_MS))) return;
  shown = v; shown_vbat = vbat; shown_at = chVTGetSystemTimeX();
  gfx_begin(theme->bg);
  scr_status_t st = { text(T_MENU_USBDRIVE), true, NULL, -1, NULL, vbat };
  scr_status(&st);
  uint16_t pc = T_USB_WAITING, note = T_USB_NOTE_WAITING;
  if (v.state == USBDRIVE_CONNECTED)    { pc = T_USB_CONNECTED; note = v.wp ? T_USB_NOTE_WP : T_USB_NOTE_CONNECTED; }
  else if (v.state == USBDRIVE_EJECTED) { pc = T_USB_EJECTED;   note = T_USB_NOTE_EJECTED; }
  int y = LIST_Y0;
  if (v.state == USBDRIVE_NO_CARD || v.state == USBDRIVE_OFF) { note = T_USB_NO_CARD; y += 8; }
  else {
    scr_row_t *r = screens_rows;
    r[0] = (scr_row_t){ .name = text(T_USB_PC),      .value = text((text_id_t)pc) };
    r[1] = (scr_row_t){ .name = text(T_USB_CARD),    .value = size(v.sectors) };
    r[2] = (scr_row_t){ .name = text(T_USB_READ),    .value = kb(v.kb_read) };
    r[3] = (scr_row_t){ .name = text(T_USB_WRITTEN), .value = kb(v.kb_written) };
    scr_list_t l = { r, ROWS, 255, 0, ROW_H, false };
    y += ROWS * ROW_H;
    scr_list(LIST_Y0, y, &l);
    y += 14;
  }
  screens_wrap(11, y, SCR_W - 22, font(F_TEXT_13), theme->text, text((text_id_t)note));
  scr_keys(keys());
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void finish(void) {
  UI_DID("done");
  usbdrive_stop();
  screen_back();
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_PUSH: case INPUT_BACK: finish(); break;
    case INPUT_TAP: if (scr_key_at(keys(), ev->x, ev->y) == 0) finish(); break;
    default: break;
  }
}

const screen_t screen_usbdrive = { "usbdrive", enter, draw, event, T_HELP_USBDRIVE };
