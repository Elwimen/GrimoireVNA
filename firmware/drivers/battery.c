/* Modified for GrimoireVNA: moved from DipStick NANOVNA_STM32_F303/adc_v3.c (DT-2.0 test 7 + overlay-poc ae8c9b8), the battery part split into its own file (T021). See CREDITS.md. */
/*
 * Copyright (c) 2019-2021, Dmitry (DiSlord) dislordlive@gmail.com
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
// Battery voltage: ADC1 reads VBAT (channel 17, through the chip's divide-by-2) and VREFINT
// (channel 18), corrected with the factory VREFINT calibration. On the H4 the VBAT pin sits
// behind a diode from the battery, so config._vbat_offset (set with the vbat_offset command) is
// added back. The ADC itself is set up in platform/adc_v3.c. battery_save_ok() guards every save.
//
#include "ch.h"
#include "hal.h"
#include "nanovna.h"

#define BAT_ADC                  ADC1

// Conversion sequence (as in platform/adc_v3.c)
#define ADC_SQR1_NUM_CH(n)      (((n) - 1) << ADC_SQR1_L_Pos)
#define ADC_SQR1_SQ1_N(n)       ((n) << ADC_SQR1_SQ1_Pos)
#define ADC_SQR1_SQ2_N(n)       ((n) << ADC_SQR1_SQ2_Pos)

// Measure vbat every 5 second
#define VBAT_MEASURE_INTERVAL   S2ST(5)

int16_t adc_vbat_read(void)
{
  static int16_t   vbat_raw = 0;
#ifdef VBAT_MEASURE_INTERVAL
  static systime_t vbat_time = -VBAT_MEASURE_INTERVAL-1;
  systime_t _time = chVTGetSystemTimeX();
  if (_time - vbat_time < VBAT_MEASURE_INTERVAL)
    goto return_cached;
  vbat_time = _time;
#endif
  const uint16_t VREFINT = 3300;
  const uint16_t VREFINT_CAL = (*((uint16_t*)0x1FFFF7BA));
//  const uint16_t V25 = 1750;// when V25=1.41V at ref 3.3V
//  const uint16_t Avg_Slope = 5; //when avg_slope=4.3mV/C at ref 3.3V
//  uint16_t temperature_cal1 = *((uint16_t*) ((uint32_t)0x1FFFF7B8U));
//                            /* Internal temperature sensor, address of parameter TS_CAL1: On STM32F3,
//                               temperature sensor ADC raw data acquired at temperature  25 DegC (tolerance: +-5 DegC),
//                               Vref+ = 3.3 V (tolerance: +-10 mV). */
//  uint16_t temperature_cal2 = *((uint16_t*) ((uint32_t)0x1FFFF7C2U));
//                            /* Internal temperature sensor, address of parameter TS_CAL2: On STM32F3,
//                               temperature sensor ADC raw data acquired at temperature 110 DegC (tolerance: +-5 DegC),
//                               Vref+ = 3.3 V (tolerance: +-10 mV). */
//  float avg_slope = ((float)(temperature_cal1 - temperature_cal2))/(110-25);
//  float ts;
  #define N_CH_VBAT    2  // 17 and 18 channels
  uint16_t samplesVBAT[N_CH_VBAT];
  adcStartMeasure(BAT_ADC, ADC_SQR1_NUM_CH(N_CH_VBAT) | ADC_SQR1_SQ1_N(17) | ADC_SQR1_SQ2_N(18)/*| ADC_SQR1_SQ3_N(16)*/, samplesVBAT);
  uint32_t vbat    = samplesVBAT[0];
  uint32_t vrefint = samplesVBAT[1];
//  ts = samplesVBAT[2];
//  uint16_t vts = (VREFINT * VREFINT_CAL * ts / (vrefint * ((1<<12)-1)));
//  uint16_t TemperatureC2 = (uint16_t)((V25-ts)/Avg_Slope+25);
//  uint16_t TemperatureC = (uint16_t)((V25-ts)/avg_slope+25);

  // vbat_raw = (3300 * 2 * vbat / 4095) * (VREFINT_CAL / vrefint)
  // uint16_t vbat_raw = (VREFINT * VREFINT_CAL * (float)vbat * 2 / (vrefint * ((1<<12)-1)));
  // For speed divide not on 4095, divide on 4096, get little error, but no matter
  vbat_raw = ((VREFINT * 2 * vbat)>>12) * VREFINT_CAL / vrefint;
return_cached:
  if (vbat_raw < 100) {
    // maybe D2 is not installed
    return -1;
  }
  return vbat_raw + config._vbat_offset;
}

// GrimoireVNA (T049): a save (the settings in flash, a calibration on the card) starts only when the
// battery can finish it: at NanoVNA-D's low-battery warning level or above (plot.c
// BATTERY_WARNING_LEVEL, 3300 mV). No reading (-1: no diode on VBAT) cannot tell, so it allows it.
#define BATTERY_SAVE_MIN_MV  3300
bool battery_save_ok(void) {
  int v = adc_vbat_read();
  return v < 0 || v >= BATTERY_SAVE_MIN_MV;
}
