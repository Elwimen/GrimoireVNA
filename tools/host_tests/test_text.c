/* GrimoireVNA: host test of the text table firmware/ui/text.c (T030). GPL v3 or later. */
// Checks the generated table (keys unique and well formed, every English text present, valid
// UTF-8, only %u and %s placeholders), the lookup, a language table overriding per id with
// English where it has none, and finding ids by key.
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "text.c"
#include "text_table.c"
#include "text_keys.c"
#include "text_help.c"

static int fails = 0;
#define CHECK(cond, ...) do { int ok_ = (cond); if (!ok_ || verbose) { printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); } if (!ok_) fails++; } while (0)
static int verbose = 1;

static int utf8_ok(const char *s) {
  const unsigned char *p = (const unsigned char *)s;
  while (*p) {
    int n = *p < 0x80 ? 0 : (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
    if (n < 0) return 0;
    for (int i = 1; i <= n; i++) if ((p[i] & 0xC0) != 0x80) return 0;
    p += n + 1;
  }
  return 1;
}
static int key_ok(const char *k) {
  if (!*k || *k == '.') return 0;
  for (const char *p = k; *p; p++) {
    if (*p == '.') { if (p[1] == 0 || p[1] == '.') return 0; continue; }
    if (!(islower((unsigned char)*p) || isdigit((unsigned char)*p) || *p == '_')) return 0;
  }
  return 1;
}
static int placeholders_ok(const char *s) {
  for (const char *p = strchr(s, '%'); p; p = strchr(p + 1, '%'))
    if (p[1] != 'u' && p[1] != 's') return 0;
  return 1;
}

int main(void) {
  printf("the generated table (%d texts, version %d)\n", T_COUNT, TEXT_TABLE_VERSION);
  int bad = 0;
  verbose = 0;
  for (int i = 0; i < T_COUNT; i++) {
    CHECK(text_key[i] && key_ok(text_key[i]), "key %d \"%s\" is well formed", i, text_key[i] ? text_key[i] : "(none)");
    CHECK(text_en[i] && *text_en[i], "%s has an English text", text_key[i]);
    CHECK(text_en[i] && utf8_ok(text_en[i]), "%s is valid UTF-8", text_key[i]);
    CHECK(text_en[i] && placeholders_ok(text_en[i]), "%s uses only %%u and %%s", text_key[i]);
    for (int j = 0; j < i; j++) if (strcmp(text_key[i], text_key[j]) == 0) bad++;
  }
  verbose = 1;
  CHECK(T_COUNT > 100, "the table holds the designed screens' texts (%d)", T_COUNT);
  CHECK(bad == 0, "every key is unique");
  CHECK(fails == 0, "every key well formed, every text present, UTF-8, placeholders %%u/%%s only");

  printf("lookup\n");
  CHECK(strcmp(text(T_MENU_ANTENNA), "Antenna") == 0, "menu.antenna is \"Antenna\"");
  CHECK(strcmp(text(T_CAL_PART_LOAD), "50 \xCE\xA9 LOAD") == 0, "cal.part.load carries the Ohm sign as UTF-8");
  CHECK(strchr(text(T_HELP_CHECK), '\n') != NULL, "help.check keeps its lines");
  CHECK(strcmp(text(T_COUNT), "") == 0 && strcmp(text((text_id_t)-1), "") == 0, "an id out of range gives an empty text");

  printf("a language table\n");
  static const char *de[T_COUNT];
  de[T_MENU_ANTENNA] = "Antenne";
  text_set_language(de);
  CHECK(strcmp(text(T_MENU_ANTENNA), "Antenne") == 0, "an id the language has: its text");
  CHECK(strcmp(text(T_MENU_TUNE), "Tune") == 0, "an id it lacks: English");
  text_set_language(NULL);
  CHECK(strcmp(text(T_MENU_ANTENNA), "Antenna") == 0, "back to English");

  printf("finding ids by key\n");
  int found = 0;
  for (int i = 0; i < T_COUNT; i++) found += text_find(text_key[i], strlen(text_key[i])) == (text_id_t)i;
  CHECK(found == T_COUNT, "every key finds its own id (%d of %d)", found, T_COUNT);
  CHECK(text_find("menu.nothing", 12) == T_COUNT, "an unknown key finds nothing");
  CHECK(text_find("menu.antenna", 4) == T_COUNT, "a prefix of a key finds nothing");

  printf("%s: %d failure(s)\n", fails ? "FAILED" : "ALL PASSED", fails);
  return fails != 0;
}
