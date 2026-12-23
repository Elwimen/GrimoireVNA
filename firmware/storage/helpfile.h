/* GrimoireVNA: the help pages, a text file on the SD card (owner, 2026-12-23). GPL v3 or later. */
// GRIMOIRE/HELP/EN.TXT (card/ in the source tree): pages, each after a line with its screen's name in
// square brackets, "[menu]". Lines before the first page are not shown. A page is read when it is
// drawn, into the front of the LCD's buffer (ui/screens/help.c), so help takes no RAM and no flash.
#ifndef HELPFILE_H
#define HELPFILE_H

#define HELPFILE_PATH    "GRIMOIRE/HELP/EN.TXT"
#define HELPFILE_MAX     2600                // a page and its terminator
#define HELPFILE_NO_CARD (-1)
#define HELPFILE_MISSING (-2)                // no file, or the page is not in it

// Page name into buf (size bytes, terminated; cut at size): its length, or HELPFILE_*
int helpfile_load(const char *name, char *buf, int size);

// The reading itself, from any source of bytes: next() gives the next one, or -1 at the end
int helpfile_page(int (*next)(void *ctx), void *ctx, const char *name, char *buf, int size);

#endif
