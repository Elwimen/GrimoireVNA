/* Modified for GrimoireVNA: moved from DipStick plot.c and vna_modules/dt_plot.c (DT-2.0 test 7 + overlay-poc ae8c9b8): only what the H4 build kept of the graph engine (dt_plot.c); drawing goes to the current screen (ui/screens/registry.c) now that the DipStick screens are retired. See CREDITS.md. */
/*
 * Copyright (c) 2019-2026, Dmitry (DiSlord) dislordlive@gmail.com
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

#include <string.h>
#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include "nanovna.h"

// What is left of the graph engine: the redraw requests the sweep thread and the shell make, the
// S11 value helpers and trace names the shell and the analyzer use. The classic NanoVNA-D graphs,
// markers and measure screens are not built (the H4 never built them under DipStick either).
#include "placeholder.h"
#include "screens/screens.h"

static uint16_t redraw_request = 0; // contains REDRAW_XXX flags

void request_to_redraw(uint16_t mask) { redraw_request |= mask; }
void request_to_draw_marker(uint16_t mk_idx) { (void)mk_idx; }
void update_grid(freq_t fstart, freq_t fstop) { (void)fstart; (void)fstop; }

#ifdef __VNA_MEASURE_MODULE__
void plot_set_measure_mode(uint8_t mode) {
  if (mode < MEASURE_END) current_props._measure = mode;
}
// DipStick only ever needs S11
uint16_t plot_get_measure_channels(void) { return 1; }
#endif

//------------------------------------------------------------------------------
// S11 values (same maths as plot.c)
//------------------------------------------------------------------------------
static float get_l(float re, float im) { return re * re + im * im; }
static float linear(int i, const float *v) { (void)i; return vna_sqrtf(get_l(v[0], v[1])); }
// In dt_analyzer.c: reflection re-referenced to 50 or 75 ohm (Settings > Reference)
static void dt_rereference(const float *v, float *o);

static float swr(int i, const float *v) {
  float g[2];
  dt_rereference(v, g);
  float x = linear(i, g);
  if (x > 0.99f) return INFINITY;
  return (1.0f + x) / (1.0f - x);
}

// Impedance is the same whatever the reference: always from the 50 ohm data
static float resistance(int i, const float *v) {
  (void)i;
  float dr = 1.0f - v[0], di = -v[1];
  return vna_fabsf(2.0f * 50.0f * dr / get_l(dr, di) - 50.0f);
}

static float reactance(int i, const float *v) {
  (void)i;
  float dr = 1.0f - v[0], di = -v[1];
  return -2.0f * 50.0f * di / get_l(dr, di);
}

//------------------------------------------------------------------------------
// Trace names and default scales, for the USB shell's trace command
//------------------------------------------------------------------------------
const trace_info_t trace_info_list[MAX_TRACE_TYPE] = {
[TRC_LOGMAG] = {"LOGMAG",  NULL, NULL, S_dB,      NGRIDY-1,  10.0f, NULL},
[TRC_PHASE]  = {"PHASE",   NULL, NULL, S_DEGREE,  NGRIDY/2,  90.0f, NULL},
[TRC_DELAY]  = {"DELAY",   NULL, NULL, S_SECOND,  NGRIDY/2,  1e-9f, NULL},
[TRC_SMITH]  = {"SMITH",   NULL, NULL, "",               0,  1.00f, NULL},
[TRC_POLAR]  = {"POLAR",   NULL, NULL, "",               0,  1.00f, NULL},
[TRC_LINEAR] = {"LINEAR",  NULL, NULL, "",               0, 0.125f, NULL},
[TRC_SWR]    = {"SWR",     NULL, NULL, "",               0,  0.25f, NULL},
[TRC_REAL]   = {"REAL",    NULL, NULL, "",        NGRIDY/2,  0.25f, NULL},
[TRC_IMAG]   = {"IMAG",    NULL, NULL, "",        NGRIDY/2,  0.25f, NULL},
[TRC_R]      = {"R",       NULL, NULL, S_OHM,            0, 100.0f, NULL},
[TRC_X]      = {"X",       NULL, NULL, S_OHM,     NGRIDY/2, 100.0f, NULL},
[TRC_Z]      = {"|Z|",     NULL, NULL, S_OHM,            0,  50.0f, NULL},
[TRC_ZPHASE] = {"Z phase", NULL, NULL, S_DEGREE,  NGRIDY/2,  90.0f, NULL},
[TRC_G]      = {"G",       NULL, NULL, S_SIEMENS,        0,  0.01f, NULL},
[TRC_B]      = {"B",       NULL, NULL, S_SIEMENS, NGRIDY/2,  0.01f, NULL},
[TRC_Y]      = {"|Y|",     NULL, NULL, S_SIEMENS,        0,  0.02f, NULL},
[TRC_Rp]     = {"Rp",      NULL, NULL, S_OHM,            0, 100.0f, NULL},
[TRC_Xp]     = {"Xp",      NULL, NULL, S_OHM,     NGRIDY/2, 100.0f, NULL},
[TRC_Cs]     = {"Cs",      NULL, NULL, S_FARAD,   NGRIDY/2,  1e-8f, NULL},
[TRC_Ls]     = {"Ls",      NULL, NULL, S_HENRY,   NGRIDY/2,  1e-8f, NULL},
[TRC_Cp]     = {"Cp",      NULL, NULL, S_FARAD,   NGRIDY/2,  1e-8f, NULL},
[TRC_Lp]     = {"Lp",      NULL, NULL, S_HENRY,   NGRIDY/2,  1e-8f, NULL},
[TRC_Q]      = {"Q",       NULL, NULL, "",               0,  10.0f, NULL},
[TRC_Rser]   = {"Rser",    NULL, NULL, S_OHM,     NGRIDY/2, 100.0f, NULL},
[TRC_Xser]   = {"Xser",    NULL, NULL, S_OHM,     NGRIDY/2, 100.0f, NULL},
[TRC_Zser]   = {"|Zser|",  NULL, NULL, S_OHM,     NGRIDY/2, 100.0f, NULL},
[TRC_Rsh]    = {"Rsh",     NULL, NULL, S_OHM,     NGRIDY/2, 100.0f, NULL},
[TRC_Xsh]    = {"Xsh",     NULL, NULL, S_OHM,     NGRIDY/2, 100.0f, NULL},
[TRC_Zsh]    = {"|Zsh|",   NULL, NULL, S_OHM,     NGRIDY/2, 100.0f, NULL},
[TRC_Qs21]   = {"Q",       NULL, NULL, "",               0,  10.0f, NULL},
};

const char *get_trace_typename(int t, int marker_smith_format) {
  (void)marker_smith_format;
  return trace_info_list[t].name;
}

//------------------------------------------------------------------------------
// The analyzer (kept until analysis/ replaces it; no screen calls it now), then drawing: the
// current screen (ui/screens/registry.c), the placeholder until the new screens
//------------------------------------------------------------------------------
#define MEASURE_UPD_SWEEP  (1<<0)
#include "dt_analyzer.c"

void draw_all(void) {
  screen_draw(redraw_request);
  redraw_request = 0;
}

void plot_init(void) {
  placeholder_init();
  screen_reset(&screen_menu);
  request_to_redraw(REDRAW_PLOT | REDRAW_ALL);
  draw_all();
}
