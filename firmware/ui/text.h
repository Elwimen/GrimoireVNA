/* GrimoireVNA: the text table (T030). GPL v3 or later. */
// Every on-screen text, by id (FR-025). The English texts and the ids come from ui/text/en.txt
// through tools/textgen (text_table.c, .h). text() is the one way a screen gets a text, so a
// language file (FR-027, ui/lang.c) can replace any of them.
#ifndef TEXT_H
#define TEXT_H

#include "text_table.h"

// Text ids pass 255 (2026-12-21): keep them in 16 bits (uint16_t or text_id_t), never uint8_t
_Static_assert(T_COUNT <= 65535, "text ids fit 16 bits");

// The text for id: the language file's when one is in use and has it, else English
const char *text(text_id_t id);

// The language in use: a table of T_COUNT texts, NULL where it has none (English is used there).
// NULL for English. The table must stay valid until it is replaced.
void text_set_language(const char *const *table);

// The id of a key as language files name it ("menu.antenna"), or T_COUNT if there is none
text_id_t text_find(const char *key, int len);

#endif
