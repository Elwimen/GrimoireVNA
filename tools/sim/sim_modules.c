/* GrimoireVNA simulator: the modules' card and the built-in modules (T093). GPL v3 or later. */
// The firmware's module code (modules/modrun.c, api.c, the two screens) runs as on the unit. The
// card's GRIMOIRE/MODULES is a list of files in memory (sim_mod_add), read through the same
// modcard_ calls as storage/modfiles.c; the built-in modules are the kit's modules built for the
// PC (GV_MOD_HOST), as part C will hold them on the unit, and sim_testmod.c. A card module that passes every check
// cannot run here (it is the unit's code): starting one gives "did not start".
#include <string.h>
#include "sim.h"
#include "modrun.h"

#define BUILTIN(var) extern const gv_hdr_t var##_header; const gv_mod_t *var##_header_init(const gv_api_t *a);
BUILTIN(dips) BUILTIN(testmod) BUILTIN(coax) BUILTIN(lossgain) BUILTIN(filter) BUILTIN(choke) BUILTIN(rlc) BUILTIN(lcmatch) BUILTIN(crystal) BUILTIN(counter) BUILTIN(modmeter) BUILTIN(siggen) BUILTIN(packet) BUILTIN(digital) BUILTIN(sstv) BUILTIN(textrx) BUILTIN(dcf77) BUILTIN(picrx) BUILTIN(nav) BUILTIN(mesh) BUILTIN(meshtas)
#define ENTRY(var) { &var##_header, var##_header_init, NULL, NULL }
// As firmware/modules/builtin.c lists them, and the test module second
const modrun_builtin_t modrun_builtins[] = { ENTRY(dips), ENTRY(testmod), ENTRY(coax), ENTRY(lossgain), ENTRY(filter), ENTRY(choke),
  ENTRY(rlc),   ENTRY(lcmatch), ENTRY(crystal), ENTRY(counter), ENTRY(modmeter), ENTRY(siggen), ENTRY(packet), ENTRY(digital), ENTRY(sstv), ENTRY(textrx), ENTRY(dcf77), ENTRY(picrx), ENTRY(nav), ENTRY(mesh), ENTRY(meshtas) };                          // from the card on the unit; here only with sim_card_modules
bool sim_card_modules;
#define CARD_MODULES 15
bool partc_ok(void) { return true; }
int modrun_builtin_count(void) { return partc_ok() ? (int)(sizeof modrun_builtins / sizeof modrun_builtins[0]) - (sim_card_modules ? 0 : CARD_MODULES) : 0; }

// The help pages: the file that goes on the card, read by the firmware's own code (storage/helpfile.c)
#include <stdio.h>
#include "helpfile.h"
bool sim_help_missing;                       // a card without it
static int next_byte(void *f) { return fgetc((FILE *)f); }
int helpfile_load(const char *name, char *buf, int size) {
  if (usbdrive_on) sim_drive_card_use++;
  if (!sim_card) return HELPFILE_NO_CARD;
  FILE *f = sim_help_missing ? NULL : fopen("../../card/" HELPFILE_PATH, "rb");
  if (!f) return HELPFILE_MISSING;
  int n = helpfile_page(next_byte, f, name, buf, size);
  fclose(f);
  return n;
}

#define SIM_MOD_FILES 8
static struct { char name[13]; const uint8_t *data; uint32_t size; } files[SIM_MOD_FILES];
static int n_files, open_i = -1;
static uint32_t pos;
int sim_mod_written;                         // bytes a module wrote to its file

void sim_mod_reset(void) { n_files = 0; open_i = -1; sim_mod_written = 0; modrun_stop(); }
void sim_mod_add(const char *name, const uint8_t *data, uint32_t size) {
  if (n_files >= SIM_MOD_FILES) return;
  strncpy(files[n_files].name, name, 12);
  files[n_files].data = data; files[n_files].size = size;
  n_files++;
}

int modcard_list(char names[][13], int max) {
  if (usbdrive_on) sim_drive_card_use++;
  if (!sim_card) return -1;
  int n = 0;
  for (int i = 0; i < n_files && n < max; i++) strcpy(names[n++], files[i].name);
  return n;
}
int modcard_open(const char *name, uint32_t *size) {
  for (int i = 0; i < n_files; i++)
    if (sim_card && !strcmp(files[i].name, name)) { open_i = i; pos = 0; *size = files[i].size; return 0; }
  return -1;
}
int modcard_read(uint8_t *dst, uint32_t n) {
  if (open_i < 0) return -1;
  uint32_t left = files[open_i].size - pos;
  if (n > left) n = left;
  memcpy(dst, files[open_i].data + pos, n);
  pos += n;
  return (int)n;
}
void modcard_close(void) { open_i = -1; }

// What the modules write, the first 4 KB of a file, kept until sim_modfiles_clear()
static struct { char name[21]; uint32_t size; uint8_t data[4096]; } own[6];
static int own_i = -1; static bool own_reading;
static int own_of(const char *name) { for (int i = 0; i < 6; i++) if (!strcmp(own[i].name, name)) return i; return -1; }
void sim_modfiles_clear(void) { memset(own, 0, sizeof own); own_i = -1; }
int modfile_open(const char *name, int append) {
  if (!sim_card) return -1;
  own_i = own_of(name);
  if (own_i < 0) own_i = own_of("");
  if (own_i < 0) return -1;
  own_reading = append == 2;
  if (own_reading && own[own_i].name[0] == 0) { own_i = -1; return -1; }
  strncpy(own[own_i].name, name, 20);
  if (!append) own[own_i].size = 0;
  return 0;
}
int modfile_write(const void *p, uint32_t n) {
  sim_mod_written += (int)n;
  if (own_i >= 0) for (uint32_t i = 0; i < n && own[own_i].size < sizeof own[0].data; i++) own[own_i].data[own[own_i].size++] = ((const uint8_t *)p)[i];
  return (int)n;
}
bool modfile_reading(void) { return own_i >= 0 && own_reading; }
void modfile_close(void) { own_i = -1; }
int modfile_read(const char *name, uint32_t offset, void *dst, uint32_t n) {
  int i = sim_card ? own_of(name) : -1;
  if (i < 0 || offset > own[i].size) return -1;
  if (n > own[i].size - offset) n = own[i].size - offset;
  memcpy(dst, own[i].data + offset, n);
  return (int)n;
}
