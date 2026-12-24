# GrimoireVNA modules

A module is a measurement that is not part of every screen. It fills a view (a list, a big value or
a chart) and the firmware draws it (`grimoire_module.h`, specs/001-grimoirevna-firmware/contracts/module-api.md).

The same source builds three ways:

| Build | How | Where it runs |
|---|---|---|
| Card module | `make -C modules` gives `build/<NAME>.GVM`; copy it to `GRIMOIRE/MODULES` on the card (or `tools/unit.py put`) | Loaded into the module RAM at 0x20006800 when opened: 6 KB, or 14 KB on a unit whose RAM above 32 KB passes the test at start (About says so) |
| Built in | Listed in `firmware/modules/builtin.c` and `firmware/platform/h4.ld` (see below) | Code in part C of the image, data copied to the module RAM when opened |
| PC | Compiled into the simulator with `GV_MOD_HOST` (`tools/sim/sim_modules.c`) | The simulator's coverage walk and scenarios |

A card module with the same id and a newer version runs instead of the built-in one.

## Built-in modules

| Module | Id | Version | Part C: code and constants, data image | Module RAM (data) |
|---|---|---|---|---|
| Dip Finder (`dips.c`) | DIPS | 1 | 1,664 + 316 bytes | 316 bytes |
| Coax Test (`coaxtest.c`), built in only | COAX | 1 | see below | 1.7 KB |
| Loss/Gain (`lossgain.c`), built in only | LOSS | 1 | see below | 0.6 KB |
| Filter Check (`filtercheck.c`), built in only | FILT | 1 | see below | 0.3 KB |
| Choke Check (`chokecheck.c`), built in only | CHOK | 1 | see below | 0.3 KB |
| RLC Meter (`rlc.c`) | RLCM | 1 | see `size-check` | 1.4 KB; as a card file 7 KB, for units with 40 KB of RAM |
| LC Match (`lcmatch.c`), card file only | LCMA | 2 | - | 4.9 KB in all, code too: any unit |

"Built in only": the module calls the firmware's analysis code (`analysis/cable.c`, `port2.c`,
the band tables) directly, so it is not built as a card file (`modules/Makefile` CARD). The four
tools and `port2.c` take 10.8 KB of part C together with their data images; their menu tiles open
them (`ui/screens/menu.c`).

Part C shares 54 KB with part B (the fonts and texts), with 16 bytes of marks; `make -C firmware size-check` reports it.

To build a module in:

1. `firmware/Makefile`: add `../modules/<name>.c` to the sources.
2. `firmware/platform/h4.ld`: add `*<name>.o(.text .text.* .rodata .rodata.*)` to `.gv_partc`, and an
   overlay section `.gvb_<name> { *<name>.o(.data .data.* .bss .bss.* COMMON) . = ALIGN(4); }`; the
   end mark's address and the 6 KB assert name the last overlay section.
3. `firmware/Makefile`: add `-R .gvb_<name>` to `BIN` and `-j .gvb_<name>` to part B's objcopy (part C is written with it).
4. `firmware/modules/builtin.c`: its header, its `<var>_init` and its `__load_start_gvb_<name>`,
   `__load_stop_gvb_<name>` in `modrun_builtins`.
