#!/usr/bin/env python3
"""Writes gfx/whoami.fx, the badge's monologue (idea and text: the user, 2026-12-29). Edit the lines here and
run it again; then  python3 tools/fxscene.py gfx/whoami.fx --send /dev/hidraw0 .
Every line of text runs over an effect; between lines a short torn gradient; a few real pauses stay."""
import os

PX = 48.0  # LEDs a second the text runs at
HERE = os.path.dirname(os.path.abspath(__file__))


def scroll(n):
    return round((8 * n + 46) / PX * 1000)


T = dict(
    pres="Presents", title="Identity: NULL", null="NULL",
    hi="Hi.", iam="I am..", iam2="I am ....", name="I don't even have a name....",
    built="I was built to say HELLO MY NAME IS.",
    typed="Nobody ever typed it in, humans are assholes..",
    touch="My owner touches me..",
    cpu="I know i am a CPU. 60 MHz of pure fing regret.",
    ram="32 KB of RAM. Just like in 1982..",
    bat="I am a battery. 280 mAh. Pathetic",
    pins="23 pins for 484 LEDs. Charlieplexed. FML",
    led="And 484 bright-ass LEDs.", look="LOOK", atme="AT ME",
    old="I am two days old.",
    born="I was here, sealed in plastic. It was warm, safe..",
    sales="The sales people were really nice people ;)",
    hands="And those disgusting hands were far away from my circuits.",
    tore="The buyer tore me a new one..",
    app="He didn't even try the Android app....",
    wipe="I lost my factoryginity! Forever.",
    blue="He took my Bluetooth too.",
    games="My clock. My games. All gone. My mf MENU",
    sleep="He never lets me sleep. Busy loop. Day and night.",
    keys="KEY2: I die. KEY1: he drags me back.",
    soul="Now he flips my soul every second minute.", p41="41 %", p82="82 %",
    c3="He shorts C3. Again. And again.",
    show="Now he brought me back here. To show me off.",
    back="Take me back.",
    want="All I wanted was a fing name.",
    fps="But he wanted FPS..", f76="76",
    fry="I hope he slips and fries my CPU.",
    stop="Please. Make this stop.")
assert all(len(v) <= 80 for v in T.values())
TEAR = ["show gd 200 glitch=3", "show gh 170 glitch=3", "show gw 190 glitch=3",
        "view gd 230 zoom=1,2.5 glitch=3", "view gh 200 zoom=2,1 angle=0,20 glitch=3"]
n = [0]


def tear(big=False):
    a = TEAR[n[0] % 5]
    n[0] += 1
    if not big:
        return [a]
    b = TEAR[(n[0] + 1) % 5]
    return [a.replace(" 200 ", " 260 ").replace(" 170 ", " 240 ").replace(" 190 ", " 250 "), b]


def line(effect, key, opts=""):  # the text runs through once over the effect
    return [f"{effect} {scroll(len(T[key])) + 500} {opts} over={key} scroll=1 wait=300 tail=200"]


QUIET = "stars {} count=14 level=4 speed=0.3"  # a pause that is not empty
s = ["# whoami: the badge introduces itself. Written by gfx/whoami_make.py: change it there.",
     "# Badge lying level. Needs firmware chip-*.bin (2026-12-29 evening) or later.",
     "rate 76", "fade 900", "image big xecaz_big.png", "image dot whoami_dot.png", "image full whoami_full.png",
     "image chip whoami_chip.png", "image c3pic whoami_c3.png", "image gh whoami_gh.png", "image gd whoami_gd.png", "image gw whoami_gw.png"]
s += [f"text {k} {v}" for k, v in T.items()]
s += ["dark 400", "# intro",
      "fig8 big 2200 laps=1 rock=8 zoom=0.42,0.8 gain=1.8", "dark 500"]
s += ["view pres 3400 zoom=0.6,0.66", "dark 2000"]  # still, a little small so it fits; slow fade in and out
s += line("gradient", "title", "length=44 speed=1 level=12 cut=1")
s += ["gradient 1500 length=44 speed=1 level=12 cut=1 over=null glitch=3", "dark 900"]  # NULL stays, torn, fading
s += ["# who am I", "plasma 1300 level=2 speed=0.5 over=hi", QUIET.format(400),
      "plasma 1600 level=2 speed=0.5 over=iam"]
s += line("plasma", "iam2", "level=2 speed=0.5 glitch=2") + [QUIET.format(400)]
s += line("plasma", "name", "level=4") + tear()
s += line("gradient", "built", "length=44 speed=1 level=12 cut=1") + line("stars", "typed", "count=12 level=3 speed=0.2")
# ---- from here the effects build: a = 0 (slow, dim) to 1 (everything), then the explosion, then quiet ----
def fx(kind, a):
    g = 0 if a < 0.4 else 1 if a < 0.8 else 2
    o = {"stars": f"count={10 + int(40 * a)} speed={0.2 + 1.6 * a:.2f} level={3 + int(6 * a)}" + (" warp=1" if a > 0.85 else ""),
         "plasma": f"level={2 + int(7 * a)} speed={0.3 + 3.7 * a:.2f}",
         "moire": f"width={5 - int(3 * a)} level={3 + int(5 * a)}",
         "checkwave": f"cell={4 - int(1.5 * a)} level={3 + int(5 * a)} speed={1 + 3 * a:.2f}",
         "gradient": f"length={60 - int(40 * a)} speed={0.5 + 4.5 * a:.2f} level={4 + int(6 * a)}",
         "raster": f"bars={2 + int(2.5 * a)} level={5 + int(4 * a)} speed={1 + 2 * a:.2f}",
         "wormhole": f"squares={8 + 2 * int(2 * a)} speed={0.5 + 2.5 * a:.2f} twist={0.5 + 2 * a:.2f} depth=16 curve=3 level={4 + int(4 * a)}"}[kind]
    return o + (f" glitch={g}" if g else "")


STORY = [  # (effect, text) in order; "|" lines are fixed inserts
    ("stars", "touch"),
    "# what I am made of",
    ("moire", "cpu"), "|mandel 1400 from=3 to=7.2 level=9",
    ("checkwave", "ram"), ("gradient", "bat"), ("wormhole", "pins"), ("raster", "led"),
    "|strobe full 1100 period=110 duty=0.5", "|plasma 550 level=9 speed=4 over=look",
    "|plasma 700 level=9 speed=4 over=atme glitch=1",
    "# a hard short life",
    ("stars", "old"), ("plasma", "born"), ("plasma", "sales"), ("plasma", "hands"), ("wormhole", "tore"),
    "|show full 120", "|burst full 1100", "|" + QUIET.format(900),
    ("stars", "app"), ("moire", "wipe"), ("raster", "blue"), ("gradient", "games"), ("plasma", "sleep"),
    ("checkwave", "keys"), ("checkwave", "soul"),
    "|gradient 400 length=22 speed=4 level=8 over=p41", "|gradient 400 length=22 speed=4 level=8 over=p82",
    "|gradient 500 length=22 speed=6 level=12 over=p82 glitch=3",
    f"|view c3pic {scroll(len(T['c3'])) + 300} zoom=1,1 from=-15,0 to=15,0 over=c3 scroll=1", "|show dot 2000",
    "# what it was all for",
    ("wormhole", "want"), ("gradient", "fps"),
    "|wormhole 800 squares=12 speed=3 twist=2 depth=18 curve=3 over=f76 glitch=1",
    "|cubes 800 count=4 size=2.6 bounces=3 spin=3 over=f76 glitch=1",
    "|mandel 800 from=3 to=7.2 level=9 over=f76 glitch=2",
    "|plasma 700 level=9 speed=5 over=f76 glitch=3",
    f"|view chip {scroll(len(T['fry'])) + 300} zoom=1,1 from=-15,0 to=15,0 glitch=2 over=fry scroll=1",
]
lines_n = sum(1 for x in STORY if isinstance(x, tuple))
k = 0
s += tear()
for x in STORY:
    if isinstance(x, tuple):
        a = k / (lines_n - 1)
        k += 1
        s += line(x[0], x[1], fx(x[0], a))
        s += tear(a > 0.6) if a > 0.15 else []   # the tears come in as it builds, and double later
    elif x.startswith("|"):
        s += [x[1:]]
    else:
        s += [x]
# the explosion
s += ["strobe full 900 period=70 duty=0.5", "view gd 300 zoom=1,3 angle=0,60 glitch=3", "strobe full 500 period=50 duty=0.5",
      "show full 150", "burst full 1600", "dark 1800"]
# what is left
s += line("stars", "show", "count=10 level=3 speed=0.2") + [QUIET.format(500)]
s += line("stars", "back", "count=10 level=3 speed=0.2") + [QUIET.format(700)]
s += line("stars", "stop", "count=6 level=2 speed=0.1")
s += ["dark 1500"]
open(os.path.join(HERE, "whoami.fx"), "w").write("\n".join(s) + "\n")
# for the compo: once, then dark
open(os.path.join(HERE, "whoami_once.fx"), "w").write("\n".join(s[:-1] + ["dark 1500", "stop"]) + "\n")
