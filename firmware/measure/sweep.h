/* Modified for GrimoireVNA: moved from DipStick main.c (DT-2.0 test 7 + overlay-poc ae8c9b8): the interface of measure/sweep.c (T023). See CREDITS.md. */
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
#ifndef SWEEP_H
#define SWEEP_H

#include <stdbool.h>
#include <stdint.h>

// What a sweep does (the mask passed to sweep())
#define SWEEP_CH0_MEASURE           (1<< 0)
#define SWEEP_CH1_MEASURE           (1<< 1)
#define SWEEP_APPLY_EDELAY_S11      (1<< 2)
#define SWEEP_APPLY_EDELAY_S21      (1<< 3)
#define SWEEP_APPLY_S21_OFFSET      (1<< 4)
#define SWEEP_APPLY_CALIBRATION     (1<< 5)
#define SWEEP_USE_INTERPOLATION     (1<< 6)
#define SWEEP_USE_RENORMALIZATION   (1<< 7)

extern uint16_t p_sweep;                 // the next point; a sweep broken off continues from it
#define RESET_SWEEP      {p_sweep = 0;}

// The I2S interrupt processes wait_count buffers, once ready_time has passed
extern systime_t ready_time;
extern volatile uint16_t wait_count;
#define DSP_START(delay) {ready_time = chVTGetSystemTimeX() + delay; wait_count = config._bandwidth+2;}
#define DSP_WAIT         while (wait_count) {__WFI();}
extern audio_sample_t rx_buffer[AUDIO_BUFFER_LEN * 2];   // the I2S DMA's double buffer (main.c starts it)
#ifdef ENABLED_DUMP_COMMAND
extern audio_sample_t *dump_buffer;      // the shell's dump command: raw samples copied here
extern volatile int16_t dump_len;
extern int16_t dump_selection;
#endif

uint16_t get_sweep_mask(void);           // the mask for the current settings
DT_HOT bool sweep(bool break_on_operation, uint16_t mask);   // true when all points are done
int  set_frequency(freq_t freq);         // Si5351; returns the settling delay
void update_frequencies(void);           // after a change of range or points
void set_frequencies(freq_t start, freq_t stop, uint16_t points);   // the frequency of each point
bool needInterpolate(freq_t start, freq_t stop, uint16_t points);   // differs from the calibration
#ifdef __DT_UI__
extern bool dt_sweep_fresh;
#endif

// main.c
void update_marker_index(freq_t fstart, freq_t fstop, uint16_t points);

#endif
