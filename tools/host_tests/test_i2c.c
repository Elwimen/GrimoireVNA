/* GrimoireVNA: host test of the I2C driver, firmware/drivers/i2c.c (2026-12-23). GPL v3 or later. */
// The driver on a model of the STM32's I2C and one chip on the bus that can refuse a byte, stick, or
// go silent: an order arrives whole and once, is tried again, is given up after three tries, and no
// wait is without an end; a unit with many errors goes to the slow speed and stays there.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// The registers' bits (RM0316, 28.7) and the two timings, as the driver sees them
#define I2C_CR1_PE 1u
#define I2C_CR2_RD_WRN (1u << 10)
#define I2C_CR2_START (1u << 13)
#define I2C_CR2_AUTOEND (1u << 25)
#define I2C_ISR_TXIS (1u << 1)
#define I2C_ISR_RXNE (1u << 2)
#define I2C_ISR_NACKF (1u << 4)
#define I2C_ISR_STOPF (1u << 5)
#define I2C_ISR_TC (1u << 6)
#define I2C_ISR_BERR (1u << 8)
#define I2C_ISR_ARLO (1u << 9)
#define I2C_ISR_BUSY (1u << 15)
#define I2C_ICR_NACKCF (1u << 4)
#define I2C_ICR_STOPCF (1u << 5)
#define I2C_ICR_BERRCF (1u << 8)
#define I2C_ICR_ARLOCF (1u << 9)
#define I2C_ICR_OVRCF (1u << 10)
#define STM32_I2C_INIT_T 400u
#define STM32_I2C_TIMINGR 900u
#define LIMIT 100

// The model. Faults: refuse_at: the byte that gets no answer (-1: none, 0: the address), for `faults`
// orders; hold: the data line held down until it is clocked out; silent: nothing happens after START
static uint32_t cr1, cr2, isr, timing, now;
static int n, nbytes, refuse_at = -1, faults, clocked;
static int hold, silent, starts;
static uint8_t got[16], taken[16];
static int taken_n, orders;            // the chip's last whole order, and how many it had

static uint32_t rd_ISR(void) { return isr | (hold ? I2C_ISR_BUSY : 0); }
static uint32_t rd_CR1(void) { return cr1; }
static uint32_t rd_TIMINGR(void) { return timing; }
static void stop(void) { isr = (isr & ~(I2C_ISR_BUSY | I2C_ISR_TXIS | I2C_ISR_TC)) | I2C_ISR_STOPF; }
static void refuse(void) { isr |= I2C_ISR_NACKF; stop(); if (--faults == 0) refuse_at = -1; }
static void wr_CR1(uint32_t v) { cr1 = v; if (!(v & I2C_CR1_PE)) isr = 0; }
static void wr_TIMINGR(uint32_t v) { timing = v; }
static void wr_ICR(uint32_t v) { isr &= ~v; }
static void wr_CR2(uint32_t v) {
  cr2 = v; starts++;
  if (silent) { if (--faults == 0) silent = 0; return; }
  isr = (isr | I2C_ISR_BUSY) & ~(uint32_t)I2C_ISR_TC;
  nbytes = (int)(v >> 16 & 0xFF);
  if (refuse_at == 0) { refuse(); return; }
  if (v & I2C_CR2_RD_WRN) isr |= I2C_ISR_RXNE;
  else { n = 0; isr |= I2C_ISR_TXIS; }
}
static void wr_TXDR(uint32_t v) {
  isr &= ~(uint32_t)I2C_ISR_TXIS;
  got[n++] = (uint8_t)v;
  if (refuse_at == n) { refuse(); return; }
  if (n < nbytes) isr |= I2C_ISR_TXIS;
  else {
    memcpy(taken, got, sizeof taken); taken_n = n; orders++;
    if (cr2 & I2C_CR2_AUTOEND) stop(); else isr |= I2C_ISR_TC;
  }
}
static uint32_t rd_RXDR(void) { if (--nbytes == 0) { isr &= ~(uint32_t)I2C_ISR_RXNE; stop(); } return (uint32_t)(0xA0 + nbytes); }
#define REG(r) rd_##r()
#define REG_SET(r, v) wr_##r(v)
#define NOW() (now++)
static void clock_out(void) { clocked++; hold = 0; }
#define I2C_TEST
#include "i2c.c"

static int fails;
#define CHECK(cond, ...) do { int ok_ = (cond); printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
static const uint8_t msg[5] = { 1, 2, 3, 4, 5 };
static int whole(void) { return taken_n == 5 && !memcmp(taken, msg, 5); }
static void fresh(void) {
  memset(&i2c_errors, 0, sizeof i2c_errors); fast_errors = 0;
  cr1 = isr = 0; refuse_at = -1; faults = hold = silent = starts = clocked = orders = taken_n = 0;
  i2c_start(); i2c_full_speed();
}

// An order and its end
static bool send(uint8_t a, const uint8_t *w, size_t k) { uint16_t f = i2c_errors.failed; i2c_transfer(a, w, k); i2c_finish(); return i2c_errors.failed == f; }

int main(void) {
  fresh();
  CHECK(send(0x60, msg, 5) && whole() && orders == 1 && starts == 1 && !i2c_errors.refused && !i2c_errors.stuck, "an order arrives whole, once");
  CHECK((cr2 & 0x3FF) == 0xC0, "at the chip's address");
  uint8_t r[3];
  CHECK(i2c_receive(0x60, msg, 1, r, 3) && r[0] == 0xA2 && r[2] == 0xA0, "and an answer is read");
  for (int at = 0; at <= 5; at++) {
    fresh(); refuse_at = at; faults = 1;
    CHECK(send(0x60, msg, 5) && whole() && i2c_errors.refused == 1 && !i2c_errors.failed && starts == 2, "%s %d refused once: tried again, whole", at ? "byte" : "the address, byte", at);
  }
  const uint8_t other[2] = { 9, 8 };
  fresh(); refuse_at = 5; faults = 1; i2c_transfer(0x60, msg, 5);
  CHECK(orders == 0 && !i2c_errors.refused, "a last byte refused: not seen yet when i2c_transfer() is back");
  i2c_transfer(0x60, other, 2);
  CHECK(orders == 2 && taken[0] == 9 && i2c_errors.refused == 1, "the next order first sends it again, then goes itself");
  CHECK(i2c_finish(), "whose end is clean");
  fresh(); refuse_at = 5; faults = 1; i2c_transfer(0x60, msg, 5);
  CHECK(!i2c_finish() && whole() && i2c_finish(), "or i2c_finish() does, and says that it is late");
  fresh(); refuse_at = 0; faults = 99;
  CHECK(!send(0x60, msg, 5) && starts == I2C_TRIES && i2c_errors.failed == 1 && i2c_errors.refused == 3, "no chip there: given up after three tries, and says so");
  fresh(); hold = 1; now = 0;
  CHECK(send(0x60, msg, 5) && whole() && clocked == 1 && i2c_errors.stuck == 1 && now < 300, "a bus held down is clocked free, and the order goes through");
  fresh(); silent = 1; faults = 1; now = 0;
  CHECK(send(0x60, msg, 5) && whole() && i2c_errors.stuck == 1 && now < 300, "a start that nothing follows: not waited for without an end");
  fresh(); silent = 1; faults = 99; now = 0;
  CHECK(!send(0x60, msg, 5) && i2c_errors.failed == 1 && now < 1000, "silent for good: given up (%u ticks)", now);
  fresh(); silent = 1; faults = 1;
  CHECK(i2c_receive(0x60, msg, 1, r, 3) && r[2] == 0xA0, "the same when reading");

  fresh();
  CHECK(timing == STM32_I2C_TIMINGR, "at full speed");
  for (int i = 0; i < I2C_SLOW_AFTER - 1; i++) { refuse_at = 2; faults = 1; send(0x60, msg, 5); }
  CHECK(timing == STM32_I2C_TIMINGR && !i2c_errors.slow, "still, after %d errors", I2C_SLOW_AFTER - 1);
  refuse_at = 2; faults = 1;
  CHECK(send(0x60, msg, 5) && whole() && timing == STM32_I2C_INIT_T && i2c_errors.slow, "the next one: slow from there on");
  i2c_full_speed();
  CHECK(timing == STM32_I2C_INIT_T, "and it stays so");
  fresh(); i2c_start();
  for (int i = 0; i < 20; i++) { refuse_at = 1; faults = 1; send(0x18, msg, 2); }
  i2c_full_speed(); refuse_at = 1; faults = 1; send(0x18, msg, 2);
  CHECK(!i2c_errors.slow && timing == STM32_I2C_TIMINGR && i2c_errors.refused == 21, "errors at the slow speed do not count against the full one");
  printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
