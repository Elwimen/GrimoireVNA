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

## Session rules

1. **No card:** USB stays the serial port, and the Modules list says "No SD card…".
2. **Entering the mode:** the shell is told the serial port is gone, USB is restarted as the
   drive, and the sweeps and screen updates stop. Only the drive screen is redrawn.
3. **While in the mode:** the firmware never reads or writes the card itself.
4. **DONE**, from a jog push or a tap in the key area:
   - the card is flushed and USB restarts as the serial port;
   - the module list is read again;
   - the USB drive row says "USB is the serial port again".
5. **Two hardware rules the code must follow** (proven by the 2026-12-19 bug):
   - re-arm the touch interrupt whenever the drive loop reads a touch, and on entry;
   - forget the button state of the push that opened the mode.
6. **Bulk-Only Mass Storage Reset:** cancel any pending transmit, then wait for the next CBW.
   This fixes a known gap in the prototype.

## Tests

- **Host:** the protocol core against a fake host and a RAM disk (from `tools/test_msc.c`: every
  command, the error paths, the short-packet rules). Add a test for the reset fix.
- **Simulator:** the drive screen's states, DONE by jog and by touch, with the touch interrupt
  modelled, and the no-card case.
- **On the unit** (`docs/hardware-tests/M3.md`): enumerate, mount, copy, eject and DONE on Linux,
  Windows and macOS. Then open the copied module (its CRC proves the copy).
