#!/usr/bin/env python3
"""Build a scene for the badge's effects engine (fw/src/fx.c) from a small script, preview it with the engine's
own code on this PC, and send it to the badge over USB. The badge then draws the effects itself, as it goes.

  fxscene.py SCRIPT.fx                       check and show the size (touches nothing)
  fxscene.py SCRIPT.fx --preview OUT.gif     run the real engine code on this PC and save what it draws
  fxscene.py SCRIPT.fx --send /dev/hidrawN   store it on the badge (replaces the scene there)
  fxscene.py --erase --send /dev/hidrawN     remove the scene: the badge goes back to its stored pictures

Script lines (# starts a comment; times in ms):
  rate N                              pictures a second the badge should draw (default 40; firmware c0f364de
                                      and older always draw 40)
  image NAME FILE.png                 a picture, at most 255 x 255, used by the steps below (at most 8)
  show NAME MS [glitch=0..3]          the picture as it is
  burst NAME MS                       its pixels fly apart and fade
  dark MS
  fade MS                             (once, like rate) every step that follows a dark step comes up out of
                                      the dark over MS, every step before a dark step goes down into it;
                                      steps that follow each other directly are not touched
                                      (needs firmware of 2026-12-29 12:45 or later; older ones ignore it)
  fig8 NAME MS laps=N [rock=DEG] [zoom=1] [gain=G] [glitch=0..3]
                                      the display flies a lying figure 8 over a picture larger than itself
  zoom NAME MS from=F to=T [turns=N] [gain=G] [glitch=0..3]
                                      zoom from F to T times life size, turning clockwise; upright at life size
  view NAME MS zoom=A,B angle=A,B [glitch=0..3]     the general form: zoom and angle (degrees) from A to B
  text NAME The words to show         a picture of text in the badge's 8 x 11 font, with a dark edge (for over=)
  plasma MS [level=6] [speed=1] [size=1] [over=NAME] [scroll=1 wait=MS tail=MS]
                                      slow waves of light. With scroll=1 the picture on top runs through from
                                      right to left: it enters after wait ms and has left tail ms before the end
  wormhole MS [squares=12] [speed=1] [twist=1] [level=15] [laps=1] [depth=8] [curve=1] [over=NAME]
                                      a flight into a tunnel with chequered walls whose far end wanders about
                                      (squares around: an even number up to 16; twist: how fast the walls turn;
                                      depth: LEDs from the far end at which the walls reach full light;
                                      curve=2: the light grows with the square of the distance, so the middle
                                      is darker and the outside brighter than with the straight ramp of 1; curve=3: steeper still)
  cubes MS [count=2] [size=2.4] [bounces=4] [spin=1] [level=15] [over=NAME]
                                      two turning cubes of wire fly at each other, meet and bounce back
                                      (size: half an edge in LEDs; count=3: a third one stands in the middle;
                                      count=4: four in a row pass the push on, the outer two fly half out)
  cubes MS orbit=1 [size=1.9] [radius=14] [laps=1] [spin=1] [level=15]
                                      four cubes on a ring that turns about the upright line through the
                                      display's middle (radius in LEDs), in perspective: the far ones are
                                      smaller and darker (needs firmware of 2026-12-29 12:35 or later)
  checkwave MS [cell=4] [stretch=0.6] [speed=1] [level=4] [over=NAME] [scroll=1 wait=MS tail=MS]
                                      a chequered board (squares of cell LEDs) whose squares are stretched up
                                      and down by a wave that runs along it (stretch 0..0.99)
  hinge NAME MS [axis=v] [angle=50] [swings=2] [zoom=0.75] [dist=60] [gain=1] [over=NAME]
                                      the picture swings like a door about the upright line through its middle,
                                      in perspective: first the left side comes towards the viewer, then the
                                      right (angle: furthest, degrees; dist: the viewer's distance in LEDs);
                                      axis=h: about the level line through its middle: the top comes
                                      towards the viewer, then the bottom (dist is 12 if not given)
  sine NAME MS [zoom=0.7] [amp=1.6] [length=22] [speed=1] [gain=1] [over=NAME]
                                      the picture (a line of text) runs through from right to left once,
                                      riding on a wave (amp: its height, length: its length, both in LEDs)
  cross NAME MS [gain=0.75] [zoom=1]  two of the picture fly in from the left and from the right, through
                                      each other and out on the other side
  gradient MS [length=44] [speed=1] [slant=0] [level=15] [over=NAME] [scroll=1 wait=MS tail=MS] [cut=1]
                                      all the lit levels along a sine wave that moves to the right (length:
                                      LEDs per wave; speed 1: one wave passes in 2 s; slant: LEDs the wave
                                      leans from one row to the next). cut=1: the picture on top is cut out
                                      of it, dark (needs firmware of 2026-12-29 12:00 or later)
  crush NAME MS [gain=1] [axis=h]     the picture is pressed together from the left and the right until it is
                                      one LED wide, slowly at first, and gets brighter as it narrows;
                                      axis=v: from the top and the bottom, until it is one row high
                                      (needs firmware of 2026-12-29 12:30 or later)
  stars MS [count=40] [speed=1] [level=15] [warp=1] [over=NAME]
                                      stars drift from right to left in three layers, the near ones brighter
                                      and faster; warp=1: a flight into the middle, the stars come out of
                                      it and race off the edges (firmware of 2026-12-29 13:30) (needs firmware of 2026-12-29 12:30 or later)
  raster MS [bars=3] [level=9] [speed=1] [thick=5] [over=NAME] [scroll=1 wait=MS tail=MS]
                                      raster bars: level bars (thick LEDs high, brightest in the middle) that
                                      bounce up and down on a sine, one after the other
                                      (needs firmware of 2026-12-29 12:40 or later)
  mandel MS [x=0.38799] [y=0.38730] [from=3] [to=10.5] [level=9] [iter=48] [over=NAME]
                                      a zoom into the Mandelbrot set at the point x, y: the display is
                                      4 / 2^from wide at the start and 4 / 2^to at the end (up to 15.9);
                                      iter = most rounds per point (firmware of 2026-12-29 13:45)
  strobe NAME MS [period=160] [duty=0.5]
                                      the picture, still, flashing: one flash and its pause take period ms,
                                      duty is the part of that it is lit (firmware of 2026-12-29 13:50)
  moire MS [width=3] [level=5] [laps=1] [over=NAME]
                                      two sets of rings (width in LEDs, brightness 0..15) drift over each other
Every drawn step (plasma, moire, wormhole, cubes, checkwave, gradient, stars, raster, mandel) also takes
  glitch=1..3  the finished picture, text and all, is torn (firmware of 2026-12-29 19:00)
and wormhole, moire and stars take scroll=1 wait= tail= like plasma (stars: same firmware).
  stop        as the last line: the badge stays dark and the scene does not loop (an older firmware
              waits 65 s and starts again). KEY2 long = off, KEY1 = on plays it from the start.
Any step with a picture also takes:
  tile=1       the picture repeats in every direction (its sides must be powers of two: 8, 16, 32 ...)
  start=X,Y    (view) the view starts X, Y pixels off the picture's middle (up to 63) and comes to the
               middle as it zooms out, so that the starting point stays in sight; when the step zooms
               in, it ends at that point instead (firmware of 2026-12-29 13:50)
  from=X,Y to=X,Y   (view) the view's middle goes from one point to the other (whole pixels off the picture's
               middle, up to 127) in step with the zoom, so the zoom runs about a fixed point that need not
               be the picture's middle (firmware of 2026-12-29 17:00)
  twin=1       the picture is drawn twice, the second one turning the other way, and the two are added
  third=1      with twin=1: a third one that does not turn at all, added too (firmware of 2026-12-29 12:50)
  through=1    with over: the top picture is dimmer where the step left an LED dark, so the pattern underneath
               runs on across it
  over=NAME    a second picture on top, still and in the middle; its lit pixels replace what is underneath
               (needs firmware of 2026-12-29 01:50 or later; older ones ignore both)
gain=G makes a step brighter (thin lines lose light when turned or shrunk); 1 = as drawn
"""
import argparse
import math
import os
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 44, 11
SCENE_MAX = 0x4000 - 8  # FX_OFFS..FX_END in fw/src/main.c


def lz(z):
    v = round(math.log2(z) * 256)
    if not -32768 <= v <= 32767:
        sys.exit(f"zoom {z} out of range")
    return v


def turn(deg):
    return round(deg * 1024 / 360)


def drawn_options(st, o, kind, where):
    """glitch= on every drawn step, scroll= on those that did not have it of their own"""
    if int(o.get("glitch", 0)):
        # byte 18: its top two bits. The low six stay: they are the wormhole's depth
        st[12] = (st[12] & 63) | (max(0, min(3, int(o["glitch"]))) << 6)
    if int(o.get("scroll", 0)) and kind in ("wormhole", "moire", "stars"):
        wait, tail = int(o.get("wait", 0)), int(o.get("tail", 0))
        if "over" not in o or wait + tail >= st[2]:
            sys.exit(f"{where}: scroll=1 needs over=NAME, and wait + tail must be shorter than the step")
        st[3], st[4], st[13] = wait, tail, st[13] | 4


class Text(bytes):
    """a text's letters, where a picture has its pixels"""


def build(path, a_old_text=False):
    from PIL import Image
    images, steps, ticks, fade, pending = {}, [], 0, 0, None
    base = os.path.dirname(os.path.abspath(path))
    for ln, line in enumerate(open(path), 1):
        w = line.split("#")[0].split()
        if not w:
            continue
        opt = dict(x.split("=", 1) for x in w[1:] if "=" in x)
        pos = [x for x in w[1:] if "=" not in x]

        def bad(msg):
            sys.exit(f"{path}:{ln}: {msg}")
        DRAWN = ("plasma", "moire", "wormhole", "cubes", "checkwave", "gradient", "stars", "raster", "mandel")
        if pending and len(steps) > pending[0]:  # options that every drawn step takes, put in after it was built
            drawn_options(steps[-1], *pending[1:])
        pending = (len(steps), opt, w[0], f"{path}:{ln}") if w[0] in DRAWN else None
        if w[0] == "rate":
            ticks = round(1600 / float(pos[0]))  # units of 0.625 ms
            if not 16 <= ticks <= 255:
                bad("rate must be between 7 and 100")
            continue
        if w[0] == "fade":
            fade = round(int(pos[0]) / 10)  # units of 10 ms
            if not 0 <= fade <= 255:
                bad("fade must be 0..2550 ms")
            continue
        if w[0] == "image":
            im = Image.open(os.path.join(base, pos[1])).convert("L")
            if im.width > 255 or im.height > 255:
                bad("picture too large")
            px = im.load()
            nib = [min(15, max(1, round(15 * (px[x, y] / 255) ** 2.2))) if px[x, y] else 0
                   for y in range(im.height) for x in range(im.width)]
            nib += [0] * (len(nib) & 1)
            images[pos[0]] = (len(images), im.width, im.height,
                              bytes((nib[i] << 4) | nib[i + 1] for i in range(0, len(nib), 2)))
            continue
        if w[0] == "stop":  # dark for good: the scene does not start again (firmware of 2026-12-29 18:15)
            steps.append([0, 0, 65535, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 0])
            continue
        if w[0] == "dark":
            steps.append([0, 0, int(pos[0]), 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 0])
            continue
        if w[0] == "text":
            import json
            words = line.split("#")[0].split(None, 2)[2].strip()
            if a_old_text:
                font = json.load(open(os.path.join(ROOT, "tools/font.json")))
                tw = 8 * len(words) + 2
                lit = set()
                for k, ch in enumerate(words):
                    rows = bytes.fromhex(font[ch])
                    lit |= {(1 + 8 * k + b, y) for y in range(11) for b in range(8) if rows[y] & (0x80 >> b)}
                nib = [15 if (x, y) in lit else
                       1 if any((x + dx, y + dy) in lit for dx in (-1, 0, 1) for dy in (-1, 0, 1)) else 0
                       for y in range(11) for x in range(tw)]
                nib += [0] * (len(nib) & 1)
                images[pos[0]] = (len(images), tw, 11,
                                  bytes((nib[i] << 4) | nib[i + 1] for i in range(0, len(nib), 2)))
                continue
            # stored as letters; the badge draws them (firmware of 2026-12-29 18:15 or later)
            if not 0 < len(words) <= 80:
                bad(f"a text can be 80 letters at most, this one has {len(words)}")
            if any(not 32 <= ord(ch) <= 126 for ch in words):
                bad("a text can only hold the letters and signs from space to ~ (no accents)")
            images[pos[0]] = (len(images), 8 * len(words) + 2, 11, Text(words.encode()))
            continue
        if w[0] == "plasma":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            ms = int(pos[0])
            wait, tail = int(opt.get("wait", 0)), int(opt.get("tail", 0))
            scroll = int(opt.get("scroll", 0))
            if scroll and ("over" not in opt or wait + tail >= ms):
                bad("scroll=1 needs over=NAME, and wait + tail must be shorter than the step")
            steps.append([4, 0, ms, wait, tail, 0, 0, max(1, round(float(opt.get("size", 1)) * 8)),
                          min(15, int(opt.get("level", 6))), max(1, round(float(opt.get("speed", 1)) * 8)), 0, 0, 16,
                          4 if scroll else 0, images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "wormhole":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            sq = int(opt.get("squares", 12))
            if sq % 2 or not 2 <= sq <= 16:
                bad("squares must be an even number from 2 to 16")
            tw = round(float(opt.get("twist", 1)) * 8)
            if not -128 <= tw <= 127:
                bad("twist out of range")
            steps.append([5, int(opt.get("curve", 1)) if int(opt.get("curve", 1)) in (2, 3) else 0, int(pos[0]), 0, 0, 0, 0, sq // 2, min(15, int(opt.get("level", 15))),
                          max(1, min(255, round(float(opt.get("speed", 1)) * 8))), tw & 255,
                          int(opt.get("laps", 1)), max(2, min(63, round(float(opt.get("depth", 8)) * 2))), 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "cubes":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            orbit = int(opt.get("orbit", 0))
            if orbit and float(opt.get("radius", 14)) < 2 * float(opt.get("size", 1.9)):
                bad("radius is too small for this size (it must be at least twice the size)")
            steps.append([6, 0, int(pos[0]), round(float(opt.get("radius", 14)) * 16) if orbit else 0, 0, 0, 0,
                          max(8, min(80, round(float(opt.get("size", 1.9 if orbit else 2.4)) * 16))),
                          min(15, int(opt.get("level", 15))),
                          max(1, min(40, int(opt.get("laps", 1) if orbit else opt.get("bounces", 4)))),
                          max(1, min(255, round(float(opt.get("spin", 1)) * 8))),
                          5 if orbit else int(opt.get("count", 2)) if int(opt.get("count", 2)) in (3, 4) else 0, 16, 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "checkwave":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            ms = int(pos[0])
            wait, tail = int(opt.get("wait", 0)), int(opt.get("tail", 0))
            scroll = int(opt.get("scroll", 0))
            if scroll and ("over" not in opt or wait + tail >= ms):
                bad("scroll=1 needs over=NAME, and wait + tail must be shorter than the step")
            steps.append([7, 0, ms, wait, tail, 0, 0, max(2, min(64, round(float(opt.get("cell", 4)) * 2))),
                          min(15, int(opt.get("level", 4))), max(1, min(255, round(float(opt.get("speed", 1)) * 8))),
                          max(0, min(255, round(float(opt.get("stretch", 0.6)) * 256))), 0, 16,
                          4 if scroll else 0, images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "gradient":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            ms = int(pos[0])
            wait, tail = int(opt.get("wait", 0)), int(opt.get("tail", 0))
            scroll = int(opt.get("scroll", 0))
            if scroll and ("over" not in opt or wait + tail >= ms):
                bad("scroll=1 needs over=NAME, and wait + tail must be shorter than the step")
            length = max(4, min(255, round(float(opt.get("length", 44)))))
            slant = max(-127, min(127, round(float(opt.get("slant", 0)) * 1024 / length)))
            steps.append([10, 0, ms, wait, tail, 0, 0, length, max(2, min(15, int(opt.get("level", 15)))),
                          max(1, min(255, round(float(opt.get("speed", 1)) * 8))), slant & 255, 0, 16,
                          (4 if scroll else 0) | (64 if int(opt.get("cut", 0)) else 0),
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "moire":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            steps.append([3, 0, int(pos[0]), 0, 0, 0, 0, max(1, round(float(opt.get("width", 3)) * 2)),
                          min(15, int(opt.get("level", 5))), int(opt.get("laps", 1)), 0, 0, 16,
                          2 if int(opt.get("through", 0)) else 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "crush":
            if pos[0] not in images:
                bad(f"no image called {pos[0]}")
            steps.append([11, images[pos[0]][0], int(pos[1]), 0, 0, 0, 0, 0, 0, 0, 0, 1 if opt.get("axis") == "v" else 0,
                          max(1, min(255, round(float(opt.get("gain", 1)) * 16))), 0, 0])
            continue
        if w[0] == "stars":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            steps.append([12, 0, int(pos[0]), 0, 0, 0, 0, max(1, min(255, int(opt.get("count", 40)))),
                          max(1, min(15, int(opt.get("level", 15)))),
                          max(1, min(255, round(float(opt.get("speed", 1)) * 8))),
                          1 if int(opt.get("warp", 0)) else 0, 0, 16, 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "raster":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            ms = int(pos[0])
            wait, tail = int(opt.get("wait", 0)), int(opt.get("tail", 0))
            scroll = int(opt.get("scroll", 0))
            if scroll and ("over" not in opt or wait + tail >= ms):
                bad("scroll=1 needs over=NAME, and wait + tail must be shorter than the step")
            steps.append([13, 0, ms, wait, tail, 0, 0, max(1, min(8, int(opt.get("bars", 3)))),
                          max(1, min(15, int(opt.get("level", 9)))),
                          max(1, min(255, round(float(opt.get("speed", 1)) * 8))),
                          max(8, min(255, round(float(opt.get("thick", 5)) * 8))), 0, 16,
                          4 if scroll else 0, images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "mandel":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            def halves(v):  # a Q28 number as two signed 16-bit values, low half first
                q = round(float(v) * (1 << 28)) & 0xffffffff
                return [h - 65536 if h > 32767 else h for h in (q & 0xffff, q >> 16)]
            steps.append([14, 0, int(pos[0])] + halves(opt.get("x", 0.38799)) + halves(opt.get("y", 0.38730)) +
                         [max(0, min(255, round(float(opt.get("from", 3)) * 16))),
                          max(2, min(15, int(opt.get("level", 9)))), max(8, min(255, int(opt.get("iter", 48)))),
                          max(0, min(255, round(float(opt.get("to", 10.5)) * 16))), 0, 16, 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "strobe":
            if pos[0] not in images:
                bad(f"no image called {pos[0]}")
            steps.append([15, images[pos[0]][0], int(pos[1]), 0, 0, 0, 0,
                          max(2, min(255, round(int(opt.get("period", 160)) / 10))),
                          max(1, min(15, round(float(opt.get("duty", 0.5)) * 16))), 0, 0, 0, 16, 0, 0])
            continue
        if w[0] == "sine":
            if pos[0] not in images:
                bad(f"no image called {pos[0]}")
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            steps.append([9, images[pos[0]][0], int(pos[1]), 0, 0, 0, 0,
                          max(0, min(255, round(float(opt.get("amp", 1.6)) * 16))),
                          max(4, min(255, int(opt.get("length", 22)))),
                          max(1, min(255, round(float(opt.get("speed", 1)) * 8))),
                          max(8, min(255, round(float(opt.get("zoom", 0.7)) * 64))), 0,
                          max(1, min(255, round(float(opt.get("gain", 1)) * 16))), 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "hinge":
            if pos[0] not in images:
                bad(f"no image called {pos[0]}")
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            steps.append([8, images[pos[0]][0], int(pos[1]), 0, 0, 0, 0,
                          max(1, min(255, round(float(opt.get("angle", 50)) * 1024 / 360))),
                          max(8, min(255, int(opt.get("dist", 12 if opt.get("axis") == "h" else 60)))),
                          max(1, min(40, int(opt.get("swings", 2)))),
                          max(8, min(255, round(float(opt.get("zoom", 0.75)) * 64))), 1 if opt.get("axis") == "h" else 0,
                          max(1, min(255, round(float(opt.get("gain", 1)) * 16))), 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] not in ("show", "burst", "fig8", "zoom", "view", "cross"):
            bad(f"unknown word {w[0]}")
        if pos[0] not in images:
            bad(f"no image called {pos[0]}")
        idx, iw, ih, _ = images[pos[0]]
        ms = int(pos[1])
        if not 0 < ms < 65536:
            bad("time must be 1..65535 ms")
        g = int(opt.get("glitch", 0))
        gain = round(float(opt.get("gain", 1)) * 16)
        if w[0] == "show":
            steps.append([1, idx, ms, 0, 0, 0, 0, 0, 0, 0, 0, g, gain])
        elif w[0] == "burst":
            steps.append([2, idx, ms, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16])
        elif w[0] == "fig8":
            zs = [float(x) for x in opt.get("zoom", "1").split(",")]  # zoom=A,B: from A to B along the way
            z0, z = zs[0], zs[-1]
            ax, ay = max(0, (iw - W / z) / 2), max(0, (ih - H / z) / 2)  # the display stays inside the picture
            steps.append([1, idx, ms, lz(z0), lz(z), 0, 0, min(255, round(ax * 4)), min(255, round(ay * 4)),
                          int(opt["laps"]), round(float(opt.get("rock", 0)) * 256 / 360), g, gain])
        elif w[0] == "cross":
            z = float(opt.get("zoom", 1))
            if "gain" not in opt:
                gain = 12
            # from just outside the display on one side to just outside on the other
            steps.append([1, idx, ms, lz(z), lz(z), 0, 0, min(255, round((iw / 2 + W / z / 2 + 1) * 4)), 0, 0, 0, g, gain])
        elif w[0] == "zoom":
            f, t, turns = float(opt["from"]), float(opt["to"]), float(opt.get("turns", 0))
            l0, l1 = lz(f), lz(t)
            a0 = -round(1024 * turns)
            # the angle runs evenly with time, like log(zoom): upright (0) at the moment of life size
            a1 = a0 - round(a0 * (l1 - l0) / (0 - l0)) if l0 < 0 < l1 else 0
            steps.append([1, idx, ms, l0, l1, a0, a1, 0, 0, 0, 0, g, gain])
        else:
            z0, z1 = (float(x) for x in opt["zoom"].split(","))
            a0, a1 = (float(x) for x in opt.get("angle", "0,0").split(","))
            sx, sy = (float(x) for x in opt.get("start", "0,0").split(","))
            if max(abs(sx), abs(sy)) > 63:
                bad("start= can be 63 pixels off the middle at most")
            if "from" in opt or "to" in opt:
                fx, fy = (int(x) for x in opt.get("from", "0,0").split(","))
                tx, ty = (int(x) for x in opt.get("to", "0,0").split(","))
                if max(abs(v) for v in (fx, fy, tx, ty)) > 127:
                    bad("from= and to= can be 127 pixels off the middle at most")
                steps.append([1, idx, ms, lz(z0), lz(z1), turn(a0), turn(a1), fx & 255, fy & 255, tx & 255, ty & 255,
                              g, gain])
            else:
                steps.append([1, idx, ms, lz(z0), lz(z1), turn(a0), turn(a1), round(sx * 2) & 255,
                              round(sy * 2) & 255, 0, 0, g, gain])
        tile = int(opt.get("tile", 0))
        if tile and ((iw & (iw - 1)) or (ih & (ih - 1))):
            bad(f"tile=1 needs a picture whose sides are powers of two, {pos[0]} is {iw} x {ih}")
        if "over" in opt and opt["over"] not in images:
            bad(f"no image called {opt['over']}")
        steps[-1] += [(1 if tile else 0) | (2 if int(opt.get("through", 0)) else 0) | (8 if int(opt.get("twin", 0)) or w[0] == "cross" else 0) | (16 if w[0] == "cross" else 0) | (32 if "start" in opt else 0) | (48 if w[0] == "view" and ("from" in opt or "to" in opt) else 0) | (128 if int(opt.get("third", 0)) else 0) | (4 if w[0] == "view" and int(opt.get("scroll", 0)) else 0), images[opt["over"]][0] + 1 if "over" in opt else 0]
    if pending and len(steps) > pending[0]:  # the same for the last line
        drawn_options(steps[-1], *pending[1:])
    if not steps:
        sys.exit("a scene needs at least one step")
    if len(images) > 64 or len(steps) > 255:
        sys.exit("too many images (64) or steps (255)")
    off = 4 + 4 * len(images) + 20 * len(steps)
    table, data = b"", b""
    for idx, iw, ih, d in images.values():
        if iw > 1023 or ih > 63:
            sys.exit("a picture can be 1023 wide and 63 high at most")
        if isinstance(d, Text):  # height 0 marks a text, the width field is its number of letters
            table += bytes([len(d), 0, (off + len(data)) & 255, (off + len(data)) >> 8])
        else:
            table += bytes([iw & 255, ih | (iw >> 8 << 6), (off + len(data)) & 255, (off + len(data)) >> 8])
        data += d
    body = b""
    for k, i, ms, l0, l1, a0, a1, ax, ay, laps, rock, g, gain, flags, over in steps:
        body += bytes([k, i]) + ms.to_bytes(2, "little") + b"".join(
            v.to_bytes(2, "little", signed=True) for v in (l0, l1, a0, a1)) + bytes(
            [ax, ay, laps, flags, rock, g, min(255, gain), over])
    blob = bytes([len(images), len(steps), ticks, fade]) + table + body + data
    if ticks:
        print(f"asks for a picture every {ticks * 0.625:g} ms = {1600 / ticks:.1f} a second")
    if len(blob) > SCENE_MAX:
        sys.exit(f"scene is {len(blob)} bytes, the badge has room for {SCENE_MAX}")
    return blob, sum(s[2] for s in steps)


def simulate(blob, fps, seconds):
    """Compile fw/src/fx.c for this PC and let it draw: the same code the badge runs."""
    with tempfile.TemporaryDirectory() as d:
        exe, scene = os.path.join(d, "fxsim"), os.path.join(d, "scene.bin")
        subprocess.run(["gcc", "-O1", "-Wall", "-I", os.path.join(ROOT, "fw/src"), "-o", exe,
                        os.path.join(ROOT, "tools/fxsim.c"), os.path.join(ROOT, "fw/src/fx.c")], check=True)
        open(scene, "wb").write(blob)
        raw = subprocess.run([exe, scene, str(fps), str(seconds)], check=True, capture_output=True).stdout
    return [raw[i:i + W * H] for i in range(0, len(raw), W * H)]


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("script", nargs="?")
    p.add_argument("--preview", metavar="GIF")
    p.add_argument("--sheet", metavar="PNG", help="every Nth picture of the preview under each other")
    p.add_argument("--every", type=int, default=5)
    p.add_argument("--fps", type=int, default=25)
    p.add_argument("--send", metavar="HIDRAW")
    p.add_argument("--erase", action="store_true")
    a = p.parse_args()

    if a.erase:
        out = [(b"xgrs" + bytes([11])).ljust(64, b"\0")]
    else:
        if not a.script:
            p.error("give a script")
        blob, total = build(a.script)
        print(f"{a.script}: scene of {len(blob)} bytes (room for {SCENE_MAX}), one loop takes {total / 1000:.1f} s")
        if a.preview or a.sheet:
            from PIL import Image
            pics = simulate(blob, a.fps, total / 1000)
            ims = [Image.frombytes("L", (W, H), bytes(round(255 * (v / 15) ** (1 / 2.2)) for v in f)) for f in pics]
            if a.preview:
                z = 8
                big = [i.resize((W * z, H * z), Image.NEAREST) for i in ims]
                big[0].save(a.preview, save_all=True, append_images=big[1:], duration=1000 // a.fps, loop=0)
                print(f"{a.preview}: {len(ims)} pictures drawn by the engine's code at {a.fps} a second")
            if a.sheet:
                z, sel = 4, ims[::a.every]
                rows = -(-len(sel) // 4)
                sheet = Image.new("L", (4 * (W * z + 4), rows * (H * z + 4)), 60)
                for k, i in enumerate(sel):
                    sheet.paste(i.resize((W * z, H * z), Image.NEAREST), ((k % 4) * (W * z + 4) + 2, (k // 4) * (H * z + 4) + 2))
                sheet.save(a.sheet)
        blob += b"\0" * (-len(blob) % 4)
        out = [(b"xgrs" + bytes([8])).ljust(64, b"\0")]
        for off in range(0, len(blob), 52):
            part = blob[off:off + 52]
            out.append((b"xgrs" + bytes([9, off & 255, (off >> 8) & 255, off >> 16, len(part)]) + part).ljust(64, b"\0"))
        out.append((b"xgrs" + bytes([10, len(blob) & 255, len(blob) >> 8])).ljust(64, b"\0"))
    if not a.send:
        return
    with open(a.send, "wb", buffering=0) as dev:
        for r in out:
            dev.write(b"\0" + r)
            time.sleep(0.03)
    print("scene erased" if a.erase else f"scene sent in {len(out)} reports (no confirmation from the badge; look at it)")


if __name__ == "__main__":
    main()
