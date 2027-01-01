/* GrimoireVNA: the frequency keypad (T060, the keypad itself; DipStick's keypad rules: digits, one decimal point, then a unit). GPL v3 or later. See CREDITS.md. */
// contracts/ui-screens.md, the design canvas's Frequency keypad board: a title, the frequency
// now, the number typed with a cursor and MHz beside it, a note, the 4 x 4 keys
//   7 8 9 MHz / 4 5 6 kHz / 1 2 3 Hz / . 0 ⌫ ENTER
// and BACK, CLEAR in the key bar. A unit key enters the number in that unit; ENTER in MHz. A
// frequency outside FREQUENCY_MIN..FREQUENCY_MAX is refused and the note says so.
// Jog: a turn moves the frame from key to key and on to BACK, CLEAR and the help mark (SC-006), a push presses
// the framed key, a long push goes back without a frequency. Touch: the keys, BACK and CLEAR.
// The screen that opens it gets the frequency through its callback, then is current again.
// keypad_number() turns it into a keypad for a whole number in a range (owner, 2026-12-21): the
// unit keys and the point are left empty (the jog passes them by), ENTER takes the number, a
// number outside the range is refused and the note says which range.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "screen.h"
#include "screens.h"

#define MAX_CHARS  10                       // 9 digits and a point: 2700.000000 MHz fits
#define NOTE_Y     (SCR_STATUS_H + 76)
#define GRID_Y     (SCR_STATUS_H + 120)
#define GRID_X     6
#define GRID_GAP   3
#define CELL_W     ((SCR_W - 2 * GRID_X - 3 * GRID_GAP) / 4)
#define CELL_H     ((SCR_KEYS_Y - 6 - GRID_Y - 3 * GRID_GAP) / 4)

// The keys in reading order; units and ENTER are letters the parser knows
static const char layout_f[16] = { '7', '8', '9', 'M', '4', '5', '6', 'k', '1', '2', '3', 'H', '.', '0', '<', 'E' };
static const char layout_n[16] = { '7', '8', '9', ' ', '4', '5', '6', ' ', '1', '2', '3', ' ', ' ', '0', '<', 'E' };   // ' ': empty
#define KEY_START  5                        // the jog's first turn or push puts the frame on 5, the middle
#define NO_FOCUS   0xFF                     // no frame: the keypad opens so (owner, 2026-12-22), and taps leave it so
#define FOCUS_N    19                       // the 16 keys, then BACK and CLEAR in the key bar, then the help mark

static struct {
  uint16_t title, note;                     // text ids
  freq_t now;
  keypad_done_t done;
  bool number;                              // keypad_number(): a whole number from lo to hi
  uint32_t lo, hi;
  const char *unit;
  keypad_number_t ndone;
  char title_s[24];                         // keypad_number_text(): a title not in the text table
} req;
#define layout (req.number ? layout_n : layout_f)
static char typed[MAX_CHARS + 1];
static uint8_t focus;
static bool refused;

void keypad_open(uint16_t title, freq_t now, uint16_t note, keypad_done_t done) {
  req.title = title; req.now = now; req.note = note; req.done = done; req.number = false; req.title_s[0] = 0;
  req.lo = 0; req.hi = UINT32_MAX;
  screen_open(&screen_keypad);
}

void keypad_number(uint16_t title, uint32_t now, uint32_t lo, uint32_t hi, const char *unit, keypad_number_t done) {
  req.title = title; req.now = now; req.lo = lo; req.hi = hi; req.unit = unit ? unit : ""; req.ndone = done; req.number = true;
  req.title_s[0] = 0;
  screen_open(&screen_keypad);
}

static void own_title(const char *title) {
  strncpy(req.title_s, title ? title : "", sizeof req.title_s - 1);
  req.title_s[sizeof req.title_s - 1] = 0;
}
void keypad_number_text(const char *title, uint32_t now, uint32_t lo, uint32_t hi, const char *unit, keypad_number_t done) {
  keypad_number(0, now, lo, hi, unit, done);
  own_title(title);
}
void keypad_freq_text(const char *title, uint32_t now, uint32_t lo, uint32_t hi, keypad_done_t done) {
  keypad_open(0, now, T_KEYPAD_HOWTO, done);
  req.lo = lo; req.hi = hi;
  own_title(title);
}

static void enter(void) { typed[0] = 0; focus = NO_FOCUS; refused = false; }

// typed, in Hz for a unit of `unit` Hz; false if empty, only a point, or out of range
bool keypad_value(const char *s, uint32_t unit, freq_t *out) {
  uint64_t whole = 0, frac = 0, scale = 1;
  bool point = false, digit = false;
  for (; *s; s++) {
    if (*s == '.') { point = true; continue; }
    digit = true;
    if (point) { if (scale < 1000000000u) { frac = frac * 10 + (uint64_t)(*s - '0'); scale *= 10; } }
    else whole = whole * 10 + (uint64_t)(*s - '0');
  }
  if (!digit) return false;
  uint64_t hz = whole * unit + (frac * unit + scale / 2) / scale;
  if (hz < FREQUENCY_MIN || hz > FREQUENCY_MAX) return false;
  *out = (freq_t)hz;
  return true;
}

static void finish_number(void) {
  uint32_t v = 0;
  for (const char *p = typed; *p; p++) v = v * 10 + (uint32_t)(*p - '0');
  if (!typed[0] || v < req.lo || v > req.hi) { refused = typed[0] != 0; if (refused) UI_DID("refused"); return; }
  UI_DID("enter");
  keypad_number_t done = req.ndone;
  screen_back();
  if (done) done(v);
}

static void finish(uint32_t unit) {
  freq_t f;
  if (!keypad_value(typed, unit, &f) || f < req.lo || f > req.hi) { refused = typed[0] != 0; if (refused) UI_DID("refused"); return; }
  UI_DID("enter");
  keypad_done_t done = req.done;
  screen_back();                            // the screen below enters again, then gets the frequency
  if (done) done(f);
}

static void press(char c) {
  int n = (int)strlen(typed);
  refused = false;
  if (c == ' ') return;                      // an empty key (the number keypad)
  if (req.number && c == 'E') { finish_number(); return; }
  if (req.number && n >= 6) return;          // 999999 is enough for any setting
  switch (c) {
    case 'M': finish(1000000u); return;
    case 'k': finish(1000u); return;
    case 'H': finish(1u); return;
    case 'E': finish(1000000u); return;
    case '<': if (n) typed[n - 1] = 0; UI_DID("delete"); return;
    case '.': if (strchr(typed, '.') || n >= MAX_CHARS) return; break;
    default:  if (n >= MAX_CHARS) return; break;
  }
  typed[n] = c; typed[n + 1] = 0;
  UI_DID(c == '.' ? "point" : "digit");
}

static void clear(void) { typed[0] = 0; refused = false; UI_DID("clear"); }

static const scr_keys_t *keys(void) {
  static const scr_keys_t k = { { { NULL, NULL, 1, 0, KEY_NORMAL }, { NULL, NULL, 1, 0, KEY_NORMAL } }, 2 };
  screens_keys = k;
  screens_keys.key[0].label = text(T_KEY_BACK);
  screens_keys.key[1].label = text(T_KEY_CLEAR);
  return &screens_keys;
}

static void cell(int i, int *x, int *y) {
  *x = GRID_X + (i % 4) * (CELL_W + GRID_GAP);
  *y = GRID_Y + (i / 4) * (CELL_H + GRID_GAP);
}
static int cell_at(int x, int y) {
  if (x < GRID_X || y < GRID_Y) return -1;
  int c = (x - GRID_X) / (CELL_W + GRID_GAP), r = (y - GRID_Y) / (CELL_H + GRID_GAP);
  return c < 4 && r < 4 ? r * 4 + c : -1;   // a gap counts as the key on its left or above
}

static const char *label(char c) {
  static char d[2];
  switch (c) {
    case 'M': return text(T_KEYPAD_MHZ);
    case 'k': return text(T_KEYPAD_KHZ);
    case 'H': return text(T_KEYPAD_HZ);
    case 'E': return text(T_KEY_ENTER);
    case '<': return text(T_KEYPAD_DELETE);
    case '.': return text(T_KEYPAD_POINT);
  }
  d[0] = c; d[1] = 0;
  return gfx_strdup(d);
}

typedef struct { char typed[MAX_CHARS + 1]; uint8_t focus; bool refused; int16_t vbat; } shown_t;
static shown_t shown;

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  shown_t v;
  memset(&v, 0, sizeof v);
  memcpy(v.typed, typed, sizeof typed);
  v.focus = focus; v.refused = refused; v.vbat = (int16_t)screens_vbat();
  if (!fresh && memcmp(&v, &shown, sizeof v) == 0) return;
  shown = v;

  gfx_begin(theme->bg);
  scr_status_t st = { req.title_s[0] ? req.title_s : text((text_id_t)req.title), true, NULL, -1, NULL, v.vbat };
  scr_status(&st);
  const font_t *lf = font(F_MONO_10), *nf = font(F_MONO_26), *uf = font(F_MONO_13), *tf = font(F_TEXT_11);
  int y = SCR_STATUS_H + 10;
  char s[32];
  if (req.number) plot_printf(s, sizeof s, "%s %u %s", text(T_KEYPAD_NOW), (unsigned)req.now, req.unit);
  else plot_printf(s, sizeof s, "%s %u.%03u MHz", text(T_KEYPAD_NOW), (unsigned)(req.now / 1000000u), (unsigned)(req.now / 1000u % 1000u));
  gfx_text(10, y, lf, theme->text_dim, GFX_LEFT, gfx_strdup(s));
  y += lf->height + 4;
  // The number typed, the cursor after it, MHz on the right, a gold line under them
  int w = gfx_text_width(nf, typed);
  if (typed[0]) gfx_text(10, y, nf, theme->text, GFX_LEFT, gfx_strdup(typed));
  gfx_rect(10 + w + 2, y - 2, 3, nf->height + 4, theme->accent);
  gfx_text(SCR_W - 10, gfx_text_baseline(nf, y, uf), uf, theme->accent, GFX_RIGHT, req.number ? req.unit : text(T_KEYPAD_MHZ));
  gfx_hline(10, y + nf->height + 5, SCR_W - 20, 1, theme->accent);
  const char *note;
  if (req.number) { plot_printf(s, sizeof s, text(refused ? T_KEYPAD_BETWEEN_AGAIN : T_KEYPAD_BETWEEN), (unsigned)req.lo, (unsigned)req.hi); note = gfx_strdup(s); }
  else note = text(refused ? T_KEYPAD_RANGE : (text_id_t)req.note);
  screens_wrap(10, NOTE_Y, SCR_W - 20, tf, refused ? theme->accent : theme->text_dim, note);
  // The keys
  const font_t *kf = font(F_MONO_11B);
  for (int i = 0; i < 16; i++) {
    int x, cy;
    cell(i, &x, &cy);
    char c = layout[i];
    bool unit = c == 'M' || c == 'k' || c == 'H', ent = c == 'E';
    if (c == ' ') { gfx_frame(x, cy, CELL_W, CELL_H, 1, theme->line); continue; }   // empty (the number keypad)
    gfx_rect(x, cy, CELL_W, CELL_H, ent ? theme->accent : theme->surface);
    if (i == focus) gfx_frame(x, cy, CELL_W, CELL_H, 2, theme->text);
    else gfx_frame(x, cy, CELL_W, CELL_H, 1, ent ? theme->accent : theme->line_2);
    const font_t *f = unit || ent ? kf : nf;
    gfx_text(x + CELL_W / 2, gfx_text_mid(f, cy, CELL_H), f, ent ? theme->on_accent : unit ? theme->accent : theme->text,
             GFX_CENTER, label(c));
  }
  scr_keys(keys());
  if (focus >= 16 && focus != NO_FOCUS) scr_jog_frame(keys(), focus - 16);   // the frame on BACK, CLEAR or the help mark
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void back(void) { UI_DID("back"); screen_back(); }

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN:                         // the keys, passing the empty ones by; the first turn shows the frame on 5
      if (focus == NO_FOCUS) { focus = KEY_START; break; }
      do { focus = (uint8_t)((focus + FOCUS_N + ev->dir) % FOCUS_N); } while (focus < 16 && layout[focus] == ' ');
      break;
    case INPUT_PUSH:
      if (focus == NO_FOCUS) focus = KEY_START;   // no frame yet: a push shows it, presses nothing
      else if (focus == 16) back();
      else if (focus == 17) clear();
      else if (focus == 18) screens_help();
      else press(layout[focus]);
      break;
    case INPUT_BACK: back(); break;
    case INPUT_TAP: {
      int k = scr_key_at(keys(), ev->x, ev->y);
      if (k == 0) { back(); break; }
      if (k == 1) { clear(); break; }
      int c = cell_at(ev->x, ev->y);
      if (c >= 0 && layout[c] != ' ') press(layout[c]);   // the frame is the jog's: a tap leaves it where it is
      break;
    }
  }
}

const screen_t screen_keypad = { "keypad", enter, draw, event, "keypad" };

#ifdef UI_COVERAGE
// For the simulator's coverage walk: what tells this screen's states apart, without the digits
// typed (each number drawn would be a state of its own, and they have no end)
uint32_t keypad_cov_state(void) {
  uint32_t v = 0;                           // the number keypad: is what is typed in range
  for (const char *p = typed; *p && *p != '.'; p++) v = v * 10 + (uint32_t)(*p - '0');
  bool in = req.number && typed[0] && v >= req.lo && v <= req.hi;
  return focus | (typed[0] ? 0x100u : 0) | (strchr(typed, '.') ? 0x200u : 0) | (refused ? 0x400u : 0) | (req.number ? 0x800u : 0) | (in ? 0x1000u : 0);
}
#endif
