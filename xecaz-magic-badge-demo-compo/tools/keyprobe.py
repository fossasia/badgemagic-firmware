#!/usr/bin/env python3
"""Ask the badge for its pin levels and the cause of its last start, and print every change.

    python3 tools/keyprobe.py /dev/hidrawN [seconds]

Needs a firmware with "xupd" op 8 (probe build of 2026-12-29 or later). Reads only: nothing is written to flash.
Shows what the firmware's scan of KEY1's pin (PA1) found, the mark in the data flash (4c = "key pulls low") and KEY2 (PB22).
"""
import os, select, struct, sys, time

CAUSE = {0: "software reset", 1: "power on", 2: "watchdog", 3: "RESET pin", 5: "wake from off"}


def ask(fd):
    while select.select([fd], [], [], 0)[0]:
        os.read(fd, 64)
    os.write(fd, b"\0" + (b"xupd" + bytes([0x88, 0])).ljust(64, b"\0"))
    end = time.time() + 0.5
    while time.time() < end:
        if select.select([fd], [], [], 0.05)[0]:
            a = os.read(fd, 64)
            if a[:5] == b"xupd\x08":
                return a
    return None


def main():
    dev = sys.argv[1]
    secs = float(sys.argv[2]) if len(sys.argv) > 2 else 60
    fd = None
    last = None
    end = time.time() + secs
    while time.time() < end:
        try:
            if fd is None:
                fd = os.open(dev, os.O_RDWR)
            a = ask(fd)
        except OSError:
            if fd is not None:
                try:
                    os.close(fd)
                except OSError:
                    pass
                fd = None
            a = None
            cur = "badge not on USB"
            time.sleep(0.2)
        if a:
            pa, pb, da, db = struct.unpack_from("<4I", a, 8)
            line = {0: "loose", 1: "held LOW", 2: "held HIGH"}
            kind = {0: "not seen yet", 1: "pulls low", 2: "pulls high"}
            cur = (f"start cause {a[6] & 7} ({CAUSE.get(a[6] & 7, '?')})  KEY1 pin {line.get(a[7], a[7])} "
                   f"(idle: {line.get(a[24], a[24])})  KEY1 {'DOWN' if a[26] else 'up'}, kind {kind.get(a[25], a[25])}, "
                   f"stored mark {a[27]:02x}  KEY2 {'up' if (pb >> 22) & 1 else 'DOWN'}")
        elif fd is not None:
            cur = "no answer"
        if cur != last:
            print(time.strftime("%H:%M:%S"), cur, flush=True)
            last = cur
        time.sleep(0.05)


main()
