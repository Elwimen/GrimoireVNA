/* GrimoireVNA: the simulator's models of the H4 hardware behaviours that cause bugs (T035, constitution III). GPL v3 or later. */
// The real drivers (drivers/buttons.c, drivers/touch.c, drivers/si5351.c) and the real input
// glue (ui/input_hw.c) run on these models instead of ideal stand-ins:
//   - the jog's three lines interrupt on the press only (EXTI, rising edge): a release raises
//     nothing, so last_button goes stale unless someone waits for the release;
//   - the touch panel is read through the ADC; while the touch watchdog is armed, every sample
//     with a finger down interrupts; touch_check() disarms it and only touch_start_watchdog()
//     arms it again; reading the ADC while it is armed is a fault;
//   - the LCD and the SD card share SPI1: drawing while a file is open is a fault;
//   - the CCM cannot be reached by DMA: a buffer in the simulator's CCM section (GFX_CCM) handed
//     to a DMA transfer is a fault;
//   - each clock chip has its own band table: the chip setting selects the real table.
// Faults are counted; the simulator fails at the end if any happened outside a test that makes
// one on purpose.
#ifndef HW_QUIRKS_H
#define HW_QUIRKS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The hardware's time, in ms; it moves when the firmware sleeps or the simulator runs it
uint32_t hwq_now(void);
void hwq_advance(uint32_t ms);           // ms by ms: button edges, touch watchdog samples

void hwq_reset(void);                    // no finger, no button, the drivers settled; faults kept

// Physical input, from `after` ms on, for `hold` ms
void hwq_button(uint16_t mask, uint32_t after, uint32_t hold);   // BUTTON_UP, BUTTON_DOWN, BUTTON_PUSH
void hwq_finger(int lx, int ly, uint32_t after, uint32_t hold);  // landscape panel pixels
bool hwq_busy(void);                     // a button or the finger is down, or will be

// The touch watchdog (the ADC's analog watchdog on the Y line)
bool hwq_watchdog_armed(void);

// The shared SPI bus: a file is open from hwq_file_open() to hwq_file_close() (the card's file
// stand-ins call them); the LCD stand-in calls hwq_lcd_transfer() for each band it sends
extern void (*hwq_each_ms)(void);            // called as each millisecond goes by (the receiver's stream)
void hwq_file_open(void);
void hwq_file_close(void);
void hwq_lcd_transfer(void);

// DMA: every buffer a DMA stand-in sends or fills goes through here
void hwq_dma(const void *p, size_t n, const char *what);
bool hwq_in_ccm(const void *p, size_t n);
size_t hwq_ccm_size(void);               // bytes the firmware placed in the CCM section

// The clock chip (Settings): 0 Si5351, 1 MS5351, 2 SWC5351; the real band table and threshold
void hwq_set_chip(int mode);

// Faults seen so far
typedef struct { int adc_while_armed, bus_clash, dma_ccm; } hwq_faults_t;
extern hwq_faults_t hwq_faults;

#endif
