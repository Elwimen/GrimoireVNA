/* GrimoireVNA: the text table (T030). GPL v3 or later. */
// See text.h
#include <string.h>
#include "text.h"

static const char *const *language;

const char *text(text_id_t id) {
  if ((unsigned)id >= T_COUNT) return "";
  if (language && language[id]) return language[id];
  return text_en[id];
}

void text_set_language(const char *const *table) { language = table; }

text_id_t text_find(const char *key, int len) {
  for (int i = 0; i < T_COUNT; i++)
    if ((int)strlen(text_key[i]) == len && memcmp(text_key[i], key, len) == 0) return (text_id_t)i;
  return T_COUNT;
}
