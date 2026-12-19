#!/usr/bin/env python3
# GrimoireVNA: set a connected NanoVNA-H4's clock (RTC) from this PC over USB serial.
# Copyright (C) 2026 GrimoireVNA contributors. GPL v3 or later.
#
# Sends NanoVNA-D's `time b 0xYYMMDD 0xHHMMSS` with the PC's local time (or UTC with --utc),
# then reads the clock back with `time`. The unit is found by its USB id (0483:5740).
# The RTC keeps two-digit years from 2000 (RTC_START_YEAR) and whole seconds.
#
#   tools/set_time.py [--utc] [--port /dev/ttyACMn]

import argparse
import datetime
import sys
import time

VCP_VID, VCP_PID = 0x0483, 0x5740


def find_port():
    from serial.tools import list_ports
    ports = [p.device for p in list_ports.comports() if p.vid == VCP_VID and p.pid == VCP_PID]
    if len(ports) > 1:
        sys.exit("set_time: more than one unit connected (%s): give --port" % ", ".join(ports))
    if not ports:
        sys.exit("set_time: no unit found on USB (0483:5740)")
    return ports[0]


def command(s, line, wait=0.5):
    s.reset_input_buffer()
    s.write(line.encode() + b"\r")
    time.sleep(wait)
    out = s.read(s.in_waiting or 1).decode(errors="replace")
    # drop the echo and the prompt
    return [l.strip() for l in out.splitlines() if l.strip() and l.strip() not in (line, "ch>")]


def main():
    ap = argparse.ArgumentParser(description="Set the unit's clock from this PC.")
    ap.add_argument("--utc", action="store_true", help="set UTC instead of local time")
    ap.add_argument("--port", help="serial port of the unit (default: found by USB id)")
    a = ap.parse_args()
    try:
        import serial
    except ImportError:
        sys.exit("set_time: needs pyserial")

    port = a.port or find_port()
    with serial.Serial(port, 115200, timeout=1) as s:
        time.sleep(0.2)
        # start the write on a whole second, so the unit is not up to a second behind
        now = time.time()
        time.sleep(1.0 - (now - int(now)))
        t = datetime.datetime.now(datetime.timezone.utc) if a.utc else datetime.datetime.now()
        if not 2000 <= t.year <= 2099:
            sys.exit("set_time: the unit's clock covers 2000-2099 only")
        dr = "0x%02d%02d%02d" % (t.year % 100, t.month, t.day)   # decimal digits = BCD
        tr = "0x%02d%02d%02d" % (t.hour, t.minute, t.second)
        command(s, "time b %s %s" % (dr, tr), wait=0.3)
        back = command(s, "time")
    shown = back[0] if back else "(no answer)"
    print("set_time: %s set to %s %s; the unit reads %s"
          % (port, t.strftime("%Y-%m-%d %H:%M:%S"), "UTC" if a.utc else "local time", shown))


if __name__ == "__main__":
    main()
