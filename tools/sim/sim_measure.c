/* GrimoireVNA: the simulator's measuring, measure/measure.h on a simulated antenna (T047). GPL v3 or later. */
// What screens measure with: the sweep settings (as measure/sweep.c keeps them, in current_props),
// a sweep that completes on every pass of the main loop (sim.c), and S11 from a simulated antenna
// on PORT 1: Z = 59 + j140 (f - 14.074 MHz) ohms, the 20 m dipole of the design canvas. The
// calibration state is chosen as the unit chooses it (measure/calsel.c over the card's list below),
// or sim_cal when a scenario sets it (0..2).
#include <complex.h>
#include <math.h>
#include "ch.h"
#include "nanovna.h"
#include "measure.h"
#include "calsel.h"
#include "sim.h"

bool sim_fresh;
pixel_t background_color;                   // the progress line of a slow sweep (measure_progress) goes to the LCD directly:
void lcd_fill(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }   // seen in Renode only

static calsel_choice_t choose(freq_t lo, freq_t hi);
static int sim_band_chosen = -1;            // choose(): the band file it took, or -1
measure_cal_t measure_cal_state(void) { return sim_cal >= 0 ? (measure_cal_t)sim_cal : (measure_cal_t)choose(frequency0, frequency1).state; }
bool measure_cal_covers(freq_t lo, freq_t hi) { return sim_cal >= 0 ? sim_cal > 0 : choose(lo, hi).index >= 0; }

void measure_set_range(freq_t lo, freq_t hi, uint16_t points) {
  if (points < MEASURE_POINTS_MIN) points = MEASURE_POINTS_MIN;
  if (points > MEASURE_POINTS_MAX) points = MEASURE_POINTS_MAX;
  sweep_points = points;
  frequency0 = lo;
  frequency1 = hi ? hi : lo;
  sim_fresh = false;                       // update_frequencies()
}
void set_bandwidth(uint16_t bw) { config._bandwidth = bw & 0x1FF; }
uint32_t get_bandwidth_frequency(uint16_t bw) { return (AUDIO_ADC_FREQ / AUDIO_SAMPLES_COUNT) / (bw + 1); }   // as measure/sweep.c
bool measure_fresh(void) { return sim_fresh; }
// A blocking sweep (a module's api->sweep, Multi-band Scan): the points come from the models below
int sim_sweeps;
int measure_sweep(freq_t lo, freq_t hi, uint16_t points) {
  measure_set_range(lo, hi, points);
  sim_fresh = true; sim_sweeps++;
  return sweep_points;
}
uint16_t measure_points(void) { return sweep_points; }
freq_t measure_freq(int i) { return (uint32_t)i < sweep_points ? getFrequency((uint16_t)i) : 0; }

double sim_load_r;                         // > 0: a plain resistance on the port (a dummy load) instead of the antenna
double complex (*sim_component)(double f);   // set: a part on the port instead (RLC Meter)
double sim_noise;                          // S11 off by up to this, differently at each point
double complex sim_antenna_z(freq_t f) { return sim_component ? sim_component(f) : sim_load_r > 0 ? sim_load_r : 59.0 + I * 140.0 * (f / 1e6 - 14.074); }

// A coax cable on PORT 1 in place of the antenna (Cable Check, Coax Test): its length (m, > 0: on),
// velocity factor, loss (dB per 100 m at 10 MHz, rising as sqrt f) and far end (+1 open, -1 short,
// 0 matched); or, with sim_cable_z0 > 0, a loss-free line of that Z0 (Coax Test's Z0)
double sim_cable_m, sim_cable_vf = 0.66, sim_cable_db100 = 4.6, sim_cable_z0;
int sim_cable_end = 1;

void measure_s11(int i, float *re, float *im) {
  if ((uint32_t)i >= sweep_points) { *re = *im = 0; return; }
  double f = getFrequency((uint16_t)i);
  if (sim_cable_m > 0) {
    double beta = 2 * M_PI * f / (sim_cable_vf * 299792458.0);
    if (sim_cable_z0 > 0) {                     // loss-free line of Z0: Zin = -j Z0 cot(bl) open, j Z0 tan(bl) shorted
      double bl = beta * sim_cable_m, zi = sim_cable_end > 0 ? -sim_cable_z0 / tan(bl) : sim_cable_z0 * tan(bl);
      double complex g = (I * zi - 50) / (I * zi + 50);
      *re = (float)creal(g); *im = (float)cimag(g);
      return;
    }
    double alpha = sim_cable_db100 * sqrt(f / 10e6) / 100.0 / 8.685889638;
    double complex g = sim_cable_end * cexp(-2 * (alpha + I * beta) * sim_cable_m);
    *re = (float)creal(g); *im = (float)cimag(g);
    return;
  }
  double complex z = sim_antenna_z(f), g = (z - 50) / (z + 50);
  if (sim_noise > 0) g += sim_noise * cexp(I * 2.4 * (i * i + i + f / 1e6));
  *re = (float)creal(g); *im = (float)cimag(g);
}
// What is between PORT 1 and PORT 2 (Loss/Gain, Filter Check, Choke Check): SIM_P2_* and its values
int sim_port2;                              // SIM_P2_NONE: nothing connected
double sim_p2_db = 6, sim_p2_f = 14e6, sim_p2_bw = 1e6, sim_p2_z = 3000;
void measure_s21(int i, float *re, float *im) {
  if ((uint32_t)i >= sweep_points) { *re = *im = 0; return; }
  double f = getFrequency((uint16_t)i), ph = -2 * M_PI * f * 2e-9;   // a short cable's delay
  double complex t;
  switch (sim_port2) {
    case SIM_P2_THRU:  t = 0.99; break;
    case SIM_P2_ATTEN: t = pow(10, -sim_p2_db / 20); break;
    case SIM_P2_LOWPASS: {                  // a 5-pole Butterworth low-pass, cut-off sim_p2_f
      double x = f / sim_p2_f; t = 1 / sqrt(1 + pow(x, 10)); break; }
    case SIM_P2_BANDPASS: {                 // a 3-pole band-pass at sim_p2_f, sim_p2_bw wide (3 dB)
      double x = (f / sim_p2_f - sim_p2_f / f) * sim_p2_f / sim_p2_bw; t = 0.9 / sqrt(1 + pow(x, 6)); break; }
    case SIM_P2_CHOKE: {                    // a choke between the centre pins: Z in series in a 100 ohm loop,
      double complex z = sim_p2_z * (f / 7e6 < 1 ? f / 7e6 : 1) + I * 300.0;   // rising to sim_p2_z from 7 MHz
      t = 100 / (100 + z); break; }
    case SIM_P2_CRYSTAL: {                  // 10 MHz: 10 ohm, 20 mH, fs 9.998 MHz; 4 pF across it
      double w = 2 * M_PI * f, ws = 2 * M_PI * 9.998e6;
      double complex zm = 10 + I * (w * 20e-3 - ws * ws * 20e-3 / w), y = 1 / zm + I * w * 4e-12;
      t = 100 / (100 + 1 / y); ph = 0; break; }
    default:           t = 1e-5;            // nothing: the leakage between the ports
  }
  t *= cexp(I * ph);
  *re = (float)creal(t); *im = (float)cimag(t);
}

// On the unit vna_sqrtf is the FPU's vsqrt (measure/vna_math.h), correctly rounded as sqrtf is;
// vna_math.c's software one is for units without an FPU (and shifts a negative exponent on a PC)
float vna_sqrtf(float x) { return sqrtf(x); }
float vna_atan2f_deg(float y, float x) { return atan2f(y, x) * (180.0f / 3.14159265358979f); }
float vna_log10f_x_10(float x) { return 10.0f * log10f(x); }
float vna_atan2f(float y, float x) { return atan2f(y, x); }

//------------------------------------------------------------------------------
// The card's calibrations (measure/calstore.h) and the wizard's unit (calwizard.h), T046
//------------------------------------------------------------------------------
#include <string.h>
#include "calstore.h"
#include "calwizard.h"
#include "calsel.h"

bool sim_card = true;
calfile_entry_t sim_cals[CALSTORE_MAX];
int sim_n_cals, sim_saves, sim_holds, sim_part = -1;   // sim_part: what is on PORT 1, -1 the right part for the step

void calfiles_unit_id(uint8_t id[12]) { for (int i = 0; i < 12; i++) id[i] = (uint8_t)(i + 1); }
int  calstore_list(const calfile_entry_t **l) { *l = sim_cals; return sim_card ? sim_n_cals : CALFILES_NO_CARD; }
void calstore_scan(bool cleanup) { (void)cleanup; if (usbdrive_on) sim_drive_card_use++; }
int  calstore_in_use(void) { return -1; }
int  calstore_delete(int i) {
  if (!sim_card || i < 0 || i >= sim_n_cals) return CALFILES_BAD;
  memmove(&sim_cals[i], &sim_cals[i + 1], sizeof sim_cals[0] * (size_t)(sim_n_cals - i - 1));
  sim_n_cals--;
  return CALFILES_OK;
}

// A calibration file as the wizard would have saved it (other unit: id + 100, chip as given)
void sim_add_cal(const char *name, uint32_t lo, uint32_t hi, uint8_t kind, uint8_t chip, bool other_unit) {
  calfile_entry_t *e = &sim_cals[sim_n_cals++];
  memset(e, 0, sizeof *e);
  strcpy(e->name, name);
  e->head.lo = lo; e->head.hi = hi; e->head.points = 201; e->head.steps = 0x07; e->head.kind = kind;
  e->head.clock_chip = chip; e->head.made_at = 0x5B93A500u;           // 2025-12-19 20:40
  calfiles_unit_id(e->head.unit_id);
  if (other_unit) e->head.unit_id[0] = 100;
  e->readable = true;
}

// The parts, as a unit with an ideal bridge reads them
static float raw[4][SWEEP_POINTS_MAX][2];
static uint32_t w_lo, w_hi;
static void w_set_range(uint32_t lo, uint32_t hi) { w_lo = lo; w_hi = hi; measure_set_range(lo, hi, SWEEP_POINTS_MAX); }
static void w_reset(void) {}
static void w_collect(uint8_t step) {
  int part = sim_part >= 0 ? sim_part : step;                            // CALW_OPEN, SHORT, LOAD, THRU
  for (int i = 0; i < SWEEP_POINTS_MAX; i++) {
    double f = w_lo + (double)(w_hi - w_lo) * i / (SWEEP_POINTS_MAX - 1);
    double complex g = part == CALW_OPEN ? 1 : part == CALW_SHORT ? -1 : 0;
    double complex v = 0.93 * g * cexp(-I * 2 * M_PI * f * 1.2e-9) + 0.02;
    raw[step][i][0] = (float)creal(v); raw[step][i][1] = (float)cimag(v);
  }
}
static const float (*w_raw(uint8_t step))[2] { return (const float (*)[2])raw[step]; }
static int w_points(void) { return SWEEP_POINTS_MAX; }
static void w_compute(void) {}
static int w_save(uint8_t kind) {
  if (sim_vbat > 0 && sim_vbat < 3300) return CALFILES_LOW_BATTERY;   // as drivers/battery.c battery_save_ok()
  if (!sim_card) return CALFILES_NO_CARD;
  for (int i = 0; i < sim_n_cals; i++)
    if (sim_cals[i].head.kind == kind && sim_cals[i].head.lo == w_lo && sim_cals[i].head.hi == w_hi && sim_cals[i].head.unit_id[0] == 1) calstore_delete(i);
  char name[16];
  snprintf(name, sizeof name, "CAL%05d.GVC", ++sim_saves);
  sim_add_cal(name, w_lo, w_hi, kind, config._band_mode, false);
  return CALFILES_OK;
}
static void w_hold(bool on) { sim_holds += on ? 1 : -1; }
const calw_ops_t calw_unit_ops = { w_set_range, w_reset, w_collect, w_raw, w_points, w_compute, w_save, w_hold };

//------------------------------------------------------------------------------
// Band calibrations and bulk calibration (calbulk.h), as measure/calstore.c has them: which bands
// have a file, its range and chip; the run's readings in memory
//------------------------------------------------------------------------------
#include "calbulk.h"
#include "bands.h"
#include "settings.h"
uint32_t sim_bands;                         // band files on the card
static uint8_t sim_band_chip[32];
static float spool[CALB_MAX][4][SWEEP_POINTS_MAX][2];
static uint32_t spool_have;                 // bit k * 4 + step... the run's band k, step kept (k < 8 checked)
int sim_spool_fail = -1;                    // > 0: this many spool writes, then the card fails one
void (*calb_unit_progress)(void);
uint32_t calstore_bands(void) { return sim_card ? sim_bands : 0; }
int calstore_bands_delete(void) { sim_bands = 0; return CALFILES_OK; }
static bool sim_band_range(int b, uint32_t *lo, uint32_t *hi) {
  freq_t l = band_lo(b, settings.itu_region), h = band_hi(b, settings.itu_region), sl, sh;
  if (!l || h <= l) return false;
  band_sweep_edges(l, h, FREQUENCY_MIN, FREQUENCY_MAX, &sl, &sh);
  *lo = sl; *hi = sh;
  return true;
}
static float (*b_raw(uint8_t step))[2] { return raw[step]; }
static int b_put(int k, uint8_t step) {
  if (!sim_card || sim_spool_fail == 0) { sim_spool_fail = -1; return CALFILES_IO; }
  if (sim_spool_fail > 0) sim_spool_fail--;
  memcpy(spool[k][step], raw[step], sizeof raw[step]);
  return CALFILES_OK;
}
static int b_get(int k, uint8_t step) { if (!sim_card) return CALFILES_IO; memcpy(raw[step], spool[k][step], sizeof raw[step]); return CALFILES_OK; }
static void b_drop(void) { spool_have = 0; }
static int b_compute_save(uint8_t b, uint32_t lo, uint32_t hi, uint8_t steps) {
  (void)lo; (void)hi; (void)steps;
  if (sim_vbat > 0 && sim_vbat < 3300) return CALFILES_LOW_BATTERY;
  if (!sim_card) return CALFILES_NO_CARD;
  sim_bands |= 1u << b;
  sim_band_chip[b] = config._band_mode;
  sim_saves++;
  return CALFILES_OK;
}
static void b_progress(void) { if (calb_unit_progress) calb_unit_progress(); }
const calb_ops_t calb_unit_ops = { sim_band_range, w_set_range, w_collect, b_raw, w_points, b_put, b_get, b_drop,
                                   b_compute_save, w_hold, b_progress };

// The full range in parts (calb_full_ops): one file on the card when the last part is saved
int sim_full_parts;                         // parts saved so far in this run; -1: the ranges did not join up
static bool f_range(int k, uint32_t *lo, uint32_t *hi) {
  if (k >= CALW_PARTS) return false;
  const calw_range_t *r = &calw_ranges[CALW_FULL];
  *lo = calsel_point_freq(r->lo, r->hi, CALW_FULL_POINTS, (uint16_t)(k * CALW_PART));
  *hi = calsel_point_freq(r->lo, r->hi, CALW_FULL_POINTS, (uint16_t)((k + 1) * CALW_PART));
  return true;
}
static int f_compute_save(uint8_t k, uint32_t lo, uint32_t hi, uint8_t steps) {
  static uint32_t end;
  (void)steps;
  if (sim_vbat > 0 && sim_vbat < 3300) return CALFILES_LOW_BATTERY;
  if (!sim_card) return CALFILES_NO_CARD;
  if (k == 0) sim_full_parts = 0;
  if (k && lo != end) sim_full_parts = -1;
  if (sim_full_parts < 0) return CALFILES_BAD;
  end = hi; sim_full_parts++;
  if (k == CALW_PARTS - 1) {
    sim_add_cal(CALFILES_FULL, calw_ranges[CALW_FULL].lo, hi, CAL_KIND_FULL, config._band_mode, false);
    sim_saves++;
  }
  return CALFILES_OK;
}
const calb_ops_t calb_full_ops = { f_range, w_set_range, w_collect, b_raw, w_points, b_put, b_get, b_drop,
                                   f_compute_save, w_hold, b_progress };

// As measure/calstore.c chooses: the card's calibrations through calsel_choose(), and the band file
// that covers the sweep as one more
static calsel_choice_t choose(freq_t lo, freq_t hi) {
  calsel_cal_t c[CALSTORE_MAX + 1];
  calsel_unit_t u = { sim_card, { 0 }, config._band_mode };
  calfiles_unit_id(u.unit_id);
  for (int i = 0; i < sim_n_cals; i++) {
    const calfile_head_t *h = &sim_cals[i].head;
    c[i] = (calsel_cal_t){ h->lo, h->hi, h->points, h->steps, h->kind, h->clock_chip, { 0 }, sim_cals[i].readable };
    memcpy(c[i].unit_id, h->unit_id, 12);
  }
  int n = sim_n_cals, best = -1;
  uint32_t bw = 0;
  for (int b = 0; b < 32; b++) {
    uint32_t l, h;
    if (!(calstore_bands() & (1u << b)) || !sim_band_range(b, &l, &h) || l > lo || h < hi) continue;
    if (best < 0 || h - l < bw) { best = b; bw = h - l; }
  }
  if (best >= 0) {
    c[n] = (calsel_cal_t){ 0, 0, SWEEP_POINTS_MAX, CAL_STEPS_NEEDED, CAL_KIND_BAND, sim_band_chip[best], { 0 }, true };
    sim_band_range(best, &c[n].lo, &c[n].hi);
    memcpy(c[n].unit_id, u.unit_id, 12);
    n++;
  }
  sim_band_chosen = -1;
  calsel_choice_t r = calsel_choose(c, n, lo, hi, &u);
  if (best >= 0 && r.index == n - 1) sim_band_chosen = best;
  return r;
}
bool sim_cal_thru;                          // the calibrations were made with the THRU step
uint8_t measure_cal_steps(void) { return measure_cal_state() == MEASURE_CAL_NONE ? 0 : sim_cal_thru ? 0x0F : 0x07; }

measure_cal_t measure_cal_for(freq_t lo, freq_t hi, uint8_t *kind) {
  calsel_choice_t r = choose(lo, hi);
  if (kind) *kind = sim_band_chosen >= 0 ? CAL_KIND_BAND : r.index >= 0 ? sim_cals[r.index].head.kind : 0;
  return r.index >= 0 ? (measure_cal_t)r.state : MEASURE_CAL_NONE;
}

//------------------------------------------------------------------------------
// Settings (T048, T050): the clock chip, saving the settings record, update mode
//------------------------------------------------------------------------------
#include "dfu.h"
// platform/chip.c: the chip of the owner's unit
#include "chip.h"
uint16_t chip_flash_kb(void) { return 128; }
chip_ram_t sim_high_ram = CHIP_RAM_OK;
chip_ram_t chip_ram_high(void) { return sim_high_ram; }
void chip_ram_text(char *s, int size) { snprintf(s, (size_t)size, "40 KB (tested, 32 rated)"); }   // the longest text it can be
int sim_config_saves, sim_dfu;
// storage/settings.c's record, as a fresh unit has it (sim_world_reset)
#include "settings.h"
#include "results.h"
#define SIM_RESULTS 24
extern result_t sim_results[SIM_RESULTS];
extern int sim_n_results;
settings_t settings;
void sim_settings_reset(void) { memset(&settings, 0, sizeof settings); settings.itu_region = 1; settings.last_band = 0xFF; settings.keys_hide = SETTINGS_KEYS_BOTH; settings.keys_delay = 10; settings.hold_time = 5; memcpy(settings.tools, TOOLS_DEFAULT, sizeof settings.tools); }
void hwq_set_chip(int mode);
void measure_set_chip(uint8_t chip) { if (chip <= 2) hwq_set_chip(chip); }   // band table and threshold (sim_si5351.c)
int config_save(void) {                     // storage/settings.c: refused when the battery is too low (T049)
  if (sim_vbat > 0 && sim_vbat < 3300) return -1;
  sim_config_saves++;
  return 0;
}
void dfu_enter(void) { sim_dfu++; }         // the unit would jump into the bootloader here

//------------------------------------------------------------------------------
// Saved results (storage/results.h, T063): a card that keeps them in memory
//------------------------------------------------------------------------------
result_t sim_results[SIM_RESULTS];
int sim_n_results;
uint32_t get_fattime(void) { return 0x5B946A80u; }   // 2025-12-20 13:20
int results_cleanup(void) { return sim_card ? 0 : RESULTS_NO_CARD; }
int results_numbers(uint32_t *out, int max) {
  if (!sim_card) return RESULTS_NO_CARD;
  int n = 0;
  for (int i = sim_n_results - 1; i >= 0 && n < max; i--) out[n++] = sim_results[i].seq;   // kept oldest first
  return n;
}
int results_read(uint32_t seq, result_t *r) {
  if (!sim_card) return RESULTS_NO_CARD;
  for (int i = 0; i < sim_n_results; i++) if (sim_results[i].seq == seq) { *r = sim_results[i]; return RESULTS_OK; }
  return RESULTS_BAD;
}
int results_save(result_t *r) {
  if (sim_vbat > 0 && sim_vbat < 3300) return RESULTS_LOW_BATTERY;
  if (!sim_card) return RESULTS_NO_CARD;
  if (sim_n_results == SIM_RESULTS) return RESULTS_IO;
  r->seq = sim_n_results ? sim_results[sim_n_results - 1].seq + 1 : 1;
  sim_results[sim_n_results++] = *r;
  return RESULTS_OK;
}
int results_delete(uint32_t seq) {
  for (int i = 0; i < sim_n_results; i++)
    if (sim_results[i].seq == seq) { memmove(&sim_results[i], &sim_results[i + 1], (size_t)(sim_n_results - i - 1) * sizeof sim_results[0]); sim_n_results--; return RESULTS_OK; }
  return RESULTS_IO;
}
