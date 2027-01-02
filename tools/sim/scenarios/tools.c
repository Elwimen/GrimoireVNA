/* GrimoireVNA: simulator scenario, Coax Test and the PORT 2 tools as built-in modules (Story 5). GPL v3 or later. */
// Story 5 scenarios 2 to 5, on the simulator's cable (PORT 1) and what joins the ports (PORT 2):
//   - Coax Test: OPEN then SHORT on a 75 ohm line gives Z0 75; its real length typed gives its VF;
//   - Loss/Gain: a 6 dB attenuator reads 6 dB of loss on the band in use, as a chart;
//   - Filter Check: a low-pass is named, its cut-off placed, the 2nd and 3rd harmonics shown blocked;
//   - Choke Check: every HF band's blocking in dB and ohms, rated;
//   - RLC Meter: capacitors, coils and resistors with their strays: value, resistance, Q, resonance;
//   - without the THRU step the PORT 2 tools say it is needed (scenario 5); each opens from its tile.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "fontset.h"
#include "calsel.h"
#include "settings.h"
#include "placeholder.h"
#include "modrun.h"
#include "screens/screen.h"
#include "screens/screens.h"
#include "../fonts.h"
#include "../sim.h"

static font_t full[F_COUNT];
static void fonts_full(void) {
  const font_t *f[F_COUNT] = { &font_title_14, &font_title_20, &font_text_11, &font_text_13, &font_text_13b,
                               &font_mono_10, &font_mono_11b, &font_mono_13, &font_mono_26, &font_mono_72 };
  for (int i = 0; i < F_COUNT; i++) full[i] = *f[i];
  fontset_use(full, F_COUNT);
}
static void shot(const char *name) { memset(sim_frame, 0, sizeof sim_frame); screen_current()->draw(true, 0); sim_shot(name); }
static void settle(void) { sim_loop(0); sim_loop(0); }
static void action(void) { sim_tap(250, 455); settle(); }
static void key(int i) { sim_tap(6 + (i % 4) * 77 + 37, 146 + (i / 4) * 70 + 33); }
static void type(const char *s) {            // the number keypad: 7 8 9 . / 4 5 6 . / 1 2 3 . / . 0 < ENTER
  static const char order[] = "789M456k123H.0<E";
  for (; *s; s++) { key((int)(strchr(order, *s) - order)); }
  settle();
}
static void open_tool(const char *id) {
  screen_reset(&screen_menu);
  modules_open_id(id);
  settle();
}

// Parts for RLC Meter: a capacitor (its leads' inductance and resistance in series), a coil (its
// winding's capacitance across it), a resistor (leads in series)
static double p_c, p_l, p_r;
static double complex cap(double f)  { double w = 2 * M_PI * f; return p_r + I * (w * p_l - 1 / (w * p_c)); }
static double complex coil(double f) { double w = 2 * M_PI * f; double complex z = p_r + I * w * p_l; return p_c > 0 ? z / (1 + I * w * p_c * z) : z; }
static double complex res(double f)  { return p_r + I * 2 * M_PI * f * p_l; }
static double complex nothing(double f) { return 1 / (I * 2 * M_PI * f * 1e-15); }
static void part(double complex (*z)(double), double c, double l, double r) {
  sim_component = z; p_c = c; p_l = l; p_r = r;
  sim_advance(1100);                         // a chart's keys hidden
  for (int i = 0; i < 12; i++) sim_loop(0);  // it measures by itself: up to 5 sweeps a reading, the one under way first
}
static void rlc(void) {
  sim_card_modules = true;                   // from the card since 2027-01-02
  open_tool("RLCM");
  part(nothing, 0, 0, 0);
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("RLC Meter") && sim_text_contains("Connect one part to PORT 1"), "RLC Meter: what to connect");
  shot("tool_rlc_start");
  part(cap, 100e-12, 5e-9, 2);
  SIM_CHECK(sim_text_shown("CAPACITOR") && sim_text_shown("100") && sim_text_shown("pF") && sim_text_contains("2.0") && sim_text_shown("Self-resonance") &&
            (sim_text_contains("224.") || sim_text_contains("225.") || sim_text_contains("226.")), "100 pF, 2 ohm, 5 nH of leads: 100 pF, resonant at 225 MHz");
  shot("tool_rlc_c");
  part(cap, 100e-12, 5e-9, 0.05);
  SIM_CHECK(sim_text_shown("100") && sim_text_contains("under 0.") && sim_text_contains("over "), "a good capacitor: resistance under, Q over what can be told");
  part(cap, 4.7e-12, 3e-9, 0.2);
  SIM_CHECK(sim_text_shown("CAPACITOR") && sim_text_shown("4.70"), "4.7 pF");
  part(cap, 1e-6, 8e-9, 0.05);
  SIM_CHECK(sim_text_shown("CAPACITOR") && sim_text_shown("1.00") && sim_text_shown("\xC2\xB5" "F") && sim_text_contains("far from 50"), "1 uF at the range's low end: read, and called rough");
  shot("tool_rlc_rough");
  part(coil, 1e-12, 1e-6, 3);
  SIM_CHECK(sim_text_shown("COIL") && sim_text_shown("1.00") && sim_text_shown("\xC2\xB5H") && (sim_text_contains("158.") || sim_text_contains("159.") || sim_text_contains("160.")),
            "1 uH, 3 ohm, 1 pF across it: 1.00 uH, resonant at 159 MHz");
  shot("tool_rlc_l");
  part(coil, 0, 22e-9, 0.1);
  SIM_CHECK(sim_text_shown("COIL") && sim_text_shown("22.0") && sim_text_shown("nH") && sim_text_contains("over 900"), "22 nH: no resonance in the range");
  part(coil, 8e-12, 100e-6, 5);
  SIM_CHECK(sim_text_shown("COIL") && (sim_text_shown("100") || sim_text_shown("99.9")) && sim_text_contains("5.6"), "100 uH, resonant at 5.6 MHz");
  part(res, 0, 3e-9, 47);
  SIM_CHECK(sim_text_shown("RESISTOR") && sim_text_shown("47.0") && sim_text_shown("Within 10 % up to"), "47 ohm");
  shot("tool_rlc_r");
  part(res, 0, 3e-9, 1000);
  SIM_CHECK(sim_text_shown("RESISTOR") && sim_text_shown("1.00") && sim_text_shown("k\xCE\xA9"), "1 k ohm");
  part(nothing, 0, 0, 0);
  SIM_CHECK(sim_text_contains("Connect one part"), "nothing connected");
  part(res, 0, 0, 0.01);
  SIM_CHECK(sim_text_contains("reads as a short"), "a short");
  // Live (owner, 2026-12-23): it follows the part; PAUSE keeps the reading, RUN goes on
  part(cap, 100e-12, 5e-9, 2);
  SIM_CHECK(sim_text_shown("PAUSE") && sim_text_shown("CAPACITOR"), "it measures without a key");
  action();
  part(coil, 1e-12, 1e-6, 3);
  SIM_CHECK(sim_text_shown("RUN") && sim_text_contains("paused") && sim_text_shown("CAPACITOR") && sim_text_shown("100"), "PAUSE: the reading stays, whatever is connected");
  shot("tool_rlc_paused");
  action();
  part(coil, 1e-12, 1e-6, 3);
  SIM_CHECK(sim_text_shown("PAUSE") && sim_text_shown("COIL"), "RUN: the part that is there now");
  int fr = 0; uint32_t f0 = 0;               // the main loop does the sweeping, a part of the range at a time
  for (int i = 0; i < 6; i++) { if (frequency0 != f0) fr++; f0 = frequency0; sim_loop(0); }
  SIM_CHECK(fr >= 4 && sweep_points == 40, "the range swept part by part (%d)", fr);

  // CHART: the impedance at the marker, what it makes, and the resonance; VALUE goes back
  part(cap, 100e-12, 5e-9, 2);
  sim_tap(180, 455); settle();
  SIM_CHECK(sim_text_shown("VALUE"), "CHART: the keys at first");
  sim_advance(1100); settle();
  SIM_CHECK(sim_text_shown("|Z| \xCE\xA9") && sim_text_shown("10k") && sim_text_contains("Self-resonance 225.") && sim_text_contains(" pF"), "CHART: the capacitor's impedance, its resonance");
  shot("tool_rlc_chart_c");
  SIM_CHECK(sim_text_contains("9.49 MHz  167 \xCE\xA9  100 pF"), "the marker in the middle, 9.5 MHz: 167 ohm, 100 pF");
  for (int i = 0; i < 40; i++) sim_turn(+1);
  settle();
  SIM_CHECK(sim_text_contains(" nH"), "the marker past the resonance: a coil there");
  part(coil, 1e-12, 1e-6, 3);
  SIM_CHECK(!sim_text_shown("VALUE") && sim_text_contains("Self-resonance 159."), "another part: the chart follows");
  shot("tool_rlc_chart_l");
  part(res, 0, 3e-9, 47);
  shot("tool_rlc_chart_r");
  sim_tap(160, 200); settle();               // the keys back
  sim_tap(180, 455); settle();
  SIM_CHECK(sim_text_shown("RESISTOR") && sim_text_shown("CHART"), "VALUE: back to the reading");
  // The close sweep: a sharp resonance to 0.1 %
  part(cap, 47e-12, 9.1e-9, 0.1);            // 243.36 MHz
  SIM_CHECK(sim_text_contains("243.3 MHz") || sim_text_contains("243.4 MHz"), "the self-resonance to 0.1 MHz");

  // A range around the part's resonance only (383-483 MHz, as the owner's unit had): not called exact
  settings.range_lo = 383000000; settings.range_hi = 483000000;
  part(coil, 25e-12, 6.08e-9, 0.1);
  SIM_CHECK(sim_text_shown("COIL") && sim_text_contains("close to its self-resonance") && !sim_text_contains("Right to about"), "read near its resonance: says so, no error promised");
  fontset_use(NULL, F_COUNT);
  shot("tool_rlc_near_unit");                // with no font file, as that unit: the unit on the digits' line
  fonts_full();
  part(coil, 24e-12, 6.6e-9, 0.1);           // 400 MHz: nearer still
  SIM_CHECK(sim_text_contains("self-resonance is in this range") || sim_text_contains("close to its self-resonance"), "nearer still: no value called exact");
  settings.range_lo = settings.range_hi = 0;
  // S11 off by 0.005 everywhere: every value still within its stated error, no part misnamed
  sim_noise = 0.005;
  part(cap, 100e-12, 5e-9, 2);
  SIM_CHECK(sim_text_shown("CAPACITOR") && (sim_text_shown("100") || sim_text_shown("99.9") || sim_text_shown("99.8") || sim_text_shown("99.7") || sim_text_shown("99.6") || sim_text_shown("99.5") || sim_text_shown("101")), "100 pF with noise");
  shot("tool_rlc_noise");
  part(coil, 1e-12, 1e-6, 3);
  SIM_CHECK(sim_text_shown("COIL") && (sim_text_shown("1.00") || sim_text_shown("1.01") || sim_text_shown("999") || sim_text_shown("998") || sim_text_shown("997")), "1 uH with noise");
  part(nothing, 0, 0, 0);
  SIM_CHECK(sim_text_contains("Connect one part"), "nothing connected, with noise");
  sim_noise = 0; sim_component = NULL;
  sim_card_modules = false;
}

void scenario_tools(void) {
  printf("tools\n");
  sim_world_reset();
  placeholder_init();
  fonts_full();
  sim_add_cal("CAL00001.GVC", 1500000, 31000000, CAL_KIND_HF, config._band_mode, false);
  settings.last_band = 5;                    // 20m
  settings.range_lo = 1500000; settings.range_hi = 31000000;   // the tools' range: HF
  sim_cal_thru = true;

  // Coax Test: a 10 m line of 75 ohm, velocity factor 0.66
  sim_cable_m = 10; sim_cable_vf = 0.66; sim_cable_z0 = 75; sim_cable_end = 1;
  open_tool("COAX");
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Coax Test") && sim_text_shown("OPEN"), "Coax Test opens on OPEN");
  action();
  SIM_CHECK(sim_text_shown("SHORT") && sim_text_contains("Now short the far end"), "OPEN measured: SHORT next");
  sim_cable_end = -1;
  action();
  SIM_CHECK(sim_text_shown("Z0") && sim_text_contains("75.0") && sim_text_shown("LENGTH"), "SHORT: Z0 75 ohm");
  action();
  SIM_CHECK(screen_current() == &screen_keypad && sim_text_shown("Length, cm"), "LENGTH: the keypad, in cm");
  type("1000E");
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Velocity factor") && sim_text_shown("10.00 m") &&
            (sim_text_shown("0.64") || sim_text_shown("0.65") || sim_text_shown("0.66") || sim_text_shown("0.67")),
            "10 m typed: velocity factor 0.66, within the phase slope's accuracy on a 75 ohm line (0.64-0.67)");
  shot("tool_coax");
  sim_cable_m = 0; sim_cable_z0 = 0;

  // Loss/Gain: a 6 dB attenuator
  sim_port2 = SIM_P2_ATTEN; sim_p2_db = 6;
  open_tool("LOSS");
  SIM_CHECK(sim_text_shown("Loss/Gain") && sim_text_contains("between PORT 1 and PORT 2"), "Loss/Gain: what to connect");
  action();
  SIM_CHECK(sim_text_shown("BACK"), "the keys over the chart at first");
  sim_advance(1100); settle();
  SIM_CHECK(sim_text_shown("S21 dB") && sim_text_contains("The same over the whole range") && sim_text_contains("-6.00 dB"), "a 6 dB attenuator: 6 dB of loss, the chart");
  shot("tool_lossgain");

  // RANGE: the list with the range alone; what is set there is every tool's
  sim_tap(160, 200); settle();               // the keys back
  sim_tap(120, 455); settle();
  SIM_CHECK(screen_current() == &screen_chart_range && sim_text_shown("Range") && sim_text_shown("1.500 000 MHz") && !sim_text_shown("Bandwidth"), "RANGE: the range rows, not the chart's others");
  shot("tool_range");
  sim_tap(160, 455); settle();
  SIM_CHECK(screen_current() == &screen_module && sim_text_shown("Loss/Gain"), "BACK: Loss/Gain again");

  // Filter Check: a 5-pole low-pass at 16 MHz; HF, then the full range
  sim_port2 = SIM_P2_LOWPASS; sim_p2_f = 16e6;
  open_tool("FILT");
  action();
  shot("tool_filter_hf");
  SIM_CHECK(sim_text_shown("Low-pass") && (sim_text_contains("below 16.0") || sim_text_contains("below 15.9")) , "HF: a low-pass, its cut-off");
  SIM_CHECK(sim_text_shown("At half") && !sim_text_shown("At 2x"), "HF: twice the cut-off is past the range, not given");
  settings.range_lo = settings.range_hi = 0;                 // the full range, not calibrated yet
  action();
  SIM_CHECK(sim_text_contains("No calibration covers this range"), "the full range without its calibration: says so");
  sim_add_cal("FULL.GVC", 100000, 900000000, CAL_KIND_FULL, config._band_mode, false);
  action();
  SIM_CHECK(sim_text_shown("Low-pass") && sim_text_shown("At 2x") && sim_text_shown("At 3x") && sim_text_shown("0 dB") &&
            (sim_text_contains("below 16.0") || sim_text_contains("below 15.9")),
            "0.1-900 MHz: the same cut-off, and twice and three times it; half reads 0 dB, not -0");
  shot("tool_filter");
  // A band-pass 400 kHz wide at 14.1 MHz in the full range: 1 part in 2,250 of it
  sim_port2 = SIM_P2_BANDPASS; sim_p2_f = 14.1e6; sim_p2_bw = 0.4e6;
  action();
  shot("tool_filter_narrow");
  SIM_CHECK(sim_text_shown("Band-pass") && sim_text_contains("13.9") && sim_text_contains("14.3"), "a 400 kHz band-pass at 14.1 MHz found in 0.1-900 MHz, its edges placed");
  sim_p2_f = 433e6; sim_p2_bw = 20e6;
  action();
  shot("tool_filter_uhf");
  SIM_CHECK(sim_text_shown("Band-pass") && (sim_text_contains("423.") || sim_text_contains("422.")) && (sim_text_contains("443.") || sim_text_contains("442.")), "and one at 433 MHz");

  // Choke Check: a choke of 3 k ohm from 7 MHz
  sim_port2 = SIM_P2_CHOKE; sim_p2_z = 3000;
  open_tool("CHOK");
  action();
  SIM_CHECK(sim_text_shown("160m") && sim_text_shown("10m") && sim_text_contains("dB") && sim_text_contains("k\xCE\xA9"), "every HF band: dB and ohms");
  shot("tool_choke");

  rlc();                                     // needs no THRU, but the full range

  // Without the THRU step (scenario 5)
  sim_cal_thru = false;
  open_tool("LOSS");
  action();
  SIM_CHECK(sim_text_contains("needs a calibration with the THRU step"), "Loss/Gain without THRU: says it is needed");
  open_tool("CHOK");
  action();
  SIM_CHECK(sim_text_contains("needs a calibration with the THRU step"), "Choke Check without THRU: the same");
  shot("tool_nothru");
  sim_back(); settle();
  SIM_CHECK(screen_current() == &screen_menu && modrun_current() == NULL, "BACK: the menu, the module stopped");
}
