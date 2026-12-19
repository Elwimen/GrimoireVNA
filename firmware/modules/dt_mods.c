/* Modified for GrimoireVNA: moved from DipStick vna_modules/dt_mods.c (DT-2.0 test 7 + overlay-poc ae8c9b8); include paths flattened. See CREDITS.md. */
/*
 * DipStick modules, the firmware side (make TARGET=F303 MODS=1). Included by dt_ui.c, after U and M.
 * Advanced > Modules lists the .DSM files in DIPSTICK/MODS; opening one copies it into the module RAM, checks
 * it and hands it the screen until BACK. See dt_mod_api.h for the contract.
 *
 * Nothing is loaded at power-on: a module that crashes the unit is simply not opened again.
 * The PC simulator has no card: it lists the modules compiled into it (dt_mod_host[]) and runs
 * them through the same code from dt_mod_start() on.
 * GPL v3 or later, same as NanoVNA-D.
 */
#include "dt_mod_api.h"
#ifdef DT_USB_DRIVE
#include "dt_usbdrive.h"
#endif

static void dt_render(void);
int dt_range_cal_slot(freq_t lo, freq_t hi);     // dt_analyzer.c

#if defined(__arm__)
#define DT_MOD_MEM ((uint8_t *)DT_MOD_BASE)      // the linker keeps everything else below it (STM32F303xC.ld)
#else
static uint8_t dt_mod_mem_host[DT_MOD_SIZE] __attribute__((aligned(8)));
#define DT_MOD_MEM dt_mod_mem_host
#endif

// While no module runs, the list of the card's modules is kept in the module RAM itself
#define DT_MOD_MAX  DT_LIST_MAX
#define DT_MOD_FILE 24                           // FatFs keeps names up to FF_MAX_LFN (22)
typedef struct { char file[DT_MOD_FILE]; char name[20]; char info[40]; } dt_mod_entry_t;
#define DT_MOD_LIST ((dt_mod_entry_t *)DT_MOD_MEM)
_Static_assert(DT_MOD_MAX * sizeof(dt_mod_entry_t) <= DT_MOD_SIZE, "the module list fits the module RAM");

static struct {
  const dt_mod_t *mod;                           // the module running, NULL none
  uint8_t n;                                     // modules listed
  uint8_t sel;                                   // the one opened last (its row in the list)
  const char *err;                               // shown under the list: no card, or why one did not open
  uint8_t err_row;                               // ...when this row is highlighted
  uint32_t lo, hi;                               // the last sweep, for api.freq()
  uint16_t points;
  dt_mod_view_t v;                               // what the module showed last
} DM;

//------------------------------------------------------------------------------
// What a module may call
//------------------------------------------------------------------------------
static int dt_mod_sweep(uint32_t lo, uint32_t hi, uint16_t points) {
  if (hi <= lo) return 0;
  if (points < 2) points = 2;
  if (points > SWEEP_POINTS_MAX) points = SWEEP_POINTS_MAX;
  int slot = dt_range_cal_slot(lo, hi);
  if (slot < 0) return 0;
  load_properties(slot);
  dt_sweep_now(lo, hi, points);
  DM.lo = lo; DM.hi = hi; DM.points = points;
  return points;
}
static void dt_mod_point(int port, int i, float *re, float *im) {
  if (i < 0 || i >= DM.points) { *re = *im = 0.0f; return; }
  *re = measured[port][i][0];
  *im = measured[port][i][1];
}
static void dt_mod_s11(int i, float *re, float *im) { dt_mod_point(0, i, re, im); }
static void dt_mod_s21(int i, float *re, float *im) { dt_mod_point(1, i, re, im); }
static uint32_t dt_mod_freq(int i) {
  if (DM.points < 2 || i < 0) return DM.lo;
  if (i >= DM.points) i = DM.points - 1;
  return DM.lo + (uint32_t)((uint64_t)(DM.hi - DM.lo) * (unsigned)i / (unsigned)(DM.points - 1));
}
static int dt_mod_band(uint32_t *lo, uint32_t *hi, const char **name) {
  if (dt_band < 0) return 0;
  if (lo) *lo = dt_band_lo(dt_band);
  if (hi) *hi = dt_band_hi(dt_band);
  if (name) *name = dt_bands[dt_band].name;
  return 1;
}
static void dt_mod_redraw(void) { U.dirty = true; dt_render(); }

static const dt_mod_api_t dt_mod_api = {
  DT_MOD_API, sizeof(dt_mod_api_t),
  dt_mod_sweep, dt_mod_s11, dt_mod_s21, dt_mod_freq, dt_mod_band,
  dt_fmt_uint, dt_fmt_fixed, dt_mod_redraw,
};

//------------------------------------------------------------------------------
// Loading
//------------------------------------------------------------------------------
static uint32_t dt_crc32(const uint8_t *p, uint32_t n) {   // as zlib.crc32
  uint32_t c = 0xFFFFFFFFu;
  while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
  return ~c;
}

#ifdef DT_USB_DRIVE
#define DT_MODS_NONE "No modules on the card yet. USB drive shows the card on a PC: copy .DSM files into " DT_MOD_DIR "."
#define DT_MODS_ROWS (DM.n + 1)                  // the modules, then USB drive
#else
#define DT_MODS_NONE "No modules on the card. They go in " DT_MOD_DIR " as .DSM files."
#define DT_MODS_ROWS DM.n
#endif

static void dt_mod_copy(char *d, const char *s, int n) {   // bounded, always terminated
  while (--n > 0 && *s) *d++ = *s++;
  *d = 0;
}

// The module is in DT_MOD_MEM, sz bytes as read: check it, clear its zeroed data, start it
static const char *dt_mod_start(uint32_t sz) {
  dt_mod_hdr_t *h = (dt_mod_hdr_t *)DT_MOD_MEM;
  if (sz < sizeof *h || h->magic != DT_MOD_MAGIC || h->hdr_size != sizeof *h) return "Not a DipStick module.";
  if (h->api != DT_MOD_API) return "Made for another DipStick version.";
#if defined(__arm__)
  uint32_t init = (uint32_t)h->init;
  if (h->base != DT_MOD_BASE || h->load_size != sz || h->mem_size < sz || h->mem_size > DT_MOD_SIZE ||
      init < DT_MOD_BASE + sizeof *h || init >= DT_MOD_BASE + sz)
    return "The module file is damaged.";
  uint32_t crc = h->crc;
  h->crc = 0;
  if (dt_crc32(DT_MOD_MEM, sz) != crc) return "The module file is damaged (CRC).";
  h->crc = crc;
  memset(DT_MOD_MEM + sz, 0, h->mem_size - sz);
  __DSB(); __ISB();                              // the code just written is what runs next
#endif
  DM.mod = h->init(&dt_mod_api);
  if (!DM.mod || !DM.mod->build) { DM.mod = NULL; return "The module did not start."; }
  return NULL;
}

// Drop the module: it may tidy up, then the band goes back as Antenna Check has it
static void dt_mod_leave(void) {
  if (!DM.mod) return;
  if (DM.mod->leave) DM.mod->leave();
  DM.mod = NULL;
  DM.points = 0;
  if (dt_band >= 0) dt_select_band(dt_band);
  U.have = false;
}

#ifdef __USE_SD_CARD__
// Every DIPSTICK/MODS/*.DSM with a module header, into DT_MOD_LIST
static void dt_mod_scan(void) {
  dt_mod_leave();
  DM.n = 0; DM.err = NULL;
  DM.err_row = 0;
  if (f_mount(fs_volume, "", 1) != FR_OK) { DM.err = "No SD card. Modules are files on the card, in " DT_MOD_DIR "."; return; }
  DIR dj; FILINFO fno;
  FRESULT fr = f_findfirst(&dj, &fno, DT_MOD_DIR, "*.DSM");
  for (; fr == FR_OK && fno.fname[0] && DM.n < DT_MOD_MAX; fr = f_findnext(&dj, &fno)) {
    char path[sizeof DT_MOD_DIR + DT_MOD_FILE + 1];
    dt_mod_hdr_t h;
    UINT r = 0;
    if (strlen(fno.fname) >= DT_MOD_FILE) continue;
    strcpy(dt_cat(dt_cat(path, DT_MOD_DIR), "/"), fno.fname);
    if (f_open(fs_file, path, FA_READ) != FR_OK) continue;
    bool ok = f_read(fs_file, &h, sizeof h, &r) == FR_OK && r == sizeof h && h.magic == DT_MOD_MAGIC;
    f_close(fs_file);
    if (!ok) continue;
    dt_mod_entry_t *e = &DT_MOD_LIST[DM.n++];
    strcpy(e->file, fno.fname);
    dt_mod_copy(e->name, h.name, sizeof e->name);
    if (h.api != DT_MOD_API) dt_mod_copy(e->info, "Made for another DipStick version.", sizeof e->info);
    else dt_mod_copy(e->info, h.info, sizeof e->info);
  }
  f_closedir(&dj);
  if (!DM.n) DM.err = DT_MODS_NONE;
}

static const char *dt_mod_load(int i) {
  char path[sizeof DT_MOD_DIR + DT_MOD_FILE + 1];
  strcpy(dt_cat(dt_cat(path, DT_MOD_DIR), "/"), DT_MOD_LIST[i].file);   // before the module overwrites the list
  if (f_mount(fs_volume, "", 1) != FR_OK) return "No SD card.";
  if (f_open(fs_file, path, FA_READ) != FR_OK) return "Could not open the module file.";
  UINT sz = (UINT)f_size(fs_file), r = 0;
  bool ok = sz >= sizeof(dt_mod_hdr_t) && sz <= DT_MOD_SIZE &&
            f_read(fs_file, DT_MOD_MEM, sz, &r) == FR_OK && r == sz;   // main RAM: SD DMA can write it
  f_close(fs_file);
  if (!ok) return sz > DT_MOD_SIZE ? "The module is too big for this firmware." : "Could not read the module file.";
  return dt_mod_start(sz);
}
#else
// The simulator: the modules it was built with stand in for the card's files
static void dt_mod_scan(void) {
  dt_mod_leave();
  DM.n = 0; DM.err = NULL;
  for (int i = 0; dt_mod_host[i] && DM.n < DT_MOD_MAX; i++) {
    dt_mod_entry_t *e = &DT_MOD_LIST[DM.n++];
    dt_mod_copy(e->file, "HOST.DSM", sizeof e->file);
    e->file[0] = (char)('0' + i);                // which one, for dt_mod_load()
    dt_mod_copy(e->name, dt_mod_host[i]->name, sizeof e->name);
    dt_mod_copy(e->info, dt_mod_host[i]->info, sizeof e->info);
  }
  DM.err_row = 0;
  if (!DM.n) DM.err = DT_MODS_NONE;
}
static const char *dt_mod_load(int i) {
  const dt_mod_hdr_t *h = dt_mod_host[DT_MOD_LIST[i].file[0] - '0'];
  memcpy(DT_MOD_MEM, h, sizeof *h);              // overwrites the list, as reading the file does
  return dt_mod_start(sizeof *h);
}
#endif

//------------------------------------------------------------------------------
// The two screens: the list (V_MODS) and the module's own (V_MOD)
//------------------------------------------------------------------------------
static void dt_mods_open(uint8_t sel) {          // Advanced > Modules, and BACK from a module
  dt_mod_scan();
  dt_go(V_MODS, sel < DT_MODS_ROWS ? sel : 0);
}

#ifdef DT_USB_DRIVE
//------------------------------------------------------------------------------
// USB drive (V_DRIVE): the card on a PC, to copy modules onto it. The USB side runs in this
// thread until DONE, and calls back to redraw.
//------------------------------------------------------------------------------
static dt_usbdrive_t DU;

// The drive runs inside the input handling that opened it, so ui_process() does not get to do
// its part until DONE: re-arm the touch interrupt (touch_check() disarms it), and forget the push
// that opened it (buttons interrupt on press only: a stale last_button hides the next push).
static bool dt_drive_stop(void) {                // DONE: a push of the jog, or a tap on the key
  bool done = false;
  if (operation_requested & OP_LEVER) {
    if (btn_check() & EVT_BUTTON_SINGLE_CLICK) { btn_wait_release(); done = true; }   // turning the jog is not DONE
  }
  if (operation_requested & OP_TOUCH) {
    if (touch_check() == EVT_TOUCH_PRESSED) {
      int lx, ly, x, y;
      touch_position(&lx, &ly);
      dt_touch_to_portrait(lx, ly, &x, &y);
      if (y >= DT_KEYS_Y) done = true;
      dt_touch_wait_up();
    }
  }
  operation_requested = OP_NONE;
  touch_start_watchdog();                        // or the next tap is never seen
  if (done) last_button = 0;
  return done;
}
static void dt_drive_status(const dt_usbdrive_t *st) { DU = *st; U.dirty = true; dt_render(); }

static void dt_drive_open(void) {
  memset(&DU, 0, sizeof DU);
  dt_go(V_DRIVE, 0);
  dt_render();
  last_button = 0;                               // the push that opened it is over
  touch_start_watchdog();                        // a tap on OPEN disarmed it
  int r = dt_usbdrive_run(dt_drive_stop, dt_drive_status);
  dt_mods_open(0);                               // read the card again: the PC may have changed it
  U.sel = DM.n;                                  // the USB drive row
  DM.err = r < 0 ? "No SD card, or it did not answer. Put one in and try again." : "USB is the serial port again. New modules are in the list.";
  DM.err_row = DM.n;
  U.dirty = true;
}

static void dt_drive_model(void) {               // V_DRIVE
  static char size[16], rd[16], wr[16];
  M.screen = DT_SCR_MENU; M.title = "USB DRIVE";
  M.items[0].label = "PC";
  M.items[0].value = DU.ejected ? "ejected" : DU.connected ? "connected" : "waiting";
  M.items[0].value_good = DU.ejected;
  M.items[1].label = "SD card";
  dt_cat(dt_fmt_fixed(size, DU.sectors / 2097152.0f, DU.sectors < 20971520 ? 1 : 0), " GB");   // 2097152 sectors = 1 GiB
  M.items[1].value = DU.sectors ? size : "-";
  M.items[2].label = "Read";    dt_cat(dt_fmt_uint(rd, DU.kb_read), " KB");    M.items[2].value = rd;
  M.items[3].label = "Written"; dt_cat(dt_fmt_uint(wr, DU.kb_written), " KB"); M.items[3].value = wr;
  M.n_items = 4;
  M.sel = 0xFF;                                  // nothing to choose here
  M.note = DU.ejected ? "Ejected. Press DONE to go back." :
           DU.connected ? "The card is a drive on the PC. Copy modules into " DT_MOD_DIR ", eject the drive on the PC, then press DONE." :
           "Connect the H4 to a PC with a USB cable. The card shows as a drive.";
  dt_set_keys("DONE", NULL, NULL, NULL);          // one key, the width of the screen (as on a help page)
}
#endif

static void dt_mod_open(int i) {
#ifdef DT_USB_DRIVE
  if (i == DM.n) { dt_drive_open(); return; }
#endif
  if (i >= DM.n) return;
  DM.sel = (uint8_t)i;
  const char *err = dt_mod_load(i);
  if (err) {                                     // the list was overwritten: read it again, say why
    dt_mod_scan();
    DM.err = err; DM.err_row = DM.sel;
    dt_go(V_MODS, DM.sel);
    return;
  }
  DM.err = NULL;
  dt_go(V_MOD, 0);
}

static void dt_mod_back(void) {
  dt_mods_open(DM.sel);
}

static void dt_mods_model(void) {                // V_MODS
  M.screen = DT_SCR_MENU; M.title = "MODULES";
  for (int i = 0; i < DM.n; i++) M.items[i].label = DT_MOD_LIST[i].name;
  M.n_items = DT_MODS_ROWS;
  M.note = U.sel < DM.n ? DT_MOD_LIST[U.sel].info : NULL;
#ifdef DT_USB_DRIVE
  M.items[DM.n].label = "USB drive";
  M.items[DM.n].value = "copy from a PC";
  if (U.sel == DM.n) M.note = DM.n ? "Shows the SD card on a PC, to copy modules into " DT_MOD_DIR "." : DT_MODS_NONE;
#endif
  if (DM.err && (U.sel == DM.err_row || !DM.n)) M.note = DM.err;
  dt_set_keys("BACK", "UP", "DOWN", DT_MODS_ROWS ? "OPEN" : NULL);
}

static void dt_mod_model(void) {                 // V_MOD
  memset(&DM.v, 0, sizeof DM.v);
  DM.v.sel = U.sel;
  if (DM.mod) DM.mod->build(&DM.v);
  if (DM.v.n_rows > DT_MOD_ROWS) DM.v.n_rows = DT_MOD_ROWS;
  if (U.sel >= DM.v.n_rows) M.sel = U.sel = 0;
  M.screen = DT_SCR_MENU;
  M.title = DM.v.title ? DM.v.title : "MODULE";
  for (int i = 0; i < DM.v.n_rows; i++) {
    const dt_mod_row_t *r = &DM.v.rows[i];
    M.items[i].label = r->label ? r->label : "";
    M.items[i].value = r->value;
    M.items[i].value_good = r->good;
    M.items[i].value_warn = r->warn;
    M.items[i].stars = r->stars > 5 ? 5 : r->stars;
  }
  M.n_items = DM.v.n_rows;
  M.note = DM.v.note;
  dt_set_keys("BACK", "UP", "DOWN", DM.v.action);
}

static void dt_mod_key(int k) {                  // V_MOD: BACK, UP, DOWN, the module's action
  if (k == 0) { dt_back(); return; }
  if (k == 1 || k == 2) { dt_move(k == 1 ? -1 : 1); return; }
  if (k == 3 && DM.mod && DM.v.action && DM.mod->action) { DM.mod->action(); U.dirty = true; }
}

static void dt_mod_select(void) {
  if (DM.mod && DM.mod->select && U.sel < DM.v.n_rows) { DM.mod->select(U.sel); U.dirty = true; }
}
