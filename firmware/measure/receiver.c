/* GrimoireVNA: the receiver alone, for signals from outside (Counter; owner, 2026-12-29). GPL v3 or later. */
// See receiver.h. In part B (platform/h4.ld): only the sweep thread calls it, after partb_check().
#include "ch.h"
#include "nanovna.h"
#include "si5351.h"
#include "receiver.h"
#include "demod.h"
#include "stream.h"
#include "measure.h"
#include "input_hw.h"

void (*volatile receiver_tap)(const int16_t *stereo);
static bool on;
static uint8_t now_port, now_gain;

// The capture under way, shared with the interrupt
static struct { int16_t *raw; float *iq; volatile int left; int skip, buffers, k, chan; int32_t i, q; } cap;

static bool giving;                          // PORT 1's signal alone instead (source_set)
bool receiver_on(void) { return on || giving; }
static void source_end(void) {
  if (giving) { si5351_source_key(true); si5351_receiver_end(); }
  giving = false;
}

uint32_t receiver_tune(uint32_t lo, int port, int gain, uint32_t *uhz) {
  source_end();
  if (!lo) {
    if (!on) return 0;
    receiver_stream(0, 0, NULL);
    on = false;
    tlv320aic3204_set_gain(0, 0);
    si5351_receiver_end();
    return 0;
  }
  if (lo < RECEIVER_LO_MIN || lo > RECEIVER_LO_MAX) return 0;
  if (!on || now_port != port) { tlv320aic3204_select(port == 2 ? 1 : 0); now_port = (uint8_t)port; }
  if (!on || now_gain != gain) { tlv320aic3204_set_gain(gain, gain); now_gain = (uint8_t)gain; }
  on = true;
  return si5351_receiver_lo(lo, uhz);
}

static void tap_raw(const int16_t *p) {
  if (cap.skip) { cap.skip--; return; }
  p += cap.chan;
  for (int i = 0; i < RECEIVER_BUF && cap.left; i++, p += 2) { *cap.raw++ = *p; cap.left--; }
  if (!cap.left) receiver_tap = NULL;
}

// 12 kHz at 192 kHz: 16 samples a turn, three turns a buffer, so what does not turn (DC) adds up to nothing
static const int16_t cos16[16] = { 16384, 15137, 11585, 6270, 0, -6270, -11585, -15137, -16384, -15137, -11585, -6270, 0, 6270, 11585, 15137 };
static void tap_iq(const int16_t *p) {
  if (cap.skip) { cap.skip--; return; }
  p += cap.chan;
  int32_t a = 0, b = 0;
  for (int i = 0; i < RECEIVER_BUF; i++, p += 2) {
    a += (*p * cos16[i & 15]) >> 5;
    b -= (*p * cos16[(i + 12) & 15]) >> 5;      // sin(x) = cos(x - 90 degrees)
  }
  cap.i += a >> 8; cap.q += b >> 8;
  if (++cap.k < cap.buffers) return;
  float s = 1.0f / (RECEIVER_BUF * cap.buffers);
  *cap.iq++ = (float)cap.i * s; *cap.iq++ = (float)cap.q * s;
  cap.k = 0; cap.i = cap.q = 0;
  if (--cap.left == 0) receiver_tap = NULL;
}

static int run(void (*tap)(const int16_t *), int n, int skip) {
  if (!on || n <= 0) return 0;
  cap.left = n; cap.skip = skip; cap.k = 0; cap.i = cap.q = 0;
  cap.chan = now_port ? 1 : 0;               // left: the reference mixer; right: the port's
  receiver_tap = tap;
  while (receiver_tap && !operation_requested && !ui_hold_due()) { __WFI(); }
  receiver_tap = NULL;
  return n - cap.left;
}
int receiver_samples(int16_t *dst, int n, int skip) { cap.raw = dst; return run(tap_raw, n, skip); }
int receiver_iq(float *dst, int n, int buffers, int skip) { cap.iq = dst; cap.buffers = buffers < 1 ? 1 : buffers; return run(tap_iq, n, skip); }

static demod_t dem;
static void tap_demod(const int16_t *p) {
  if (demod_feed(&dem, p + cap.chan, 2, vna_atan2f)) { cap.left = 0; receiver_tap = NULL; }
}
int receiver_demod(float *dst, int n, int every, int skip) {
  dem.sum = dem.amp = 0; dem.k = 0;
  dem.dst = dst; dem.left = n; dem.every = every < 1 ? 1 : every; dem.skip = skip < 1 ? 1 : skip;
  return run(tap_demod, n, 0) ? n : 0;       // all of them, or a key came
}

//------------------------------------------------------------------------------
// The stream: the interrupt puts the samples by, 4 ms of them at the most, a thread works on them
//------------------------------------------------------------------------------
#define AHEAD 4
typedef struct { stream_t s; int16_t in[AHEAD][STREAM_IN]; } room_t;
_Static_assert(sizeof(room_t) <= sizeof measured, "the stream works in the sweep's room, idle while the receiver is on");
#define ROOM ((room_t *)(void *)&measured[0][0][0])
// The samples as they are (rate 192,000): nothing is worked out here, so all the room is for them, 8 ms
#define AHEAD_RAW 8
_Static_assert(AHEAD_RAW * STREAM_IN * 2 <= sizeof measured, "8 ms fit");
static uint8_t stream_raw; static uint32_t stream_ahead = AHEAD;
static int16_t *stream_ms(uint32_t at) { return stream_raw ? (int16_t *)(void *)&measured[0][0][0] + at % AHEAD_RAW * STREAM_IN : ROOM->in[at % AHEAD]; }
static THD_WORKING_AREA(waStream, 768);
static thread_reference_t stream_waits;
static void (*volatile stream_block)(float *iq, int n);
static volatile uint32_t put_at, done_at, stream_lost;   // milliseconds: put by, worked on, lost
static uint8_t stream_quarter;
static bool stream_there;

static void tap_stream(const int16_t *p) {
  if (put_at - done_at >= stream_ahead) { if (++stream_quarter == 4) { stream_quarter = 0; stream_lost++; } return; }
  int16_t *d = stream_ms(put_at) + stream_quarter * RECEIVER_BUF;
  p += cap.chan;
  for (int i = 0; i < RECEIVER_BUF; i++, p += 2) *d++ = *p;
  if (++stream_quarter < 4) return;
  stream_quarter = 0; put_at++;
  chSysLockFromISR();
  chThdResumeI(&stream_waits, MSG_OK);
  chSysUnlockFromISR();
}
// A card module's code runs out of the RAM its data is in, and the two wait for each other. The chip can show the RAM
// at address 0 too (SYSCFG_CFGR1, RM0316 12.1.1), and from there code comes over the bus for code: 17 to 25 % quicker
// (measured 2027-01-02). The interrupts' table, read at 0 until then, is taken from the flash's own address first. Where
// 0 does not show the RAM (the emulator), the function stays where it is
static void *stream_quick(void *fn) {
  const uint32_t at = (uint32_t)fn;
  if (at - 0x20000000u >= 0xA000u) return fn;
  RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
  SCB->VTOR = 0x08000000u; __DSB();
  SYSCFG->CFGR1 = (SYSCFG->CFGR1 & ~3u) | 3u; __DSB(); __ISB();
  const volatile uint32_t *a = (const volatile uint32_t *)(at & ~3u), *b = (const volatile uint32_t *)((at & ~3u) - 0x20000000u);
  for (int i = 0; i < 4; i++) if (a[i] != b[i]) return fn;
  return (void *)(at - 0x20000000u);
}
HOT_CODE static THD_FUNCTION(stream_thread, arg) {
  (void)arg;
  while (1) {
    chSysLock();
    if (put_at == done_at || !stream_block) chThdSuspendS(&stream_waits);
    chSysUnlock();
    void (*block)(float *, int) = stream_block;
    if (!block || put_at == done_at) continue;
    int16_t *in = stream_ms(done_at);
    if (stream_raw) block((float *)(void *)in, STREAM_IN);
    else { int n = stream_feed(&ROOM->s, in); block(ROOM->s.w, n); }
    // So far behind that the samples ran out of room: what waits is dropped, and the other threads get a turn. (Without the
    // sleep a module that is too slow for the processor left them so little that no key was answered: 2027-01-02)
    if (put_at - done_at >= stream_ahead) { stream_lost += put_at - done_at - 1; done_at = put_at; chThdSleepMilliseconds(2); }
    else done_at++;
  }
}
uint32_t receiver_stream(uint32_t rate, float shift, void (*block)(float *iq, int n)) {
  // The thread is over this one: here it is never in the middle of a block
  if (receiver_tap == tap_stream) receiver_tap = NULL;
  stream_block = NULL;
  if (!block) return stream_lost;
  int halves = stream_halves(rate);
  const bool raw = rate == RECEIVER_FS;
  if (!on || (halves < 0 && !raw)) return 0;
  stream_raw = raw; stream_ahead = raw ? AHEAD_RAW : AHEAD;
  float s, c;
  vna_sincosf((shift < 0 ? -shift : shift) * (1.0f / STREAM_RATE), &s, &c);
  if (!raw) stream_start(&ROOM->s, halves, shift < 0, c, s);
  put_at = done_at = stream_lost = 0; stream_quarter = 0;
  cap.chan = now_port ? 1 : 0;
  if (!stream_there) { stream_there = true; chThdCreateStatic(waStream, sizeof waStream, NORMALPRIO + 1, stream_thread, NULL); }
  stream_block = (void (*)(float *, int))stream_quick((void *)block);
  receiver_tap = tap_stream;
  return rate;
}

//------------------------------------------------------------------------------
// To a PC. The display's buffer is the ring: nothing is drawn while the command runs
//------------------------------------------------------------------------------
#define PC_RING (sizeof spi_buffer / sizeof spi_buffer[0] / 2)   // pairs
_Static_assert(sizeof spi_buffer[0] == 2 && (PC_RING & (PC_RING - 1)) == 0, "the ring is a power of two");
#define PC ((int16_t (*)[2])(void *)spi_buffer)
static volatile uint32_t pc_in, pc_out, pc_lost;
static int16_t clip16(float v) { return v > 32767 ? 32767 : v < -32767 ? -32767 : (int16_t)(v < 0 ? v - 0.5f : v + 0.5f); }
static void pc_block(float *iq, int n) {
  if (pc_in - pc_out + (uint32_t)n > PC_RING) { pc_lost++; return; }
  for (int i = 0; i < n; i++, iq += 2) { int16_t *p = PC[(pc_in + (uint32_t)i) % PC_RING]; p[0] = clip16(iq[0]); p[1] = clip16(iq[1]); }
  pc_in += (uint32_t)n;
}
// The mixer's own samples, 192,000 a second, the LO in the middle: two of them in a pair's place
static void tap_pc(const int16_t *p) {
  if (pc_in - pc_out + RECEIVER_BUF / 2 > PC_RING) { pc_lost++; return; }
  p += cap.chan;
  for (uint32_t i = 0; i < RECEIVER_BUF; i++, p += 2) PC[(pc_in + i / 2) % PC_RING][i & 1] = *p;
  pc_in += RECEIVER_BUF / 2;
}
static bool pc_tune(uint32_t f, uint32_t rate, int gain) {
  if (rate == RECEIVER_FS) {
    receiver_tap = NULL;
    const uint32_t lo = receiver_tune(f > RECEIVER_LO_MAX ? f / 3 : f, 2, gain, NULL);
    cap.chan = 1;
    if (lo) receiver_tap = tap_pc;
    return lo;
  }
  const uint32_t h = f > RECEIVER_LO_MAX ? 3 : 1, away = rate > 48000 ? 48000 : rate > 24000 ? 30000 : 15250;   // (15250: the unit has a tone of its own at 12,000)
  uint32_t uhz;
  const uint32_t lo = receiver_tune((h == 1 && f < away + RECEIVER_LO_MIN ? f + away : f - away) / h, 2, gain, &uhz);
  return lo && receiver_stream(rate, (float)(int32_t)(f - lo * h) - (float)(uhz * h) * 1e-6f, pc_block);
}
uint32_t receiver_to_pc(uint32_t f, uint32_t rate, int gain, int (*get)(void), void (*put)(const void *p, uint32_t n)) {
  uint32_t next = 0, lost = 0;
  lcd_bulk_finish();
  pc_in = pc_out = pc_lost = 0;
  bool run = pc_tune(f, rate, gain);
  while (run) {
    uint32_t n = pc_in - pc_out;
    const uint32_t at = pc_out % PC_RING;
    if (n > PC_RING - at) n = PC_RING - at;
    if (n > 256) n = 256;
    if (n >= 16 || n == PC_RING - at) { put(PC[at], n * 4); pc_out += n; } else __WFI();
    for (int c; (c = get()) >= 0;) {
      if (c == 'q') { run = false; break; }
      if (c >= '0' && c <= '9') next = next * 10 + (uint32_t)(c - '0');
      else if (next) { if (rate != RECEIVER_FS) lost += receiver_stream(0, 0, NULL); run = pc_tune(next, rate, gain); next = 0; }
    }
  }
  if (rate == RECEIVER_FS) { receiver_tap = NULL; lost = pc_lost / 4; }
  else lost += receiver_stream(0, 0, NULL) + pc_lost;
  receiver_tune(0, 0, 0, NULL);
  return lost;
}

uint32_t source_set(uint32_t f, int drive) {
  if (on) receiver_tune(0, 0, 0, NULL);
  if (!f) { source_end(); return 0; }
  if (f < SOURCE_MIN || f > SOURCE_MAX) return 0;
  if (!giving) si5351_receiver_end();        // from the start: the LO was the one from PLL A
  giving = true;
  if (drive < 0) si5351_source_key(false);
  si5351_source(f, drive < 0 ? 0 : (uint8_t)drive);
  if (drive >= 0) si5351_source_key(true);
  return f;
}
static volatile uint32_t slots;
static void tap_slot(const int16_t *p) { (void)p; slots++; }
int source_play(int32_t (*next)(uint32_t slot)) {
  if (!giving) return 0;
  int32_t was = 0;
  bool keyed = true, first = true;
  int done = 0;
  slots = 0;
  receiver_tap = tap_slot;
  for (uint32_t at = 0; !operation_requested && !ui_hold_due();) {
    int32_t v = next(at);
    if (v == SOURCE_END) { done = 1; break; }
    if (v != SOURCE_OFF && (first || v != was)) { si5351_source_offset(v); was = v; first = false; }
    if (keyed != (v != SOURCE_OFF)) si5351_source_key(keyed = v != SOURCE_OFF);
    while (slots == at && !operation_requested) { __WFI(); }
    at = slots;
  }
  receiver_tap = NULL;
  return done;
}

int source_stream(int32_t (*next)(uint32_t n), uint32_t per_second, uint32_t *late) {
  if (!giving || per_second < 100 || per_second > 50000) return 0;
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  const uint32_t per = (STM32_CORE_CLOCK * 1000000U) / per_second, more = (STM32_CORE_CLOCK * 1000000U) % per_second;
  uint32_t due = DWT->CYCCNT, rest = 0, missed = 0;
  int32_t over = 0;                          // mHz owed from the step before
  bool keyed = true;
  int done = 0;
  for (uint32_t at = 0; !operation_requested && !ui_hold_due();) {
    int32_t v = next(at);
    if (v == SOURCE_END) { done = 1; break; }
    if (v != SOURCE_OFF) { v += over; over = v - si5351_source_offset(v); }
    if (keyed != (v != SOURCE_OFF)) si5351_source_key(keyed = v != SOURCE_OFF);
    for (int n = 0; ; n++) {
      at++; due += per; rest += more;
      if (rest >= per_second) { rest -= per_second; due++; }
      if ((int32_t)(DWT->CYCCNT - due) < (int32_t)per) break;
      missed++;
    }
    while ((int32_t)(DWT->CYCCNT - due) < 0) {}
  }
  if (late) *late = missed;
  return done;
}
