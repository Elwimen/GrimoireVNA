# Contract: USB Drive Mode

**Requirements**: FR-053 · **Story**: 6 · **Research**: R9

Taken from the prototype proven on a 4.3_MS unit on 2026-12-19: `dt_msc.c`, `dt_usbdrive.c` and
`tools/test_msc.c` (28 checks) in DipStick `overlay-poc`.

## How the user gets there

Main menu → **USB drive** (a SETUP tile), or Modules → **USB drive** (the last row). DONE is the only key, and the jog push does the
same. Turning the jog does nothing.

## The device

| Item | Value |
|---|---|
| USB ID | `0483:5720` (ST mass storage) |
| Class | Mass storage, SCSI transparent command set, Bulk-Only Transport |
| Endpoints | One bulk pair, 64 bytes (full speed) |
| LUNs | 1 |
| INQUIRY | removable, vendor `Grimoire`, product `NanoVNA SD card`, revision `1.0` |
| Capacity | From the card's CSD register, 512-byte sectors |

## SCSI commands

| Supported | Behaviour |
|---|---|
| TEST UNIT READY | Passes with a card and not ejected. Otherwise NOT READY / MEDIUM NOT PRESENT. |
| REQUEST SENSE | Reports the sense of the previous command, then clears it. |
| INQUIRY | 36 bytes. Requests for VPD pages are refused (ILLEGAL REQUEST / INVALID FIELD). |
| MODE SENSE (6) and (10) | Header only, with the write-protect bit. |
| START STOP UNIT | With eject: flush and mark ejected (the screen shows "ejected"). |
| PREVENT ALLOW MEDIUM REMOVAL, VERIFY (10) | Pass. |
| SYNCHRONIZE CACHE (10) | Flush, then pass. |
| READ FORMAT CAPACITIES, READ CAPACITY (10) | From the card's size. |
| READ (10), WRITE (10) | 512-byte sectors. Range checked. A write-protected card refuses writes. A medium error fills the rest with zeros and fails the command. |
| Anything else | ILLEGAL REQUEST / INVALID COMMAND. |

**Data phase rules:**
- A shorter reply ends with a short or zero-length packet.
- The CSW reports the residue.
- No endpoint is ever stalled.
- The serial number is the chip's unique ID in hex (24 digits).

## Session rules

1. **No card:** USB stays the serial port, and the drive screen says "No SD card, or it did not answer…".
2. **Entering the mode:** the shell is told the serial port is gone, USB is restarted as the
   drive, and the sweeps and screen updates stop. Only the drive screen is redrawn.
3. **While in the mode:** the firmware never reads or writes the card itself.
4. **DONE**, from a jog push or a tap in the key area:
   - the card is flushed and USB restarts as the serial port;
   - the module list is read again;
   - the USB drive row says "USB is the serial port again".
5. **The drive is a screen like any other.** The main loop serves the PC (`usbdrive_poll()`, up to
   about 100 ms at a time) where it would sweep, then runs input and drawing as always. The two
   hardware rules behind the 2026-12-19 bug (re-arm the touch interrupt after reading a touch,
   forget the push that opened the mode) are then kept by the same code as for every screen; the
   prototype ran a loop of its own inside the input handling.
6. **Reset recovery** (Bulk-Only Mass Storage Reset, then Clear Halt for both directions), and any
   other cut (bus reset, suspend, unplugged):
   - stop both directions of the endpoint, and drop a packet not served yet;
   - remember the cut until the next CBW is waited for. A reset that comes while the card is being
     read must not be lost, or the old sector goes out as the answer to the next command;
   - Clear Halt sets the endpoint's data toggle to DATA0 (ChibiOS does not), or the PC drops the
     next packet as one it already has and the drive hangs.
7. **Plugged in again** after an eject: the drive is there again.
8. **A PC that stops inside a command** without a reset: after 1 s, a key or a touch ends the
   command, so DONE always works.
9. **Memory:** the sector buffer is in the module RAM (no module runs meanwhile), so the Modules
   list is read again afterwards.

## Tests

- **Host:** the protocol core against a fake host and a RAM disk (from `tools/test_msc.c`: every
  command, the error paths, the short-packet rules, commands cut by a reset).
- **Simulator:** the drive screen's states, DONE by jog and by touch, with the touch interrupt
  modelled, and the no-card case.
- **Renode** (`tools/renode/check.sh`, `drive.*`): the real firmware against a host that checks data
  toggles: enumerate, read, resets between packets and inside a card read, a module copied and read
  back, unplugged and back, eject, DONE, the shell again, the copied module opened.
- **On the unit** (`docs/hardware-tests/M3.md`): enumerate, mount, copy, eject and DONE on Linux,
  Windows and macOS. Then open the copied module (its CRC proves the copy).
