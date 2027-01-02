/* Modified for GrimoireVNA: moved from DipStick main.c (DT-2.0 test 7 + overlay-poc ae8c9b8); include paths flattened. See CREDITS.md. */
/*
 * Copyright (c) 2019-2024, Dmitry (DiSlord) dislordlive@gmail.com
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

#include "ch.h"
#include "hal.h"
#include "usbcfg.h"
#include "si5351.h"
#include "nanovna.h"
#include "calstore.h"
#include "fontstore.h"
#include "dfu.h"
#include "chip.h"
#include "receiver.h"
#include "screens/registry.h"
#include "sweep.h"
#include "input.h"
#include "cal_apply.h"
#include "crc32.h"

#include <chprintf.h>
#include <string.h>

/*
 *  Shell settings
 */
// If need run shell as thread (use more amount of memory fore stack), after
// enable this need reduce spi_buffer size, by default shell run in main thread
// #define VNA_SHELL_THREAD

static BaseSequentialStream *shell_stream = 0;
threads_queue_t shell_thread;

// Shell new line
#define VNA_SHELL_NEWLINE_STR    "\r\n"
// Shell command promt
#define VNA_SHELL_PROMPT_STR     "ch> "
// Shell max arguments
#define VNA_SHELL_MAX_ARGUMENTS   4
// Shell max command line size
#define VNA_SHELL_MAX_LENGTH     64
// Shell frequency printf format
//#define VNA_FREQ_FMT_STR         "%lu"
#define VNA_FREQ_FMT_STR         "%u"

// Shell command functions prototypes
typedef void (*vna_shellcmd_t)(int argc, char *argv[]);
#define VNA_SHELL_FUNCTION(command_name) \
      static void command_name(int argc, char *argv[])

// Shell command line buffer, args, nargs, and function ptr
static char shell_line[VNA_SHELL_MAX_LENGTH];
static char *shell_args[VNA_SHELL_MAX_ARGUMENTS + 1];
static uint16_t shell_nargs;
static volatile vna_shellcmd_t  shell_function = 0;

// ENABLED_DUMP_COMMAND: nanovna.h (the I2S interrupt in measure/sweep.c fills the dump buffer)
// Allow get threads debug info
//#define ENABLE_THREADS_COMMAND
// Enable vbat_offset command, allow change battery voltage correction in config
#define ENABLE_VBAT_OFFSET_COMMAND
// Info about NanoVNA, need fore soft
#define ENABLE_INFO_COMMAND
// Enable color command, allow change config color for traces, grid, menu
#define ENABLE_COLOR_COMMAND
// Enable transform command
#define ENABLE_TRANSFORM_COMMAND
// Enable I2C command for send data to AIC3204, used for debug
//#define ENABLE_I2C_COMMAND
// Enable LCD command for send data to LCD screen, used for debug
//#define ENABLE_LCD_COMMAND
// Enable output debug data on screen on hard fault
//#define ENABLE_HARD_FAULT_HANDLER_DEBUG
// Enable test command, used for debug
//#define ENABLE_TEST_COMMAND
// Enable stat command, used for debug
//#define ENABLE_STAT_COMMAND
// Enable gain command, used for debug
//#define ENABLE_GAIN_COMMAND
// Enable port command, used for debug
//#define ENABLE_PORT_COMMAND
// Enable si5351 register write, used for debug
//#define ENABLE_SI5351_REG_WRITE
// Enable band setting command, used for debug
//#define ENABLE_BAND_COMMAND
// Enable scan_bin command (need use ex scan in future)
#define ENABLE_SCANBIN_COMMAND
// Enable debug for console command
//#define DEBUG_CONSOLE_SHOW
// Enable usart command
#define ENABLE_USART_COMMAND
// Enable config command
#define ENABLE_CONFIG_COMMAND
#ifdef __USE_SD_CARD__
// Enable SD card console command
#define ENABLE_SD_CARD_COMMAND
#endif

static void transform_domain(uint16_t ch_mask);

uint8_t sweep_mode = SWEEP_ENABLE;
// Sweep measured data
float measured[2][SWEEP_POINTS_MAX][2];

static const char build_version[] = VERSION;   // "GrimoireVNA <git version>", from the Makefile
// The version PC programs see: NanoVNA-D's, whose serial commands this firmware keeps (FR-070)
#undef VERSION
#define VERSION "1.2.52"

// What the shell's info command sends
const char *const info_about[]={
  "Board: " BOARD_NAME,
  "2019-2024 Copyright @DiSlord (based on @edy555 source)",
  "Licensed under GPL.",
  "  https://github.com/DiSlord/NanoVNA-D",
  build_version,
  "  https://github.com/Elwimen/GrimoireVNA",
  "Donate support (NanoVNA-D, DiSlord):",
//  "  https://paypal.me/DiSlord",
  "  WebMoney: Z313822869119",
  "Version: " VERSION " ["\
  "p:"define_to_STR(SWEEP_POINTS_MAX)", "\
  "IF:"define_to_STR(FREQUENCY_IF_K)"k, "\
  "ADC:"define_to_STR(AUDIO_ADC_FREQ_K1)"k, "\
  "Lcd:"define_to_STR(LCD_WIDTH)"x"define_to_STR(LCD_HEIGHT)\
  "]",  "Build Time: " __DATE__ " - " __TIME__,
//  "Kernel: " CH_KERNEL_VERSION,
//  "Compiler: " PORT_COMPILER_NAME,
  "Architecture: " PORT_ARCHITECTURE_NAME " Core Variant: " PORT_CORE_VARIANT_NAME,
//  "Port Info: " PORT_INFO,
  "Platform: " PLATFORM_NAME,
  0 // sentinel
};

// Allow draw some debug on LCD
#ifdef DEBUG_CONSOLE_SHOW
void my_debug_log(int offs, char *log){
  static uint16_t shell_line_y = 0;
  lcd_set_foreground(LCD_FG_COLOR);
  lcd_set_background(LCD_BG_COLOR);
  lcd_fill(FREQUENCIES_XPOS1, shell_line_y, LCD_WIDTH-FREQUENCIES_XPOS1, 2 * FONT_GET_HEIGHT);
  lcd_drawstring(FREQUENCIES_XPOS1 + offs, shell_line_y, log);
  shell_line_y+=FONT_STR_HEIGHT;
  if (shell_line_y >= LCD_HEIGHT - FONT_STR_HEIGHT*4) shell_line_y=0;
}
#define DEBUG_LOG(offs, text)    my_debug_log(offs, text);
#else
#define DEBUG_LOG(offs, text)
#endif

#ifdef __USE_SMOOTH__
static float arifmetic_mean(float v0, float v1, float v2){
  return (v0+2*v1+v2)/4;
}

static float geometry_mean(float v0, float v1, float v2){
  float v = vna_cbrtf(vna_fabsf(v0*v1*v2));
  if (v0+v1+v2 < 0) v = -v;
  return v;
}

uint8_t smooth_factor = 0;
void set_smooth_factor(uint8_t factor){
  if (factor > 8) factor = 8;
  smooth_factor = factor;
  request_to_redraw(REDRAW_CAL_STATUS);
}

uint8_t get_smooth_factor(void) {
  return smooth_factor;
}

// Allow smooth complex data point array (this remove noise, smooth power depend form count)
// see https://terpconnect.umd.edu/~toh/spectrum/Smoothing.html
static void measurementDataSmooth(uint16_t ch_mask){
  int j;
//  ch_mask = 2;
//  memcpy(measured[0], measured[1], sizeof(measured[0]));
  float (*smooth_func)(float v0, float v1, float v2) = VNA_MODE(VNA_MODE_SMOOTH) ? arifmetic_mean : geometry_mean;
  for (int ch = 0; ch < 2; ch++,ch_mask>>=1) {
    if ((ch_mask&1)==0) continue;
    int count = 1<<(smooth_factor-1), n;
    float *data = measured[ch][0];
    for (n = 0; n < count; n++){
      float prev_re = data[2*0  ];
      float prev_im = data[2*0+1];
// first point smooth (use first and second points), disabled it made phase shift
//      data[0] = smooth_func(prev_re, prev_re, data[2  ]);
//      data[1] = smooth_func(prev_im, prev_im, data[2+1]);
// simple data smooth on 3 points
      for (j = 1; j < sweep_points - 1; j++){
        float old_re = data[2*j  ]; // save current data point for next point smooth
        float old_im = data[2*j+1];
        data[2*j  ] = smooth_func(prev_re, data[2*j  ], data[2*j+2]);
        data[2*j+1] = smooth_func(prev_im, data[2*j+1], data[2*j+3]);
        prev_re = old_re;
        prev_im = old_im;
      }
// last point smooth, disabled it made phase shift
//      data[2*j  ] = smooth_func(data[2*j  ], data[2*j  ], prev_re);
//      data[2*j+1] = smooth_func(data[2*j+1], data[2*j+1], prev_im);
    }
  }
}
#endif

// DipStick draws its screens from this thread: more room than stock
static THD_WORKING_AREA(waThread1, 1536);
// A PC program that reads measurements gets them whatever the screen shows: each such command (CMD_SWEEPS)
// keeps the sweep going for so long
#define SHELL_SWEEPS_MS 30000
static volatile systime_t shell_at;
static volatile bool shell_asked, sweep_idle;
static volatile uint32_t sweeps_done;
static bool shell_wants(void) {
  if (shell_asked && chVTGetSystemTimeX() - shell_at > MS2ST(SHELL_SWEEPS_MS)) shell_asked = false;
  return shell_asked;
}

static THD_FUNCTION(Thread1, arg)
{
  (void)arg;
  chRegSetThreadName("sweep");
#ifdef __FLIP_DISPLAY__
  // DipStick rotates the screen, touch and jog itself (Settings -> Screen).
  // A FLIP DISPLAY left on by the stock firmware would mirror touch and the
  // jog a second time, with no menu left to turn it off: clear it. Touch
  // calibration is stored the same way either way, so it stays valid.
  config._vna_mode &= ~(1 << VNA_MODE_FLIP_DISPLAY);
#endif
/*
 * UI (menu, touch, buttons) and plot initialize
 */
  ui_init();
#ifdef __USE_SD_CARD__
  // GrimoireVNA (T043): the calibrations on the card, after a cut save is settled. Here, on the
  // sweep thread's stack, where every card access runs: main()'s 512 bytes do not hold FatFs and
  // the scan (the unit stopped there, before the screen was first drawn).
  calstore_scan(true);
  // GrimoireVNA (T141): a new font file on the card installed, then the installed fonts used (or
  // the fallback ones), before the first screen is drawn
  fontstore_start();
#endif
  //Initialize graph plotting
  plot_init();
  partb_check();               // H4: nothing is drawn from part B unless it is there and this build's
  while (1) {
    bool completed = false;
    uint16_t mask = 0;
    if (usbdrive_on) {
      usbdrive_poll();             // GrimoireVNA: the PC has the card (T098); no sweep, which reads calibrations from it
    } else if (receiver_on()) {
      __WFI();                       // a module has the receiver: no sweep (measure/receiver.h)
    } else if ((sweep_mode & (SWEEP_ENABLE|SWEEP_ONCE)) == SWEEP_ENABLE && !screen_measures() && !shell_wants()) {
      calstore_prepare();            // which calibration there is, the menu shows
      si5351_quiet();                // nothing is measured: PORT 1 is silent (owner, 2027-01-02)
      sweep_idle = true;
      __WFI();
    } else if (sweep_mode&(SWEEP_ENABLE|SWEEP_ONCE)) {
      sweep_idle = false;
      calstore_prepare();          // GrimoireVNA: the calibration from the card, when the settings changed (T043)
      // What the sweep corrects with is known only now: asked before, the first sweep after a change went by
      // the calibration before it. Tune showed the raw 4.7 as BEST SEEN that way (2026-12-23)
      mask = get_sweep_mask();
      completed = sweep(true, mask);
      sweep_mode&=~SWEEP_ONCE;
    } else {
      __WFI();
    }
    // Set before the shell and ui_process() run: if either changes what is swept,
    // update_frequencies() clears it again and the DT screens wait for the next sweep
    if (completed) { sweep_fresh = true; sweeps_done++; }
    // Run Shell command in sweep thread
    while (shell_function) {
      if (!usbdrive_on) shell_function(shell_nargs - 1, &shell_args[1]);   // a command caught by USB drive mode is dropped: it may use the card
      shell_function = 0;
      osalThreadDequeueNextI(&shell_thread, MSG_OK);
    }
#if defined(NANOVNA_F303)
    // A PC program's `scan` leaves sweeping paused on its own frequencies, and only `resume`
    // starts it again: NanoVNA-Saver sends that only after a sweep of several segments. The
    // screen has no RESUME key, so a key or a touch (a remote `touch` too) does what cmd_resume
    // does. `scan` raises only OP_CONSOLE.
    if ((operation_requested & (OP_LEVER|OP_TOUCH)) && !(sweep_mode & SWEEP_ENABLE)) {
      update_frequencies();
      sweep_mode|= SWEEP_ENABLE;
    }
#endif
    // Process UI inputs
    sweep_mode|= SWEEP_UI_MODE;
    ui_process();
    sweep_mode&=~SWEEP_UI_MODE;
    // Process collected data, calculate trace coordinates and plot only if scan completed
    if (completed) {
#ifdef __USE_SMOOTH__
//    START_PROFILE;
      if (smooth_factor)
        measurementDataSmooth(mask);
//    STOP_PROFILE;
#endif
//      START_PROFILE
      if ((props_mode & DOMAIN_MODE) == DOMAIN_TIME) transform_domain(mask);
//      STOP_PROFILE;
      // Prepare draw graphics, cache all lines, mark screen cells for redraw
      request_to_redraw(REDRAW_PLOT);
    }
    request_to_redraw(REDRAW_BATTERY);
#ifndef DEBUG_CONSOLE_SHOW
    // plot trace and other indications as raster; a held jog's step waits for its reading (ui/input.h)
    if (!input_waiting()) draw_all();
#endif
  }
}

void
pause_sweep(void)
{
  sweep_mode &= ~SWEEP_ENABLE;
}

static inline void
resume_sweep(void)
{
  sweep_mode |= SWEEP_ENABLE;
}

void
toggle_sweep(void)
{
  sweep_mode ^= SWEEP_ENABLE;
}

//
//  Optimized Kaiser window functions for transform domain
//
//       Zero-order modified Bessel function
//                 (x/2)^(2n)
// Bessel I0 = 1 + ---------- => For bessel_I0_ext(z) set input as z = (x/2)^2 (input range 0 .. beta*beta/4)
//                   (n!)^2
//
//       z^n         z    z^2   z^3   z^4    z^5              z^n
// 1 + ------ = 1 + --- + --- + --- + --- + -----  ...... + ------
//     (n!)^2        1     4     36   576   14400           (n!)^2
//    or
//       z^n            1        1        1        1         1                  1
// 1 + ------ = 1 + z*(--- + z*(--- + z*(--- + z*(--- + z*(-----  ...... + z*(------
//     (n!)^2           1        4       36       576      14400              (n!)^2
static float bessel_I0_ext(float z) {
// Set calculated elements count, more size - less error but longer (bigger beta also need more size for less error)
// Use BESSEL_SIZE = 12 (last used n = 12), use constant size faster then check every time limits in float
// For beta =  6 and BESSEL_SIZE = 12 max error 4.2e-7
// For beta = 13 and BESSEL_SIZE = 12 max error 2.5e-4
#define BESSEL_SIZE     12
  // Precalculated multipliers: 1 / (n!^2)
  static const float besseli0_k[BESSEL_SIZE - 1] = {//        Error (use fmaf)
//  1.0000000000000000000000000000000e+00,    // 1 / ( 1!^2)  beta = 6     beta = 13
    2.5000000000000000000000000000000e-01,    // 1 / ( 2!^2)  5.501e-01    9.901e-01
    2.7777777777777777777777777777778e-02,    // 1 / ( 3!^2)  2.489e-01    9.477e-01
    1.7361111111111111111111111111111e-03,    // 1 / ( 4!^2)  7.948e-02    8.358e-01
    6.9444444444444444444444444444444e-05,    // 1 / ( 5!^2)  1.849e-02    6.468e-01
    1.9290123456790123456790123456790e-06,    // 1 / ( 6!^2)  3.242e-03    4.249e-01
    3.9367598891408415217939027462837e-08,    // 1 / ( 7!^2)  4.419e-04    2.335e-01
    6.1511873267825648778029730410683e-10,    // 1 / ( 8!^2)  4.807e-05    1.072e-01
    7.5940584281266233059295963469979e-12,    // 1 / ( 9!^2)  4.327e-06    4.131e-02
    7.5940584281266233059295963469979e-14,    // 1 / (10!^2)  4.069e-07    1.347e-02
    6.2760813455591928148178482206594e-16,    // 1 / (11!^2)  1.454e-07    3.753e-03
    4.3583898233049950102901723754579e-18,    // 1 / (12!^2)  1.454e-07    9.011e-04
//  2.5789288895295828463255457842946e-20,    // 1 / (13!^2)  1.454e-07    1.881e-04
//  1.3157800456783585950640539715789e-22,    // 1 / (14!^2)  1.454e-07    3.451e-05
//  5.8479113141260382002846843181284e-25,    // 1 / (15!^2)  1.454e-07    5.652e-06
//  2.2843403570804836719862048117689e-27,    // 1 / (16!^2)  1.454e-07    8.994e-07
//  7.9042918930120542283259682068128e-30,    // 1 / (17!^2)  1.454e-07    2.212e-07
  };
#if 0
  int i = BESSEL_SIZE - 1;
  float term = z, ret =  1.0f + z;
  do {ret += (term*= z) * besseli0_k[BESSEL_SIZE - 1 - i];} while(--i);
  return ret;
#else
  int i = BESSEL_SIZE - 3;
  float ret = besseli0_k[BESSEL_SIZE - 2];
  do {ret = vna_fmaf(ret, z, besseli0_k[i]);} while (i--); // acc = besseli0_k[i] + z * (acc ...
//  return vna_fmaf(vna_fmaf(ret, z, 1.0f), z, 1.0f);
  return z * (z * ret + 1.0f) + 1.0f;
#endif
}
//                        Kaiser window
//           bessel_I0(beta*sqrt(1 - (2*k/N - 1)^2))
// Kaiser = -------------------------------------
//                   bessel_I0(beta)
// Move out constant divider: bessel_I0(beta) = bessel_I0_ext(beta * beta / 4)
// Made calculation optimization (in integer)
// x = (2*k)/(n-1) - 1 = (set n=n-1) = 2*k/n - 1 = (2*k-n)/n
// calculate kaiser window vs bessel_I0(w) there:
//                                      n*n - (2*k-n)*(2*k-n)                4*k*(n-k)
// w = beta*sqrt(1 - x*x) = beta * sqrt(---------------------) = beta * sqrt(---------)
//                                             n*n                              n*n
// bessel_I0(w) = bessel_I0_ext(z) (there z = (w*w)/4 for speed)
//     w^2                  k*(n-k)
// z = --- = beta * beta * (-------)
//      4                     n*n
// return = bessel_I0_ext(z)
static float kaiser_window_ext(uint32_t k, uint32_t n, uint16_t beta) {
  if (beta == 0) return 1.0f;
  n = n - 1;
  k = k * (n - k) * beta * beta;
  n = n * n;
  return bessel_I0_ext((float)k / n);
}

static void
transform_domain(uint16_t ch_mask)
{
  // use spi_buffer as temporary buffer and calculate ifft for time domain
  // Need 2 * sizeof(float) * FFT_SIZE bytes for work
#if 2*4*FFT_SIZE > (SPI_BUFFER_SIZE * LCD_PIXEL_SIZE)
#error "Need increase spi_buffer or use less FFT_SIZE value"
#endif
  int i;
  uint16_t offset = 0;
  uint8_t is_lowpass = FALSE;
  switch (domain_func) {
//  case TD_FUNC_BANDPASS:
//    break;
    case TD_FUNC_LOWPASS_IMPULSE:
    case TD_FUNC_LOWPASS_STEP:
      is_lowpass = TRUE;
      offset = sweep_points;
      break;
  }
  uint16_t window_size = sweep_points + offset;
  uint16_t beta = 0;
  switch (domain_window) {
//    case TD_WINDOW_MINIMUM:
//    beta = 0;  // this is rectangular
//      break;
    case TD_WINDOW_NORMAL:
      beta = 6;
      break;
    case TD_WINDOW_MAXIMUM:
      beta = 13;
      break;
  }
  // Add amplitude correction for not full size FFT data and also add computed default scale
  // recalculate the scale factor if any window details are changed. The scale factor is to compensate for windowing.
  // Add constant multiplier for kaiser_window_ext use 1.0f / bessel0_ext(beta*beta/4.0f)
  // Add constant multiplier 1.0f / FFT_SIZE
  static float window_scale = 0.0f;
  static uint16_t td_cache = 0;
  // Check mode cache data
  uint16_t td_check = (props_mode & (TD_WINDOW|TD_FUNC))|(sweep_points<<5);
  if (td_cache!=td_check){
    td_cache = td_check;
    if (domain_func == TD_FUNC_LOWPASS_STEP)
      window_scale = FFT_SIZE * bessel_I0_ext(beta*beta/4.0f);
    else {
      window_scale = 0.0f;
      for (int i = 0; i < sweep_points; i++)
        window_scale += kaiser_window_ext(i + offset, window_size, beta);
      if (domain_func == TD_FUNC_LOWPASS_IMPULSE) window_scale*= 2.0f;
//    window_scale/= FFT_SIZE                      // add correction from kaiser_window summ
//    window_scale*= FFT_SIZE                      // add default from FFT_SIZE
//    window_scale/= bessel_I0_ext(beta*beta/4.0f) // for get result as kaiser_window summ
//    window_scale*= bessel_I0_ext(beta*beta/4.0f) // for set correction on calculated kaiser_window for value
    }
    window_scale = 1.0f / window_scale;
#ifdef USE_FFT_WINDOW_BUFFER
    // Cache window function data to static buffer
    static float kaiser_data[FFT_SIZE];
    for (i = 0; i < sweep_points; i++)
      kaiser_data[i] = kaiser_window_ext(i + offset, window_size, beta) * window_scale;
#endif
  }
  // Made Time Domain Calculations
  for (int ch = 0; ch < 2; ch++,ch_mask>>=1) {
    if ((ch_mask&1)==0) continue;
    // Prepare data in tmp buffer (use spi_buffer), apply window function and constant correction factor
    float* tmp  = (float*)spi_buffer;
    float *data = measured[ch][0];
    for (i = 0; i < sweep_points; i++) {
#ifdef USE_FFT_WINDOW_BUFFER
      float w = kaiser_data[i];
#else
      float w = kaiser_window_ext(i + offset, window_size, beta) * window_scale;
#endif
      tmp[i * 2 + 0] = data[i * 2 + 0] * w;
      tmp[i * 2 + 1] = data[i * 2 + 1] * w;
    }
    // Fill zeroes last
    for (; i < FFT_SIZE; i++) {
      tmp[i * 2 + 0] = 0.0f;
      tmp[i * 2 + 1] = 0.0f;
    }
    // For lowpass mode swap
    if (is_lowpass) {
      for (i = 1; i < sweep_points; i++) {
        tmp[(FFT_SIZE - i) * 2 + 0] =  tmp[i * 2 + 0];
        tmp[(FFT_SIZE - i) * 2 + 1] = -tmp[i * 2 + 1];
      }
    }
    // Made iFFT in temp buffer
    fft_inverse((float(*)[2])tmp);
    if (is_lowpass) {
      // The IFFT of the Hermitian conjugate spectrum contains 0 in the imaginary part, just for safe
      for (i = 1; i < sweep_points*2; i+=2) tmp[i] = 0.0f;

      if (domain_func == TD_FUNC_LOWPASS_STEP) {
        for (i = 1; i < sweep_points; i++) {
          tmp[i * 2 + 0]+= tmp[(i - 1) * 2 + 0];
//        tmp[i * 2 + 1]+= tmp[(i - 1) * 2 + 1];  // already zero as is_lowpass
        }
      }
    }
    // Copy data back
    for (i = 0; i < 2 * sweep_points; i++) data[i] = tmp[i];
  }
}

// Shell commands output
int shell_printf(const char *fmt, ...)
{
  if (shell_stream == NULL) return 0;
  va_list ap;
  int formatted_bytes;
  va_start(ap, fmt);
  formatted_bytes = chvprintf(shell_stream, fmt, ap);
  va_end(ap);
  return formatted_bytes;
}

static void shell_write(const void *buf, uint32_t size) {streamWrite(shell_stream, buf, size);}
static int  shell_read(void *buf, uint32_t size)        {return streamRead(shell_stream, buf, size);}
//static void shell_put(uint8_t c)                      {streamPut(shell_stream, c);}
//static uint8_t shell_getc(void)                       {return streamGet(shell_stream);}

#ifdef __USE_SERIAL_CONSOLE__
// Serial Shell commands output
int serial_shell_printf(const char *fmt, ...)
{
  va_list ap;
  int formatted_bytes;
  va_start(ap, fmt);
  formatted_bytes = chvprintf((BaseSequentialStream *)&SD1, fmt, ap);
  va_end(ap);
  return formatted_bytes;
}
#endif

VNA_SHELL_FUNCTION(cmd_pause)
{
  (void)argc;
  (void)argv;
  pause_sweep();
}

VNA_SHELL_FUNCTION(cmd_resume)
{
  (void)argc;
  (void)argv;

  // restore frequencies array and cal
  update_frequencies();
  resume_sweep();
}

VNA_SHELL_FUNCTION(cmd_reset)
{
  (void)argc;
  (void)argv;
#ifdef __DFU_SOFTWARE_MODE__
  if (argc == 1) {
    if (get_str_index(argv[0], "dfu") == 0) {
      shell_printf("Performing reset to DFU mode" VNA_SHELL_NEWLINE_STR);
      dfu_enter();
      return;
    }
  }
#endif
  shell_printf("Performing reset" VNA_SHELL_NEWLINE_STR);
  NVIC_SystemReset();
}

#ifdef __USE_SMOOTH__
VNA_SHELL_FUNCTION(cmd_smooth)
{
  if (argc != 1) {
    shell_printf("usage: %s" VNA_SHELL_NEWLINE_STR \
                 "current: %u" VNA_SHELL_NEWLINE_STR, "smooth {0-8}", smooth_factor);
    return;
  }
  set_smooth_factor(my_atoui(argv[0]));
}
#endif

#ifdef ENABLE_CONFIG_COMMAND
VNA_SHELL_FUNCTION(cmd_config) {
  static const char cmd_mode_list[] =
    "auto"
#ifdef __USE_SMOOTH__
    "|avg"
#endif
#ifdef __USE_SERIAL_CONSOLE__
    "|connection"
#endif
    "|mode"
    "|grid"
    "|dot"
#ifdef __USE_BACKUP__
    "|bk"
#endif
#ifdef __FLIP_DISPLAY__
    "|flip"
#endif
#ifdef __DIGIT_SEPARATOR__
    "|separator"
#endif
#ifdef __SD_CARD_DUMP_TIFF__
    "|tif"
#endif
  ;
  int idx;
  if (argc == 2 && (idx = get_str_index(argv[0], cmd_mode_list)) >= 0) {
    apply_VNA_mode(idx, my_atoui(argv[1]));
  }
  else
    shell_printf("usage: config {%s} [0|1]" VNA_SHELL_NEWLINE_STR, cmd_mode_list);
}
#endif

#ifdef __VNA_MEASURE_MODULE__
  VNA_SHELL_FUNCTION(cmd_measure) {
    static const char cmd_measure_list[] =
    "none"
#ifdef __USE_LC_MATCHING__
    "|lc"        // Add LC match function
#endif
#ifdef __S21_MEASURE__
    "|lcshunt"   // Enable LC shunt measure option
    "|lcseries"  // Enable LC series  measure option
    "|xtal"      // Enable XTAL measure option
    "|filter"    // Enable filter measure option
#endif
#ifdef __S11_CABLE_MEASURE__
    "|cable"     // Enable S11 cable measure option
#endif
#ifdef __S11_RESONANCE_MEASURE__
    "|resonance" // Enable S11 resonance search option
#endif
    ;
    int idx;
    if (argc == 1 && (idx = get_str_index(argv[0], cmd_measure_list)) >= 0)
      plot_set_measure_mode(idx);
    else
      shell_printf("usage: measure {%s}" VNA_SHELL_NEWLINE_STR, cmd_measure_list);
  }
#endif

#ifdef USE_VARIABLE_OFFSET
VNA_SHELL_FUNCTION(cmd_offset)
{
  if (argc != 1) {
    shell_printf("usage: %s" VNA_SHELL_NEWLINE_STR \
                 "current: %u" VNA_SHELL_NEWLINE_STR, "offset {frequency offset(Hz)}", IF_OFFSET);
    return;
  }
  si5351_set_frequency_offset(my_atoi(argv[0]));
}
#endif

VNA_SHELL_FUNCTION(cmd_freq)
{
  if (argc != 1) {
    shell_printf("usage: freq {frequency(Hz)}" VNA_SHELL_NEWLINE_STR);
    return;
  }
  uint32_t freq = my_atoui(argv[0]);
  pause_sweep();
  set_frequency(freq);
  return;
}

void set_power(uint8_t value){
  request_to_redraw(REDRAW_CAL_STATUS);
  if (value > SI5351_CLK_DRIVE_STRENGTH_8MA) value = SI5351_CLK_DRIVE_STRENGTH_AUTO;
  if (current_props._power == value) return;
  current_props._power = value;
  // Update power if pause, need for generation in CW mode
  if (!(sweep_mode&SWEEP_ENABLE)) si5351_set_power(value);
}

VNA_SHELL_FUNCTION(cmd_power)
{
  if (argc != 1) {
    shell_printf("usage: power {0-3}|{255 - auto}" VNA_SHELL_NEWLINE_STR \
                 "power: %d" VNA_SHELL_NEWLINE_STR, current_props._power);
    return;
  }
  set_power(my_atoi(argv[0]));
}

#ifdef __USE_RTC__
VNA_SHELL_FUNCTION(cmd_time)
{
  (void)argc;
  (void)argv;
  uint32_t  rtc_bcd[2];
  rtc_bcd[0] = rtc_get_tr_bcd(); // TR should be read first for sync
  rtc_bcd[1] = rtc_get_dr_bcd(); // DR should be read second
  static const uint8_t idx_to_time[] = {6,5,4,2,  1,  0};
  static const char       time_cmd[] = "y|m|d|h|min|sec|ppm";
  //            0    1   2       4      5     6
  // time[] ={sec, min, hr, 0, day, month, year, 0}
  uint8_t   *time = (uint8_t*)rtc_bcd;
  if (argc == 3 &&  get_str_index(argv[0], "b") == 0){
    rtc_set_time(my_atoui(argv[1]), my_atoui(argv[2]));
    return;
  }
  if (argc!=2) goto usage;
  int idx = get_str_index(argv[0], time_cmd);
  if(idx == 6) {
    rtc_set_cal(my_atof(argv[1]));
    return;
  }
  uint32_t val = my_atoui(argv[1]);
  if (idx < 0 || val > 99)
    goto usage;
  // Write byte value in struct
  time[idx_to_time[idx]] = ((val/10)<<4)|(val%10); // value in bcd format
  rtc_set_time(rtc_bcd[1], rtc_bcd[0]);
  return;
usage:
  shell_printf("20%02x/%02x/%02x %02x:%02x:%02x" VNA_SHELL_NEWLINE_STR \
               "usage: time {[%s] 0-99} or {b 0xYYMMDD 0xHHMMSS}" VNA_SHELL_NEWLINE_STR,
                time[6], time[5], time[4], time[2], time[1], time[0], time_cmd);
}
#endif

#ifdef __VNA_ENABLE_DAC__
VNA_SHELL_FUNCTION(cmd_dac)
{
  if (argc != 1) {
    shell_printf("usage: %s" VNA_SHELL_NEWLINE_STR \
                 "current: %u" VNA_SHELL_NEWLINE_STR, "dac {value(0-4095)}", config._dac_value);
    return;
  }
  dac_setvalue_ch2(my_atoui(argv[0])&0xFFF);
}
#endif

VNA_SHELL_FUNCTION(cmd_threshold)
{
  uint32_t value;
  if (argc != 1) {
    shell_printf("usage: %s" VNA_SHELL_NEWLINE_STR \
                 "current: %u" VNA_SHELL_NEWLINE_STR, "threshold {frequency in harmonic mode}", config._harmonic_freq_threshold);
    return;
  }
  value = my_atoui(argv[0]);
  config._harmonic_freq_threshold = clamp_harmonic_threshold(value);   // GrimoireVNA: bounded (research R4)
}

VNA_SHELL_FUNCTION(cmd_saveconfig)
{
  (void)argc;
  (void)argv;
  config_save();
  shell_printf("Config saved" VNA_SHELL_NEWLINE_STR);
}

VNA_SHELL_FUNCTION(cmd_clearconfig)
{
  if (argc != 1) {
    shell_printf("usage: clearconfig {protection key}" VNA_SHELL_NEWLINE_STR);
    return;
  }

  if (get_str_index(argv[0], "1234") != 0) {
    shell_printf("Key unmatched." VNA_SHELL_NEWLINE_STR);
    return;
  }

  clear_all_config_prop_data();
  shell_printf("Config cleared; the calibrations on the SD card stay." VNA_SHELL_NEWLINE_STR \
               "Do reset manually to take effect. Then do touch cal and save." VNA_SHELL_NEWLINE_STR);
}

VNA_SHELL_FUNCTION(cmd_data)
{
  int i;
  int sel = 0;
  float (*array)[2];
  if (argc == 1)
    sel = my_atoi(argv[0]);
  if (sel < 0 || sel >=7)
    goto usage;

  array = sel < 2 ? measured[sel] : cal_data[sel-2];

  for (i = 0; i < sweep_points; i++)
    shell_printf("%f %f" VNA_SHELL_NEWLINE_STR, ARG_F(array[i][0]), ARG_F(array[i][1]));
  return;
usage:
  shell_printf("usage: data [array]" VNA_SHELL_NEWLINE_STR);
}

#ifdef __CAPTURE_RLE8__
void capture_rle8(void) {
  static const struct {
    uint16_t header;
    uint16_t width, height;
    uint8_t  bit_per_pixel, compression;
  } screenshot_header = {
    0x4D42,
    LCD_WIDTH, LCD_HEIGHT,
    8, 1
  };

  uint16_t size = sizeof(config._lcd_palette);
  shell_write(&screenshot_header, sizeof(screenshot_header));      // write header
  shell_write(&size, sizeof(uint16_t));                            // write palette block size
  shell_write(config._lcd_palette, size);                          // write palette block
  uint16_t *data  = &spi_buffer[32];                               // most bad pack situation increase on 1 byte every 128, so put not compressed data on 64 byte offset
  for (int y = 0, idx = 0; y < LCD_HEIGHT; y++) {
    lcd_read_memory(0, y, LCD_WIDTH, 1, data);                     // read in 16bpp format
    for (int x = 0; x < LCD_WIDTH; x++) {                          // convert to palette mode
      if (config._lcd_palette[idx] != data[x]) {                   // search color in palette
        for (idx = 0; idx < MAX_PALETTE && config._lcd_palette[idx] != data[x]; idx++);
        if (idx >= MAX_PALETTE) idx = 0;
      }
      ((uint8_t*)data)[x] = idx;                                   // put palette index
    }
    spi_buffer[0] = packbits((char *)data, (char *)&spi_buffer[1], LCD_WIDTH); // pack
    shell_write(spi_buffer, spi_buffer[0] + sizeof(uint16_t));
  }
}
#endif

VNA_SHELL_FUNCTION(cmd_capture)
{
  (void)argc;
  (void)argv;
  // DipStick draws in portrait: the panel is then 240 wide, and reading LCD_WIDTH
  // (320) pixel rows from it wraps each row and stops 80 rows short (a scrambled
  // picture in PC programs). Read it in landscape: the screenshot comes out turned
  // a quarter turn, but whole. MADCTL only changes how memory is read and written,
  // not what the panel shows, and this runs in the UI thread (nothing draws now).
  uint8_t rot = lcd_get_rotation();
  if (rot & 1) { lcd_bulk_finish(); lcd_set_rotation(0); }
#ifdef __CAPTURE_RLE8__
  if (argc > 0) { capture_rle8(); if (rot & 1) lcd_set_rotation(rot); return; }
#endif
// Check buffer limits, if less possible reduce rows count
#define READ_ROWS 2
#if (SPI_BUFFER_SIZE*LCD_PIXEL_SIZE) < (LCD_RX_PIXEL_SIZE*LCD_WIDTH*READ_ROWS)
#error "Low size of spi_buffer for cmd_capture"
#endif
  // read 2 row pixel time
  for (int y = 0; y < LCD_HEIGHT; y += READ_ROWS) {
    // use uint16_t spi_buffer[2048] (defined in ili9341) for read buffer
    lcd_read_memory(0, y, LCD_WIDTH, READ_ROWS, (uint16_t *)spi_buffer);
    shell_write(spi_buffer, READ_ROWS * LCD_WIDTH * sizeof(uint16_t));
  }
  if (rot & 1) lcd_set_rotation(rot);
}

#if 0
VNA_SHELL_FUNCTION(cmd_gamma)
{
  float gamma[2];
  (void)argc;
  (void)argv;
  
  pause_sweep();
  chMtxLock(&mutex);
  wait_dsp(4);  
  calculate_gamma(gamma);
  chMtxUnlock(&mutex);

  shell_printf("%d %d" VNA_SHELL_NEWLINE_STR, gamma[0], gamma[1]);
}
#endif

// sample_func (what each point measures): measure/sweep.c

config_t config = {
  .magic       = CONFIG_MAGIC,
  ._harmonic_freq_threshold = FREQUENCY_THRESHOLD,
  ._IF_freq    = FREQUENCY_OFFSET,
  ._touch_cal  = DEFAULT_TOUCH_CONFIG,
  ._vna_mode   = 0, // USB mode, search max
  ._brightness = DEFAULT_BRIGHTNESS,
  ._dac_value   = 1922,
  ._vbat_offset = 420,
  ._bandwidth = BANDWIDTH_1000,
  ._lcd_palette = LCD_DT_PALETTE,
  ._serial_speed = SERIAL_DEFAULT_BITRATE,
  ._xtal_freq = XTALFREQ,
  ._measure_r = MEASURE_DEFAULT_R,
  ._lever_mode = LM_MARKER,
  ._band_mode = 1,                 // GrimoireVNA: MS5351, the chip of most current units (data-model.md Settings.clock_chip)
};

properties_t current_props;

// NanoVNA Default settings
static const trace_t def_trace[TRACES_MAX] = {//enable, type, channel, smith format, scale, refpos
  { TRUE, TRC_LOGMAG, 0,   MS_RX, 10.0, NGRIDY-1 },
  { TRUE, TRC_LOGMAG, 1, MS_REIM, 10.0, NGRIDY-1 },
  { TRUE, TRC_SMITH,  0,   MS_RX, 1.0,         0 },
  { TRUE, TRC_PHASE,  1, MS_REIM, 90.0, NGRIDY/2 }
};

static const marker_t def_markers[MARKERS_MAX] = {
  { TRUE, 0, 10*SWEEP_POINTS_MAX/100-1, 0 },
#if MARKERS_MAX > 1
  {FALSE, 0, 20*SWEEP_POINTS_MAX/100-1, 0 },
#endif
#if MARKERS_MAX > 2
  {FALSE, 0, 30*SWEEP_POINTS_MAX/100-1, 0 },
#endif
#if MARKERS_MAX > 3
  {FALSE, 0, 40*SWEEP_POINTS_MAX/100-1, 0 },
#endif
#if MARKERS_MAX > 4
  {FALSE, 0, 50*SWEEP_POINTS_MAX/100-1, 0 },
#endif
#if MARKERS_MAX > 5
  {FALSE, 0, 60*SWEEP_POINTS_MAX/100-1, 0 },
#endif
#if MARKERS_MAX > 6
  {FALSE, 0, 70*SWEEP_POINTS_MAX/100-1, 0 },
#endif
#if MARKERS_MAX > 7
  {FALSE, 0, 80*SWEEP_POINTS_MAX/100-1, 0 },
#endif
};

// Load propeties default settings
static void load_default_properties(void) {
//Magic add on caldata_save
  current_props.magic             = PROPERTIES_MAGIC;
  current_props._frequency0       =     50000;    // start =  50kHz
  current_props._frequency1       = 900000000;    // end   = 900MHz
  current_props._var_freq         = 0;
  current_props._sweep_points     = POINTS_COUNT_DEFAULT; // Set default points count
  current_props._cal_frequency0   =     50000;    // calibration start =  50kHz
  current_props._cal_frequency1   = 900000000;    // calibration end   = 900MHz
  current_props._cal_sweep_points = POINTS_COUNT_DEFAULT; // Set calibration default points count
  current_props._cal_status       = 0;
//=============================================
  memcpy(current_props._trace, def_trace, sizeof(def_trace));
  memcpy(current_props._markers, def_markers, sizeof(def_markers));
//=============================================
  current_props._electrical_delay[0] = 0.0f;
  current_props._electrical_delay[1] = 0.0f;
  current_props._var_delay       = 0.0f;
  current_props._s21_offset      = 0.0f;
  current_props._portz           = 50.0f;
  current_props._cal_load_r      = 50.0f;
  current_props._velocity_factor = 70;
  current_props._current_trace   = 0;
  current_props._active_marker   = 0;
  current_props._previous_marker = MARKER_INVALID;
  current_props._mode            = 0;
  current_props._reserved        = 0;
  current_props._power           = SI5351_CLK_DRIVE_STRENGTH_AUTO;
  current_props._cal_power       = SI5351_CLK_DRIVE_STRENGTH_AUTO;
  current_props._measure         = 0;
//This data not loaded by default
//current_props._cal_data[5][POINTS_COUNT][2];
//Checksum add on caldata_save
//current_props.checksum = 0;
}

//
// Backup registers support, allow save data on power off (while vbat power enabled)
//
#ifdef __USE_BACKUP__
#if SWEEP_POINTS_MAX > 511
#error "Check backup data limits!!"
#endif

// backup_0 bitfield
typedef union {
  struct {
    uint32_t points     : 9; //  9 !! limit 511 points!!
    uint32_t bw         : 9; // 18 !! limit 511
    uint32_t id         : 4; // 22 !! 15 save slots
    uint32_t leveler    : 3; // 25
    uint32_t brightness : 7; // 32
  };
  uint32_t v;
} backup_0;

void update_backup_data(void) {
  backup_0 bk = {
    .points     = sweep_points,
    .bw         = config._bandwidth,
    .id         = 0,              // GrimoireVNA: calibrations come from the card (T043)
    .leveler    = lever_mode,
    .brightness = config._brightness
  };
  set_backup_data32(0, bk.v);
  set_backup_data32(1, frequency0);
  set_backup_data32(2, frequency1);
  set_backup_data32(3, var_freq);
  set_backup_data32(4, config._vna_mode);
}

static void load_settings(void) {
  load_default_properties();                                     // Load default settings
  if (config_recall() == 0 && VNA_MODE(VNA_MODE_BACKUP)) {       // Config loaded ok and need restore backup if enabled
    backup_0 bk = {.v = get_backup_data32(0)};
    if (bk.v != 0) {                                             // if backup data valid
      // GrimoireVNA (T043): the sweep comes back; its calibration is chosen from the card
      sweep_points = bk.points;
      frequency0 = get_backup_data32(1);
      frequency1 = get_backup_data32(2);
      var_freq   = get_backup_data32(3);
      // Here need restore settings not depend from cal data
      config._brightness = bk.brightness;
      lever_mode         = bk.leveler;
      config._vna_mode   = get_backup_data32(4) | (1<<VNA_MODE_BACKUP); // refresh backup settings
      set_bandwidth(bk.bw);
    }
  }
  update_frequencies();
#ifdef __VNA_MEASURE_MODULE__
  plot_set_measure_mode(current_props._measure);
#endif
  GLOG("boot: pts %d", sweep_points);
}
#else
static void load_settings(void) {
  load_default_properties();
  config_recall();
  update_frequencies();
}
#endif


// The I2S receive interrupt, the sweep mask and sweep(): measure/sweep.c

#ifdef ENABLED_DUMP_COMMAND
VNA_SHELL_FUNCTION(cmd_dump)
{
  int i, j;
  audio_sample_t dump[96*2];
  dump_buffer = dump;
  dump_len = ARRAY_COUNT(dump);
  int len = dump_len;
  if (argc == 1)
    dump_selection = my_atoi(argv[0]) == 1 ? 0 : 1;

  tlv320aic3204_select(0);
  DSP_START(DELAY_SWEEP_START);
  while (dump_len > 0) {__WFI();}
  for (i = 0, j = 0; i < len; i++) {
    shell_printf("%6d ", dump[i]);
    if (++j == 12) {
      shell_printf(VNA_SHELL_NEWLINE_STR);
      j = 0;
    }
  }
}
#endif

#ifdef ENABLE_GAIN_COMMAND
VNA_SHELL_FUNCTION(cmd_gain)
{
  int rvalue = 0;
  int lvalue = 0;
  if (argc == 0 && argc > 2) {
    shell_printf("usage: gain {lgain(0-95)} [rgain(0-95)]" VNA_SHELL_NEWLINE_STR);
    return;
  };
  lvalue = rvalue = my_atoui(argv[0]);
  if (argc == 3)
    rvalue = my_atoui(argv[1]);
  tlv320aic3204_set_gain(lvalue, rvalue);
}
#endif

// set_frequency, set_bandwidth, get_bandwidth_frequency: measure/sweep.c

#define MAX_BANDWIDTH      (AUDIO_ADC_FREQ/AUDIO_SAMPLES_COUNT)
#define MIN_BANDWIDTH      ((AUDIO_ADC_FREQ/AUDIO_SAMPLES_COUNT)/512 + 1)

VNA_SHELL_FUNCTION(cmd_bandwidth)
{
  uint16_t user_bw;
  if (argc == 1)
    user_bw = my_atoui(argv[0]);
  else if (argc == 2){
    uint16_t f = my_atoui(argv[0]);
         if (f > MAX_BANDWIDTH) user_bw = 0;
    else if (f < MIN_BANDWIDTH) user_bw = 511;
    else user_bw = ((AUDIO_ADC_FREQ+AUDIO_SAMPLES_COUNT/2)/AUDIO_SAMPLES_COUNT)/f - 1;
  }
  else
    goto result;
  set_bandwidth(user_bw);
result:
  shell_printf("bandwidth %d (%uHz)" VNA_SHELL_NEWLINE_STR, config._bandwidth, get_bandwidth_frequency(config._bandwidth));
}

// Sweep points and frequency list: measure/sweep.c

#define SCAN_MASK_OUT_FREQ       0b00000001
#define SCAN_MASK_OUT_DATA0      0b00000010
#define SCAN_MASK_OUT_DATA1      0b00000100
#define SCAN_MASK_NO_CALIBRATION 0b00001000
#define SCAN_MASK_NO_EDELAY      0b00010000
#define SCAN_MASK_NO_S21OFFS     0b00100000
#define SCAN_MASK_BINARY         0b10000000

VNA_SHELL_FUNCTION(cmd_scan)
{
  freq_t start, stop;
  uint16_t points = sweep_points;
  if (argc < 2 || argc > 4) {
    shell_printf("usage: scan {start(Hz)} {stop(Hz)} [points] [outmask]" VNA_SHELL_NEWLINE_STR);
    return;
  }

  start = my_atoui(argv[0]);
  stop = my_atoui(argv[1]);
  if (start == 0 || stop == 0 || start > stop) {
      shell_printf("frequency range is invalid" VNA_SHELL_NEWLINE_STR);
      return;
  }
  if (argc >= 3) {
    points = my_atoui(argv[2]);
    if (points == 0 || points > SWEEP_POINTS_MAX) {
      shell_printf("sweep points exceeds range " define_to_STR(SWEEP_POINTS_MAX) VNA_SHELL_NEWLINE_STR);
      return;
    }
    sweep_points = points;
  }
  uint16_t mask = 0;
  uint16_t sweep_ch = SWEEP_CH0_MEASURE|SWEEP_CH1_MEASURE;

#ifdef ENABLE_SCANBIN_COMMAND
  if (argc == 4) {
    mask = my_atoui(argv[3]);
    if (sweep_mode&SWEEP_BINARY) mask|=SCAN_MASK_BINARY;
    sweep_ch = (mask>>1)&3;
  }
  sweep_mode&=~(SWEEP_BINARY);
#else
  if (argc == 4) {
    mask = my_atoui(argv[3]);
    sweep_ch = (mask>>1)&3;
  }
#endif

  if ((cal_status & CALSTAT_APPLY) && !(mask&SCAN_MASK_NO_CALIBRATION)) sweep_ch|= SWEEP_APPLY_CALIBRATION;
  if (electrical_delayS11          && !(mask&SCAN_MASK_NO_EDELAY     )) sweep_ch|= SWEEP_APPLY_EDELAY_S11;
  if (electrical_delayS21          && !(mask&SCAN_MASK_NO_EDELAY     )) sweep_ch|= SWEEP_APPLY_EDELAY_S21;
  if (s21_offset                   && !(mask&SCAN_MASK_NO_S21OFFS    )) sweep_ch|= SWEEP_APPLY_S21_OFFSET;

  if (needInterpolate(start, stop, sweep_points))
    sweep_ch|= SWEEP_USE_INTERPOLATION;

  sweep_points = points;
  set_frequencies(start, stop, points);
  if (sweep_ch & (SWEEP_CH0_MEASURE|SWEEP_CH1_MEASURE))
    sweep(false, sweep_ch);
  pause_sweep();
  // Output data after if set (faster data receive)
  if (mask) {
    if (mask&SCAN_MASK_BINARY){
      shell_write(&mask, sizeof(uint16_t));
      shell_write(&points, sizeof(uint16_t));
      for (int i = 0; i < points; i++) {
        if (mask & SCAN_MASK_OUT_FREQ ) {freq_t f = getFrequency(i); shell_write(&f, sizeof(freq_t));} // 4 bytes .. frequency
        if (mask & SCAN_MASK_OUT_DATA0) shell_write(&measured[0][i][0], sizeof(float)* 2);             // 4+4 bytes .. S11 real/imag
        if (mask & SCAN_MASK_OUT_DATA1) shell_write(&measured[1][i][0], sizeof(float)* 2);             // 4+4 bytes .. S21 real/imag
      }
    } else {
      for (int i = 0; i < points; i++) {
        if (mask & SCAN_MASK_OUT_FREQ ) shell_printf(VNA_FREQ_FMT_STR " ", getFrequency(i));
        if (mask & SCAN_MASK_OUT_DATA0) shell_printf("%f %f ", ARG_F(measured[0][i][0]), ARG_F(measured[0][i][1]));
        if (mask & SCAN_MASK_OUT_DATA1) shell_printf("%f %f ", ARG_F(measured[1][i][0]), ARG_F(measured[1][i][1]));
        shell_printf(VNA_SHELL_NEWLINE_STR);
      }
    }
  }
}

#ifdef ENABLE_SCANBIN_COMMAND
VNA_SHELL_FUNCTION(cmd_scan_bin)
{
  sweep_mode|= SWEEP_BINARY;
  cmd_scan(argc, argv);
  sweep_mode&=~(SWEEP_BINARY);
}
#endif

VNA_SHELL_FUNCTION(cmd_tcxo)
{
  if (argc != 1) {
    shell_printf("usage: %s" VNA_SHELL_NEWLINE_STR \
                 "current: %u" VNA_SHELL_NEWLINE_STR, "tcxo {TCXO frequency(Hz)}", config._xtal_freq);
    return;
  }
  si5351_set_tcxo(my_atoui(argv[0]));
}

void set_marker_index(int m, int idx)
{
  if (m == MARKER_INVALID || (uint32_t)idx >= sweep_points) return;
  markers[m].frequency = getFrequency(idx);
  if (markers[m].index == idx) return;
  request_to_draw_marker(markers[m].index); // Mark old marker position for erase
  markers[m].index = idx;                   // Set new position
  request_to_redraw(REDRAW_MARKER);
}

freq_t get_marker_frequency(int marker)
{
  if ((uint32_t)marker >= MARKERS_MAX)
    return 0;
  return markers[marker].frequency;
}

void
update_marker_index(freq_t fstart, freq_t fstop, uint16_t points)
{
  int m, idx;
  for (m = 0; m < MARKERS_MAX; m++) {
    // Update index for all markers !!
    freq_t f = markers[m].frequency;
    if (f == 0) idx = markers[m].index; // Not need update index in no freq
    else if (f <= fstart) idx = 0;
    else if (f >= fstop ) idx = points-1;
    else { // Search frequency index for marker frequency
#if 0
      for (idx = 1; idx < points; idx++) {
        if (frequencies[idx] <= f) continue;
        if (f < (frequencies[idx-1]/2 + frequencies[idx]/2)) idx--; // Correct closest idx
        break;
      }
#else
      float r = ((float)(f - fstart))/(fstop - fstart);
      idx = r * (points-1);
#endif
    }
    if (idx < 0) idx = 0;                        // a stored index can come from a longer sweep
    if (idx >= points) idx = points - 1;         // (calibrations saved with more points)
    set_marker_index(m, idx);
  }
}

// Frequency update and set: measure/sweep.c

VNA_SHELL_FUNCTION(cmd_sweep)
{
  if (argc == 0) {
    shell_printf(VNA_FREQ_FMT_STR " " VNA_FREQ_FMT_STR " %d" VNA_SHELL_NEWLINE_STR, get_sweep_frequency(ST_START), get_sweep_frequency(ST_STOP), sweep_points);
    return;
  } else if (argc > 3) {
    goto usage;
  }
  freq_t   value0 = 0;
  freq_t   value1 = 0;
  uint32_t value2 = 0;
  if (argc >= 1) value0 = my_atoui(argv[0]);
  if (argc >= 2) value1 = my_atoui(argv[1]);
  if (argc >= 3) value2 = my_atoui(argv[2]);
#if MAX_FREQ_TYPE != 5
#error "Sweep mode possibly changed, check cmd_sweep function"
#endif
  // Parse sweep {start|stop|center|span|cw|step|var} {freq(Hz)}
  // get enum ST_START, ST_STOP, ST_CENTER, ST_SPAN, ST_CW, ST_STEP, ST_VAR
  static const char sweep_cmd[] = "start|stop|center|span|cw|step|var";
  if (argc == 2 && value0 == 0) {
    int type = get_str_index(argv[0], sweep_cmd);
    if (type == -1)
      goto usage;
    set_sweep_frequency(type, value1);
    return;
  }
  //  Parse sweep {start(Hz)} [stop(Hz)]
  if (value0)
    set_sweep_frequency(ST_START, value0);
  if (value1)
    set_sweep_frequency(ST_STOP, value1);
  if (value2)
    set_sweep_points(value2);
  return;
usage:
  shell_printf("usage: sweep {start(Hz)} [stop(Hz)] [points]" VNA_SHELL_NEWLINE_STR \
               "\tsweep {%s} {freq(Hz)}" VNA_SHELL_NEWLINE_STR, sweep_cmd);
}




VNA_SHELL_FUNCTION(cmd_cal)
{
  static const char *items[] = { "load", "open", "short", "thru", "isoln", "Es", "Er", "Et", "cal'ed" };

  if (argc == 0) {
    int i;
    for (i = 0; i < 9; i++) {
      if (cal_status & (1<<i))
        shell_printf("%s ", items[i]);
    }
    shell_printf(VNA_SHELL_NEWLINE_STR);
    return;
  }
  request_to_redraw(REDRAW_CAL_STATUS);
  //                                     0    1     2    3     4    5  6   7     8
  static const char cmd_cal_list[] = "load|open|short|thru|isoln|done|on|off|reset";
  switch (get_str_index(argv[0], cmd_cal_list)) {
    case 0:
      cal_collect(CAL_LOAD);
      return;
    case 1:
      cal_collect(CAL_OPEN);
      return;
    case 2:
      cal_collect(CAL_SHORT);
      return;
    case 3:
      cal_collect(CAL_THRU);
      return;
    case 4:
      cal_collect(CAL_ISOLN);
      return;
    case 5:
      cal_done();
      return;
    case 6:
      cal_status |= CALSTAT_APPLY;
      calstore_user_off(false);
      return;
    case 7:
      calstore_user_off(true);     // and it stays off when the calibration is chosen again
      return;
    case 8:
      cal_status = 0;
      cal_steps = 0;
      calstore_user_off(false);
      cal_status &= ~CALSTAT_APPLY;
      return;
    default:
      break;
  }
  shell_printf("usage: cal [%s]" VNA_SHELL_NEWLINE_STR, cmd_cal_list);
}

// GrimoireVNA (T043): calibrations are files on the SD card, GRIMOIRE/CAL/SLOTn.GVC
static void cal_file_error(int r) {
  if (r == CALFILES_NO_CARD) shell_printf("err: no card" VNA_SHELL_NEWLINE_STR);
  else if (r != CALFILES_OK) shell_printf("err: no such calibration, or the card failed" VNA_SHELL_NEWLINE_STR);
}

VNA_SHELL_FUNCTION(cmd_save)
{
  uint32_t id;
  if (argc == 1 && (id = my_atoui(argv[0])) < 10) {
    cal_file_error(calstore_save_slot((int)id));
    request_to_redraw(REDRAW_CAL_STATUS);
    return;
  }
  shell_printf("usage: %s 0..%d" VNA_SHELL_NEWLINE_STR, "save", 9);
}

VNA_SHELL_FUNCTION(cmd_recall)
{
  uint32_t id;
  if (argc == 1 && (id = my_atoui(argv[0])) < 10) {
    cal_file_error(calstore_recall_slot((int)id));
    return;
  }
  shell_printf("usage: %s 0..%d" VNA_SHELL_NEWLINE_STR, "recall", 9);
}

static const char * const trc_channel_name[] = {
  "S11", "S21"
};

const char *get_trace_chname(int t)
{
  return trc_channel_name[trace[t].channel&1];
}

void set_trace_type(int t, int type, int channel)
{
  channel&= 1;
  bool update = trace[t].type != type || trace[t].channel != channel;
  if (!update) return;
  if (trace[t].type != type) {
    trace[t].type = type;
    // Set default trace refpos
    set_trace_refpos(t, trace_info_list[type].refpos);
    // Set default trace scale
    set_trace_scale(t, trace_info_list[type].scale_unit);
    request_to_redraw(REDRAW_AREA | REDRAW_PLOT | REDRAW_BACKUP); // need for update grid
  }
  set_trace_channel(t, channel);
}

void set_trace_channel(int t, int channel)
{
  channel&= 1;
  if (trace[t].channel != channel) {
    trace[t].channel = channel;
    request_to_redraw(REDRAW_MARKER | REDRAW_PLOT);
  }
}

void set_active_trace(int t) {
  if (current_trace == t) return;
  current_trace = t;
  request_to_redraw(REDRAW_MARKER | REDRAW_GRID_VALUE);
}

void set_trace_scale(int t, float scale)
{
  if (trace[t].scale != scale) {
    trace[t].scale = scale;
    request_to_redraw(REDRAW_MARKER | REDRAW_GRID_VALUE | REDRAW_PLOT);
  }
}

void set_trace_refpos(int t, float refpos)
{
  if (trace[t].refpos != refpos) {
    trace[t].refpos = refpos;
    request_to_redraw(REDRAW_REFERENCE | REDRAW_GRID_VALUE | REDRAW_PLOT);
  }
}

void set_trace_enable(int t, bool enable)
{
  trace[t].enabled = enable;
  current_trace = enable ? t : TRACE_INVALID;
  if (!enable) {
    for (int i = 0; i < TRACES_MAX; i++)  // set first enabled as current trace
      if (trace[i].enabled) {set_active_trace(i); break;}
  }
  request_to_redraw(REDRAW_AREA);
}

void set_electrical_delay(int ch, float seconds)
{
  if (current_props._electrical_delay[ch] == seconds) return;
  current_props._electrical_delay[ch] = seconds;
  request_to_redraw(REDRAW_MARKER);
}

float get_electrical_delay(void)
{
  if (current_trace == TRACE_INVALID) return 0.0f;
  int ch = trace[current_trace].channel;
  return current_props._electrical_delay[ch];
}

void set_s21_offset(float offset)
{
  if (s21_offset != offset) {
    s21_offset = offset;
    request_to_redraw(REDRAW_MARKER);
  }
}

VNA_SHELL_FUNCTION(cmd_trace)
{
  uint32_t t;
  if (argc == 0) {
    for (t = 0; t < TRACES_MAX; t++) {
      if (trace[t].enabled) {
        const char *type = get_trace_typename(trace[t].type, 0);
        const char *channel = get_trace_chname(t);
        float scale = get_trace_scale(t);
        float refpos = get_trace_refpos(t);
        shell_printf("%d %s %s %f %f" VNA_SHELL_NEWLINE_STR, t, type, channel, ARG_F(scale), ARG_F(refpos));
      }
    }
    return;
  }

  if (get_str_index(argv[0], "all") == 0 &&
      argc > 1 && get_str_index(argv[1], "off") == 0) {
    for (t = 0; t < TRACES_MAX; t++)
      set_trace_enable(t, false);
    return;
  }

  t = (uint32_t)my_atoi(argv[0]);
  if (t >= TRACES_MAX)
    goto usage;
  if (argc == 1) {
    const char *type = get_trace_typename(trace[t].type, 0);
    const char *channel = get_trace_chname(t);
    shell_printf("%d %s %s" VNA_SHELL_NEWLINE_STR, t, type, channel);
    return;
  }
  if (get_str_index(argv[1], "off") == 0) {
    set_trace_enable(t, false);
    return;
  }
#if MAX_TRACE_TYPE != 30
#error "Trace type enum possibly changed, check cmd_trace function"
#endif
  // enum TRC_LOGMAG, TRC_PHASE, TRC_DELAY, TRC_SMITH, TRC_POLAR, TRC_LINEAR, TRC_SWR, TRC_REAL, TRC_IMAG, TRC_R, TRC_X, TRC_Z, TRC_ZPHASE,
  //      TRC_G, TRC_B, TRC_Y, TRC_Rp, TRC_Xp, TRC_sC, TRC_sL, TRC_pC, TRC_pL, TRC_Q, TRC_Rser, TRC_Xser, TRC_Zser, TRC_Rsh, TRC_Xsh, TRC_Zsh, TRC_Qs21
  static const char cmd_type_list[] = "logmag|phase|delay|smith|polar|linear|swr|real|imag|r|x|z|zp|g|b|y|rp|xp|cs|ls|cp|lp|q|rser|xser|zser|rsh|xsh|zsh|q21";
  int type = get_str_index(argv[1], cmd_type_list);
  if (type >= 0) {
    int src = trace[t].channel;
    if (argc > 2) {
      src = my_atoi(argv[2]);
      if ((uint32_t)src > 1)
        goto usage;
    }
    set_trace_type(t, type, src);
    set_trace_enable(t, true);
    return;
  }

  static const char cmd_marker_smith[] = "lin|log|ri|rx|rlc|gb|glc|rpxp|rplc|rxsh|rlcsh|rxser|rlcser";
  // Set marker smith format
  int format = get_str_index(argv[1], cmd_marker_smith);
  if (format >=0) {
    trace[t].smith_format = format;
    return;
  }
  //                                            0      1
  static const char cmd_scale_ref_list[] = "scale|refpos";
  if (argc >= 3) {
    switch (get_str_index(argv[1], cmd_scale_ref_list)) {
      case 0: set_trace_scale(t, my_atof(argv[2])); break;
      case 1: set_trace_refpos(t, my_atof(argv[2])); break;
      default:
        goto usage;
    }
  }
  return;
usage:
  shell_printf("trace {0|1|2|3|all} [%s] [src]" VNA_SHELL_NEWLINE_STR \
               "trace {0|1|2|3} [%s]" VNA_SHELL_NEWLINE_STR\
               "trace {0|1|2|3} {%s} {value}" VNA_SHELL_NEWLINE_STR, cmd_type_list, cmd_marker_smith, cmd_scale_ref_list);
}

VNA_SHELL_FUNCTION(cmd_edelay)
{
  int ch = 0;
  float value;
  static const char cmd_edelay_list[] = "s11|s21";
  if (argc >= 1) {
    int idx = get_str_index(argv[0], cmd_edelay_list);
    if (idx == -1) value = my_atof(argv[0]);
    else  {
      ch = idx;
      if (argc != 2) goto usage;
      value = my_atof(argv[0]);
    }
    set_electrical_delay(ch, value * 1e-12); // input value in seconds
    return;
  }
usage:
  shell_printf("%f" VNA_SHELL_NEWLINE_STR, ARG_F(current_props._electrical_delay[ch] * (1.0f / 1e-12f))); // return in picoseconds
}

VNA_SHELL_FUNCTION(cmd_s21offset)
{
  if (argc != 1) {
    shell_printf("%f" VNA_SHELL_NEWLINE_STR, ARG_F(s21_offset)); // return in dB
    return;
  }
  set_s21_offset(my_atof(argv[0]));     // input value in dB
}

VNA_SHELL_FUNCTION(cmd_marker)
{
  static const char cmd_marker_list[] = "on|off";
  int t;
  if (argc == 0) {
    for (t = 0; t < MARKERS_MAX; t++) {
      if (markers[t].enabled) {
        shell_printf("%d %d " VNA_FREQ_FMT_STR "" VNA_SHELL_NEWLINE_STR, t+1, markers[t].index, markers[t].frequency);
      }
    }
    return;
  }
  request_to_redraw(REDRAW_MARKER|REDRAW_AREA);
  // Marker on|off command
  int enable = get_str_index(argv[0], cmd_marker_list);
  if (enable >= 0) { // string found: 0 - on, 1 - off
    active_marker = enable == 1 ? MARKER_INVALID : 0;
    for (t = 0; t < MARKERS_MAX; t++)
      markers[t].enabled = enable == 0;
    return;
  }

  t = my_atoi(argv[0])-1;
  if (t < 0 || t >= MARKERS_MAX)
    goto usage;
  if (argc == 1) {
    shell_printf("%d %d " VNA_FREQ_FMT_STR "" VNA_SHELL_NEWLINE_STR, t+1, markers[t].index, markers[t].frequency);
    active_marker = t;
    // select active marker
    markers[t].enabled = TRUE;
    return;
  }

  switch (get_str_index(argv[1], cmd_marker_list)) {
    case 0: markers[t].enabled = TRUE; active_marker = t; return;
    case 1: markers[t].enabled =FALSE; if (active_marker == t) active_marker = MARKER_INVALID; return;
    default:
      // select active marker and move to index
      markers[t].enabled = TRUE;
      int index = my_atoi(argv[1]);
      set_marker_index(t, index);
      active_marker = t;
      return;
  }
 usage:
  shell_printf("marker [n] [%s|{index}]" VNA_SHELL_NEWLINE_STR, cmd_marker_list);
}

VNA_SHELL_FUNCTION(cmd_touchcal)
{
  (void)argc;
  (void)argv;
  shell_printf("first touch upper left, then lower right...");
  ui_touch_cal_exec();
  shell_printf("done" VNA_SHELL_NEWLINE_STR \
               "touch cal params: %d %d %d %d" VNA_SHELL_NEWLINE_STR,
               config._touch_cal[0], config._touch_cal[1], config._touch_cal[2], config._touch_cal[3]);
  request_to_redraw(REDRAW_ALL);
}

VNA_SHELL_FUNCTION(cmd_touchtest)
{
  (void)argc;
  (void)argv;
  ui_touch_draw_test();
}

VNA_SHELL_FUNCTION(cmd_frequencies)
{
  int i;
  (void)argc;
  (void)argv;
  for (i = 0; i < sweep_points; i++) {
    shell_printf(VNA_FREQ_FMT_STR VNA_SHELL_NEWLINE_STR, getFrequency(i));
  }
}

#ifdef ENABLE_TRANSFORM_COMMAND
static void
set_domain_mode(int mode) // accept DOMAIN_FREQ or DOMAIN_TIME
{
  if (mode != (props_mode & DOMAIN_MODE)) {
    props_mode = (props_mode & ~DOMAIN_MODE) | (mode & DOMAIN_MODE);
    request_to_redraw(REDRAW_FREQUENCY | REDRAW_MARKER);
    lever_mode = LM_MARKER;
  }
}

static inline void
set_timedomain_func(uint32_t func) // accept TD_FUNC_LOWPASS_IMPULSE, TD_FUNC_LOWPASS_STEP or TD_FUNC_BANDPASS
{
  props_mode = (props_mode & ~TD_FUNC) | func;
}

static inline void
set_timedomain_window(uint32_t func) // accept TD_WINDOW_MINIMUM/TD_WINDOW_NORMAL/TD_WINDOW_MAXIMUM
{
  props_mode = (props_mode & ~TD_WINDOW) | func;
}

VNA_SHELL_FUNCTION(cmd_transform)
{
  int i;
  if (argc == 0) {
    goto usage;
  }
  //                                         0   1       2    3        4       5      6       7
  static const char cmd_transform_list[] = "on|off|impulse|step|bandpass|minimum|normal|maximum";
  for (i = 0; i < argc; i++) {
    switch (get_str_index(argv[i], cmd_transform_list)) {
      case 0: set_domain_mode(DOMAIN_TIME); break;
      case 1: set_domain_mode(DOMAIN_FREQ); break;
      case 2: set_timedomain_func(TD_FUNC_LOWPASS_IMPULSE); break;
      case 3: set_timedomain_func(TD_FUNC_LOWPASS_STEP); break;
      case 4: set_timedomain_func(TD_FUNC_BANDPASS); break;
      case 5: set_timedomain_window(TD_WINDOW_MINIMUM); break;
      case 6: set_timedomain_window(TD_WINDOW_NORMAL); break;
      case 7: set_timedomain_window(TD_WINDOW_MAXIMUM); break;
      default:
        goto usage;
    }
  }
  return;
usage:
  shell_printf("usage: transform {%s} [...]" VNA_SHELL_NEWLINE_STR, cmd_transform_list);
}
#endif

#ifdef ENABLE_TEST_COMMAND
VNA_SHELL_FUNCTION(cmd_test)
{
  (void)argc;
  (void)argv;

#if 0
  int i;
  for (i = 0; i < 100; i++) {
    palClearPad(GPIOC, GPIOC_LED);
    set_frequency(10000000);
    palSetPad(GPIOC, GPIOC_LED);
    chThdSleepMilliseconds(50);

    palClearPad(GPIOC, GPIOC_LED);
    set_frequency(90000000);
    palSetPad(GPIOC, GPIOC_LED);
    chThdSleepMilliseconds(50);
  }
#endif

#if 0
  int i;
  int mode = 0;
  if (argc >= 1)
    mode = my_atoi(argv[0]);

  for (i = 0; i < 20; i++) {
    palClearPad(GPIOC, GPIOC_LED);
    ili9341_test(mode);
    palSetPad(GPIOC, GPIOC_LED);
    chThdSleepMilliseconds(50);
  }
#endif

#if 0
  //extern adcsample_t adc_samples[2];
  //shell_printf("adc: %d %d" VNA_SHELL_NEWLINE_STR, adc_samples[0], adc_samples[1]);
  int i;
  int x, y;
  for (i = 0; i < 50; i++) {
    test_touch(&x, &y);
    shell_printf("adc: %d %d" VNA_SHELL_NEWLINE_STR, x, y);
    chThdSleepMilliseconds(200);
  }
  //extern int touch_x, touch_y;
  //shell_printf("adc: %d %d" VNA_SHELL_NEWLINE_STR, touch_x, touch_y);
#endif
#if 0
  while (argc > 1) {
    int16_t x, y;
    touch_position(&x, &y);
    shell_printf("touch: %d %d" VNA_SHELL_NEWLINE_STR, x, y);
    chThdSleepMilliseconds(200);
  }
#endif
}
#endif

#ifdef ENABLE_PORT_COMMAND
VNA_SHELL_FUNCTION(cmd_port)
{
  int port;
  if (argc != 1) {
    shell_printf("usage: port {0:TX 1:RX}" VNA_SHELL_NEWLINE_STR);
    return;
  }
  port = my_atoi(argv[0]);
  tlv320aic3204_select(port);
}
#endif

#ifdef ENABLE_STAT_COMMAND
static struct {
  int16_t rms[2];
  int16_t ave[2];
#if 0
  int callback_count;
  int32_t last_counter_value;
  int32_t interval_cycles;
  int32_t busy_cycles;
#endif
} stat;

VNA_SHELL_FUNCTION(cmd_stat)
{
  int16_t *p = &rx_buffer[0];
  int32_t acc0, acc1;
  int32_t ave0, ave1;
//  float sample[2], ref[2];
//  minr, maxr,  mins, maxs;
  int32_t count = AUDIO_BUFFER_LEN;
  int i;
  (void)argc;
  (void)argv;
  for (int ch=0;ch<2;ch++){
    tlv320aic3204_select(ch);
    DSP_START(4);
    DSP_WAIT;
//    reset_dsp_accumerator();
//    dsp_process(&p[               0], AUDIO_BUFFER_LEN);
//    dsp_process(&p[AUDIO_BUFFER_LEN], AUDIO_BUFFER_LEN);

    acc0 = acc1 = 0;
    for (i = 0; i < AUDIO_BUFFER_LEN*2; i += 2) {
      acc0 += p[i  ];
      acc1 += p[i+1];
    }
    ave0 = acc0 / count;
    ave1 = acc1 / count;
    acc0 = acc1 = 0;
//    minr  = maxr = 0;
//    mins  = maxs = 0;
    for (i = 0; i < AUDIO_BUFFER_LEN*2; i += 2) {
      acc0 += (p[i  ] - ave0)*(p[i  ] - ave0);
      acc1 += (p[i+1] - ave1)*(p[i+1] - ave1);
//      if (minr < p[i  ]) minr = p[i  ];
//      if (maxr > p[i  ]) maxr = p[i  ];
//      if (mins < p[i+1]) mins = p[i+1];
//      if (maxs > p[i+1]) maxs = p[i+1];
    }
    stat.rms[0] = vna_sqrtf(acc0 / count);
    stat.rms[1] = vna_sqrtf(acc1 / count);
    stat.ave[0] = ave0;
    stat.ave[1] = ave1;
    shell_printf("Ch: %d" VNA_SHELL_NEWLINE_STR, ch);
    shell_printf("average:   r: %6d s: %6d" VNA_SHELL_NEWLINE_STR, stat.ave[0], stat.ave[1]);
    shell_printf("rms:       r: %6d s: %6d" VNA_SHELL_NEWLINE_STR, stat.rms[0], stat.rms[1]);
//    shell_printf("min:     ref %6d ch %6d" VNA_SHELL_NEWLINE_STR, minr, mins);
//    shell_printf("max:     ref %6d ch %6d" VNA_SHELL_NEWLINE_STR, maxr, maxs);
  }
  //shell_printf("callback count: %d" VNA_SHELL_NEWLINE_STR, stat.callback_count);
  //shell_printf("interval cycle: %d" VNA_SHELL_NEWLINE_STR, stat.interval_cycles);
  //shell_printf("busy cycle: %d" VNA_SHELL_NEWLINE_STR, stat.busy_cycles);
  //shell_printf("load: %d" VNA_SHELL_NEWLINE_STR, stat.busy_cycles * 100 / stat.interval_cycles);
//  extern int awd_count;
//  shell_printf("awd: %d" VNA_SHELL_NEWLINE_STR, awd_count);
}
#endif

#ifndef VERSION
#define VERSION "unknown"
#endif

const char NANOVNA_VERSION[] = VERSION;

VNA_SHELL_FUNCTION(cmd_version)
{
  (void)argc;
  (void)argv;
  shell_printf("%s" VNA_SHELL_NEWLINE_STR, NANOVNA_VERSION);
}

VNA_SHELL_FUNCTION(cmd_vbat)
{
  (void)argc;
  (void)argv;
  shell_printf("%d m" S_VOLT VNA_SHELL_NEWLINE_STR, adc_vbat_read());
}

#ifdef ENABLE_VBAT_OFFSET_COMMAND
VNA_SHELL_FUNCTION(cmd_vbat_offset)
{
  if (argc != 1) {
    shell_printf("%d" VNA_SHELL_NEWLINE_STR, config._vbat_offset);
    return;
  }
  config._vbat_offset = (int16_t)my_atoi(argv[0]);
}
#endif

#ifdef ENABLE_SI5351_TIMINGS
VNA_SHELL_FUNCTION(cmd_si5351time)
{
  (void)argc;
  int idx = my_atoui(argv[0]);
  uint16_t value = my_atoui(argv[1]);
  si5351_set_timing(idx, value);
}
#endif

#ifdef ENABLE_SI5351_REG_WRITE
VNA_SHELL_FUNCTION(cmd_si5351reg)
{
#if 0
  (void) argc;
  uint32_t reg = my_atoui(argv[0]);
  uint8_t buf[1] = {0xAA};
  if (si5351_bulk_read(reg, buf, 1))
    shell_printf("si reg[%d] = 0x%02x" VNA_SHELL_NEWLINE_STR, reg, buf[0]);
#else
  if (argc != 2) {
    shell_printf("usage: si reg data" VNA_SHELL_NEWLINE_STR);
    return;
  }
  uint8_t reg = my_atoui(argv[0]);
  uint8_t dat = my_atoui(argv[1]);
  uint8_t buf[] = { reg, dat };
  si5351_bulk_write(buf, 2);
#endif
}
#endif

#ifdef I2C_SPEED_TEST
// i2cspeed {chip} {TIMINGR} {rounds}
VNA_SHELL_FUNCTION(cmd_i2cspeed)
{
  if (argc != 3) return;
  i2c_speed_t o;
  i2c_speed_test((uint8_t)my_atoui(argv[0]), my_atoui(argv[1]), (int)my_atoui(argv[2]), &o);
  shell_printf("holds %u write %u read %u noanswer %u stuck %u ticks %u" VNA_SHELL_NEWLINE_STR, (unsigned)o.holds, (unsigned)o.write_bad,
               (unsigned)o.read_bad, (unsigned)o.no_answer, (unsigned)o.stuck, (unsigned)o.ticks);
}
#endif

#ifdef ENABLE_INFO_COMMAND
VNA_SHELL_FUNCTION(cmd_info)
{
  (void)argc;
  (void)argv;
  int i = 0;
  while (info_about[i])
    shell_printf("%s" VNA_SHELL_NEWLINE_STR, info_about[i++]);
  char s[32];
  chip_ram_text(s, sizeof s);
  shell_printf("Chip: %u KB flash, RAM %s" VNA_SHELL_NEWLINE_STR, (unsigned)chip_flash_kb(), s);
  shell_printf("I2C: %s speed, stuck %u, refused %u, failed %u" VNA_SHELL_NEWLINE_STR, i2c_errors.slow ? "slow" : "full",
               (unsigned)i2c_errors.stuck, (unsigned)i2c_errors.refused, (unsigned)i2c_errors.failed);
}
#endif

#ifdef ENABLE_COLOR_COMMAND
VNA_SHELL_FUNCTION(cmd_color)
{
  uint32_t color;
  uint16_t i;
  if (argc != 2) {
    shell_printf("usage: color {id} {rgb24}" VNA_SHELL_NEWLINE_STR);
    for (i=0; i < MAX_PALETTE; i++) {
      color = GET_PALETTE_COLOR(i);
      color = HEXRGB(color);
      shell_printf(" %2d: 0x%06x" VNA_SHELL_NEWLINE_STR, i, color);
    }
    return;
  }
  i = my_atoui(argv[0]);
  if (i >= MAX_PALETTE)
    return;
  color = RGBHEX(my_atoui(argv[1]));
  config._lcd_palette[i] = color;
  // Redraw all
  request_to_redraw(REDRAW_ALL);
}
#endif

// GrimoireVNA: read the clock chip's registers, to compare the Si5351, MS5351 and SWC5351 on real
// units (can one be told from another by its registers?). Reads only: nothing is written, and on
// the Si5351 a read changes nothing (its sticky bits clear on a write, AN619). Runs between sweeps.
//   clkreg                 registers 0..255
//   clkreg first [count]   count registers (default 16) from first
VNA_SHELL_FUNCTION(cmd_clkreg)
{
  uint32_t first = argc >= 1 ? my_atoui(argv[0]) : 0, count = argc >= 2 ? my_atoui(argv[1]) : argc ? 16 : 256;
  if (first > 255) return;
  if (first + count > 256) count = 256 - first;
  for (uint32_t at = first; at < first + count; at += 16) {
    uint8_t reg = (uint8_t)at, buf[16];
    uint32_t n = first + count - at < 16 ? first + count - at : 16;
    if (!i2c_receive(SI5351_I2C_ADDR, &reg, 1, buf, n)) { shell_printf("0x%02x: no answer" VNA_SHELL_NEWLINE_STR, at); return; }
    shell_printf("0x%02x:", at);
    for (uint32_t i = 0; i < n; i++) shell_printf(" %02x", buf[i]);
    shell_printf(VNA_SHELL_NEWLINE_STR);
  }
}

#ifdef ENABLE_I2C_COMMAND
VNA_SHELL_FUNCTION(cmd_i2c){
  if (argc != 3) {
    shell_printf("usage: i2c page reg data" VNA_SHELL_NEWLINE_STR);
    return;
  }
  uint8_t page = my_atoui(argv[0]);
  uint8_t reg  = my_atoui(argv[1]);
  uint8_t data = my_atoui(argv[2]);
  tlv320aic3204_write_reg(page, reg, data);
}
#endif

#ifdef ENABLE_BAND_COMMAND
VNA_SHELL_FUNCTION(cmd_band){
  static const char cmd_sweep_list[] = "mode|freq|div|mul|omul|pow|opow|l|r|lr|adj";
  if (argc != 3){
    shell_printf("cmd error" VNA_SHELL_NEWLINE_STR);
    return;
  }
  int idx = my_atoui(argv[0]);
  int pidx = get_str_index(argv[1], cmd_sweep_list);
  si5351_update_band_config(idx, pidx, my_atoui(argv[2]));
}
#endif

#ifdef ENABLE_LCD_COMMAND
VNA_SHELL_FUNCTION(cmd_lcd){
  uint8_t d[VNA_SHELL_MAX_ARGUMENTS];
  if (argc == 0) return;
  for (int i=0;i<argc;i++)
    d[i] =  my_atoui(argv[i]);
  uint32_t ret = lcd_send_register(d[0], argc-1, &d[1]);
  shell_printf("ret = 0x%08X" VNA_SHELL_NEWLINE_STR, ret);
  chThdSleepMilliseconds(5);
}
#endif

#ifdef ENABLE_THREADS_COMMAND
#if CH_CFG_USE_REGISTRY == FALSE
#error "Threads Requite enabled CH_CFG_USE_REGISTRY in chconf.h"
#endif
VNA_SHELL_FUNCTION(cmd_threads) 
{
  static const char *states[] = {CH_STATE_NAMES};
  thread_t *tp;
  (void)argc;
  (void)argv;
  shell_printf("stklimit|   stack|stk free|    addr|refs|prio|    state|        name" VNA_SHELL_NEWLINE_STR);
  tp = chRegFirstThread();
  do {
    uint32_t max_stack_use = 0U;
#if (CH_DBG_ENABLE_STACK_CHECK == TRUE) || (CH_CFG_USE_DYNAMIC == TRUE)
    uint32_t stklimit = (uint32_t)tp->wabase;
#if CH_DBG_FILL_THREADS == TRUE
    uint8_t *p = (uint8_t *)tp->wabase; while(p[max_stack_use]==CH_DBG_STACK_FILL_VALUE) max_stack_use++;
#endif
#else
    uint32_t stklimit = 0U;
#endif
    shell_printf("%08x|%08x|%08x|%08x|%4u|%4u|%9s|%12s" VNA_SHELL_NEWLINE_STR,
             stklimit, (uint32_t)tp->ctx.sp, max_stack_use, (uint32_t)tp,
             (uint32_t)tp->refs - 1, (uint32_t)tp->prio, states[tp->state],
             tp->name == NULL ? "" : tp->name);
    tp = chRegNextThread(tp);
  } while (tp != NULL);
}
#endif

#ifdef __USE_SERIAL_CONSOLE__
#ifdef ENABLE_USART_COMMAND
VNA_SHELL_FUNCTION(cmd_usart_cfg)
{
  if (argc != 1) {
//    shell_printf("usage: %s" VNA_SHELL_NEWLINE_STR "current: %u" VNA_SHELL_NEWLINE_STR, "usart_cfg {baudrate}", config._serial_speed);
    shell_printf("Serial: %u baud" VNA_SHELL_NEWLINE_STR, config._serial_speed);
    return;
  }
  uint32_t speed = my_atoui(argv[0]);
  if (speed < 300) speed = 300;
  shell_update_speed(speed);
}

VNA_SHELL_FUNCTION(cmd_usart)
{
  uint32_t time = MS2ST(200); // 200ms wait answer by default
  if (argc == 0 || argc > 2 || VNA_MODE(VNA_MODE_CONNECTION)) return; // Not work in serial mode
  if (argc == 2) time = MS2ST(my_atoui(argv[1]));
  sdWriteTimeout(&SD1, (uint8_t *)argv[0], strlen(argv[0]), time);
  sdWriteTimeout(&SD1, (uint8_t *)VNA_SHELL_NEWLINE_STR, sizeof(VNA_SHELL_NEWLINE_STR)-1, time);
  uint32_t size;
  uint8_t buffer[64];
  while ((size = sdReadTimeout(&SD1, buffer, sizeof(buffer), time)))
    streamWrite(&SDU1, buffer, size);
}
#endif
#endif

#ifdef __REMOTE_DESKTOP__
void send_region(remote_region_t *rd, uint8_t * buf, uint16_t size)
{
  if (SDU1.config->usbp->state == USB_ACTIVE) {
    shell_write(rd, sizeof(remote_region_t));
    shell_write(buf, size);
    shell_write(VNA_SHELL_PROMPT_STR VNA_SHELL_NEWLINE_STR, 6);
  }
  else
    sweep_mode&=~SWEEP_REMOTE;
}

VNA_SHELL_FUNCTION(cmd_refresh)
{
  static const char cmd_enable_list[] = "on|off";
  if (argc != 1) return;
  int enable = get_str_index(argv[0], cmd_enable_list);
       if (enable == 0) sweep_mode|= SWEEP_REMOTE;
  else if (enable == 1) sweep_mode&=~SWEEP_REMOTE;
  // redraw all on screen
  request_to_redraw(REDRAW_FREQUENCY | REDRAW_CAL_STATUS | REDRAW_AREA | REDRAW_BATTERY);
}

VNA_SHELL_FUNCTION(cmd_touch)
{
  if (argc != 2) return;
  remote_touch_set(REMOTE_PRESS, my_atoi(argv[0]), my_atoi(argv[1]));
}

VNA_SHELL_FUNCTION(cmd_release)
{
  int16_t x = -1, y = -1;
  if (argc == 2) {
    x = my_atoi(argv[0]);
    y = my_atoi(argv[1]);
  }
  remote_touch_set(REMOTE_RELEASE, x, y);
}
#endif

#ifdef ENABLE_SD_CARD_COMMAND
#ifndef __USE_SD_CARD__
#error "Need enable SD card support __USE_SD_CARD__ in nanovna.h, for use ENABLE_SD_CARD_COMMAND"
#endif

static FRESULT cmd_sd_card_mount(void){
  const FRESULT res = f_mount(fs_volume, "", 1);
  if (res != FR_OK)
    shell_printf("err: no card" VNA_SHELL_NEWLINE_STR);
  return res;
}

VNA_SHELL_FUNCTION(cmd_sd_list)
{
  DIR dj;
  FILINFO fno;
  if (cmd_sd_card_mount() != FR_OK)
    return;
  switch (argc) {
    case 0: dj.pat =   "*.*";break;
    case 1: dj.pat = argv[0];break;
    default: shell_printf("usage: sd_list {pattern}" VNA_SHELL_NEWLINE_STR); return;
  }
  if (f_opendir(&dj, "") == FR_OK) {
    while (f_findnext(&dj, &fno) == FR_OK && fno.fname[0])
      shell_printf("%s %u" VNA_SHELL_NEWLINE_STR, fno.fname, fno.fsize);
  }
  f_closedir(&dj);
}

VNA_SHELL_FUNCTION(cmd_sd_read)
{
  char *buf = (char *)spi_buffer;
  if (argc != 1)
  {
     shell_printf("usage: sd_read {filename}" VNA_SHELL_NEWLINE_STR);
     return;
  }
  const char *filename = argv[0];
  if (cmd_sd_card_mount() != FR_OK)
    return;

  if (f_open(fs_file, filename, FA_OPEN_EXISTING | FA_READ) != FR_OK){
    shell_printf("err: no file" VNA_SHELL_NEWLINE_STR);
    return;
  }
  // shell_printf("sd_read: %s" VNA_SHELL_NEWLINE_STR, filename);
  // number of bytes to follow (file size)
  uint32_t filesize = f_size(fs_file);
  shell_write(&filesize, 4);
  UINT size = 0;
  // file data (send all data from file)
  while (f_read(fs_file, buf, 512, &size) == FR_OK && size > 0)
    shell_write(buf, size);

  f_close(fs_file);
  return;
}

// GrimoireVNA: what PORT 2 hears, to a PC (owner, 2027-01-02): "gv_iq HZ RATE [GAIN]" answers "iq RATE" and then sends
// pairs of 16 bits until a 'q' comes, and "lost MS" (measure/receiver.h); 192000: the mixer's own samples, real, HZ at 0. tools/sdr/bridge.py makes an SDR of it
static int iq_get(void) { return (int)ibqGetTimeout(&SDU1.ibqueue, TIME_IMMEDIATE); }   // (the driver's own table has no entry for it)
static void iq_put(const void *p, uint32_t n) { shell_write(p, n); }
VNA_SHELL_FUNCTION(cmd_gv_iq)
{
  const uint32_t f = argc > 0 ? my_atoui(argv[0]) : 0, rate = argc > 1 ? my_atoui(argv[1]) : 0;
  if (shell_stream != (BaseSequentialStream *)&SDU1 || f < 20000 || f > 869900000 || (rate != 192000 && (rate > 96000 || rate < 6000 || 96000 % rate)) || receiver_on()) {
    shell_printf("usage: gv_iq {20000-869900000} {192000|96000|48000|24000|12000|6000} [gain 0-95], over USB, no module listening" VNA_SHELL_NEWLINE_STR);
    return;
  }
  shell_printf("iq %d" VNA_SHELL_NEWLINE_STR, rate);
  const uint32_t lost = receiver_to_pc(f, rate, argc > 2 ? (int)my_atoui(argv[2]) % 96 : 24, iq_get, iq_put);
  shell_printf(VNA_SHELL_NEWLINE_STR "lost %d" VNA_SHELL_NEWLINE_STR, lost);
}

// GrimoireVNA: put a file on the card over USB (tools/unit.py put), until USB drive mode (T098).
// "sd_write PATH SIZE CRC32HEX": answers "ready", reads SIZE raw bytes (giving up after 2 s with
// none), writes them to GRIMOIRE/UPLOAD.TMP, and only when the CRC-32 (zlib) matches puts the file
// in place of PATH (folders made as needed); else the old file stays and the answer says why.
#define SD_WRITE_TMP  "GRIMOIRE/UPLOAD.TMP"
#define SD_WRITE_MAX  (1024u * 1024u)
static void sd_write_dirs(const char *path) {
  char d[64];
  for (int i = 0; path[i] && i < (int)sizeof d - 1; i++) {
    if (path[i] == '/') { d[i] = 0; f_mkdir(d); }   // FR_EXIST when there already
    d[i] = path[i];
  }
}
VNA_SHELL_FUNCTION(cmd_sd_write)
{
  if (argc != 3) {
    shell_printf("usage: sd_write {path} {size} {crc32 hex}" VNA_SHELL_NEWLINE_STR);
    return;
  }
  const char *path = argv[0];
  uint32_t size = my_atoui(argv[1]), want = (uint32_t)my_atoui(argv[2]);   // my_atoui reads 0x.. too
  if (strlen(path) >= 60 || size > SD_WRITE_MAX) { shell_printf("err: bad path or size" VNA_SHELL_NEWLINE_STR); return; }
  if (shell_stream != (BaseSequentialStream *)&SDU1) { shell_printf("err: USB only" VNA_SHELL_NEWLINE_STR); return; }
  if (cmd_sd_card_mount() != FR_OK) return;
  f_mkdir("GRIMOIRE");
  if (f_open(fs_file, SD_WRITE_TMP, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) {
    shell_printf("err: cannot write" VNA_SHELL_NEWLINE_STR);
    return;
  }
  shell_printf("ready" VNA_SHELL_NEWLINE_STR);
  uint8_t *buf = (uint8_t *)spi_buffer;
  uint32_t got = 0, crc = 0;
  bool ok = true;
  while (got < size) {
    uint32_t n = size - got < 512 ? size - got : 512;
    // the USB queue's own timed read: the driver's readt is compiled out (DISABLE_TIME_FUNCTIONS)
    size_t r = ibqReadTimeout(&SDU1.ibqueue, buf, n, MS2ST(2000));
    if (r == 0) { ok = false; break; }
    UINT put = 0;
    if (f_write(fs_file, buf, r, &put) != FR_OK || put != r) { ok = false; break; }
    crc = crc32_update(crc, buf, r);
    got += r;
  }
  f_close(fs_file);
  if (!ok || crc != want) {
    f_unlink(SD_WRITE_TMP);
    shell_printf("err: %s" VNA_SHELL_NEWLINE_STR, !ok ? "transfer stopped" : "crc");
    return;
  }
  sd_write_dirs(path);
  f_unlink(path);
  if (f_rename(SD_WRITE_TMP, path) != FR_OK) { f_unlink(SD_WRITE_TMP); shell_printf("err: rename" VNA_SHELL_NEWLINE_STR); return; }
  shell_printf("OK %u" VNA_SHELL_NEWLINE_STR, (unsigned)got);
}

VNA_SHELL_FUNCTION(cmd_sd_delete)
{
  FRESULT res;
  if (argc != 1) {
     shell_printf("usage: sd_delete {filename}" VNA_SHELL_NEWLINE_STR);
     return;
  }
  if (cmd_sd_card_mount() != FR_OK)
    return;
  const char *filename = argv[0];
  res = f_unlink(filename);
  shell_printf("delete: %s %s" VNA_SHELL_NEWLINE_STR, filename, res == FR_OK ? "OK" : "err");
  return;
}
#endif

#ifdef __SD_CARD_LOAD__
VNA_SHELL_FUNCTION(cmd_msg)
{
  if (argc == 0) {
    shell_printf("usage: msg delay [text] [header]" VNA_SHELL_NEWLINE_STR);
    return;
  }
  uint32_t delay = my_atoui(argv[0]);
  char *header = 0, *text = 0;
  if (argc > 1) text = argv[1];
  if (argc > 2) header = argv[2];
  ui_message_box(header, text, delay);
}
#endif

//=============================================================================
VNA_SHELL_FUNCTION(cmd_help);

#pragma pack(push, 2)
typedef struct {
  const char           *sc_name;
  vna_shellcmd_t    sc_function;
  uint16_t flags;
} VNAShellCommand;
#pragma pack(pop)

// Some commands can executed only in sweep thread, not in main cycle
#define CMD_WAIT_MUTEX  1
// Command execution need in sweep thread, and need break sweep for run
#define CMD_BREAK_SWEEP 2
// Command can run in shell thread (if sweep thread process UI, not sweep)
// Never with a command that gives the generator or the codec orders: a tool on the screen sweeps from there
// too, and two threads on the I2C bus cut into each other's orders (tools/memview/check.py looks for it)
#define CMD_RUN_IN_UI   4
// Command can run in load script
#define CMD_RUN_IN_LOAD 8
// Command reads or sets what is measured: the sweep goes on for a while, on any screen
#define CMD_SWEEPS      32
// Command uses the screen's bus (the LCD, or the SD card on the same bus). DipStick draws its
// screens while the sweep thread is in ui_process(), so these must not run beside it (issue #80).
#define CMD_USE_BUS     16

#ifdef GRIMOIRE_DEBUG
VNA_SHELL_FUNCTION(cmd_dtlog);
VNA_SHELL_FUNCTION(cmd_dtstack);
#endif
static const VNAShellCommand commands[] =
{
#ifdef GRIMOIRE_DEBUG
    {"dtlog"       , cmd_dtlog       , 0},
    {"dtstack"     , cmd_dtstack     , 0},
#endif
    {"scan"        , cmd_scan        , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_SWEEPS},
#ifdef ENABLE_SCANBIN_COMMAND
    {"scan_bin"    , cmd_scan_bin    , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_SWEEPS},
#endif
    {"data"        , cmd_data        , CMD_SWEEPS},
    {"frequencies" , cmd_frequencies , 0},
    {"freq"        , cmd_freq        , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_LOAD|CMD_SWEEPS},
    {"sweep"       , cmd_sweep       , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD|CMD_SWEEPS},
    {"power"       , cmd_power       , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_LOAD|CMD_SWEEPS},
#ifdef USE_VARIABLE_OFFSET
    {"offset"      , cmd_offset      , CMD_WAIT_MUTEX|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD|CMD_SWEEPS},
#endif
    {"bandwidth"   , cmd_bandwidth   , CMD_RUN_IN_LOAD},
#ifdef __USE_RTC__
    {"time"        , cmd_time        , CMD_RUN_IN_UI},
#endif
#ifdef ENABLE_SD_CARD_COMMAND
    {"sd_list"     , cmd_sd_list     , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_USE_BUS},
    {"sd_read"     , cmd_sd_read     , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_USE_BUS},
    {"sd_delete"   , cmd_sd_delete   , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_USE_BUS},
    {"gv_iq"       , cmd_gv_iq       , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_USE_BUS},   // (on the sweep's thread only: it tunes the clock chip)
    {"sd_write"    , cmd_sd_write    , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_USE_BUS},   // GrimoireVNA: tools/unit.py put
#endif
#ifdef __VNA_ENABLE_DAC__
    {"dac"         , cmd_dac         , CMD_RUN_IN_LOAD},
#endif
    {"saveconfig"  , cmd_saveconfig  , CMD_RUN_IN_LOAD},
    {"clearconfig" , cmd_clearconfig , CMD_RUN_IN_LOAD},
#ifdef ENABLED_DUMP_COMMAND
    {"dump"        , cmd_dump        , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_SWEEPS},
#endif
#ifdef ENABLE_PORT_COMMAND
    {"port"        , cmd_port        , CMD_RUN_IN_LOAD},
#endif
#ifdef ENABLE_STAT_COMMAND
    {"stat"        , cmd_stat        , CMD_WAIT_MUTEX},
#endif
#ifdef ENABLE_GAIN_COMMAND
    {"gain"        , cmd_gain        , CMD_WAIT_MUTEX},
#endif
#ifdef ENABLE_TEST_COMMAND
    {"test"        , cmd_test        , 0},
#endif
    {"touchcal"    , cmd_touchcal    , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP},
    {"touchtest"   , cmd_touchtest   , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP},
    {"pause"       , cmd_pause       , CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD},
    {"resume"      , cmd_resume      , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD|CMD_SWEEPS},
#ifdef __SD_CARD_LOAD__
    {"msg"         , cmd_msg         , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_LOAD},
#endif
    {"cal"         , cmd_cal         , CMD_WAIT_MUTEX|CMD_SWEEPS},
    {"save"        , cmd_save        , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_USE_BUS|CMD_RUN_IN_LOAD},   // GrimoireVNA: writes the SD card (T043)
    {"recall"      , cmd_recall      , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD|CMD_SWEEPS},
    {"trace"       , cmd_trace       , CMD_RUN_IN_LOAD},
    {"marker"      , cmd_marker      , CMD_RUN_IN_LOAD},
    {"edelay"      , cmd_edelay      , CMD_RUN_IN_LOAD},
    {"s21offset"   , cmd_s21offset   , CMD_RUN_IN_LOAD},
    {"capture"     , cmd_capture     , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_USE_BUS},
#ifdef __VNA_MEASURE_MODULE__
    {"measure"     , cmd_measure     , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD|CMD_SWEEPS},
#endif
#ifdef __REMOTE_DESKTOP__
    {"refresh"     , cmd_refresh     , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI},
    {"touch"       , cmd_touch       , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI},
    {"release"     , cmd_release     , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI},
#endif
    {"vbat"        , cmd_vbat        , CMD_RUN_IN_LOAD},
    {"tcxo"        , cmd_tcxo        , CMD_RUN_IN_LOAD},
    {"reset"       , cmd_reset       , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_LOAD},
#ifdef __USE_SMOOTH__
    {"smooth"      , cmd_smooth      , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD},
#endif
#ifdef ENABLE_CONFIG_COMMAND
    {"config"      , cmd_config      , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD},
#endif
#ifdef __USE_SERIAL_CONSOLE__
#ifdef ENABLE_USART_COMMAND
    {"usart_cfg"   , cmd_usart_cfg   , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD},
    {"usart"       , cmd_usart       , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP|CMD_RUN_IN_UI|CMD_RUN_IN_LOAD},
#endif
#endif
#ifdef ENABLE_VBAT_OFFSET_COMMAND
    {"vbat_offset" , cmd_vbat_offset , CMD_RUN_IN_LOAD},
#endif
#ifdef ENABLE_TRANSFORM_COMMAND
    {"transform"   , cmd_transform   , CMD_RUN_IN_LOAD},
#endif
    {"threshold"   , cmd_threshold   , CMD_RUN_IN_LOAD},
    {"help"        , cmd_help        , 0},
#ifdef ENABLE_INFO_COMMAND
    {"info"        , cmd_info        , 0},
#endif
    {"version"     , cmd_version     , 0},
    {"clkreg"      , cmd_clkreg      , CMD_WAIT_MUTEX},
#ifdef ENABLE_COLOR_COMMAND
    {"color"       , cmd_color       , CMD_RUN_IN_LOAD},
#endif
#ifdef ENABLE_I2C_COMMAND
    {"i2c"         , cmd_i2c         , CMD_WAIT_MUTEX},
#endif
#ifdef ENABLE_SI5351_REG_WRITE
    {"si"          , cmd_si5351reg   , CMD_WAIT_MUTEX},
#endif
#ifdef ENABLE_LCD_COMMAND
    {"lcd"         , cmd_lcd         , CMD_WAIT_MUTEX},
#endif
#ifdef ENABLE_THREADS_COMMAND
    {"threads"     , cmd_threads     , 0},
#endif
#ifdef ENABLE_SI5351_TIMINGS
    {"t"           , cmd_si5351time  , CMD_WAIT_MUTEX},
#endif
#ifdef ENABLE_BAND_COMMAND
    {"b"           , cmd_band        , CMD_WAIT_MUTEX},
#endif
#ifdef I2C_SPEED_TEST
    {"i2cspeed"    , cmd_i2cspeed    , CMD_WAIT_MUTEX|CMD_BREAK_SWEEP},
#endif
    {NULL          , NULL            , 0}
};

VNA_SHELL_FUNCTION(cmd_help)
{
  (void)argc;
  (void)argv;
  const VNAShellCommand *scp = commands;
  shell_printf("Commands:");
  while (scp->sc_name != NULL) {
    shell_printf(" %s", scp->sc_name);
    scp++;
  }
  shell_printf(VNA_SHELL_NEWLINE_STR);
  return;
}

/*
 * VNA shell functions
 */

// Check Serial connection requirements
#ifdef __USE_SERIAL_CONSOLE__
#if HAL_USE_SERIAL == FALSE
#error "For serial console need HAL_USE_SERIAL as TRUE in halconf.h"
#endif

// Before start process command from shell, need select input stream
#define PREPARE_STREAM shell_stream = VNA_MODE(VNA_MODE_CONNECTION) ? (BaseSequentialStream *)&SD1 : (BaseSequentialStream *)&SDU1;

// Update Serial connection speed and settings
void shell_update_speed(uint32_t speed){
  config._serial_speed = speed;
  // Update Serial speed settings
  sdSetBaudrate(&SD1, speed);
}

// Check USB connection status
static bool usb_IsActive(void){
  return usbGetDriverStateI(&USBD1) == USB_ACTIVE;
}

// Reset shell I/O queue
void shell_reset_console(void){
  // Reset I/O queue over USB (for USB need also connect/disconnect)
  if (usb_IsActive()){
    if (VNA_MODE(VNA_MODE_CONNECTION))
      sduDisconnectI(&SDU1);
    else
      sduConfigureHookI(&SDU1);
  }
  // Reset I/O queue over Serial
  qResetI(&SD1.oqueue);
  qResetI(&SD1.iqueue);
  // Prepare I/O for shell_stream
  PREPARE_STREAM;
}

// Check active connection for Shell
static bool shell_check_connect(void){
  // Serial connection always active
  if (VNA_MODE(VNA_MODE_CONNECTION))
    return true;
  // USB connection can be USB_SUSPENDED
  if (usbdrive_on) return false;                // USB is a drive just now, not the serial port
  return usb_IsActive();
}

static void shell_init_connection(void){
  osalThreadQueueObjectInit(&shell_thread);
/*
 * Initializes and start serial-over-USB CDC driver SDU1, connected to USBD1
 */
  sduObjectInit(&SDU1);
  sduStart(&SDU1, &serusbcfg);
  SerialConfig s_config = {config._serial_speed, 0, USART_CR2_STOP1_BITS, 0 };
  sdStart(&SD1, &s_config);
/*
 * Set Serial speed settings for SD1
 */
  shell_update_speed(config._serial_speed);

/*
 * Activates the USB driver and then the USB bus pull-up on D+.
 * Note, a delay is inserted in order to not have to disconnect the cable
 * after a reset.
 */
  usbDisconnectBus(&USBD1);
  chThdSleepMilliseconds(100);
  usbStart(&USBD1, &usbcfg);
  usbConnectBus(&USBD1);

  shell_reset_console();
}

#else
// Only USB console, shell_stream always on USB
#define PREPARE_STREAM shell_stream = (BaseSequentialStream *)&SDU1;

// Check connection as Active, if no suspend input
static bool shell_check_connect(void){
  if (usbdrive_on) return false;                // USB is a drive just now, not the serial port
  return SDU1.config->usbp->state == USB_ACTIVE;
}

// Init shell I/O connection over USB
static void shell_init_connection(void){
  // The queue a PC command waits on while the sweep thread runs it. Without this a USB-only
  // build (the H4) froze on the first sweep, scan or cal command from a PC program (issue #29).
  osalThreadQueueObjectInit(&shell_thread);
/*
 * Initializes and start serial-over-USB CDC driver SDU1, connected to USBD1
 */
  sduObjectInit(&SDU1);
  sduStart(&SDU1, &serusbcfg);

/*
 * Activates the USB driver and then the USB bus pull-up on D+.
 * Note, a delay is inserted in order to not have to disconnect the cable
 * after a reset.
 */
  usbDisconnectBus(&USBD1);
  chThdSleepMilliseconds(100);
  usbStart(&USBD1, &usbcfg);
  usbConnectBus(&USBD1);

/*
 *  Set I/O stream SDU1 for shell
 */
  PREPARE_STREAM;
}
#endif

static const VNAShellCommand *VNAShell_parceLine(char *line){
  // Parse and execute line
  shell_nargs = parse_line(line, shell_args, ARRAY_COUNT(shell_args));
  if (shell_nargs > ARRAY_COUNT(shell_args)) {
    shell_printf("too many arguments, max " define_to_STR(VNA_SHELL_MAX_ARGUMENTS) "" VNA_SHELL_NEWLINE_STR);
    return NULL;
  }
  if (shell_nargs > 0) {
    const VNAShellCommand *scp;
    for (scp = commands; scp->sc_name != NULL; scp++)
      if (get_str_index(scp->sc_name, shell_args[0]) == 0)
        return scp;
  }
  return NULL;
}

//
// Read command line from shell_stream
//
static const char backspace[] = {0x08, 0x20, 0x08, 0x00};
static int VNAShell_readLine(char *line, int max_size)
{
  // send backspace, space for erase, backspace again
  uint8_t c;
  uint16_t j = 0;
  // Return 0 only if stream not active
  while (shell_read(&c, 1)) {
    // Backspace or Delete
    if (c == 0x08 || c == 0x7f) {
      if (j > 0) {shell_write(backspace, sizeof(backspace)); j--;}
      continue;
    }
    // New line (Enter)
    if (c == '\r') {
      shell_printf(VNA_SHELL_NEWLINE_STR);
      line[j] = 0;
      return 1;
    }
    // Others (skip) or too long - skip
    if (c < ' ' || j >= max_size - 1) continue;
    shell_write(&c, 1); // Echo
    line[j++] = (char)c;
  }
  return 0;
}

//
// Parse and run command line
//
static void VNAShell_executeLine(char *line)
{
  DEBUG_LOG(0, line); // debug console log
  // Execute line
  const VNAShellCommand *scp = VNAShell_parceLine(line);
  if (scp) {
    uint16_t cmd_flag = scp->flags;
    if (cmd_flag & CMD_SWEEPS) {
      bool idle = sweep_idle;
      uint32_t n = sweeps_done;
      shell_at = chVTGetSystemTimeX(); shell_asked = true;
      // `data` after a silence: of a sweep made now, not the last one of some time ago
      for (int i = 0; idle && !(cmd_flag & CMD_WAIT_MUTEX) && sweeps_done == n && i < 300; i++) chThdSleepMilliseconds(10);
    }
    // Skip wait mutex if process UI
    // Not for a command that uses the screen's bus, with DipStick's screens. Stock sets
    // SWEEP_UI_MODE while a menu waits for input and draws nothing, so a command may run beside
    // it. DipStick draws its screens in that same call: `capture` run from the shell thread then
    // turned the panel and used the screen bus and its buffer under the drawing, and the unit
    // could hang (issue #80). Those commands wait for the sweep thread, as at any other moment.
    // Every other command still runs straight away. `touch` and `release` have to: the UI waits
    // for the touch to lift inside the sweep thread, so a queued `release` never ran (issue #93).
    if ((cmd_flag & CMD_RUN_IN_UI) && !(cmd_flag & CMD_USE_BUS) && (sweep_mode&SWEEP_UI_MODE)) cmd_flag&=~CMD_WAIT_MUTEX;
    // Break current sweep operation
    if (scp->flags & CMD_BREAK_SWEEP) operation_requested|=OP_CONSOLE;
    // Add function for run on sweep end or on break sweep
    if (cmd_flag & CMD_WAIT_MUTEX) {
      shell_function = scp->sc_function;
      // Wait execute command in sweep thread
      osalThreadEnqueueTimeoutS(&shell_thread, TIME_INFINITE);
//      do {
//        chThdSleepMilliseconds(10);
//      } while (shell_function);
    } else
      scp->sc_function(shell_nargs - 1, &shell_args[1]);
//  DEBUG_LOG(10, "ok");
  } else if (**shell_args) // unknown command (not empty), ignore <CR>
    shell_printf("%s?" VNA_SHELL_NEWLINE_STR, shell_args[0]);
}

void VNAShell_executeCMDLine(char *line) {
  // Disable shell output (not allow shell_printf write, but not block other output!!)
  shell_stream = NULL;
  const VNAShellCommand *scp = VNAShell_parceLine(line);
  if (scp && (scp->flags & CMD_RUN_IN_LOAD))
    scp->sc_function(shell_nargs - 1, &shell_args[1]);
  PREPARE_STREAM;
}

#ifdef __SD_CARD_LOAD__
#ifndef __USE_SD_CARD__
#error "Need enable SD card support __USE_SD_CARD__ in nanovna.h, for use __SD_CARD_LOAD__"
#endif
bool sd_card_load_config(void){
  // Mount card
  if (f_mount(fs_volume, "", 1) != FR_OK)
    return FALSE;

  if (f_open(fs_file, "config.ini", FA_OPEN_EXISTING | FA_READ) != FR_OK)
    return FALSE;

  // Disable shell output (not allow shell_printf write, but not block other output!!)
  shell_stream = NULL;
  char *buf = (char *)spi_buffer;
  UINT size = 0;

  uint16_t j = 0, i;
  while (f_read(fs_file, buf, 512, &size) == FR_OK && size > 0){
    i = 0;
    while (i < size) {
      uint8_t c = buf[i++];
      // New line (Enter)
      if (c == '\r') {
//        shell_line[j  ] = '\r';
//        shell_line[j+1] = '\n';
//        shell_line[j+2] = 0;
//        shell_printf(shell_line);
        shell_line[j] = 0; j = 0;
        const VNAShellCommand *scp = VNAShell_parceLine(shell_line);
        if (scp && (scp->flags&CMD_RUN_IN_LOAD))
          scp->sc_function(shell_nargs - 1, &shell_args[1]);
        continue;
      }
      // Others (skip)
      if (c < 0x20) continue;
      // Store
      if (j < VNA_SHELL_MAX_LENGTH - 1)
        shell_line[j++] = (char)c;
    }
  }
  f_close(fs_file);
  PREPARE_STREAM;
  return TRUE;
}
#endif

#ifdef VNA_SHELL_THREAD
static THD_WORKING_AREA(waThread2, /* cmd_* max stack size + alpha */442);
THD_FUNCTION(myshellThread, p)
{
  (void)p;
  chRegSetThreadName("shell");
  while (true) {
    shell_printf(VNA_SHELL_PROMPT_STR);
    if (VNAShell_readLine(shell_line, VNA_SHELL_MAX_LENGTH))
      VNAShell_executeLine(shell_line);
    else // Putting a delay in order to avoid an endless loop trying to read an unavailable stream.
      chThdSleepMilliseconds(100);
  }
}
#endif

// Main thread stack size defined in makefile USE_PROCESS_STACKSIZE = 0x200
// Profile stack usage (enable threads command by def ENABLE_THREADS_COMMAND) show:
// Stack maximum usage = 472 bytes (need test more and run all commands), free stack = 40 bytes
//
int main(void)
{
/*
 * Initialize ChibiOS systems
 */
  halInit();
  chSysInit();
  chip_check();

/*
 * Init used hardware
 */
/*
 *  Init DMA channels (used for direct send data, used for i2s and spi)
 */
  rccEnableDMA1(false);
//rccEnableDMA2(false);

/*
 * Init GPIO (pin control)
 */
#if HAL_USE_PAL == FALSE
  initPal();
#endif

/*
 * Initialize RTC library (not used ChibiOS RTC module)
 */
#ifdef __USE_RTC__
  rtc_init();
#endif

/*
 * Starting DAC1 driver, setting up the output pin as analog as suggested by the Reference Manual.
 */
#if defined(__VNA_ENABLE_DAC__) ||  defined(__LCD_BRIGHTNESS__)
  dac_init();
#endif

/*
 * restore config and calibration 0 slot from flash memory, also if need use backup data
 */
  load_settings();

/*
 * I2C bus
 */
  i2c_start();

/*
 * Start si5351
 */
  si5351_init();

/*
 * Set frequency offset
 */
#ifdef USE_VARIABLE_OFFSET
  si5351_set_frequency_offset(IF_OFFSET);
#endif
/*
 * Init Shell console connection data
 */
  shell_init_connection();

/*
 * SPI bus and LCD Initialize
 */
  lcd_init();

/*
 * tlv320aic Initialize (audio codec)
 */
  tlv320aic3204_init();
  chThdSleepMilliseconds(200); // Wait for aic codec start
/*
 * I2S Initialize
 */
  initI2S(rx_buffer, ARRAY_COUNT(rx_buffer) * sizeof(audio_sample_t) / sizeof(int16_t));

/*
 * SD Card init (if inserted) allow fix issues
 * Some card after insert work in SDIO mode and can corrupt SPI exchange (need switch it to SPI)
 */
#ifdef __USE_SD_CARD__
  disk_initialize(0);              // the card is scanned by the sweep thread (Thread1)
#endif

/*
 * I2C bus run on work speed
 */
  i2c_full_speed();

/*
 * Startup sweep thread
 */
  chThdCreateStatic(waThread1, sizeof(waThread1), NORMALPRIO-1, Thread1, NULL);

  while (1) {
    if (shell_check_connect()) {
      shell_printf(VNA_SHELL_NEWLINE_STR "NanoVNA Shell" VNA_SHELL_NEWLINE_STR);
#ifdef VNA_SHELL_THREAD
#if CH_CFG_USE_WAITEXIT == FALSE
#error "VNA_SHELL_THREAD use chThdWait, need enable CH_CFG_USE_WAITEXIT in chconf.h"
#endif
      thread_t *shelltp = chThdCreateStatic(waThread2, sizeof(waThread2),
                                            NORMALPRIO + 1,
                                            myshellThread, NULL);
      chThdWait(shelltp);
#else
      do {
        shell_printf(VNA_SHELL_PROMPT_STR);
        if (VNAShell_readLine(shell_line, VNA_SHELL_MAX_LENGTH))
          VNAShell_executeLine(shell_line);
        else
          chThdSleepMilliseconds(200);
      } while (shell_check_connect());
#endif
    }
    chThdSleepMilliseconds(1000);
  }
}

#ifdef GRIMOIRE_DEBUG
//------------------------------------------------------------------------------
// DipStick debug build: a RAM log (dtlog over USB) and a crash screen
//------------------------------------------------------------------------------
#include "memstreams.h"
void lcd_set_rotation(uint8_t r);
#define GLOG_SIZE 1536
static char glog_buf[GLOG_SIZE];
static uint16_t glog_len;

void glogf(const char *fmt, ...) {
  char line[80];
  MemoryStream ms;
  int t = plot_printf(line, 8, "%5u ", (unsigned)(chVTGetSystemTimeX() / (CH_CFG_ST_FREQUENCY / 1000)));
  msObjectInit(&ms, (uint8_t *)line + t, sizeof line - 2 - t, 0);
  va_list ap;
  va_start(ap, fmt);
  chvprintf((BaseSequentialStream *)&ms, fmt, ap);
  va_end(ap);
  int n = t + ms.eos; line[n++] = '\n';
  if (glog_len + n > GLOG_SIZE) {              // full: drop the oldest lines
    int cut = glog_len + n - GLOG_SIZE;
    while (cut < glog_len && glog_buf[cut - 1] != '\n') cut++;
    memmove(glog_buf, glog_buf + cut, glog_len - cut);
    glog_len -= cut;
  }
  memcpy(glog_buf + glog_len, line, n);
  glog_len += n;
}

VNA_SHELL_FUNCTION(cmd_dtlog)
{
  (void)argc; (void)argv;
  int a = 0;                                       // straight from the buffer: small stack
  for (int i = 0; i < glog_len; i++)
    if (glog_buf[i] == '\n') {
      streamWrite(shell_stream, (const uint8_t *)glog_buf + a, i - a);
      streamWrite(shell_stream, (const uint8_t *)VNA_SHELL_NEWLINE_STR, sizeof VNA_SHELL_NEWLINE_STR - 1);
      a = i + 1;
    }
}

// dtstack: bytes of each stack never used since power-on. Every stack starts
// filled with 0x55 (ChibiOS CH_DBG_FILL_THREADS, crt0 CRT0_INIT_STACKS) and
// grows down, so the untouched bytes are the run of 0x55 at its bottom.
static uint32_t stack_unused(const void *base, uint32_t size) {
  const uint8_t *p = base;
  uint32_t n = 0;
  while (n < size && p[n] == 0x55) n++;
  return n;
}
VNA_SHELL_FUNCTION(cmd_dtstack)
{
  (void)argc; (void)argv;
  extern uint8_t __main_stack_base__[], __main_stack_end__[], __process_stack_base__[], __process_stack_end__[];
  uint32_t ms = __main_stack_end__ - __main_stack_base__, ps = __process_stack_end__ - __process_stack_base__;
  shell_printf("sweep thread: %u of %u unused" VNA_SHELL_NEWLINE_STR,
               (unsigned)stack_unused(waThread1, sizeof waThread1), (unsigned)sizeof waThread1);
  shell_printf("main thread:  %u of %u unused" VNA_SHELL_NEWLINE_STR, (unsigned)stack_unused(__process_stack_base__, ps), (unsigned)ps);
  shell_printf("interrupts:   %u of %u unused" VNA_SHELL_NEWLINE_STR, (unsigned)stack_unused(__main_stack_base__, ms), (unsigned)ms);
}


// Drawn with interrupts off: plain text, landscape, then the newest log lines
void halt_screen(const char *reason, uint32_t pc, uint32_t lr) {
  static bool once;
  if (once) return;
  once = true;
  lcd_set_rotation(0);
  lcd_set_colors(LCD_FG_COLOR, LCD_BG_COLOR);
  lcd_set_background(LCD_BG_COLOR);
  lcd_clear_screen();
  int y = 4;
  lcd_printf(4, y, "DIPSTICK STOPPED: %s", reason ? reason : "?"); y += FONT_STR_HEIGHT;
  lcd_printf(4, y, "thread %08x  pc %08x  lr %08x", (uint32_t)chThdGetSelfX(), pc, lr); y += FONT_STR_HEIGHT;
#ifdef NANOVNA_F303   // Cortex-M4 fault status registers (the H's Cortex-M0 has none)
  lcd_printf(4, y, "cfsr %08x hfsr %08x bfar %08x", SCB->CFSR, SCB->HFSR, SCB->BFAR);
#endif
  y += FONT_STR_HEIGHT + 4;
  // newest lines that fit, oldest first
  int lines = (LCD_HEIGHT - y) / FONT_STR_HEIGHT, start = glog_len, k = 0;
  while (start > 0 && k <= lines) { start--; if (start == 0 || glog_buf[start - 1] == '\n') k++; }
  if (k > lines) { while (glog_buf[start] != '\n') start++; start++; }
  int a = start;
  for (int i = start; i < glog_len && y < LCD_HEIGHT - FONT_STR_HEIGHT; i++)
    if (glog_buf[i] == '\n') {
      char l[60]; int n = i - a < 59 ? i - a : 59;
      memcpy(l, glog_buf + a, n); l[n] = 0;
      lcd_printf(4, y, "%s", l); y += FONT_STR_HEIGHT;
      a = i + 1;
    }
}
#endif

/* The prototype shows it is a naked function - in effect this is just an
assembly function. */
void HardFault_Handler(void);

void hard_fault_handler_c(uint32_t *sp) __attribute__((naked));

void HardFault_Handler(void)
{
  uint32_t *sp;
  //__asm volatile ("mrs %0, msp \n\t": "=r" (sp) );
  __asm volatile("mrs %0, psp \n\t" : "=r"(sp));
  hard_fault_handler_c(sp);
}

void hard_fault_handler_c(uint32_t *sp) 
{
#ifdef GRIMOIRE_DEBUG
  halt_screen("HARD FAULT", sp[6], sp[5]);
  while (true) {}
#endif
#ifdef ENABLE_HARD_FAULT_HANDLER_DEBUG
  uint32_t r0  = sp[0];
  uint32_t r1  = sp[1];
  uint32_t r2  = sp[2];
  uint32_t r3  = sp[3];
  register uint32_t  r4 __asm("r4");
  register uint32_t  r5 __asm("r5");
  register uint32_t  r6 __asm("r6");
  register uint32_t  r7 __asm("r7");
  register uint32_t  r8 __asm("r8");
  register uint32_t  r9 __asm("r9");
  register uint32_t r10 __asm("r10");
  register uint32_t r11 __asm("r11");
  uint32_t r12 = sp[4];
  uint32_t lr  = sp[5];
  uint32_t pc  = sp[6];
  uint32_t psr = sp[7];
  int y = 0;
  int x = 20;
  lcd_set_colors(LCD_FG_COLOR, LCD_BG_COLOR);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "SP  0x%08x",  (uint32_t)sp);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R0  0x%08x",  r0);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R1  0x%08x",  r1);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R2  0x%08x",  r2);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R3  0x%08x",  r3);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R4  0x%08x",  r4);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R5  0x%08x",  r5);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R6  0x%08x",  r6);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R7  0x%08x",  r7);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R8  0x%08x",  r8);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R9  0x%08x",  r9);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R10 0x%08x", r10);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R11 0x%08x", r11);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "R12 0x%08x", r12);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "LR  0x%08x",  lr);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "PC  0x%08x",  pc);
  lcd_printf(x, y+=FONT_STR_HEIGHT, "PSR 0x%08x", psr);

  shell_printf("===================================" VNA_SHELL_NEWLINE_STR);
#else
  (void)sp;
#endif
  while (true) {
  }
}
// For new compilers
//void _exit(int x){(void)x;}
//void _kill(void){}
//int  _write (int file, char *data, int len) {(void)file; (void)data; return len;}
//void _getpid(void){}
