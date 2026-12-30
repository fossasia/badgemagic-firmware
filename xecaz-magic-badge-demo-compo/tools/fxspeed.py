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


DRAWN = ("dark", "plasma", "moire", "wormhole", "cubes", "checkwave", "gradient", "stars", "raster", "mandel")


def steps_of(script):
    """the scene's steps as (text, ms), read the way fxscene.py reads them"""
    out = []
    for ln in open(script):
        ln = ln.split("#")[0].strip()
        w = ln.split()
        if not w or w[0] in ("rate", "fade", "image", "text"):
            continue
        pos = [x for x in w[1:] if "=" not in x]
        if w[0] == "stop":
            ms = 0
        elif w[0] in DRAWN:
            ms = int(pos[0])  # MS comes first
        else:
            ms = int(pos[1])  # NAME MS
        out.append((ln, ms))
    return out


def main():
    script = sys.argv[1]
    dev = next((a for a in sys.argv[2:] if a.startswith("/dev/")), "/dev/hidraw0")
    loops = 1
    if "--loops" in sys.argv:
        loops = int(sys.argv[sys.argv.index("--loops") + 1])
        if loops < 1:
            sys.exit("--loops must be 1 or more")
    steps = steps_of(script)
    lines = [ln for ln, _ in steps]
    total = loops * sum(ms for _, ms in steps) / 1000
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
