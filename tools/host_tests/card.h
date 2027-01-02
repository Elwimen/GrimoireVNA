/* GrimoireVNA: a card with one small file on it, for the tests of modules that keep their setup (modules/setup.h). GPL v3 or later. */
#ifndef CARD_H
#define CARD_H
#include <string.h>
static struct { int in, size, writes; char name[16]; uint8_t data[256]; } card = { .in = 1, .size = -1 };
static int card_open(const char *name, int append) { (void)append; if (!card.in) return -1; strcpy(card.name, name); card.size = 0; card.writes++; return 0; }
static int card_write(const void *p, uint32_t n) { memcpy(card.data + card.size, p, n); card.size += (int)n; return (int)n; }
static void card_close(void) {}
static int card_read(const char *name, uint32_t at, void *d, uint32_t n) {
  if (!card.in || card.size < 0 || strcmp(name, card.name) || (int)at > card.size) return -1;
  if (n > (uint32_t)card.size - at) n = (uint32_t)card.size - at;
  memcpy(d, card.data + at, n); return (int)n;
}
#define CARD_API .file_open = card_open, .file_write = card_write, .file_close = card_close, .file_read = card_read
// Left and opened again: as it was; with a byte of the file wrong, a file of another version, no card: as new.
// `same` looks at what was set, `spoil` sets something else
#define CARD_TEST(MOD, INIT, API, same, spoil) do { \
    MOD.leave(); int w = card.writes; CHECK(card.size > 4, "the setup is written"); \
    spoil; CHECK(!(same), "spoiled"); INIT(API); CHECK(same, "opened again: as it was left"); \
    MOD.leave(); CHECK(card.writes == w, "not written again when nothing changed"); \
    for (int i = 0; i < card.size; i++) { card.data[i] ^= 0x40; INIT(API); CHECK(!(same), "byte %d of the setup wrong: as new", i); card.data[i] ^= 0x40; } \
    card.size--; INIT(API); CHECK(!(same), "cut short: as new"); card.size++; \
    card.in = 0; INIT(API); CHECK(!(same), "no card: as new"); MOD.leave(); card.in = 1; \
    INIT(API); CHECK(same, "the card back"); } while (0)
#endif
