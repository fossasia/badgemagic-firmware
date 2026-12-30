# Identity: NULL

A demo for the 11 x 44 LED name badge (WCH CH582M, board `B1144C_250901`), made for a demo compo on
29 December 2026. The badge introduces itself: it has a CPU, a battery, 484 LEDs and no name.

![the first 48 seconds](gfx/preview.gif)

It runs on a fork of this firmware that is built around an effects engine
([badge.magic.xecaz](https://github.com/xecaz/badge.magic.xecaz)): 16 brightness levels per LED, 76 pictures
a second, everything drawn by the badge itself from a scene of 6.6 KB. This folder holds the state of that
fork as it ran at the compo, the tools, and the demo.

**Warning:** flashing replaces the badge's factory firmware for good (it is read-protected and cannot be
saved first). Board revisions differ in their LED pins and keys; a wrong build can leave the display dark.
This firmware has no Bluetooth, menu, clock or games. You do this at your own risk.

## What is here

| Path | What |
|---|---|
| `bin/xecaz-demo-compo-60894ea8.bin` | the firmware image (54,448 bytes, for boards with 2 keys and LED line T on PB6): what ran at the compo plus the fixes from this pull request's review (see the end) |
| `fw/src`, `fw/Makefile` | its source: this repository's `src` at commit `b2137f0`, changed (see below) |
| `gfx/whoami_make.py` | writes the demo: `gfx/whoami.fx` (loops) and `gfx/whoami_once.fx` (plays once, then stays dark) |
| `gfx/*.png` | the demo's pictures (logo, gradients, two strips of a photo of the board) |
| `tools/fxscene.py`, `tools/fxsim.c` | scene compiler; checks a scene, renders a preview on the PC with the engine's own code, sends it over USB |
| `tools/fwupdate.py` | firmware update over USB (once this firmware runs) |
| `tools/fxspeed.py` | reads from the badge how fast each step of a scene is drawn |
| `tools/keyprobe.py` | reads the keys' state and the reason for the last start |
| `tools/font.json` | the 8 x 11 font, from FOSSASIA's Badge Magic app |
| `tools/build-fw.sh` | how the image was built (bubblewrap sandbox around the compiler; expects the compiler in `tools/toolchain`) |

## Running it

First time, through the chip's bootloader (USB in, hold KEY2, short capacitor C3 for a moment, release):

```
wchisp flash bin/xecaz-demo-compo-60894ea8.bin
python3 tools/fxscene.py gfx/whoami.fx --send /dev/hidrawN
```

`/dev/hidrawN` is the badge's HID device (`0416:5020`). The scene is stored in the badge's flash and plays
from then on. Other things to try:

```
python3 tools/fxscene.py gfx/whoami.fx                     # check: size and length
python3 tools/fxscene.py gfx/whoami.fx --preview out.gif   # needs gcc and Pillow
python3 gfx/whoami_make.py                                 # after changing the text
```

Keys: KEY1 short shows the speed ("FF MM": pictures in the last second, slowest picture in ms), KEY2 long
switches off, KEY1 switches on.

## Building

The source was built against the SDK folder as it was at commit `b2137f0`; the linker script has changed
since, and a build against the current one was not tried.

```
git archive b2137f0 CH5xx_ble_firmware_library | tar -x -C xecaz-magic-badge-demo-compo/fw
cd xecaz-magic-badge-demo-compo/fw
make KEY_COUNT=2 LED_PIN_T_B6=1 PREFIX=/path/to/riscv-none-embed-
```

## What is different from this repository's firmware

- 16 brightness levels per LED from 4 bit planes; the pin write of the display interrupt runs from RAM
  (`led_write2dcol_fast`), which is what makes the levels come out evenly.
- An effects engine (`fw/src/fx.c`, no hardware in it): picture steps (zoom, turn, figure 8, burst, glitch),
  drawn steps (plasma, moire, tunnel, cubes, stars, raster bars, Mandelbrot, gradient), text stored as
  letters and drawn by the badge, a text that runs through on top of any of them.
- Firmware update and scene store over USB HID.
- Bluetooth, the menu, the clock and the games are taken out; a small scheduler (`fw/src/sched.c`) stands
  in for the one in WCH's Bluetooth library.
- KEY1 works on both wirings of these boards (pulling PA1 to the supply or to ground).

## Licence

Apache License 2.0, as the firmware it is based on. The font comes from FOSSASIA's Badge Magic app.

## After the review

The review of this pull request found faults in the demo's own code, in the tools and in the code taken over
from this repository's `src`. They are fixed here; the list is in the commit message. In short:

- Engine and tools: the wormhole's depth and `glitch=` shared one byte (three scenes of the demo had the wrong
  depth), a cube ring with a too small radius divided by zero, and several faults in `fxscene.py`,
  `fxspeed.py`, `fwupdate.py`, `fxsim.c` and `build-fw.sh`.
- USB: DATA0/1 kept per direction, repeated packets not handed on twice, unknown control requests stalled,
  answers cut to the length the host asks for, serial port (CDC) requests answered, state cleared on a bus
  reset.
- Messages and display code from upstream: the "wang" receiver (sizes in 32 bits, bounds, a time-out), stored
  sizes checked, a leak in `bmlist_drop()`, the splash cut at the display's width, the laser animation, mode
  bytes checked.
- `KEY_COUNT=4` builds again (`auxbtn.c` no longer needs the Bluetooth library); `BLEsecurity.md` is gone, this
  firmware has no Bluetooth.

Tested on one badge (B1144C_250901, 2 keys) with the image in `bin/`: it enumerates on Linux with the same
descriptors as before (apart from the serial string and `iConfiguration`), takes a firmware update and a scene
through the new USB code, the serial port opens at once, an unfinished message transfer no longer blocks what
is sent after it, pictures can be streamed over a playing scene, and the demo runs at 74 to 77 pictures a
second with 8.6 ms for the slowest picture. Not tested: a full "wang" message upload, the 1-bit animations and
the splash on the display (nobody looked), `KEY_COUNT=4` on hardware (it only was built), Windows and macOS.
