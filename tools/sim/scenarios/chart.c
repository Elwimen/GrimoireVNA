/* GrimoireVNA: simulator scenario, the charts (T077, for T078). GPL v3 or later. */
// Story 4 on the simulated antenna with an HF calibration:
//   - the Charts tile opens it on the tools' shared range: 100 kHz to 900 MHz until it is set, then as set;
//   - SWR, return loss, R and X, in turn by CHART and by the jog's push;
//   - a marker read at Antenna Check's target gives the same SWR and impedance as Antenna Check;
//   - the jog moves the selected marker by a point, a tap on the chart places it, MARKER and a
//     tap on a row select the other; past the last chart the jog goes to the key bar;
//   - the readings follow Settings' reference.
#include <string.h>
#include <math.h>
#include "ch.h"
#include "nanovna.h"
#include "settings.h"
#include "gfx.h"
#include "fontset.h"
#include "calsel.h"
#include "measure.h"
#include "placeholder.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

uint32_t chart_cov_state(void);
void chart_cov_marker(int m, int *i, uint32_t *f, float *swr, float *r, float *x);
void check_cov_reading(float *swr, float *r, float *x);

static font_t full[F_COUNT];
static void fonts_full(bool on) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(on ? full : NULL, F_COUNT);
}
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void settle(void) { sim_loop(0); sim_loop(0); }
// The frequency keypad's keys (reading order 7 8 9 MHz / 4 5 6 kHz / 1 2 3 Hz / . 0 < ENTER), as scenarios/keypad.c taps them
static void type_freq(const char *s) {
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { int i = (int)(strchr(order, *s) - order); sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
  settle(); settle();
}
static void range_row(int r) { sim_tap(160, 26 + 5 + 33 * r + 16); settle(); }   // the Range list's rows
#define CHART_FREQ_ROW_Y (26 + 22 + (432 - 6 - 2 * 24) - 20 - 26 - 22 + 8)   // just under the chart (portrait)
static void key_tap(int k) { static const int x[5] = { 28, 95, 163, 226, 288 }; sim_tap(x[k], 455); settle(); }   // BACK, CHART, MARKER, SPAN, WIDE

void scenario_chart(void) {
  printf("charts\n");
  sim_world_reset();
  settings.keys_hide = SETTINGS_KEYS_LANDSCAPE;            // the keys always there in portrait; Both, the default, is tried at the end
  placeholder_init();
  fonts_full(true);
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);

  config._bandwidth = BANDWIDTH_1000;        // as the unit starts
  // Antenna Check's reading at its target (20m's centre, 14.175 MHz)
  float cs, cr, cx;
  screen_reset(&screen_menu); screen_open(&screen_check); settle();
  check_cov_reading(&cs, &cr, &cx);

  // The Charts tile, before a range was ever set: all of 100 kHz to 900 MHz
  screen_reset(&screen_menu); settle();
  sim_tap(53, 32 + 18 + 65 + 30); settle();
  SIM_CHECK(screen_current() == &screen_chart && frequency0 == 100000 && frequency1 == 900000000 && !sim_text_shown("20m"),
            "Charts at first: 0.1-900 MHz (%u..%u), no band named", (unsigned)frequency0, (unsigned)frequency1);
  shot("chart_full_range");
  sim_tap(28, 455); settle();

  // The Charts tile
  settings.range_lo = 13825000; settings.range_hi = 14525000;   // as Antenna Check sweeps 20m
  screen_reset(&screen_menu); settle();
  sim_tap(53, 32 + 18 + 65 + 30); settle();                   // MEASURE's second row, first tile: Charts
  SIM_CHECK(screen_current() == &screen_chart && frequency0 == 13825000 && frequency1 == 14525000,
            "the Charts tile: the chart on 20m, swept 13.825-14.525 MHz (%u..%u)", (unsigned)frequency0, (unsigned)frequency1);
  SIM_CHECK(sim_text_shown("SWR") && sim_text_shown("M1") && sim_text_shown("M2"), "SWR, the band, both markers");
  shot("chart_swr");

  // M1 at the target: the same reading as Antenna Check
  int i; uint32_t f; float s, r, x;
  chart_cov_marker(0, &i, &f, &s, &r, &x);
  int want = (int)((14175000u - 13825000u) / ((14525000u - 13825000u) / 200));   // 14.175's point: 100
  for (int k = 0; k < 250 && i != want; k++) { sim_turn(i < want ? +1 : -1); chart_cov_marker(0, &i, &f, &s, &r, &x); }
  settle();
  chart_cov_marker(0, &i, &f, &s, &r, &x);
  SIM_CHECK(f == 14175000 && fabsf(s - cs) < 0.005f && fabsf(r - cr) < 0.05f && fabsf(x - cx) < 0.05f,
            "M1 at 14.175 MHz reads as Antenna Check: SWR %.3f / %.3f, %.2f%+.2fj / %.2f%+.2fj", s, cs, r, x, cr, cx);
  SIM_CHECK(sim_text_shown("14.175"), "its row shows 14.175");

  // The charts in turn
  key_tap(1); settle();
  SIM_CHECK(sim_text_shown("Return loss") && sim_text_shown("RL dB"), "CHART: return loss");
  shot("chart_rl");
  sim_push(); settle();
  SIM_CHECK(sim_text_shown("R and X") && sim_text_shown("X"), "the jog's push: R and X");
  shot("chart_rx");
  // S21 and its phase, with a 6 dB attenuator between the ports; without a THRU they are uncalibrated
  sim_port2 = SIM_P2_ATTEN; sim_p2_db = 6; sim_cal_thru = false;
  sim_push(); settle();
  SIM_CHECK(sim_text_shown("S21") && sim_text_shown("S21 dB") && sim_text_shown("\xE2\x88\x92" "6.0dB"), "the next: S21, the marker reads -6.0 dB");
  SIM_CHECK(sim_text_shown("NO CAL"), "S21 with a calibration that has no THRU: NO CAL");
  sim_cal_thru = true; settle(); settle();
  SIM_CHECK(!sim_text_shown("NO CAL"), "with a THRU: calibrated");
  shot("chart_s21");
  sim_push(); settle();
  SIM_CHECK(sim_text_shown("S21 phase") && sim_text_shown("180"), "the next: S21 phase, -180 to 180 degrees");
  shot("chart_phase");
  // The Traces chart: return loss, S21 and SWR over one another, each on its own scale
  sim_port2 = SIM_P2_BANDPASS; sim_p2_f = 14.1e6; sim_p2_bw = 0.1e6;
  sim_push(); settle(); settle();
  SIM_CHECK(sim_text_shown("Traces") && sim_text_shown("RL") && sim_text_shown("S21") && sim_text_shown("SWR") && !sim_text_shown("PHASE"), "the next: Traces, the default three named");
  shot("chart_traces");
  settings.chart_traces = 3 | 6 << 4 | 2 << 8 | 7 << 12;   // return loss, S21, SWR, S21 phase
  settle();
  shot("chart_traces_4");
  SIM_CHECK(!gfx_overflow(), "four traces fit the display list (%d primitives)", gfx_prim_count());
  settings.chart_traces = 0;
  sim_push(); settle();
  SIM_CHECK(sim_text_shown("Smith") && sim_text_shown("INSIDE 2:1") && sim_text_shown("2:1"), "the next: Smith, the 2:1 circle");
  SIM_CHECK(!gfx_overflow(), "the Smith chart fits the display list (%d primitives)", gfx_prim_count());
  shot("chart_smith");
  {                                            // a tap on the Smith chart: the nearest point
    int i0; uint32_t f0; float s0, r0, x0;
    chart_cov_marker(0, &i0, &f0, &s0, &r0, &x0);
    sim_tap(160, 48 + (432 - 6 - 48 - 4 - 48) / 2); settle();   // the Smith chart's centre: the point nearest 50 ohm
    int i1; chart_cov_marker(0, &i1, &f0, &s0, &r0, &x0);
    SIM_CHECK(s0 < 1.25f, "a tap at the Smith chart's centre puts M1 on the best match (point %d, SWR %.2f)", i1, s0);
    (void)i0;
  }
  sim_push(); settle();
  SIM_CHECK(chart_cov_state() >> 3 & 1, "after the last chart the jog goes to the key bar");
  sim_back(); settle();
  sim_push(); settle();
  SIM_CHECK(sim_text_shown("SWR") && !(chart_cov_state() >> 3 & 1), "off the key bar, the next push: SWR again");

  // Markers: MARKER selects M2, a tap places it; a tap on M1's row selects M1 again
  key_tap(2);
  SIM_CHECK((chart_cov_state() >> 2 & 1) == 1, "MARKER: M2 selected");
  sim_tap(7 + 306 * 3 / 4, 150); settle();
  chart_cov_marker(1, &i, &f, &s, &r, &x);
  SIM_CHECK(i >= 148 && i <= 152, "a tap at three quarters of the chart puts M2 at point %d", i);
  sim_turn(+1); settle();
  int j; chart_cov_marker(1, &j, &f, &s, &r, &x);
  SIM_CHECK(j == i + 1, "a turn moves M2 one point");
  sim_tap(100, 432 - 6 - 48 + 10); settle();                  // M1's row (the rows sit over the keys)
  SIM_CHECK((chart_cov_state() >> 2 & 1) == 0, "a tap on M1's row: M1 selected");
  shot("chart_markers");

  // The reference: 75 ohm moves the SWR, not the impedance
  float s50 = s, r50 = r;
  config._reserved[1] |= UI_FLAG_Z75;
  settle();
  chart_cov_marker(1, &j, &f, &s, &r, &x);
  SIM_CHECK(fabsf(s - s50) > 0.005f && fabsf(r - r50) < 0.01f, "75 ohm: the SWR follows (%.3f -> %.3f), R does not", s50, s);
  config._reserved[1] &= (uint8_t)~UI_FLAG_Z75;

  // A 500 ohm load: SWR 10 everywhere: the scale 1 to 9 in whole numbers, R read as 500
  { extern double sim_load_r; sim_load_r = 500; }
  sim_loop(0); settle(); settle();
  chart_cov_marker(0, &j, &f, &s, &r, &x);
  SIM_CHECK(sim_text_shown("9") && sim_text_shown("7") && sim_text_shown("5") && sim_text_shown("3") && !sim_text_shown("7.8"),
            "SWR 10: the scale 1 to 9 by 2");
  SIM_CHECK(fabsf(r - 500) < 5 && fabsf(s - 10) < 0.2f, "a 500 ohm load reads R %.1f, SWR %.2f", r, s);
  SIM_CHECK(sim_text_shown("10.00") && !sim_text_shown("9.00"), "its rows show SWR 10.00 (rounded once, not 9.00)");
  shot("chart_swr_high");
  { extern double sim_load_r; sim_load_r = 0; }
  settle();

  // The landscape view (T080): WIDE turns it, the markers kept; BACK turns it back
  int k0, k1; uint32_t fq; float sw, rr, xx;
  chart_cov_marker(0, &k0, &fq, &sw, &rr, &xx); chart_cov_marker(1, &k1, &fq, &sw, &rr, &xx);
  sim_tap(288, 455); settle();                                // WIDE, the fifth key
  SIM_CHECK(gfx_orientation() == GFX_LANDSCAPE && sim_frame_w() == 480 && sim_rotation == 0 && (chart_cov_state() >> 8 & 1),
            "WIDE: the landscape view, 480 x 320, the panel turned (rotation %d)", sim_rotation);
  SIM_CHECK(sim_text_shown("BACK") && sim_text_shown("CHART") && !sim_text_shown("14.525 MHz"), "the keys shown over the chart's bottom (its rows under them not drawn)");
  shot("chart_landscape");
  // The keys over the chart's bottom, for a second after a tap, a turn or a key (owner, 2026-12-22)
  sim_advance(1200); settle();
  SIM_CHECK(!sim_text_shown("BACK") && sim_text_shown("14.525 MHz") && sim_text_shown("M1") && sim_text_shown("M2"),
            "after a second the keys hide: both markers' rows and the sweep's edge, the chart as it was");
  shot("chart_landscape_nokeys");
  int kb; chart_cov_marker(0, &kb, &fq, &sw, &rr, &xx);
  sim_tap(240, 120); settle();                                // keys hidden: the tap only shows them
  int ka; chart_cov_marker(0, &ka, &fq, &sw, &rr, &xx);
  SIM_CHECK(sim_text_shown("BACK") && ka == kb, "a tap with the keys hidden shows them, the marker stays (%d)", ka);
  sim_tap(240, 120); settle();                                // a tap in the middle of the wide chart: M1 there
  int km; chart_cov_marker(0, &km, &fq, &sw, &rr, &xx);
  SIM_CHECK(km >= 97 && km <= 103, "with the keys shown, a tap at the wide chart's middle puts M1 at its middle (point %d)", km);
  sim_tap(160, 296); settle();                                // CHART, the second key of four
  SIM_CHECK(sim_text_shown("Return loss"), "CHART in landscape: return loss");
  shot("chart_landscape_rl");
  for (int k = 0; k < 4; k++) { sim_tap(160, 296); settle(); }   // R and X, S21, its phase, Traces
  SIM_CHECK(sim_text_shown("Traces"), "CHART in landscape: Traces");
  sim_advance(1200); settle(); shot("chart_landscape_traces"); sim_tap(240, 120); settle();
  sim_tap(160, 296); settle();                                // then SWR: no Smith in landscape (it is round)
  SIM_CHECK(sim_text_shown("SWR") && !sim_text_shown("Smith"), "CHART in landscape skips the Smith chart");
  sim_tap(160, 296); settle();                                // return loss again, as before
  sim_back(); settle();                                       // a long push: back to portrait, not out
  int k0b; chart_cov_marker(1, &k0b, &fq, &sw, &rr, &xx);
  SIM_CHECK(gfx_orientation() == GFX_PORTRAIT && sim_rotation == 3 && screen_current() == &screen_chart && k0b == k1,
            "BACK in landscape: portrait again (rotation %d), on the chart, M2 kept", sim_rotation);

  // The range, as NanoVNA-D's stimulus (owner, 2026-12-22): SPAN opens it; START keeps the stop, STOP the
  // start, CENTER the span, SPAN the center; around the band steps 1, 2, 5, 10 band widths
  uint32_t a0 = frequency0, b0 = frequency1;
  key_tap(3);
  SIM_CHECK(screen_current() == &screen_chart_range && sim_text_shown("Start") && sim_text_shown("Center") && sim_text_shown("Span"),
            "SPAN: the Range list");
  shot("chart_range");
  range_row(0); type_freq("13.9M");
  SIM_CHECK(screen_current() == &screen_chart_range && frequency0 == 13900000 && frequency1 == b0, "START typed: 13.9 MHz, the stop kept");
  range_row(1); type_freq("14.6M");
  SIM_CHECK(frequency0 == 13900000 && frequency1 == 14600000, "STOP typed: 14.6 MHz, the start kept");
  range_row(2); type_freq("21.2M");
  SIM_CHECK(frequency0 == 20850000 && frequency1 == 21550000, "CENTER 21.2 MHz: the 700 kHz span kept (%u - %u)", (unsigned)frequency0, (unsigned)frequency1);
  range_row(3); type_freq("2M");
  SIM_CHECK(frequency0 == 20200000 && frequency1 == 22200000, "SPAN 2 MHz: the center kept (%u - %u)", (unsigned)frequency0, (unsigned)frequency1);
  int saves_r = sim_config_saves;
  range_row(4);
  SIM_CHECK(sim_text_shown("1\xC3\x97") && frequency1 - frequency0 == (b0 - a0) / 2, "around the band: 1x, the band alone again");
  sim_back(); settle();
  SIM_CHECK(screen_current() == &screen_chart && sim_text_shown("350k"), "BACK: the chart, SPAN showing 350k");
  SIM_CHECK(sim_config_saves == saves_r + 1 && settings.range_hi - settings.range_lo == 350000, "the range is kept in the settings");
  sim_tap(40, CHART_FREQ_ROW_Y); settle();
  SIM_CHECK(screen_current() == &screen_chart_range, "a tap on the frequency row: the Range list too");
  range_row(4);                              // 1x, then 2x
  SIM_CHECK(frequency0 == a0 && frequency1 == b0, "around the band 2x: as Antenna Check sweeps it");
  // The bandwidth: the chart's own, the other screens' back on leaving. The traces: kept in the settings
  uint16_t bw0 = config._bandwidth;
  range_row(5);
  SIM_CHECK(sim_text_shown("333 Hz") && config._bandwidth == BANDWIDTH_333, "Bandwidth: 1000 to 333 Hz");
  range_row(5); range_row(5);
  SIM_CHECK(sim_text_shown("30 Hz"), "and down to 30 Hz (%u)", (unsigned)get_bandwidth_frequency(config._bandwidth));
  int saves = sim_config_saves;
  range_row(9);
  SIM_CHECK(sim_text_shown("S21 phase") == false && (settings.chart_traces >> 12) == 2 && (settings.chart_traces & 0xFFF) == (3 | 6 << 4 | 2 << 8), "Trace 4: from Off to SWR, the others as they were (%04x)", settings.chart_traces);
  shot("chart_setup");
  sim_back(); settle();
  SIM_CHECK(sim_config_saves == saves + 1 && config._bandwidth == BANDWIDTH_30, "leaving the list saves the traces; the chart's bandwidth stays");
  key_tap(0);
  SIM_CHECK(screen_current() == &screen_menu && config._bandwidth == bw0, "leaving the chart puts the other screens' bandwidth back");
  settings.chart_traces = 0; sim_port2 = SIM_P2_NONE;
  screen_open(&screen_chart); settle();

  // Keys that hide in portrait too (Settings, owner 2026-12-22): the chart the whole height, the keys over it
  settings.keys_hide = SETTINGS_KEYS_BOTH; settings.keys_delay = 20;
  key_tap(1); settle();                                      // a key: the keys wanted now
  SIM_CHECK(sim_text_shown("BACK"), "Both: in portrait the keys show after a key");
  sim_advance(1500); settle();
  SIM_CHECK(sim_text_shown("BACK"), "the delay set to 2 s: still shown after 1.5 s");
  sim_advance(700); settle();
  SIM_CHECK(!sim_text_shown("BACK") && sim_text_shown("M1") && sim_text_shown("M2"), "after 2 s they hide: both markers' rows under them");
  shot("chart_portrait_nokeys");
  sim_tap(160, 200); settle();
  SIM_CHECK(sim_text_shown("BACK"), "a tap brings them back");
  settings.keys_hide = SETTINGS_KEYS_LANDSCAPE; settings.keys_delay = 10;

  fonts_full(false);
  SIM_CHECK(screen_current() == &screen_chart, "the fallback-font shot is of the chart");
  shot("chart_unit");
  fonts_full(true);
  key_tap(0);
  sim_world_reset();
}
