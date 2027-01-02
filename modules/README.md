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

| Module | Id | Version | Built in | As a card file: RAM, code too |
|---|---|---|---|---|
| Dip Finder (`dips.c`) | DIPS | 2 | yes | 2.0 KB |
| Coax Test (`coaxtest.c`) | COAX | 1 | yes | 5.9 KB (`COAXTEST.GVM`) |
| Loss/Gain (`lossgain.c`) | LOSS | 2 | yes | 3.0 KB (`LOSSGAIN.GVM`) |
| Filter Check (`filtercheck.c`) | FILT | 3 | yes | 5.5 KB (`FILTER.GVM`) |
| Choke Check (`chokecheck.c`) | CHOK | 1 | yes | 2.6 KB (`CHOKE.GVM`) |
| RLC Meter (`rlc.c`) | RLCM | 1 | no (until 2027-01-02) | 7.1 KB: only units with 40 KB of RAM |
| LC Match (`lcmatch.c`) | LCMA | 2 | no | 4.8 KB |
| Crystal (`crystal.c`) | XTAL | 1 | no | 3.5 KB |
| Counter (`counter.c`) | CNTR | 2 | no | 14.2 KB: only units with 40 KB of RAM |
| Generator (`siggen.c`) | GENR | 4 | no | 7.0 KB: only units with 40 KB of RAM |
| Digital (`digital.c`), FT8, FT4, JT65, WSPR | DIGI | 3 | no | 13.8 KB: only units with 40 KB of RAM |
| SSTV (`sstv.c`) | SSTV | 1 | no | 10.1 KB: only units with 40 KB of RAM |
| Text (`textrx.c`): Morse, RTTY, Navtex heard | TEXT | 1 | no | 13.1 KB: only units with 40 KB of RAM |
| Pictures (`picrx.c`): SSTV and weather fax heard | PICS | 1 | no | 14.3 KB: only units with 40 KB of RAM |
| Nav (`nav.c`): VOR and ILS heard | NAVI | 1 | no | 5.6 KB |
| Mesh (`mesh.c`, `lora_rx.h`): MeshCore packets heard | MESH | 1 | no | 12.9 KB: only units with 40 KB of RAM |
| Meshtastic (`meshtas.c`, `fold_rx.h`): its packets heard, 250 kHz wide | MTAS | 1 | no | 14.3 KB: only units with 40 KB of RAM |
| Radio Clock (`dcf77.c`) | DCFC | 1 | no | 6.1 KB: only units with 40 KB of RAM |
| Packet (`packet.c`) | PACK | 3 | no | 14.3 KB: only units with 40 KB of RAM |
| Modulation (`modmeter.c`) | MODU | 2 | no | 8.3 KB: only units with 40 KB of RAM |

Every module builds both ways (constitution VI). The firmware's analysis code a module uses
(`analysis/port2.c`, `analysis/cable.c`, and the functions of `measure/vna_math.c` they call) is in part
C for the built-in ones and linked into the card file (`Makefile`, `SRC_<name>`). To update a built-in
module from the card, raise its version: the same version on the card does not replace it.

Part C shares 54 KB with part B (the fonts, texts and some screens), with 16 bytes of marks;
`make -C firmware size-check` reports it.

`fm_rx.h` (an FM channel out of the firmware's stream, `api->rx_stream`) and `ax25_rx.h` (packets of 1200 baud out of
that) are the parts of the receiving modules that others can use.

`setup.h` keeps what a module was set to in a small file of its own (`GRIMOIRE/<ID>.SET`) for the next time it is
opened; what is on or sending is never kept.

To build a module in:

1. `firmware/Makefile`: add `../modules/<name>.c` to the sources.
2. `firmware/platform/h4.ld`: add `*<name>.o(.text .text.* .rodata .rodata.*)` to `.gv_partc`, and an
   overlay section `.gvb_<name> { *<name>.o(.data .data.* .bss .bss.* COMMON) . = ALIGN(4); }`; the
   end mark's address and the 6 KB assert name the last overlay section.
3. `firmware/Makefile`: add `-R .gvb_<name>` to `BIN` and `-j .gvb_<name>` to part B's objcopy (part C is written with it).
4. `firmware/modules/builtin.c`: its header, its `<var>_init` and its `__load_start_gvb_<name>`,
   `__load_stop_gvb_<name>` in `modrun_builtins`.
