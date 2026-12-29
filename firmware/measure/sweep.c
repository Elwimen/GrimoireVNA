/* Modified for GrimoireVNA: moved from DipStick main.c (DT-2.0 test 7 + overlay-poc ae8c9b8), the sweep part split into its own file (T023); the disabled Si5351 timing, Z renormalization and frequency table branches removed. See CREDITS.md. */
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
//
// The sweep: for each point, set the Si5351 frequency, let the codec's I2S stream settle, and
// let the DSP (measure/dsp.c) accumulate config._bandwidth+1 buffers per channel in the I2S
// receive interrupt. Calibration correction per point is in measure/cal_apply.c. The results
// go to measured[][][] (main.c).
//
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#include "si5351.h"
#include "receiver.h"
#include "sweep.h"
#include "measure.h"
#include "cal_apply.h"
#include "calstore.h"
#include "input_hw.h"

// current sweep point (used for continue sweep if user break)
uint16_t p_sweep = 0;
// What each point measures (calculate_gamma; NanoVNA-D's debug `sample` command could change it)
static void (*sample_func)(float *gamma) = calculate_gamma;

#ifdef ENABLED_DUMP_COMMAND
audio_sample_t *dump_buffer;
volatile int16_t dump_len = 0;
int16_t dump_selection = 0;
static void
duplicate_buffer_to_dump(audio_sample_t *p, size_t n)
{
  p+=dump_selection;
  while (n) {
    if (dump_len == 0) return;
    dump_len--;
    *dump_buffer++ = *p;
    p+=2;
    n-=2;
  }
}
#endif

// DMA i2s callback function, called on get 'half' and 'full' buffer size data need for process data, while DMA fill next buffer
systime_t ready_time = 0;
// sweep operation variables
volatile uint16_t wait_count = 0;
// i2s buffer must be 2x size (for process one while next buffer filled by DMA)
audio_sample_t rx_buffer[AUDIO_BUFFER_LEN * 2];

HOT_CODE void i2s_lld_serve_rx_interrupt(uint32_t flags) {
//if ((flags & (STM32_DMA_ISR_TCIF|STM32_DMA_ISR_HTIF)) == 0) return;
  void (*tap)(const int16_t *) = receiver_tap;       // the receiver alone (receiver.h)
  if (tap) { tap((flags & STM32_DMA_ISR_TCIF) ? rx_buffer + AUDIO_BUFFER_LEN : rx_buffer); return; }
  uint16_t wait = wait_count;
  // As a difference: the clock runs over every 11.9 hours. Compared as they are (NanoVNA-D), a reading under
  // way at that moment was "not yet" until the next time round, and the unit stood still (2026-12-24)
  if (wait == 0 || (int32_t)(chVTGetSystemTimeX() - ready_time) < 0) return;
  uint16_t count = AUDIO_BUFFER_LEN;
  audio_sample_t *p = (flags & STM32_DMA_ISR_TCIF) ? rx_buffer + AUDIO_BUFFER_LEN : rx_buffer; // Full or Half transfer complete
  if (wait >= config._bandwidth+2)      // At this moment in buffer exist noise data, reset and wait next clean buffer
    reset_dsp_accumerator();
  else
    dsp_process(p, count);
#ifdef ENABLED_DUMP_COMMAND
  duplicate_buffer_to_dump(p, count);
#endif
  --wait_count;
}




uint16_t get_sweep_mask(void){
  uint16_t ch_mask = 0;
#if 0
  // Sweep only used channels (FIXME strange bug in 400-500M on switch channels if only 1 Trace)
  int t;
  for (t = 0; t < TRACES_MAX; t++) {
    if (!trace[t].enabled)
      continue;
    if ((trace[t].channel&1) == 0) ch_mask|= SWEEP_CH0_MEASURE;
    else/*if (trace[t].channel == 1)*/ ch_mask|= SWEEP_CH1_MEASURE;
  }
#else
  // sweep 2 channels in any case
  ch_mask|= SWEEP_CH0_MEASURE|SWEEP_CH1_MEASURE;
#endif

#ifdef __VNA_MEASURE_MODULE__
  // For measure calculations need data
  ch_mask|= plot_get_measure_channels();
#endif
  if (cal_status & CALSTAT_APPLY)        ch_mask|= SWEEP_APPLY_CALIBRATION;
  if (cal_status & CALSTAT_INTERPOLATED) ch_mask|= SWEEP_USE_INTERPOLATION;
  if (electrical_delayS11)               ch_mask|= SWEEP_APPLY_EDELAY_S11;
  if (electrical_delayS21)               ch_mask|= SWEEP_APPLY_EDELAY_S21;
  if (s21_offset)                        ch_mask|= SWEEP_APPLY_S21_OFFSET;
  return ch_mask;
}

HOT_CODE static void applyEDelay(float w, float data[2]) {
  float s, c;
  float real = data[0];
  float imag = data[1];
  vna_sincosf(w, &s, &c);
  data[0] = real * c - imag * s;
  data[1] = imag * c + real * s;
}

static void applyOffset(float data[2], float offset){
  data[0]*= offset;
  data[1]*= offset;
}


// main loop for measurement
HOT_CODE bool sweep(bool break_on_operation, uint16_t mask)
{
  if (p_sweep>=sweep_points || break_on_operation == false) RESET_SWEEP;
  if (break_on_operation && mask == 0)
    return false;
  static uint16_t failed_before;           // orders to the generator or the codec that did not get there (drivers/i2c.h)
  if (p_sweep == 0) failed_before = i2c_errors.failed;
  float data[4];
  float c_data[CAL_TYPE_COUNT][2];
  // Blink LED while scanning
  palClearPad(GPIOC, GPIOC_LED);
  int delay = 0;
  float offset = vna_expf(s21_offset * (logf(10.0f) / 20.0f));
//  START_PROFILE;
  // Wait some time for stable power
  int st_delay = DELAY_SWEEP_START;
  int interpolation_idx;

  for (; p_sweep < sweep_points; p_sweep++) {
    freq_t frequency = getFrequency(p_sweep);
    // Need made measure - set frequency
    if (mask & (SWEEP_CH0_MEASURE|SWEEP_CH1_MEASURE)) {
      delay = set_frequency(frequency);
      interpolation_idx = mask & SWEEP_USE_INTERPOLATION ? -1 : p_sweep;
    }
    // CH0:REFLECTION, reset and begin measure
    if (mask & SWEEP_CH0_MEASURE) {
      tlv320aic3204_select(0);
      const int settle = delay+st_delay;
      DSP_START(settle);
      delay = DELAY_CHANNEL_CHANGE;
      // Get calibration data
      if (mask & SWEEP_APPLY_CALIBRATION)
        cal_interpolate(interpolation_idx, frequency, c_data);
      //================================================
      // Place some code thats need execute while delay
      //================================================
      if (!i2c_finish()) DSP_START(settle);   // an order had to be sent again: settle from now
      DSP_WAIT;
      (*sample_func)(&data[0]);             // calculate reflection coefficient
      if (mask & SWEEP_APPLY_CALIBRATION)   // Apply calibration
        apply_CH0_error_term(data, c_data);
    }
    // CH1:TRANSMISSION, reset and begin measure
    if (mask & SWEEP_CH1_MEASURE) {
      tlv320aic3204_select(1);
      DSP_START(delay+st_delay);
      // Get calibration data, only if not do this in 0 channel wait
      if ((mask & SWEEP_APPLY_CALIBRATION) && !(mask & SWEEP_CH0_MEASURE))
        cal_interpolate(interpolation_idx, frequency, c_data);
      //================================================
      // Place some code thats need execute while delay
      //================================================
      if (!i2c_finish()) DSP_START(delay+st_delay);
      DSP_WAIT;
      (*sample_func)(&data[2]);              // Measure transmission coefficient
      if (mask & SWEEP_APPLY_CALIBRATION)    // Apply calibration
        apply_CH1_error_term(data, c_data);
    }
    if (p_sweep < SWEEP_POINTS_MAX){
      if (mask & SWEEP_CH0_MEASURE) {
        if (mask & SWEEP_APPLY_EDELAY_S11) applyEDelay(electrical_delayS11 * frequency, &data[0]); // Apply e-delay
        measured[0][p_sweep][0] = data[0];
        measured[0][p_sweep][1] = data[1];
      }
      if (mask & SWEEP_CH1_MEASURE) {
        if (mask & SWEEP_APPLY_EDELAY_S21) applyEDelay(electrical_delayS21 * frequency, &data[2]); // Apply e-delay
        if (mask & SWEEP_APPLY_S21_OFFSET) applyOffset(&data[2], offset);
        measured[1][p_sweep][0] = data[2];
        measured[1][p_sweep][1] = data[3];
      }
    }
    if (break_on_operation && (operation_requested || ui_hold_due())) break;
    st_delay = 0;
    // A slow sweep shows how far it is, every few points only: the LCD's SPI is heard in the measurement
    if (config._bandwidth >= BANDWIDTH_100 && p_sweep % 4 == 0) measure_progress(p_sweep, sweep_points);
  }

//  STOP_PROFILE;
  // blink LED while scanning
  palSetPad(GPIOC, GPIOC_LED);
  // A point was measured on the wrong frequency or port: the main loop shows nothing of it and sweeps again
  if (break_on_operation && i2c_errors.failed != failed_before) return false;
  return p_sweep == sweep_points;
}

int set_frequency(freq_t freq)
{
  return si5351_set_frequency(freq, current_props._power);
}

void set_bandwidth(uint16_t bw_count){
  config._bandwidth = bw_count&0x1FF;
  request_to_redraw(REDRAW_BACKUP | REDRAW_FREQUENCY);
}

uint32_t get_bandwidth_frequency(uint16_t bw_freq){
  return (AUDIO_ADC_FREQ/AUDIO_SAMPLES_COUNT)/(bw_freq+1);
}

void set_sweep_points(uint16_t points) {
  if (points > SWEEP_POINTS_MAX) points = SWEEP_POINTS_MAX;
  if (points < SWEEP_POINTS_MIN) points = SWEEP_POINTS_MIN;
  if (points == sweep_points)
    return;
  sweep_points = points;
  update_frequencies();
}

/*
 * Frequency list functions
 */
static freq_t   _f_start;
static freq_t   _f_delta;
static freq_t   _f_error;
static uint16_t _f_points;

void
set_frequencies(freq_t start, freq_t stop, uint16_t points)
{
  freq_t span = stop - start;
  _f_start  = start;
  _f_points = (points - 1);
  _f_delta  = span / _f_points;
  _f_error  = span % _f_points;
}
freq_t getFrequency(uint16_t idx) {return _f_start + _f_delta * idx + (_f_points / 2 + _f_error * idx) / _f_points;}
freq_t getFrequencyStep(void) {return _f_delta;}

bool needInterpolate(freq_t start, freq_t stop, uint16_t points){
  return start != cal_frequency0 || stop != cal_frequency1 || points != cal_sweep_points;
}

// True from a completed sweep until what is swept changes. update_frequencies() also asks for
// REDRAW_PLOT, so the DT screens use this to tell a new sweep from a frequency change.
bool sweep_fresh;

void
update_frequencies(void)
{
  sweep_fresh = false;              // measured[] no longer matches the frequencies
  calstore_changed();                  // the next sweep chooses its calibration (T043)
  freq_t start = get_sweep_frequency(ST_START);
  freq_t stop  = get_sweep_frequency(ST_STOP);
  // Settings restored from backup registers or flash may come from a build with more points
  if (sweep_points > SWEEP_POINTS_MAX) { GLOG("clamp pts %d", sweep_points); sweep_points = SWEEP_POINTS_MAX; }
  if (sweep_points < SWEEP_POINTS_MIN) sweep_points = SWEEP_POINTS_MIN;

  set_frequencies(start, stop, sweep_points);

  update_marker_index(start, stop, sweep_points);
  // set grid layout
  update_grid(start, stop);
  // Update interpolation flag
  if (needInterpolate(start, stop, sweep_points))
    cal_status|= CALSTAT_INTERPOLATED;
  else
    cal_status&= ~CALSTAT_INTERPOLATED;

  request_to_redraw(REDRAW_BACKUP | REDRAW_PLOT | REDRAW_CAL_STATUS | REDRAW_FREQUENCY | REDRAW_AREA);
  RESET_SWEEP;
}

void
set_sweep_frequency(uint16_t type, freq_t freq)
{
  // Check frequency for out of bounds (minimum SPAN can be any value)
  if (type < ST_SPAN && freq < FREQUENCY_MIN)
    freq = FREQUENCY_MIN;
  // One point step input, so change stop freq or span depend from mode
  if (type == ST_STEP) {
    freq*= (sweep_points - 1);
    type = FREQ_IS_CENTERSPAN() ? ST_SPAN : ST_STOP;
    if (type == ST_STOP) freq+= frequency0;
  }
  if (freq > FREQUENCY_MAX)
    freq = FREQUENCY_MAX;
  freq_t center, span;
  switch (type) {
    case ST_START:
      FREQ_STARTSTOP();
      frequency0 = freq;
      // if start > stop then make start = stop
      if (frequency1 < freq) frequency1 = freq;
      break;
    case ST_STOP:
      FREQ_STARTSTOP()
      frequency1 = freq;
        // if start > stop then make start = stop
      if (frequency0 > freq) frequency0 = freq;
      break;
    case ST_CENTER:
      FREQ_CENTERSPAN();
      center = freq;
      span   = (frequency1 - frequency0 + 1)>>1;
      if (span > center - FREQUENCY_MIN)
        span = (center - FREQUENCY_MIN);
      if (span > FREQUENCY_MAX - center)
        span = (FREQUENCY_MAX - center);
      frequency0 = center - span;
      frequency1 = center + span;
      break;
    case ST_SPAN:
      FREQ_CENTERSPAN();
      center = get_sweep_frequency(ST_CENTER);
      span = freq>>1;
      if (center < FREQUENCY_MIN + span)
        center = FREQUENCY_MIN + span;
      if (center > FREQUENCY_MAX - span)
        center = FREQUENCY_MAX - span;
      frequency0 = center - span;
      frequency1 = center + span;
      break;
    case ST_CW:
      FREQ_CENTERSPAN();
      frequency0 = freq;
      frequency1 = freq;
      break;
    case ST_VAR:
      var_freq = freq;
      request_to_redraw(REDRAW_BACKUP);
      return;
  }
  update_frequencies();
}

void reset_sweep_frequency(void){
  frequency0 = cal_frequency0;
  frequency1 = cal_frequency1;
  sweep_points = cal_sweep_points;
  update_frequencies();
}

// Sweep [lo, hi] right now (blocking), calibrated if a calibration is loaded.
// Results are left in measured[]. Used by the multi-band scan.
void sweep_now(freq_t lo, freq_t hi, uint16_t points) {
  (void)measure_sweep(lo, hi, points);
}

//------------------------------------------------------------------------------
// The measurement interface (measure.h, T024)
//------------------------------------------------------------------------------
int measure_sweep(freq_t lo, freq_t hi, uint16_t points) {
  set_sweep_points(points);
  set_sweep_frequency(ST_START, lo);
  set_sweep_frequency(ST_STOP, hi);
  calstore_prepare();
  return sweep(false, get_sweep_mask()) ? sweep_points : 0;
}

void measure_set_range(freq_t lo, freq_t hi, uint16_t points) {
  set_sweep_points(points);
  if (hi == 0) { set_sweep_frequency(ST_CW, lo); return; }
  set_sweep_frequency(ST_START, lo);
  set_sweep_frequency(ST_STOP, hi);
}

bool measure_fresh(void) { return sweep_fresh; }

void measure_set_chip(uint8_t chip) {
  if (chip > 2) return;
  config._band_mode = chip;
  config._harmonic_freq_threshold = si5351_default_threshold(chip);
  si5351_set_band_mode(chip);
  update_frequencies();                     // the next sweep chooses its calibration again
}

uint16_t measure_points(void) { return sweep_points; }

freq_t measure_freq(int i) { return (uint32_t)i < sweep_points ? getFrequency(i) : 0; }

void measure_s11(int i, float *re, float *im) {
  if ((uint32_t)i >= sweep_points) { *re = *im = 0.0f; return; }
  *re = measured[0][i][0];
  *im = measured[0][i][1];
}

void measure_s21(int i, float *re, float *im) {
  if ((uint32_t)i >= sweep_points) { *re = *im = 0.0f; return; }
  *re = measured[1][i][0];
  *im = measured[1][i][1];
}

// The calibration in use (measure/calstore.c): from the card, or made in RAM by `cal done`
measure_cal_t measure_cal_state(void) { return (measure_cal_t)calstore_state(); }

bool measure_cal_covers(freq_t lo, freq_t hi) {
  return (cal_status & CALSTAT_APPLY) && lo >= cal_frequency0 && hi <= cal_frequency1;
}

int measure_cal_slot(void) { return calstore_slot(); }
uint8_t measure_cal_steps(void) { return (cal_status & CALSTAT_APPLY) ? cal_steps : 0; }

measure_cal_t measure_cal_for(freq_t lo, freq_t hi, uint8_t *kind) { return (measure_cal_t)calstore_cover(lo, hi, kind); }

int measure_harmonic_from(void) {
  freq_t limit = config._harmonic_freq_threshold;
  int i;
  for (i = 0; i < sweep_points; i++)
    if (getFrequency(i) > limit) break;
  return i;
}
