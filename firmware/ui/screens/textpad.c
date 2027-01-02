/* GrimoireVNA: the text pad: letters, digits and a few signs (owner, 2027-01-02: Morse). GPL v3 or later. */
// For a module's text (api->text): all 42 keys at once, six in a row, the text typed above them, BACK, CLEAR and
// ENTER below. Capitals only: Morse and the digital modes have no others. In part B (platform/h4.ld).
// Jog: a turn goes from key to key and on to the bar and the help mark, a push presses, a long push goes back.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "screen.h"
#include "screens.h"

#define COLS   6
#define KEYS   42
#define GAP    3
#define GRID_X 6
#define GRID_Y (SCR_STATUS_H + 62)
#define CELL_W ((SCR_W - 2 * GRID_X - (COLS - 1) * GAP) / COLS)
#define CELL_H ((SCR_KEYS_Y - 6 - GRID_Y - 6 * GAP) / 7)
#define BAR    3
#define NONE   0xFF                         // no frame: until the jog is turned

static const char keys_[KEYS + 1] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?.- <";   // ' ' the space, '<' deletes
static char typed[TEXTPAD_MAX + 1], title[24];
static uint8_t most, focus;
static textpad_done_t done_;

void textpad_open(const char *t, const char *now, int max, textpad_done_t done) {
  most = (uint8_t)(max > TEXTPAD_MAX ? TEXTPAD_MAX : max);
  done_ = done;
  strncpy(title, t ? t : "", sizeof title - 1);
  strncpy(typed, now ? now : "", most); typed[most] = 0;
  screen_open(&screen_textpad);
}
static void enter(void) { focus = NONE; }

static const scr_keys_t *bar(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 1, 0, KEY_NORMAL, 0 }, { text(T_KEY_CLEAR), NULL, 1, 0, KEY_NORMAL, 0 }, { text(T_KEY_ENTER), NULL, 1, 0, KEY_MAIN, 0 } }, BAR };
  return &screens_keys;
}
static void press(int k) {
  int n = (int)strlen(typed);
  if (k < KEYS) {
    char c = keys_[k];
    if (c == '<') { if (n) typed[n - 1] = 0; }
    else if (n < most) { typed[n] = c; typed[n + 1] = 0; }
    UI_DID("char");
  }
  else if (k == KEYS) { UI_DID("back"); screen_back(); }
  else if (k == KEYS + 1) { typed[0] = 0; UI_DID("clear"); }
  else if (k == KEYS + 2) { UI_DID("enter"); screen_back(); if (done_) done_(typed); }
  else screens_help();
}

static void draw(bool fresh, uint16_t redraw) {
  (void)redraw;
  static uint32_t shown;
  uint32_t h = 2166136261u;
  for (const char *p = typed; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
  h = ((h ^ focus) * 16777619u ^ (uint32_t)screens_vbat()) * 16777619u;
  if (!fresh && h == shown) return;
  shown = h;
  gfx_begin(theme->bg);
  scr_status_t st = { title, true, NULL, -1, NULL, (int16_t)screens_vbat() };
  scr_status(&st);
  const font_t *tf = font(F_MONO_13), *kf = font(F_TITLE_20);
  int y = SCR_STATUS_H + 22, w = gfx_text_width(tf, typed);
  if (typed[0]) gfx_text(10, y, tf, theme->text, GFX_LEFT, typed);
  gfx_rect(10 + w + 2, y - 2, 2, tf->height + 4, theme->accent);
  gfx_hline(10, y + tf->height + 6, SCR_W - 20, 1, theme->accent);
  for (int i = 0; i < KEYS; i++) {
    int x = GRID_X + i % COLS * (CELL_W + GAP), cy = GRID_Y + i / COLS * (CELL_H + GAP);
    gfx_rect(x, cy, CELL_W, CELL_H, theme->surface);
    if (i == focus) gfx_frame(x, cy, CELL_W, CELL_H, 2, theme->text);   // no lines around the others: 42 of them fill the display list
    if (keys_[i] == ' ') { gfx_rect(x + 12, cy + CELL_H / 2 + 6, CELL_W - 24, 2, theme->text); continue; }   // the space bar's sign
    char s[2] = { keys_[i], 0 };
    const font_t *f = keys_[i] == '<' ? font(F_MONO_26) : kf;
    gfx_text(x + CELL_W / 2, gfx_text_mid(f, cy, CELL_H), f, theme->text, GFX_CENTER, keys_[i] == '<' ? text(T_KEYPAD_DELETE) : gfx_strdup(s));
  }
  scr_keys(bar());
  if (focus >= KEYS && focus != NONE) scr_jog_frame(bar(), focus - KEYS);
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void event(const input_event_t *ev) {
  const int n = KEYS + BAR + 1;
  switch (ev->kind) {
    case INPUT_TURN: focus = (uint8_t)(focus == NONE ? 0 : (focus + n + ev->dir) % n); break;
    case INPUT_PUSH: if (focus == NONE) focus = 0; else press(focus); break;
    case INPUT_BACK: press(KEYS); break;
    case INPUT_TAP: {
      int k = scr_key_at(bar(), ev->x, ev->y);
      if (k >= 0) { press(KEYS + k); break; }
      if (ev->x < GRID_X || ev->y < GRID_Y) break;
      int c = (ev->x - GRID_X) / (CELL_W + GAP), r = (ev->y - GRID_Y) / (CELL_H + GAP);
      if (c < COLS && r < KEYS / COLS) press(r * COLS + c);
      break;
    }
    default: break;
  }
}

const screen_t screen_textpad = { "textpad", enter, draw, event, "keypad", NULL, NULL, NULL };
