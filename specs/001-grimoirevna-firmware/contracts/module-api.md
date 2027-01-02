# Contract: Module File Format and Module API v1

**Requirements**: FR-050 to FR-055, FR-060, FR-061 · **Constitution**: VI (1.1.0) · **Research**: R8, R13, R16

Grown from the prototype proven on a 4.3_MS unit on 2026-12-19 (`dt_mod_api.h` in DipStick
`overlay-poc`). The names change from `dt_` to `gv_` and the magic number from `DSM1` to `GVM1`.

## Location on the card

The files are `GRIMOIRE/MODULES/<NAME>.GVM`. NAME is up to 8 characters; long file names are
accepted up to 22 characters. The list shows each file's header name, not its file name.

## Built-in modules

A module can also be built into the firmware image (FR-055): from the same source, against the same
API, with the same header. Built-in modules sit in **part C** of the image (research R16), after
part B and before the font area (research R18), and part C starts and ends with a build mark that
part A checks, as part B does. A built-in module's code and constants run from flash; only its data
and the data that starts at zero go into the module RAM, so the 6 KB limit applies to its RAM,
not its code. The exact header fields for that split (where in the image its initial data is) are
fixed with T136.

## Which one runs

The list holds one row per module ID. When a built-in module and a card module have the same ID,
the one with the newer version runs, and the row says which ("from card"). With the same version,
the built-in one runs. A card module that fails a check is refused on its row and the built-in one
stays usable.

## Where a module runs

A card module is linked to run at **0x20006800** and uses up to **0x3800 bytes (14 KB)**: its code,
its constants and data, and the data that starts at zero. Over **0x1800 bytes (6 KB)** it reaches into the
RAM above 32 KB, and runs only on units where that passes the test at start (constitution II, 1.3.0); others
refuse it. A built-in module's data stays within 6 KB, so it runs everywhere. That RAM is main SRAM, so DMA can read and
write it. Nothing else uses it while a module runs. While none runs, it holds the module list.

## Header (96 bytes, little-endian; built-in and card modules)

| Offset | Size | Field | Rule |
|---|---|---|---|
| 0 | 4 | magic | `GVM1` (0x314D5647) |
| 4 | 2 | api | Must equal the firmware's `GV_MOD_API` (1 for v1) |
| 6 | 2 | hdr_size | 96 |
| 8 | 4 | base | 0x20006800 |
| 12 | 4 | load_size | The file size in bytes |
| 16 | 4 | mem_size | load_size plus the data that starts at zero. At most 0x3800. |
| 20 | 4 | crc32 | CRC-32 (as zlib) of the whole file, with this field set to 0 |
| 24 | 4 | init | The entry point's address, inside the file and past the header (Thumb bit set) |
| 28 | 20 | name | Null-terminated, shown in the list |
| 48 | 40 | info | Null-terminated, shown under the list |
| 88 | 4 | id | Four ASCII characters naming the module, for example `DIPS`. The same in every version. |
| 92 | 2 | version | Increases with each release of the module. Decides between a built-in and a card module with the same id. |
| 94 | 2 | flags | Bit 0: built in. Other bits 0 in v1. |

**The loader's checks, in order.** The first failure decides the message shown on the module's row:

| Check | Message |
|---|---|
| The magic number and header size | "Not a GrimoireVNA module." |
| The API version | "Made for another GrimoireVNA version." |
| base, the sizes and init | "The module file is damaged." |
| The CRC | "The module file is damaged (CRC)." |
| The file fits | "The module is too big for this firmware." |
| The unit has the RAM | "Needs more memory than this unit has." |
| init returns a module with a `build` function | "The module did not start." |

## The module's side

```c
const gv_mod_t *init(const gv_api_t *api);    // called once after loading

typedef struct {
  void (*build)(gv_view_t *v);   // fill the view; called before every draw; v starts zeroed
  void (*action)(void);          // the action key
  void (*select)(int row);       // jog push or a tap on a row (list views)
  void (*tick)(void);            // periodic call if requested with api->set_tick (may be NULL)
  void (*leave)(void);           // BACK: about to be dropped (may be NULL)
} gv_mod_t;
```

## Views (the firmware draws them)

A module never draws pixels. `build()` fills one of these views:

| Kind | Content |
|---|---|
| `GV_VIEW_LIST` | Title, up to 10 rows (label, value, good or warn colour, 0–5 rating), a note, an action key (8 in the prototype; 10 since 2026-12-22, for Choke Check's HF bands). |
| `GV_VIEW_BIG` | Title, one big value with its unit and rating, up to 4 detail rows, a note, an action key. Laid out like Antenna Check. |
| `GV_VIEW_CHART` | Title, up to 101 points of one or two traces (y values per x step), the axis labels, one marker row, a note, an action key. Drawn like the SWR chart, including the landscape option. With `log` set both scales are logarithmic: the values are log10, labelled 0.1 to 10k (RLC Meter's impedance chart). |

A list view of up to 6 rows may add a circuit (`circuit`, `n_circuit`, `from`, `to`): up to 4 coils, capacitors
and resistors, in series, to ground, or (the last) across all the others, each with a name and a value, drawn under the note from left to right
(LC Match; added 2026-12-24, before API v1 shipped; a module checks `view_size` first).

A chart may give `stops`, the points its marker steps through with the jog (past the last: the keys; a tap
near one goes to it), and `pick`: a push, or a tap on the marker, calls `select()` with the marker's point
(Counter; added 2026-12-30, a module checks `view_size` first). With `hold` set, a finger held above the keys calls
`select(GV_HOLD)`; the jog needs another way to the same (a key). A big view with `series[0]` gets a small chart of it under the note.

Any view may add one more key left of the action (`key2`), which calls the module's `key2()`.

Every text a module gives is copied or used before `build()` returns, or must stay valid until the
next `build()`.

## The firmware's side: `gv_api_t`, version 1

The table starts with `uint16_t version, size`. Entries are only ever added at the end. A module
checks `size` before using an entry added after the version it was built for.

| Function | Purpose |
|---|---|
| `int sweep(uint32_t lo, uint32_t hi, uint16_t points)` | Sweeps both ports with the calibration that covers the range. Returns the points swept, or 0 when none covers it. |
| `void s11(int i, float *re, float *im)` / `void s21(...)` | Calibrated values at point i. |
| `uint32_t freq(int i)` | The frequency of point i. |
| `void range(lo, hi)` | The range the measuring tools share, set by the user (FR-035); a view with `range` set gets a RANGE key for it. |
| `int cal_state(void)` | Calibrated, rough or none, for the last sweep. |
| `int band(uint32_t *lo, uint32_t *hi, const char **name)` | The band in use: 1, or 0 when there is none. |
| `float z_ref(void)` | 50 or 75 ohm, from Settings. |
| `char *fmt_uint(char *p, uint32_t v)` / `char *fmt_fixed(char *p, float v, int dec)` | Number to text. Returns the end of the text. |
| `void redraw(void)` | Draws the view now, for example "Measuring..." before a sweep. |
| `void keypad(const char *prompt, uint32_t now, uint32_t lo, uint32_t hi, const char *unit, void (*done)(uint32_t v))` | Opens the number keypad for a whole number from lo to hi. `done(v)` runs once a number is entered and the module's view is current again; nothing happens on BACK. With the unit "MHz" (since 2027-01-01) it is the frequency keypad, with MHz, kHz and Hz keys, and now, lo, hi and v are in Hz. It does not block: the keypad is a screen of its own (changed 2026-12-21 from a blocking call, before API v1 shipped). |
| `int file_open(const char *name, int append)` / `int file_write(const void *p, uint32_t n)` / `void file_close(void)` | One file at a time, inside `GRIMOIRE/` only. Returns < 0 with no card. The screen is not drawn while a file is open. append 1: behind what is there; 2 (since 2027-01-02): to read from it with `file_read`, some 2 ms each instead of 22. |
| `int now(gv_time_t *t)` | Date and time. Returns 0 when the clock has not been set. |
| `void set_tick(uint32_t ms)` | Calls `tick()` every ms (minimum 20, since 2026-12-30; 0 to stop), for the logger, or for long work done in slices: keys are handled between two. `action()` and `select()` run while the key that called them is still pending, so `rx_samples` and `rx_iq` give nothing there: use them in `tick()`. |
| `int cal_steps(void)` | The calibration of the last sweep: which steps it was made with (bit 0 OPEN, 1 SHORT, 2 LOAD, 3 THRU). PORT 2 measurements need THRU (FR-042). Added 2026-12-22, before API v1 shipped. |
| `uint16_t view_size` | The size of the firmware's `gv_view_t`: a module checks it before setting `log` or `key2`. Added 2026-12-23, before API v1 shipped. |
| `int live(uint32_t lo, uint32_t hi, uint16_t points)` | Measuring all the time without holding up the jog: the main loop sweeps the range from now on, and `tick()` runs after each whole sweep. 0 when no calibration covers it; points 0 stops. Added 2026-12-23, before API v1 shipped. |
| `int units(void)` | 0 metres, 1 feet (Settings). Added 2026-12-26, before API v1 shipped: a module checks `size` (`GV_API_HAS`). |
| `int bands(int group, int k, uint32_t *lo, uint32_t *hi, const char **name)` | How many bands a group has (HF, VHF/UHF, LoRa/ISM, other), and band k's edges in the user's ITU region and its name. Added 2026-12-26, as `units`. |
| `uint32_t rx(uint32_t lo, int port, int gain, uint32_t *uhz)` | The receiver alone, for signals from outside: the unit's own signal off, the LO at lo Hz (10 kHz to 290 MHz), listening on port 1 or 2 with the codec's gain in 0.5 dB steps. Returns the LO as it is, in whole hertz, the rest in `*uhz`; 0 when out of range. lo 0: off, the sweeps go on. The firmware turns it off when the module closes. Added 2026-12-29, as `units`. |
| `int rx_samples(int16_t *dst, int n, int skip)` | n samples in a row at 192 kHz, after `skip` buffers of 48 for the LO to settle. Fewer than n: a key or a touch came. Added 2026-12-29. |
| `int rx_iq(float *dst, int n, int buffers, int skip)` | n pairs (I, Q) of what is around 12 kHz, each the mean of `buffers` buffers, without a gap. Added 2026-12-29. |
| `int32_t clock_ppb(const int32_t *set)` | The 26 MHz crystal's error in parts of 10^9, 0: not known; with `set`, stores it in the settings. Added 2026-12-29. |
| `uint32_t ms(void)` | Milliseconds since the start. Added 2026-12-30. |
| `float *rx_buffer(void)` | 800 floats to work in while the receiver is on: the sweep's own, idle then. A USB command that sweeps writes over them. Added 2026-12-30. |
| `int rx_demod(float *dst, int n, int every, int skip)` | n pairs without a gap of a signal 48 kHz over the LO: Hz from there and the amplitude in counts, each the mean over `every` of 96,000 values a second (`firmware/measure/demod.h`; good to 37 kHz either way). 0: a key or a touch came. Added 2026-12-30. |
| `uint32_t tx(uint32_t f, int drive)` | PORT 1 as a generator, 10 kHz to 290 MHz, drive 0 to 3 (2 to 8 mA), or -1: silent, with no sweep either: f, or 0 when out of range. Nothing sweeps until `tx(0, 0)`, which also runs when the module closes. Added 2027-01-01. |
| `int tx_play(int32_t (*next)(uint32_t slot))` | Asks `next` every 250 us (by the codec's samples, from the same crystal) for millihertz from f, `GV_TX_OFF` or `GV_TX_END`. 1 at the end, 0 when a key or a touch came. Only in `tick()`. Added 2027-01-01. |
| `void text(const char *prompt, char *buf, int size, void (*done)(void))` | A pad of capitals, digits, `/ ? . -` and the space to change the text in buf (36 characters at most); done() after ENTER. Does not block. Added 2027-01-02. |
| `int tx_stream(int32_t (*next)(uint32_t n), uint32_t per_second, uint32_t *late)` | `tx_play` with 100 to 50,000 values a second by the CPU's clock; *late: how many were skipped. Added 2027-01-02. |
| `const char *station(int what, const char *set)` | The callsign (0) and the locator (1), kept in the settings for every mode that sends; with `set`, stores it. Added 2027-01-02. |
| `int file_read(const char *name, uint32_t offset, void *dst, uint32_t n)` | Bytes of a file under `GRIMOIRE/`; how many there were, -1 for none. Added 2027-01-02. |
| `uint32_t rx_stream(uint32_t rate, float shift, void (*block)(float *iq, int n))` | What is `shift` Hz over the LO as a complex signal around 0 Hz, without a gap, while the screen, the keys and the card go on (`firmware/measure/stream.h`): 96,000, 48,000, 24,000, 12,000 or 6,000 values a second, clean in the inner two thirds. `block` gets each millisecond's in a thread over the others: short, and nothing of this table in it. After `rx`; any other capture ends it, and `rx_buffer` is the stream's. `block` 0: ends it, returns the milliseconds lost. Rate 192,000: the samples as they are, 192 of 16 bits a call, for what is wider than one side; a call may then take up to 7 ms now and then. Added 2027-01-02. |
| `const uint32_t *turn`, `int fourier(uint32_t *z, int n, uint32_t *power)` | For receivers, out of the flash (`firmware/measure/tools.h`): a turn in 256 steps, cosine and sine in 16 bits each, and a Fourier transform of 256 or 128 such pairs: the strongest one's place, its power and that of all. May be used in `rx_stream`'s `block`. Added 2027-01-02. |
| `void aes(const uint8_t *key, uint8_t *block)` | AES-128: 16 bytes encrypted in place. Added 2027-01-02. |
| `int lora(gv_lora_t *l, const uint16_t *sym, int bits, int n, int head)` | LoRa's coding, from symbols to bytes: `GV_LORA_*`. Added 2027-01-02. |
| `void picture(int y, const uint16_t *row)`, `gv_view_t.pic_h` | A list view without rows can keep `pic_h` rows of the screen for a picture, 320 wide, which the module fills row by row in `tick()`. Added 2027-01-02. |
| `void set_now(const gv_time_t *t)` | Sets the unit's clock: this second begins now. Added 2027-01-02. |
| `gv_view_t.lines`, `n_lines` | A list view without rows shows up to 20 lines of 38 characters in the fixed-width font, for text from the air. Added 2027-01-02: check `view_size`. |
| `int copy_sweep(gv_point_t *dst, int max)` | Copies the last sweep's frequencies and S11 values, for FFT work such as TDR. For a streamed sweep (research R14) they come from the raw point spool on the SD card. |

## The module kit (`modules/`)

- `grimoire_module.h`: this contract in C, and the `GV_MODULE_HEADER()` macro.
- `mod.ld`, `crt.c`, `Makefile`: link at 0x20006800, provide memset and memcpy, use libgcc.
- `gvm_pack.py`: checks the header and writes the CRC.
- Example and v1 modules: `dips.c`, `lcmatch.c`, `crystal.c`, `linez0.c`, `tdr.c`, `logger.c`,
  `rlc.c`, `counter.c`, `modmeter.c`, `siggen.c`, `packet.c`, `digital.c`, `sstv.c`, `textrx.c`, `dcf77.c`, `picrx.c`, `nav.c`, `mesh.c`, `meshtas.c`.

Every module also builds for the PC (`-DGV_MOD_HOST`) and runs in the simulator through the same
loader code from the CRC check onwards.

## Safety

- Nothing loads at power-on (FR-052). A module runs only after OPEN.
- Modules run with full access to the hardware. The CRC catches damage, not malice: only load
  modules you trust (stated in the user manual).
- Stopping a module that has crashed is out of scope for v1. A restart brings the unit back,
  because nothing loads at start.
