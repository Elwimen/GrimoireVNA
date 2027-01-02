/* GrimoireVNA: the module runtime (T095, the part with the card and the module RAM), on DipStick's overlay-poc dt_mods.c. GPL v3 or later. See CREDITS.md. */
// contracts/module-api.md: the built-in modules and GRIMOIRE/MODULES/*.GVM, one row per id
// (loader.c chooses), and the one module that runs, in the module RAM at GV_MOD_BASE. Nothing
// loads at power-on (FR-052): a module is read and started only by modrun_start(), from the
// module list's OPEN. Card reads happen in enter() and event handlers, never while drawing
// (FatFs shares the LCD buffer).
#ifndef MODRUN_H
#define MODRUN_H

#include <stdint.h>
#include <stdbool.h>
#include "grimoire_module.h"
#include "loader.h"

#define MODRUN_MAX 24                        // modules found (built in and on the card)

// A built-in module: its header, its entry point, and the image of its data (data and zeroed data,
// copied to the module RAM before init; NULL in the simulator, where a module's data is the PC's)
typedef struct { const gv_hdr_t *hdr; gv_init_t init; const uint8_t *data, *data_end; } modrun_builtin_t;
extern const modrun_builtin_t modrun_builtins[];
bool partc_ok(void);                         // part C is there and this build's (the built-in modules)
int modrun_builtin_count(void);              // how many may run: none when part C is missing or another build's

// One module found, as the list shows it
typedef struct {
  gv_entry_t e;
  char name[20], info[40];                   // from its header, terminated (a damaged file: its file name)
  char file[13];                             // a card module's 8.3 name
  uint8_t builtin;                           // index in modrun_builtins, for a built-in module
} modrun_mod_t;

// The list lives in the module RAM while no module runs (fixed RAM has no room for it): starting a
// module overwrites it, so modrun_valid() goes false and the list screen scans again when it shows.
// A refusal at start (a file changed since the scan, or init gave no module) is kept apart and put
// back on its row by the next scan.
//
// Lists the modules again (the card's are read in pieces and checked); returns the rows, < 0 for no
// card with no built-in module either. *card is set to the card's state: 1 read, 0 no card.
int modrun_scan(int *card);
bool modrun_valid(void);
int modrun_name_cmp(const char *a, const char *b);   // < 0, 0, > 0: the order of the rows
int modrun_rows(void);
const modrun_mod_t *modrun_row(int r);       // row r: the chosen entry of its id (while valid)
// Starts row r's module (read again and checked, the zeroed data cleared, init called): GV_OK,
// or why not (gv_check_t, which the next scan puts on the row)
int modrun_start(int r);
const gv_mod_t *modrun_current(void);        // the running module, or NULL
const char *modrun_current_name(void);       // its name, from its header
void modrun_stop(void);                      // BACK: leave() and drop it

// The card's side (storage/modfiles.c on the unit, a stand-in in the simulator): one file at a time
int  modcard_list(char names[][13], int max);                // GRIMOIRE/MODULES/*.GVM; < 0 no card
int  modcard_open(const char *name, uint32_t *size);         // 0 open, < 0 not
int  modcard_read(uint8_t *dst, uint32_t n);                 // the next bytes: bytes read, < 0 error
void modcard_close(void);
// One file at a time inside GRIMOIRE/ for a module (api.c checks the name): >= 0 open, < 0 no card
int  modfile_open(const char *name, int append);
int  modfile_read(const char *name, uint32_t offset, void *dst, uint32_t n);   // opens and closes it; the bytes read, -1: no such file
bool modfile_reading(void);                  // one is open to be read from
int  modfile_write(const void *p, uint32_t n);               // bytes written, < 0 error
void modfile_close(void);
// module_view.c: draw the running module's view now (api->redraw)
void modview_redraw(void);
void modview_picture(int y, const uint16_t *row);  // a row of the view's picture (gv_view_t.pic_h)
// The module RAM: GV_MOD_BASE on the unit
uint8_t *modrun_ram(void);
uint32_t modrun_room(void);                  // for a card module on this unit: GV_MOD_SIZE, or GV_MOD_SIZE_MAX with 40 KB of RAM
uint8_t *modrun_take_ram(void);              // for USB drive mode: no module runs, the list is gone (modrun_valid)

// api.c: the table given to init, and what the module view needs of it
const gv_api_t *gv_api(void);
void gv_api_reset(void);                     // a module starts: no tick, no file, no keypad
uint32_t gv_api_tick_ms(void);               // set_tick's period, 0 none
bool gv_api_live(void);                      // a module wants the main loop's sweep
bool gv_api_live_done(void);                 // api->live: a whole sweep of what it asked for is there (asks again when something else was swept)
int gv_api_file_busy(void);                  // a file is open: the screen is not drawn

#endif
