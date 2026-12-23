/* GrimoireVNA: the I2C bus to the clock generator and the codec (2026-12-23). GPL v3 or later. */
// See i2c.h. Written new; the bus timings are NanoVNA-D's (platform/hardware.h).
#include "i2c.h"
#ifndef I2C_TEST                       // tools/host_tests/test_i2c.c brings its own registers and clock
#include "ch.h"
#include "hal.h"
#include "nanovna.h"
#define REG(r)          (I2C1->r)
#define REG_SET(r, v)   (I2C1->r = (v))
#define NOW()           chVTGetSystemTimeX()
#define LIMIT           (MS2ST(1) + 1)
static void half_clock(void) { for (volatile int i = 0; i < 60; i++) ; }   // about 5 us

// A chip that was cut off in the middle of a byte holds the data line down until it has been clocked
// through it: the two pins by hand, up to nine clocks and a stop. PB8 is SCL, PB9 SDA
static void clock_out(void) {
  const uint32_t mode = GPIOB->MODER, type = GPIOB->OTYPER, scl = 1u << 8, sda = 1u << 9;
  GPIOB->BSRR = scl | sda;
  GPIOB->OTYPER = type | scl | sda;                              // open drain
  GPIOB->MODER = (mode & ~(0xFu << 16)) | (0x5u << 16);          // both outputs
  for (int i = 0; i < 9 && !(GPIOB->IDR & sda); i++) {
    GPIOB->BSRR = scl << 16; half_clock();
    GPIOB->BSRR = scl;       half_clock();
  }
  GPIOB->BSRR = scl << 16; half_clock();
  GPIOB->BSRR = sda << 16; half_clock();
  GPIOB->BSRR = scl;       half_clock();
  GPIOB->BSRR = sda;       half_clock();
  GPIOB->MODER = mode;
  GPIOB->OTYPER = type;
}
#endif

i2c_errors_t i2c_errors;
static uint8_t fast_errors;            // those at full speed: the codec not awake yet at the start is not the speed's doing

typedef enum { DONE, REFUSED, STUCK } result_t;
#define BAD     (I2C_ISR_NACKF | I2C_ISR_BERR | I2C_ISR_ARLO)
#define CLEAR   (I2C_ICR_NACKCF | I2C_ICR_STOPCF | I2C_ICR_BERRCF | I2C_ICR_ARLOCF | I2C_ICR_OVRCF)

// Until one of the flags is there (on) or gone (!on). The time is read before the flags: a thread put
// aside for longer than the limit still finds what came meanwhile
static bool wait(uint32_t flags, bool on) {
  const uint32_t t0 = NOW();
  for (;;) {
    bool late = (uint32_t)(NOW() - t0) > LIMIT;
    if (((REG(ISR) & flags) != 0) == on) return true;
    if (late) return false;
  }
}

// The end of an order: only now is the last byte known to have been taken
static result_t ended(void) {
  if (!wait(I2C_ISR_STOPF | BAD, true)) return STUCK;
  if (REG(ISR) & BAD) return REFUSED;
  REG_SET(ICR, CLEAR);
  return DONE;
}

static result_t sent(uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn) {
  const uint32_t to = (uint32_t)addr << 1;
  if (!wait(I2C_ISR_BUSY, false)) return STUCK;
  REG_SET(CR1, REG(CR1) | I2C_CR1_PE);
  REG_SET(ICR, CLEAR);
  if (wn) {
    REG_SET(CR2, to | (uint32_t)wn << 16 | I2C_CR2_START | (rn ? 0 : I2C_CR2_AUTOEND));
    for (size_t i = 0; i < wn; i++) {
      if (!wait(I2C_ISR_TXIS | BAD, true)) return STUCK;
      if (REG(ISR) & BAD) return REFUSED;
      REG_SET(TXDR, w[i]);
    }
    if (rn) {
      if (!wait(I2C_ISR_TC | BAD, true)) return STUCK;
      if (REG(ISR) & BAD) return REFUSED;
    }
  }
  if (rn) {
    REG_SET(CR2, to | (uint32_t)rn << 16 | I2C_CR2_RD_WRN | I2C_CR2_START | I2C_CR2_AUTOEND);
    for (size_t i = 0; i < rn; i++) {
      if (!wait(I2C_ISR_RXNE | BAD, true)) return STUCK;
      if (REG(ISR) & BAD) return REFUSED;
      r[i] = (uint8_t)REG(RXDR);
    }
  }
  return DONE;
}

static result_t once(uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn) {
  result_t e = sent(addr, w, wn, r, rn);
  return e == DONE ? ended() : e;
}

static void set_timings(uint32_t t) {
  REG_SET(CR1, 0);                     // off: also stops whatever it was doing
  (void)REG(CR1);
  REG_SET(TIMINGR, t);
  REG_SET(CR1, I2C_CR1_PE);
}

// What an error asks for: counted, the bus freed, the slow speed after too many
static void recover(result_t e) {
  uint16_t *n = e == STUCK ? &i2c_errors.stuck : &i2c_errors.refused;
  if (*n < 0xFFFF) (*n)++;
  uint32_t t = REG(TIMINGR);
  if (!i2c_errors.slow && t == STM32_I2C_TIMINGR && ++fast_errors >= I2C_SLOW_AFTER) {
    i2c_errors.slow = true;
    t = STM32_I2C_INIT_T;
  }
  REG_SET(CR1, 0);
  if (e == STUCK) clock_out();
  set_timings(t);
}

static bool order(uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn, int tries) {
  while (tries-- > 0) {
    result_t e = once(addr, w, wn, r, rn);
    if (e == DONE) return true;
    recover(e);
  }
  if (i2c_errors.failed < 0xFFFF) i2c_errors.failed++;
  return false;
}

// The last order while its end is still on the bus: the sweep has other work to do meanwhile
static struct { uint8_t n, addr, w[16]; } last;

bool i2c_finish(void) {
  if (!last.n) return true;
  uint8_t n = last.n;
  last.n = 0;
  result_t e = ended();
  if (e == DONE) return true;
  recover(e);
  order(last.addr, last.w, n, NULL, 0, I2C_TRIES - 1);
  return false;
}

bool i2c_transfer(uint8_t addr, const uint8_t *w, size_t wn) {
  i2c_finish();
  if (wn > sizeof last.w) return order(addr, w, wn, NULL, 0, I2C_TRIES);
  result_t e = sent(addr, w, wn, NULL, 0);
  if (e != DONE) { recover(e); return order(addr, w, wn, NULL, 0, I2C_TRIES - 1); }
  last.addr = addr;
  for (size_t i = 0; i < wn; i++) last.w[i] = w[i];
  last.n = (uint8_t)wn;
  return true;
}

bool i2c_receive(uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn) {
  i2c_finish();
  return order(addr, w, wn, r, rn, I2C_TRIES);
}

void i2c_start(void) {
#ifndef I2C_TEST
  rccEnableI2C1(FALSE);
#endif
  set_timings(STM32_I2C_INIT_T);
}
void i2c_full_speed(void) { i2c_finish(); if (!i2c_errors.slow) set_timings(STM32_I2C_TIMINGR); }

#ifdef I2C_SPEED_TEST
// Generator: the divider of an output its package does not have (registers 66..73). Codec: page 0's
// DAC volume (65), the DAC is off. `holds`: they keep a pattern at the slow speed, so they can judge
void i2c_speed_test(uint8_t chip, uint32_t t, int rounds, i2c_speed_t *o) {
  const uint8_t addr = chip ? 0x18 : 0x60, reg = chip ? 65 : 66, page0[2] = { 0, 0 };
  const int len = chip ? 1 : 8;
  i2c_finish();
  const uint32_t was = REG(TIMINGR);
  uint8_t keep[8], b[9], got[8], page = 0;
  *o = (i2c_speed_t){ 0 };
  set_timings(STM32_I2C_INIT_T);
  if (chip) { once(addr, page0, 1, &page, 1); once(addr, page0, 2, NULL, 0); }
  once(addr, &reg, 1, keep, (size_t)len);
  uint32_t x = 0x1234567;
  for (int k = -1; k < rounds; k++) {        // -1: all at the slow speed
    b[0] = reg;
    for (int i = 1; i <= len; i++) { x = x * 1664525u + 1013904223u; b[i] = (uint8_t)(x >> 24) & (chip ? 0x2F : 0xFF); }
    if (k >= 0) set_timings(t);
    uint32_t t0 = NOW();
    result_t e = once(addr, b, (size_t)len + 1, NULL, 0);
    o->ticks += NOW() - t0;
    if (e == STUCK) { o->stuck++; REG_SET(CR1, 0); clock_out(); } else if (e == REFUSED) o->no_answer++;
    set_timings(STM32_I2C_INIT_T);
    bool same = once(addr, &reg, 1, got, (size_t)len) == DONE;
    for (int i = 0; i < len; i++) if (got[i] != b[i + 1]) same = false;
    if (k < 0) { o->holds = same; o->ticks = 0; if (!same) break; continue; }
    if (e == DONE && !same) o->write_bad++;
    if (!same) once(addr, b, (size_t)len + 1, NULL, 0);          // right again, for the reading
    set_timings(t);
    e = once(addr, &reg, 1, got, (size_t)len);
    if (e == STUCK) { o->stuck++; REG_SET(CR1, 0); clock_out(); } else if (e == REFUSED) o->no_answer++;
    else for (int i = 0; i < len; i++) if (got[i] != b[i + 1]) { o->read_bad++; break; }
  }
  set_timings(STM32_I2C_INIT_T);
  b[0] = reg;
  for (int i = 0; i < len; i++) b[i + 1] = keep[i];
  once(addr, b, (size_t)len + 1, NULL, 0);
  if (chip) { const uint8_t back[2] = { 0, page }; once(addr, back, 2, NULL, 0); }
  set_timings(was);
}
#endif
