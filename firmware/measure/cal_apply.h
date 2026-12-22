/* Modified for GrimoireVNA: moved from DipStick main.c (DT-2.0 test 7 + overlay-poc ae8c9b8): the interface of measure/cal_apply.c (T023). See CREDITS.md. */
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
#ifndef CAL_APPLY_H
#define CAL_APPLY_H

// Error terms at frequency f (from the calibration's points: copied when idx >= 0, else
// interpolated, never across a Si5351 harmonic boundary)
HOT_CODE void cal_interpolate(int idx, freq_t f, float data[CAL_TYPE_COUNT][2]);
// Correct S11 (data[0..1]) and S21 (data[2..3]) of one point
HOT_CODE void apply_CH0_error_term(float data[4], float c_data[CAL_TYPE_COUNT][2]);
HOT_CODE void apply_CH1_error_term(float data[4], float c_data[CAL_TYPE_COUNT][2]);

#endif
