#!/usr/bin/env python3
# GrimoireVNA: put a connected NanoVNA-H4 into DFU (update) mode over USB serial.
# Copyright (C) 2026 GrimoireVNA contributors. GPL v3 or later.
#
# Used by `make flash`. If a DFU device (0483:df11) is already there, it does nothing. Otherwise
# it looks for the unit's serial port by its USB id (0483:5740; the /dev/ttyACMn number changes
# between boots), sends `reset dfu`, and waits for the DFU device to appear.
#
#   tools/to_dfu.py [--port /dev/ttyACMn] [--timeout SECONDS]

import argparse
import subprocess
import sys
import time

DFU_ID = "0483:df11"
VCP_VID, VCP_PID = 0x0483, 0x5740


def dfu_present():
    try:
        out = subprocess.run(["dfu-util", "-l"], capture_output=True, text=True).stdout
    except FileNotFoundError:
        sys.exit("to_dfu: dfu-util not found")
    return DFU_ID in out


def find_port():
    from serial.tools import list_ports
    ports = [p.device for p in list_ports.comports() if p.vid == VCP_VID and p.pid == VCP_PID]
    if len(ports) > 1:
        sys.exit("to_dfu: more than one unit connected (%s): give --port" % ", ".join(ports))
    return ports[0] if ports else None


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--port", help="serial port of the unit (default: found by USB id)")
    ap.add_argument("--timeout", type=float, default=10.0, help="seconds to wait for DFU")
    a = ap.parse_args()

    if dfu_present():
        print("to_dfu: unit already in DFU mode")
        return
    try:
        import serial
    except ImportError:
        sys.exit("to_dfu: needs pyserial (or put the unit in DFU mode by hand)")
    port = a.port or find_port()
    if not port:
        sys.exit("to_dfu: no unit found on USB (0483:5740) and no DFU device: "
                 "connect it, or put it in DFU mode by hand")
    print("to_dfu: sending 'reset dfu' to %s" % port)
    with serial.Serial(port, 115200, timeout=1) as s:
        s.reset_input_buffer()
        s.write(b"\rreset dfu\r")
        s.flush()
    t0 = time.time()
    while time.time() - t0 < a.timeout:
        time.sleep(0.25)
        if dfu_present():
            print("to_dfu: DFU mode after %.1f s" % (time.time() - t0))
            return
    sys.exit("to_dfu: no DFU device after %.0f s" % a.timeout)


if __name__ == "__main__":
    main()
