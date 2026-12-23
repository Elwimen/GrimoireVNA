/* GrimoireVNA: host test of the help file's reading, firmware/storage/helpfile.c. GPL v3 or later. */
#include <stdio.h>
#include <string.h>
#define HELPFILE_CORE_ONLY
#include "helpfile.c"

static int fails;
#define CHECK(c, ...) do { int ok_ = (c); printf("  %s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
static int next(void *p) { const char **s = p; return **s ? (unsigned char)*(*s)++ : -1; }
static char b[64];
static int page(const char *file, const char *name, int size) { return helpfile_page(next, &file, name, b, size); }

int main(void) {
  static const char f[] = "# a note\n[no\n\n[menu]\nOne.\n\n## Two\nThree [x] four.\n\n[menus]\nOther.\n[last]\nEnd";
  CHECK(page(f, "menu", 64) == 28 && !strcmp(b, "One.\n\n## Two\nThree [x] four."), "a page, its empty lines kept, those at its end not");
  CHECK(page(f, "menus", 64) == 6 && !strcmp(b, "Other."), "a name that starts like another");
  CHECK(page(f, "last", 64) == 3 && !strcmp(b, "End"), "the last page, no line end");
  CHECK(page(f, "men", 64) == HELPFILE_MISSING && page(f, "no", 64) == HELPFILE_MISSING && page(f, "x", 64) == HELPFILE_MISSING, "names that are not pages");
  CHECK(page("[menu]\r\nA\r\nB\r\n", "menu", 64) == 3 && !strcmp(b, "A\nB"), "lines ended as on Windows");
  CHECK(page(f, "menu", 5) == 4 && !strcmp(b, "One."), "a page longer than the buffer: cut, terminated");
  CHECK(page("", "menu", 64) == HELPFILE_MISSING && page("[menu]\n\n[b]\n", "menu", 64) == HELPFILE_MISSING, "an empty file, an empty page");
  printf("%s\n", fails ? "FAILED" : "ALL PASSED");
  return fails != 0;
}
