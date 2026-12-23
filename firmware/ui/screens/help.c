/* GrimoireVNA: the help screen, a page of help for every screen (T073). GPL v3 or later. */
// FR-024, Story 3 scenario 2, contracts/ui-screens.md "Help", the design canvas's Help page board.
// A tap on a screen's title (the "?" mark beside it, layouts.c) opens the help page its screen_t
// names; BACK shows that screen again as it was (screen_open_over: no enter()).
//
// The pages are a file on the SD card (storage/helpfile.h). One is read each time it is drawn, into the
// front of the LCD's buffer: free until gfx_render(), as FatFs has only its end, and the words that show
// are in the display list by then. Without the file or the card the page says so.
//
// A help page is a multi-line text: each line a paragraph, "## " a heading, an
// empty line a gap. It is laid out into pages that fit between the status bar and the key bar; the
// status bar says HELP, the screen's title and "1 / 2", and a bar on the right shows where the page
// is. The layout is worked out again for each draw (a few dozen lines), so nothing is kept in RAM
// but the page number and the title.
// Jog: a turn moves a page, a push or a long push goes back. Touch: a tap on the text shows the
// next page (after the last, the first); BACK.
#include <string.h>
#include "ch.h"
#include "nanovna.h"
#include "gfx.h"
#include "theme.h"
#include "text.h"
#include "fontset.h"
#include "screen.h"
#include "screens.h"
#include "helpfile.h"
#include "usbdrive.h"

#define X0       12
#define TEXT_W   (SCR_W - X0 - 15)          // the bar on the right: 3 px, 6 px from the edge
#define BAR_X    (SCR_W - 9)
#define TOP      (SCR_STATUS_H + 10)
#define BOTTOM   (SCR_KEYS_Y - 8)
#define GAP      10                         // between sections
#define HEAD_GAP 3                          // a heading to its text
#define LEADING  2                          // added to the text font's line box (19 px in Inter 13)

static const char *name;                    // the page shown (helpfile.h), or
static const char *body;                    // the text given to help_open_text()
static const char *src;                     // its text, while it is laid out
static char title[28];                      // its screen's title, as the status bar showed it
static uint8_t page, pages;

static const scr_keys_t *keys(void) {
  screens_keys = (scr_keys_t){ { { text(T_KEY_BACK), NULL, 1, 0, KEY_NORMAL } }, 1 };
  return &screens_keys;
}

// The longest run of s (len bytes) from its start, cut at a space, that fits w in font f; at
// least one word. Copies it into out.
static int fit(const font_t *f, const char *s, int len, int w, char *out, int size) {
  int best = 0, i = 0;
  for (;;) {
    int e = i;
    while (e < len && s[e] != ' ') e++;
    if (e >= size) break;
    memcpy(out, s, e); out[e] = 0;
    if (best && gfx_text_width(f, out) > w) break;
    best = e;
    if (e >= len) break;
    i = e + 1;
  }
  if (!best) best = len < size - 1 ? len : size - 1;
  memcpy(out, s, best); out[best] = 0;
  return best;
}

// Lays the page out; draws page `want` when draw is true. Returns the number of pages.
static int layout(int want, bool draw) {
  const font_t *bf = font(F_TEXT_13), *head = font(F_TITLE_14);
  const int lh = bf->height + LEADING;
  const char *s = src ? src : "";
  int pg = 0, y = TOP;
  bool gap = false;                         // a gap is due before the next text
  char line[96];
  while (*s) {
    const char *e = strchr(s, '\n');
    int len = e ? (int)(e - s) : (int)strlen(s);
    if (len == 0) { gap = y > TOP; s += e ? 1 : 0; continue; }
    if (len > 3 && s[0] == '#' && s[1] == '#' && s[2] == ' ') {
      // A heading, kept on the page with the first line of its text
      int h = (gap && y > TOP ? GAP : 0) + head->height + HEAD_GAP + lh;
      if (y > TOP && y + h > BOTTOM) { pg++; y = TOP; }
      else if (gap && y > TOP) y += GAP;
      fit(head, s + 3, len - 3, TEXT_W, line, sizeof line);
      if (draw && pg == want) gfx_text(X0, y, head, theme->accent, GFX_LEFT, gfx_strdup(line));
      y += head->height + HEAD_GAP;
      gap = false;
    } else {
      if (gap && y > TOP) y += GAP;
      gap = false;
      int at = 0;
      while (at < len) {
        if (y + lh > BOTTOM + LEADING) { pg++; y = TOP; }
        int n = fit(bf, s + at, len - at, TEXT_W, line, sizeof line);
        if (draw && pg == want) gfx_text(X0, y, bf, theme->text, GFX_LEFT, gfx_strdup(line));
        y += lh;
        at += n;
        while (at < len && s[at] == ' ') at++;
      }
      gap = true;
    }
    s += len + (e ? 1 : 0);
  }
  return pg + 1;
}

bool help_filter(const input_event_t *ev) {
  const screen_t *cur = screen_current();
  if (ev->kind != INPUT_TAP || !cur || !cur->help || !scr_title_at(ev->x, ev->y)) return false;
  if (gfx_orientation() != GFX_PORTRAIT) return false;   // the chart's landscape view: help is portrait
  screens_help();
  return true;
}

void screens_help(void) {
  const screen_t *cur = screen_current();
  if (!cur || !cur->help) return;
  UI_DID("help");
  help_open(cur->help, scr_status_title());
}

void help_open(const char *page_, const char *t) { help_open_text(NULL, t); name = page_; }

// The text to lay out: the page from the card, or why there is none
static void load(void) {
  _Static_assert(HELPFILE_MAX <= sizeof(pixel_t) * SPI_BUFFER_SIZE - sizeof(FATFS) - sizeof(FIL), "a page fits before FatFs's part of the LCD buffer");
  if (body) { src = body; return; }
  char *buf = (char *)spi_buffer;
  int r = usbdrive_on ? 0 : helpfile_load(name, buf, HELPFILE_MAX);   // in USB drive mode the card is the PC's
  src = r > 0 ? buf : text(usbdrive_on ? T_HELP_BUSY : r == HELPFILE_NO_CARD ? T_HELP_NO_CARD : T_HELP_MISSING);
}

void help_open_text(const char *b, const char *t) {
  body = b; name = NULL;
  strncpy(title, t ? t : "", sizeof title - 1);
  title[sizeof title - 1] = 0;
  screen_open_over(&screen_help);
}

static uint8_t shown;
static void enter(void) { page = 0; }

static void draw(bool fresh, uint16_t redraw) {
  if (!fresh && page == shown && !(redraw & (REDRAW_CLRSCR | REDRAW_AREA))) return;   // the card is read only when there is something to draw
  load();
  pages = (uint8_t)layout(-1, false);
  if (page >= pages) page = (uint8_t)(pages - 1);
  shown = page;
  gfx_begin(theme->bg);

  // The status bar: HELP, the screen's title, the page
  const font_t *mono = font(F_MONO_11B), *small = font(F_MONO_10), *t = font(F_TITLE_14);
  gfx_rect(0, 0, SCR_W, SCR_STATUS_H, theme->surface);
  gfx_hline(0, SCR_STATUS_H, SCR_W, 1, theme->line);
  const char *h = text(T_HELP_TITLE);
  gfx_text(8, gfx_text_mid(mono, 0, SCR_STATUS_H), mono, theme->accent_deep, GFX_LEFT, h);
  gfx_text(8 + gfx_text_width(mono, h) + 8, gfx_text_mid(t, 0, SCR_STATUS_H), t, theme->text, GFX_LEFT, title);
  if (pages > 1) {
    char s[12];
    plot_printf(s, sizeof s, "%u / %u", page + 1, pages);
    gfx_text(SCR_W - 8, gfx_text_mid(small, 0, SCR_STATUS_H), small, theme->text_dim, GFX_RIGHT, gfx_strdup(s));
  }

  layout(page, true);

  // Where this page is: the track, and the page's share of it
  if (pages > 1) {
    int th = BOTTOM - TOP;
    gfx_vline(BAR_X, TOP, th, 3, theme->line);
    gfx_vline(BAR_X, TOP + th * page / pages, th / pages, 3, theme->accent_deep);
  }

  scr_keys(keys());
  gfx_render(0, gfx_height(), (uint16_t *)spi_buffer, SPI_BUFFER_SIZE, screens_flush);
}

static void back(void) { UI_DID("back"); screen_back(); }

static void turn(int d) {
  int p = page + d;
  if (p < 0 || p >= pages) return;
  page = (uint8_t)p;
  UI_DID("page");
}

static void event(const input_event_t *ev) {
  switch (ev->kind) {
    case INPUT_TURN: turn(ev->dir); break;
    case INPUT_PUSH: case INPUT_BACK: back(); break;
    case INPUT_TAP:
      if (scr_key_at(keys(), ev->x, ev->y) == 0) back();
      else if (ev->y > SCR_STATUS_H && ev->y < SCR_KEYS_Y && pages > 1) {
        page = (uint8_t)((page + 1) % pages);
        UI_DID("page");
      }
      break;
  }
}

uint32_t help_cov_state(void) { return page; }
int help_pages(void) { load(); return layout(-1, false); }   // of the page shown, in the fonts in use

const screen_t screen_help = { "help", enter, draw, event, NULL };
