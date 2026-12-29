#!/usr/bin/env python3
"""Watch the scene play on the badge and print, for every step, how fast it is drawn.
  fxspeed.py SCRIPT.fx [/dev/hidraw0] [--loops 1]
Asks the badge five times a second (firmware probe-*.bin of 2026-12-29 19:00 or later): pictures drawn since
the last question, their slowest and their average drawing time, and which step is playing."""
import os
import select
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))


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
    script = sys.argv[1]
    dev = next((a for a in sys.argv[2:] if a.startswith("/dev/")), "/dev/hidraw0")
    lines = [ln.strip() for ln in open(script) if ln.split() and ln.split()[0] not in
             ("#", "rate", "fade", "image", "text") and not ln.startswith("#")]
    total = sum(0 if len(w) < 2 else int(w[1]) if w[1].isdigit() else int(w[2])
                for w in (ln.split() for ln in lines)) / 1000  # "stop" has no time
    fd = os.open(dev, os.O_RDWR)
    ask(fd)
    stat = {}
    end = time.time() + total + 3
    while time.time() < end:
        time.sleep(0.2)
        a = ask(fd)
        if not a:
            continue
        frames, worst, gone, summ = struct.unpack("<IIII", a[28:44])
        step = a[44]
        if step == 0xff or not frames or gone > 32768:
            continue
        s = stat.setdefault(step, [0, 0, 0, 0])
        s[0] += frames
        s[1] = max(s[1], worst)
        s[2] += gone
        s[3] += summ
    print(f"{'step':>4} {'a second':>8} {'average':>8} {'slowest':>8}   (ms; a question that falls on a change of step counts for the later one)")
    for i, ln in enumerate(lines):
        if i in stat:
            f, w, g, sm = stat[i]
            flag = "  <-- over 12 ms" if w * 1000 / 32768 > 12 else ""
            print(f"{i:4d} {f * 32768 / g:8.1f} {sm * 1000 / 32768 / f:8.2f} {w * 1000 / 32768:8.2f}   {ln[:60]}{flag}")
        else:
            print(f"{i:4d} {'-':>8} {'-':>8} {'-':>8}   {ln[:60]}")


if __name__ == "__main__":
    main()
