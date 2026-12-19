/* Modified for GrimoireVNA: moved from DipStick ui.c (DT-2.0 test 7 + overlay-poc ae8c9b8); include paths flattened; cut to what the firmware needs once the DipStick screens are retired: the message box, touch calibration and test, update mode, the part B check, the VNA mode flags, input and its interrupts. See CREDITS.md. */
/*
 * Copyright (c) 2019-2023, Dmitry (DiSlord) dislordlive@gmail.com
 * Based on TAKAHASHI Tomohiro (TTRFTECH) edy555@gmail.com
 * All rights reserved.
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3, or (at your option)
 * any later version.
 *
 * The software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with GNU Radio; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 */

#include "nanovna.h"
#include "hal.h"
#include "chprintf.h"
#include <string.h>
#include "si5351.h"
#include "buttons.h"
#include "touch.h"
#include "placeholder.h"
#include "input.h"
#include "uiflags.h"

// Use size optimization (UI not need fast speed, better have smallest size)
#pragma GCC optimize ("Os")

// Buttons and touch: drivers/buttons.c, drivers/touch.c
uint8_t operation_requested = OP_NONE;

// The touch calibration mark (icons_menu.c, the 480 x 320 panel's)
#define CALIBRATION_OFFSET 16
#define TOUCH_MARK_W        9
#define TOUCH_MARK_H        9
#define TOUCH_MARK_X        4
#define TOUCH_MARK_Y        4
static const uint8_t touch_bitmap[]={
  _BMP16(0b0000100000000000),
  _BMP16(0b0100100100000000),
  _BMP16(0b0010101000000000),
  _BMP16(0b0000100000000000),
  _BMP16(0b1111011110000000),
  _BMP16(0b0000100000000000),
  _BMP16(0b0010101000000000),
  _BMP16(0b0100100100000000),
  _BMP16(0b0000100000000000),
};

// The message box's button (the rest of the classic menu code is gone)
typedef struct {
  uint8_t bg;
  uint8_t fg;
  uint8_t border;
} button_t;
#define BUTTON_BORDER_WIDTH_MASK     0x07
#define BUTTON_BORDER_NO_FILL        0x08
#define BUTTON_BORDER_TOP            0x10
#define BUTTON_BORDER_BOTTOM         0x20
#define BUTTON_BORDER_LEFT           0x40
#define BUTTON_BORDER_RIGHT          0x80
#define BUTTON_BORDER_FLAT           0x00

//*******************************************************************************
//                           UI functions
//*******************************************************************************
// Draw button function
static void ui_draw_button(uint16_t x, uint16_t y, uint16_t w, uint16_t h, button_t *b) {
  uint16_t type = b->border;
  uint16_t bw = type & BUTTON_BORDER_WIDTH_MASK;
  // Draw border if width > 0
  if (bw) {
    uint16_t br = LCD_RISE_EDGE_COLOR;
    uint16_t bd = LCD_FALLEN_EDGE_COLOR;
    lcd_set_background(type&BUTTON_BORDER_TOP    ? br : bd);lcd_fill(x,          y,           w, bw); // top
    lcd_set_background(type&BUTTON_BORDER_LEFT   ? br : bd);lcd_fill(x,          y,          bw,  h); // left
    lcd_set_background(type&BUTTON_BORDER_RIGHT  ? br : bd);lcd_fill(x + w - bw, y,          bw,  h); // right
    lcd_set_background(type&BUTTON_BORDER_BOTTOM ? br : bd);lcd_fill(x,          y + h - bw,  w, bw); // bottom
  }
  // Set colors for button and text
  lcd_set_colors(b->fg, b->bg);
  if (type & BUTTON_BORDER_NO_FILL) return;
  lcd_fill(x + bw, y + bw, w - (bw * 2), h - (bw * 2));
}

// The stock screens below (touch calibration, touch test, update mode) are laid out for landscape:
// the panel turns to landscape for them and back to the portrait placeholder afterwards. The
// message box is drawn over the portrait screen, centred on it.
#define UI_LANDSCAPE(on)        placeholder_landscape(on)
#define UI_REDRAW()             request_to_redraw(REDRAW_AREA)
#define UI_BOX_W                LCD_HEIGHT
#define UI_BOX_H                LCD_WIDTH

// Draw message box function
void ui_message_box(const char *header, const char *text, uint32_t delay) {
  button_t b;
  int x , y;
  const int W = UI_BOX_W, H = UI_BOX_H;   // portrait, as the placeholder is drawn
  b.bg = LCD_MENU_COLOR;
  b.fg = LCD_MENU_TEXT_COLOR;
  b.border = BUTTON_BORDER_FLAT;
  if (header) {// Draw header
    ui_draw_button((W-MESSAGE_BOX_WIDTH)/2, H/2-40, MESSAGE_BOX_WIDTH, 60, &b);
    x = (W-MESSAGE_BOX_WIDTH)/2 + 10;
    y = H/2-40 + 5;
    lcd_drawstring(x, y, header);
    request_to_redraw(REDRAW_AREA);
  }
  if (text) {  // Draw window
    lcd_set_colors(LCD_MENU_TEXT_COLOR, LCD_FG_COLOR);
    lcd_fill((W-MESSAGE_BOX_WIDTH)/2+3, H/2-40+FONT_STR_HEIGHT+8, MESSAGE_BOX_WIDTH-6, 60-FONT_STR_HEIGHT-8-3);
    x = (W-MESSAGE_BOX_WIDTH)/2 + 20;
    y = H/2-40 + FONT_STR_HEIGHT + 8 + 14;
    lcd_drawstring(x, y, text);
    request_to_redraw(REDRAW_AREA);
  }

  do {
    chThdSleepMilliseconds(delay == 0 ? 50 : delay);
  } while (delay == 0 && btn_check() != EVT_BUTTON_SINGLE_CLICK && touch_check() != EVT_TOUCH_PRESSED);
  UI_REDRAW();
}

static void getTouchPoint(uint16_t x, uint16_t y, const char *name, int16_t *data) {
  // Clear screen and ask for press
  lcd_set_colors(LCD_FG_COLOR, LCD_BG_COLOR);
  lcd_clear_screen();
  lcd_blitBitmap(x, y, TOUCH_MARK_W, TOUCH_MARK_H, (const uint8_t*)touch_bitmap);
  lcd_printf((LCD_WIDTH-FONT_STR_WIDTH(18))/2, (LCD_HEIGHT-FONT_GET_HEIGHT)/2, "TOUCH %s *", name);
  // Wait release, and fill data
  touch_wait_release();
  data[0] = last_touch_x;
  data[1] = last_touch_y;
}

void ui_touch_cal_exec(void) {
  const uint16_t x1 = CALIBRATION_OFFSET - TOUCH_MARK_X;
  const uint16_t y1 = CALIBRATION_OFFSET - TOUCH_MARK_Y;
  const uint16_t x2 = LCD_WIDTH  - 1 - CALIBRATION_OFFSET - TOUCH_MARK_X;
  const uint16_t y2 = LCD_HEIGHT - 1 - CALIBRATION_OFFSET - TOUCH_MARK_Y;
  uint16_t p1 = 0, p2 = 2;
#ifdef __FLIP_DISPLAY__
  if (VNA_MODE(VNA_MODE_FLIP_DISPLAY)) {p1 = 2, p2 = 0;}
#endif
  UI_LANDSCAPE(true);
  getTouchPoint(x1, y1, "UPPER LEFT", &config._touch_cal[p1]);
  getTouchPoint(x2, y2, "LOWER RIGHT", &config._touch_cal[p2]);
  UI_LANDSCAPE(false);
}

static void touch_position(int *x, int *y) {
#ifdef __REMOTE_DESKTOP__
  if (touch_remote != REMOTE_NONE) {
    *x = last_touch_x;
    *y = last_touch_y;
    return;
  }
#endif
  int tx, ty;
  tx = (LCD_WIDTH - 1 - 2 * CALIBRATION_OFFSET)*(last_touch_x - config._touch_cal[0]) / (config._touch_cal[2] - config._touch_cal[0]) + CALIBRATION_OFFSET;
  if (tx<0) tx = 0; else if (tx>=LCD_WIDTH ) tx = LCD_WIDTH -1;
  ty = (LCD_HEIGHT- 1 - 2 * CALIBRATION_OFFSET)*(last_touch_y - config._touch_cal[1]) / (config._touch_cal[3] - config._touch_cal[1]) + CALIBRATION_OFFSET;
  if (ty<0) ty = 0; else if (ty>=LCD_HEIGHT) ty = LCD_HEIGHT-1;
#ifdef __FLIP_DISPLAY__
  if (VNA_MODE(VNA_MODE_FLIP_DISPLAY)) {
    tx = LCD_WIDTH - 1 - tx;
    ty = LCD_HEIGHT - 1 - ty;
  }
#endif
  *x = tx;
  *y = ty;
}

void ui_touch_draw_test(void) {
  int x0, y0;
  int x1, y1;
  UI_LANDSCAPE(true);
  lcd_set_colors(LCD_FG_COLOR, LCD_BG_COLOR);
  lcd_clear_screen();
  lcd_drawstring(OFFSETX, LCD_HEIGHT - FONT_GET_HEIGHT, "TOUCH TEST: DRAG PANEL, PRESS BUTTON TO FINISH");

  while (1) {
    if (btn_check() & EVT_BUTTON_SINGLE_CLICK) break;
    if (touch_check() == EVT_TOUCH_PRESSED) {
      touch_position(&x0, &y0);
      do {
        lcd_printf(10, 30, "%3d %3d ", x0, y0);
        chThdSleepMilliseconds(50);
        touch_position(&x1, &y1);
        lcd_line(x0, y0, x1, y1);
        x0 = x1;
        y0 = y1;
      } while (touch_check() != EVT_TOUCH_RELEASED);
    }
  }
  UI_LANDSCAPE(false);
}

#ifdef __DFU_SOFTWARE_MODE__
void ui_enter_dfu(void) {
  touch_stop_watchdog();
  int x = 5, y = 20;
  lcd_set_colors(LCD_FG_COLOR, LCD_BG_COLOR);
  // leave a last message 
  UI_LANDSCAPE(true);
  lcd_clear_screen();
  lcd_drawstring(x, y, "DFU: Device Firmware Update Mode\n"
                       "To exit DFU mode, please reset device yourself.");
  boardDFUEnter();
}
#endif

#ifdef __DT_PART_B__
// The H4 firmware is in two parts, with the stock firmware's first calibration slot between
// them (NANOVNA_STM32_F303/STM32F303xC.ld). Part B holds the fallback fonts (ui/fonts/fallback.c). It
// starts and ends with a mark that carries this build's number. The end mark is the last thing
// an installer writes, so the two together show that all of part B is there and that it belongs
// to this part A. Without them nothing may be drawn from part B: say so with the stock font,
// which is in part A, and go to update mode.
#define DT_PARTB_MAGIC 0x42325444u                       // "DT2B"
typedef struct { uint32_t magic, build; } dt_partb_mark_t;
__attribute__((section(".dt_partb_head"), used))
static const dt_partb_mark_t dt_partb_head = { DT_PARTB_MAGIC, DT_BUILD_ID };
__attribute__((section(".dt_partb_tail"), used))
static const dt_partb_mark_t dt_partb_tail = { ~DT_PARTB_MAGIC, DT_BUILD_ID };
// The build's number as a word of part A. The check below reads it from here, and so does
// tools/check_h4_parts.py (by this name, from the map file). volatile: without it the compiler
// is free to work the number out from another constant instead of storing it. It did, from the
// magic number, in a build whose number made that shorter, and the build check then could not
// find the number in part A.
__attribute__((used)) const volatile uint32_t dt_parta_build = DT_BUILD_ID;

void dt_partb_check(void) {
  extern const uint8_t __dt_partb_start[], __dt_partb_end[];           // from the linker script
  const dt_partb_mark_t *head = (const dt_partb_mark_t *)(uintptr_t)__dt_partb_start;
  const dt_partb_mark_t *tail = (const dt_partb_mark_t *)((uintptr_t)__dt_partb_end - sizeof *tail);
  uint32_t build = dt_parta_build;
  if (head->magic == DT_PARTB_MAGIC && head->build == build &&
      tail->magic == ~DT_PARTB_MAGIC && tail->build == build)
    return;
  touch_stop_watchdog();
  lcd_set_colors(LCD_FG_COLOR, LCD_BG_COLOR);
  lcd_clear_screen();                                    // still the landscape screen: nothing has been drawn yet
  lcd_drawstring(5, 20, "GrimoireVNA: the firmware on this unit is incomplete.\n"
                        "Its second part is missing or from another version.\n"
                        "\n"
                        "Install the .dfu or .hex file again (not a .bin).\n"
                        "\n"
                        "In 10 seconds this unit goes to update mode (DFU), and\n"
                        "the screen goes dark. If the computer does not see it:\n"
                        "switch off, hold the jog in, switch on.");
  // Once the jump to update mode works the screen goes dark at once: without this wait the
  // message is gone before it has finished drawing (seen on a 4.4_ZK H4).
  chThdSleepMilliseconds(10000);
  boardDFUEnter();
}
#endif

typedef struct {
  const char* text;
  uint16_t update_flag;
} __attribute__((packed)) vna_mode_data_t;

const vna_mode_data_t vna_mode_data[] = {
//                        text (if 0 use checkbox) Redraw flags on change
  [VNA_MODE_AUTO_NAME]   = {0,                     REDRAW_BACKUP},
#ifdef __USE_SMOOTH__
  [VNA_MODE_SMOOTH]      = {"Geom\0Arith",         REDRAW_BACKUP},
#endif
#ifdef __USE_SERIAL_CONSOLE__
  [VNA_MODE_CONNECTION]  = {"USB\0SERIAL",         REDRAW_BACKUP},
#endif
  [VNA_MODE_SEARCH]      = {"MAXIMUM\0MINIMUM",    REDRAW_BACKUP},
  [VNA_MODE_SHOW_GRID]   = {0,                     REDRAW_BACKUP | REDRAW_AREA},
  [VNA_MODE_DOT_GRID]    = {0,                     REDRAW_BACKUP | REDRAW_AREA},
#ifdef __USE_BACKUP__
  [VNA_MODE_BACKUP]      = {0,                     REDRAW_BACKUP},
#endif
#ifdef __FLIP_DISPLAY__
  [VNA_MODE_FLIP_DISPLAY]= {0,                     REDRAW_BACKUP | REDRAW_ALL},
#endif
#ifdef __DIGIT_SEPARATOR__
  [VNA_MODE_SEPARATOR]   = {"DOT '.'\0COMMA ','",  REDRAW_BACKUP | REDRAW_MARKER | REDRAW_FREQUENCY},
#endif
#ifdef __SD_CARD_DUMP_TIFF__
  [VNA_MODE_TIFF]        = {"BMP\0TIFF",           REDRAW_BACKUP},
#endif
#ifdef __USB_UID__
  [VNA_MODE_USB_UID]      = {0,                    REDRAW_BACKUP},
#endif
};

void apply_VNA_mode(uint16_t idx, vna_mode_ops operation) {
  uint32_t m = 1<<idx;
  uint32_t old = config._vna_mode;
       if (operation == VNA_MODE_CLR) config._vna_mode&=~m; // clear
  else if (operation == VNA_MODE_SET) config._vna_mode|= m; // set
  else                                config._vna_mode^= m; // toggle
  if (old == config._vna_mode) return;
  request_to_redraw(vna_mode_data[idx].update_flag);
  // Custom processing after apply
  switch(idx) {
#ifdef __USE_SERIAL_CONSOLE__
    case VNA_MODE_CONNECTION: shell_reset_console(); break;
#endif
#ifdef __FLIP_DISPLAY__
    case VNA_MODE_FLIP_DISPLAY:
      lcd_set_flip(VNA_MODE(VNA_MODE_FLIP_DISPLAY));
      draw_all();
    break;
#endif
  }
}


#ifdef __LCD_BRIGHTNESS__
// Brightness control range 0 - 100
static void lcd_setBrightness(uint16_t b) {
  dac_setvalue_ch2(700 + b*(4000-700)/100);
}
#endif

// Input (ui/input.c) on the unit's own hardware
_Static_assert(INPUT_OP_LEVER == OP_LEVER && INPUT_OP_TOUCH == OP_TOUCH, "input.h: request bits");
static uint32_t hw_now_ms(void)            { return ST2MS(chVTGetSystemTimeX()); }
static void     hw_sleep_ms(uint32_t ms)    { chThdSleepMilliseconds(ms); }
static bool     hw_turn_held(void)          { return (get_buttons() & (BUTTON_UP | BUTTON_DOWN)) != 0; }
static void     hw_buttons_settle(void)     { last_button = get_buttons(); last_button_down_ticks = chVTGetSystemTimeX(); }
static int      hw_touch_check(void)        { return touch_check(); }
static bool     hw_console_waiting(void)    { return dt_console_waiting(); }
static uint8_t  hw_flags(void)              { return UI_FLAGS; }
static const input_hw_t input_hw = {
  hw_now_ms, hw_sleep_ms, btn_check, btn_wait_release, hw_turn_held, hw_buttons_settle,
  hw_touch_check, touch_position, hw_console_waiting, hw_flags,
};

// Until the new screens the placeholder has nothing to do with an event; taking the events still
// keeps the buttons' and the touch panel's state right (T020), and a key or a tap resumes a
// sweep a PC program left paused (main.c).
static void placeholder_event(const input_event_t *ev) { (void)ev; }

void ui_process(void) {
  input_poll(&input_hw, operation_requested, placeholder_event);
  touch_start_watchdog();                          // touch_check() disarmed it
  operation_requested = OP_NONE;
}

void handle_button_interrupt(uint16_t channel) {
  (void)channel;
  operation_requested|= OP_LEVER;
  //cur_button = READ_PORT() & BUTTON_MASK;
}

//static systime_t t_time = 0;
// Triggered touch interrupt call
void handle_touch_interrupt(void) {
  operation_requested|= OP_TOUCH;
//  systime_t n_time = chVTGetSystemTimeX();
//  shell_printf("%d\r\n", n_time - t_time);
//  t_time = n_time;
}

void ui_init() {
  adc_init();
  // Rising-edge interrupts on the jog buttons
  buttons_init();
  // Init touch subsystem
  touch_init();
  // Set LCD display brightness
#ifdef  __LCD_BRIGHTNESS__
  lcd_setBrightness(config._brightness);
#endif
}

