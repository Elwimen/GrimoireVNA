/* GrimoireVNA: the I2C bus to the clock generator and the codec (2026-12-23). GPL v3 or later. */
// Every point of a sweep sends both chips orders over it. An order is tried again when a chip does not
// answer or the bus sticks, and no wait is without an end: NanoVNA-D's driver waited for ever, and an
// H4 whose bus stuck now and then stopped measuring (DipStick issue 325). A unit that keeps having
// errors goes to the slow speed by itself, until it is switched off.
// The speeds: what NanoVNA-D calls 900 and 400 kHz. Its timings give at most 670 and 400, and orders
// took as long as at 535 and 345 on the owner's unit, whose codec makes errors from 1.4 times the full
// speed on, and none at 1.2 (tools/dev/i2c_speed.py, 2026-12-23).
#ifndef I2C_H
#define I2C_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
  uint16_t stuck;                      // the bus stayed busy, or nothing happened for a millisecond
  uint16_t refused;                    // a chip did not answer (NACK), or the bus reported an error
  uint16_t failed;                     // orders given up after I2C_TRIES tries: a chip did not get them
  bool     slow;                       // at the slow speed because of the errors
} i2c_errors_t;
extern i2c_errors_t i2c_errors;        // since power-on

#define I2C_TRIES       3
#define I2C_SLOW_AFTER  8              // errors at full speed, then the slow one

void i2c_start(void);                  // at the slow speed: the codec's first orders
void i2c_full_speed(void);
// Sends an order and comes back with its last byte still on its way. An error in that is seen, and the
// order sent again, by the next call or by i2c_finish(). false: given up
bool i2c_transfer(uint8_t addr, const uint8_t *w, size_t wn);
bool i2c_finish(void);                 // the last order has arrived; false: only now, or not at all (i2c_errors)
bool i2c_receive(uint8_t addr, const uint8_t *w, size_t wn, uint8_t *r, size_t rn);

#ifdef I2C_SPEED_TEST
// How fast the bus can go (make -C firmware I2C_SPEED_TEST=1, tools/dev/i2c_speed.py; owner, 2026-12-23): rounds of
// patterns written to registers of a chip that nothing uses and read back, each way once at timings t
// and once at the slow speed, without a second try
typedef struct { uint16_t write_bad, read_bad, no_answer, stuck; uint32_t ticks; bool holds; } i2c_speed_t;
void i2c_speed_test(uint8_t chip, uint32_t t, int rounds, i2c_speed_t *out);   // chip: 0 generator, 1 codec
#endif

#endif
