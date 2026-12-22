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
BUILTIN(dips) BUILTIN(testmod) BUILTIN(coax) BUILTIN(lossgain) BUILTIN(filter) BUILTIN(choke)
#define ENTRY(var) { &var##_header, var##_header_init, NULL, NULL }
// As firmware/modules/builtin.c lists them, and the test module second
const modrun_builtin_t modrun_builtins[] = { ENTRY(dips), ENTRY(testmod), ENTRY(coax), ENTRY(lossgain), ENTRY(filter), ENTRY(choke) };
bool sim_partc_missing;                       // part C's marks do not check (partc_ok, builtin.c)
bool partc_ok(void) { return !sim_partc_missing; }
int modrun_builtin_count(void) { return partc_ok() ? (int)(sizeof modrun_builtins / sizeof modrun_builtins[0]) : 0; }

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

int modfile_open(const char *name, int append) { (void)name; (void)append; return sim_card ? 0 : -1; }
int modfile_write(const void *p, uint32_t n) { (void)p; sim_mod_written += (int)n; return (int)n; }
void modfile_close(void) {}
