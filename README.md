# badgemagic-firmware

Hardware details and information to build an open firmware for Bluetooth LED badges, compatible with [Badge Magic app](https://github.com/fossasia/badgemagic-app)

## Alternative firmwares

Other firmwares that run on the same badge. They are separate projects, not
maintained here: check each project's own notes on supported boards and risks
before flashing.

| Firmware | What it does |
|----------|--------------|
| [BadgeKino](https://github.com/marcoag/BadgeKino) | Plays one long movie in a loop, several minutes of animation uploaded over USB and stored in the chip's flash. No Bluetooth, text or menu. |
| [MagicKey](https://github.com/marcoag/MagicKey) | Experimental security key: FIDO U2F and FIDO2, typed passwords, OATH, OpenPGP card and PIV over USB, confirmed with the badge's display and buttons. For learning only, the chip cannot protect the keys. |
| [MagicDoom](https://github.com/marcoag/MagicDoom) | An original first-person maze shooter played with the two buttons. Game-only image, comes with a desktop simulator. |
| [rustbadge](https://git.chaostreffbern.ch/ceemos/rustbadge) | Work-in-progress demo firmware in Rust. No Bluetooth or power management, the graphics are changed in the source code. |
| [badgewitch](https://puck.moe/git/badgewitch) | Firmware with Bluetooth, including bonding, and USB over HID and CDC-ACM as in this firmware. |
| [badge.magic.xecaz](https://github.com/xecaz/badge.magic.xecaz) | Demo-scene fork of this firmware built around an effects engine: 16 brightness levels per LED at about 76 pictures per second, firmware update over USB. No Bluetooth, menu, clock or games. Comes with the scenes it plays, including *Identity: NULL*, the demo shown at a compo on 29 December 2026. |
| [badgefun](https://github.com/taxfromdk/badgefun) | Fork of this firmware that keeps Bluetooth, USB, menu, clock and games and adds a reel of scenes drawn in real time: fluid simulation, Mandelbrot zoom, Menger sponge flight, fireworks, wire-frame teapot and more, in 256 brightness levels measured with a camera. Flashes over USB without the button, and can send its frames to a PC, where a small server shows them live in a web browser together with the badge's performance figures. Developed on the USB-C board with two buttons. |
| [magic-multi-badge](https://github.com/sekwah41/magic-multi-badge) | Fork of the firmware as well as [the magic badge app](https://github.com/sekwah41/magic-multi-badge-app) which allows for drawing, importing and syncing of multi badge animations. The badges can also have animations transferred via USB on Android and iOS. This is achieved via a small MIDI driver on the badges, as iOS does not expose serial access via USB. You can select up to 4 badges in a horizontal or linear layout (likely could go higher). There are also tools to convert media via ffmpeg into compatible .json files. You can set 1 bit animations for maximum length, or up to 3 bit for more lighting detail while still having a reasonably long animation. A number of methods have been implemented to also reduce the storage size of animations to help make them even longer. |
| [BadgeGotchi](https://github.com/marcoag/BadgeGotchi) | A virtual pet: it hatches, grows over three days, gets hungry, makes a mess, falls ill if neglected, and plays three small games on the two buttons. Pet-only image, comes with a desktop simulator. No Bluetooth, name tag or clock. |
| [pwngotchi-badge](https://github.com/marcoag/pwngotchi-badge) | A moth that feeds on the Bluetooth around it: it listens to advertising only, sorts what it hears into trackers, phones, likely connections and other badges, and shows its mood, a feed of catches and the totals. Badges running it whisper to each other over advertising. Comes with a desktop simulator. |
| [BDG FLT CPT](https://github.com/RedGreenGeek/bdg-flt-cpt) | Three badges worn as one costume: one on the chest leads and two on the shoulders follow it by radio. Animations in 16 brightness levels that start when the badge is switched on, a flashlight, a counter of the Bluetooth devices heard, a charging screen, and scripts that turn GIFs into badge images. Meant for badges worn vertically; one badge on its own works too. |
| [badgehax](https://github.com/ngorgi/badgehax) | Fork that trades phone Bluetooth for WCH's raw `RF_PHY` radio and drives the panel at 64 brightness levels. Badges dropped on a table at any angle negotiate their own places in a video wall and a webcam works out where each one ended up, then a desktop app streams GIFs, a video file, a webcam feed or built-in shaders to them over USB at up to about 58 pictures a second. Also a koi pond spread across stacked badges, 66 sample animations and a prebuilt image. No phone Bluetooth, clock or games. Aimed at the 2-key USB-C `B1144C` board; its author notes the fork was written by AI and asks you to read it before flashing. |

## Supported Hardware

> **Warning: Flashing this firmware on an unsupported badge can brick it permanently.**
> The OEM firmware is read-protected. Copies of the original firmware are linked under
> [Restoring the original firmware](#restoring-the-original-firmware), but only for 2-key USB-C
> CH582M badges. Other supported badges (4-key, Micro-USB) may have no matching recovery image:
> [read out your own firmware](tools/oem-dump/README.md) before overwriting it.
> See [#59](https://github.com/fossasia/badgemagic-firmware/issues/59) for a real example of this happening.

This firmware targets **one specific badge variant**:

- **Chipset:** WCH CH582M (RISC-V)
- **Display:** 11×44 LED matrix
- **OEM BLE name often:** `LSLED`

After flashing this firmware, the default BLE device name is **`LED Badge Magic`**.

### Am I using the right badge?

Many LED badges look identical on the outside and often ship with OEM firmware advertising the same BLE name (`LSLED`), but differ internally in chipset or LED grid size (e.g. 11×44 vs 11×55). **Identical appearance and OEM BLE name do not guarantee compatibility.**

To verify your badge before flashing:

1. Open the badge and locate the chip marking on the PCB — it should read **CH582M**
2. Count the LED columns — there should be **44** (not 48, 55 or any other number)
3. If you are unsure, do **not** flash this firmware

For hardware photos and further identification help, see [CH582.md](./CH582.md).

> **Note:** Compatibility with other badge variants (e.g. LeSun B1144 or other
> Alibaba sourced clones) is not established. Pinout reverse engineering for those
> boards is still in progress.

## Installation

Install [wchisp](https://github.com/ch32-rs/wchisp?tab=readme-ov-file#installing).

Download prebuilt binaries from [release](https://github.com/fossasia/badgemagic-firmware/releases) or [the latest development builds](https://github.com/fossasia/badgemagic-firmware/tree/bin).

Make the chip enter bootloader mode (ISP mode) by power cycling the chip while
the boot pin is pulled down in one of two ways:

- Disconnect the battery, press and hold KEY2 (the button near the USB port)
  while plugging in the USB to enter the bootloader.
- Alternatively, connect the USB, press and hold KEY2, then short and release
  the C3 capacitor using metal tweezers or a wire.

See [CH582.md](CH582.md) for a technical explanation on why both the above methods work.

If the badge has successfully entered ISP mode, a single pixel roughly in the middle of the display will be lit. The badge will stay in ISP mode for approximately ten seconds before rebooting into normal mode.

On Linux, you can also check `dmesg` if the chip has entered the ISP mode with idVendor=4348 and idProduct=55e0.

Note: The photos shown below for option 2 show two different hardware revisions (Micro-USB and USB-C). C3 is in a different position on each board - Identify your revision before proceeding.

![c3](assets/burn-badge.svg)

With the badge in ISP mode, run:

```sh
wchisp config reset
wchisp flash badgemagic-ch582.bin
```

### Windows
On Windows, you have the option to install and run [wchisp studio](https://www.wch-ic.com/downloads/WCHISPTool_Setup_exe.html) instead of the wchisp CLI tool.
Connect the badge via USB and enter bootloader mode, per the instructions above.

The device will automatically appear in the UI.

Select the `badgemagic-ch582.bin` file and click 'Download'.

Where badgemagic-ch582.bin is the binary downloaded above, the .elf file also
works.

### Updating

Once the open source firmware is installed, there is no further need to remove the battery or short-circuit C3 to enter ISP mode. Simply long-press KEY2 to enter ISP mode. Then, flash updated firmware with

```sh
wchisp config reset
wchisp flash badgemagic-ch582.bin
```

## Usage

For usual usages, please refer to [badgemagic-app](https://github.com/fossasia/badgemagic-app) and [led-name-badge-ls32](https://github.com/fossasia/led-name-badge-ls32).

### Transferring Bitmap

#### over BLE

See [BadgeBLE.md](BadgeBLE.md).

#### over USB HID

From the device perspective, the data format is just the same as [the BLE Data
Format](BadgeBLE.md#data-format). The only difference is the data width. It's 64 bytes, while BLE, is only 16.

Located at Interface 0x00 and Endpoint 0x01. Interface Number and Enpoint Address might not be always fixed, any app using this should check them before using. 

For more detail about USB HID, please refer to [USB HID Device Class
Definition](https://www.usb.org/hid).

#### over USB CDC ACM

Similar to USB HID, but more convenient. From the host's perspective, it appears as a serial device, which can be interacted directly without the additional library. e.g. A `bitmap.bin` file with a format just like [the BLE Data Format](BadgeBLE.md#data-format) can be transferred to the badge by:

```sh
stty -F /dev/ttyACM0 raw && cat bitmap.bin > /dev/ttyACM0
```

For more detail about USB CDC ACM, see [Class definitions for Communication Devices 1.2](https://www.usb.org/document-library/class-definitions-communication-devices-12).

### Read firmware version from the badge

#### over BLE

This firmware was implemented following [the BLE Device
Information](https://www.bluetooth.com/specifications/specs/device-information-service-1-1/)
standard. Any device with BLE-capable can easily get the version by reading the
value of the Firmware Revision String Characteristic (0x2A26) in the Device
Information Profile (0x18A).

#### over USB

The version can be read from USB by reading the [USB Serial Number
String](https://www.usb.org/document-library/usb-20-specification).

#### from the screen

While the badge is in charging state, it display a animation followed by a
version repeatedly.

![Badge Magic LED charging animation](assets/charging-animation.gif)

## Development

### Tools

- [GNU make](https://www.gnu.org/software/make/)
- ~[MounRiver Toolchain (removed)](http://file-oss.mounriver.com/tools/MRS_Toolchain_Linux_x64_V1.91.tar.xz)~ 
- [MounRiver Toolchain (community mirror)](https://github.com/ch32-riscv-ug/MounRiver_Studio_Community_miror/releases), specifically:
  - [MRS_Toolchain_Linux_x64_V1.92.tar.xz](https://github.com/ch32-riscv-ug/MounRiver_Studio_Community_miror/releases/download/1.92-toolchain/MRS_Toolchain_Linux_x64_V1.92.tar.xz)
- [wchisp](https://github.com/ch32-rs/wchisp)

### Build

Set the toolchain location, e.g.:

```sh
export PREFIX=../MRS_Toolchain_Linux_x64_V1.92/RISC-V_Embedded_GCC/bin/riscv-none-embed-
```

Simply run `make` to build the firmware for the second generation version (previously known as the USB-C version), with the output directed to the `build/` directory. To build for the Micro USB version of the badge and specify a custom output directory:

```sh
BUILD_DIR=custom-dir HARDWARE_REV1=1 make
```

To build for the third generation hardware, simply replace `HARDWARE_REV1=1` with `HARDWARE_REV3=1`.

> [!NOTE]
>
> Switching `HARDWARE_REV*` will require a clean build to make sure the new build
> does not contain the previous build blob. To rebuild:
>
> ```sh
> make clean all
> ```

To flash the firmware, enter the bootloader, then run:

```sh
BUILD_DIR=custom-dir-if-needed make isp
```

### Image layout: single image or dual boot

By default `make` produces one self-contained image, `badgemagic-ch582.bin`,
that starts at the beginning of the flash and can be written directly with
`wchisp` or `make isp`. It has no wireless firmware update.

Wireless firmware update needs the dual-boot layout, selected with `SLOT`:

| Build | Output | Linked at | Flash it |
|-------|--------|-----------|----------|
| `make` | `badgemagic-ch582.bin` | `0x0` | directly, with `wchisp` or `make isp` |
| `SLOT=A make` | `badgemagic-ch582-slotA.bin` | `0x1000` | merged with the bootloader, see [bootloader/README.md](bootloader/README.md) |
| `SLOT=B make` | `badgemagic-ch582-slotB.bin` | `0x37000` | over the air, from a badge running slot A |

> [!WARNING]
> A slot image flashed on its own does not boot. It only works together with
> the bootloader, which this repository does not build yet.

Switching `SLOT` requires a clean build, like the other build flags.
## Building and flashing per hardware variant

This firmware supports two independent build choices — you need to know both
before building or downloading:

1. **Board revision** — controlled by `HARDWARE_REV1` / `HARDWARE_REV3`
   (see the [Build](#build) section above for what each targets).
2. **Button count** — controlled by the new `KEY_COUNT` flag: `KEY_COUNT=4`
   (default) or `KEY_COUNT=2`.

If you're not sure which board revision or button count your badge has, see
[CH582.md](./CH582.md) for identification help before flashing.

### Building from source

Set the toolchain location first, as described in [Build](#build):

```sh
export PREFIX=../MRS_Toolchain_Linux_x64_V1.92/RISC-V_Embedded_GCC/bin/riscv-none-embed-
```

Pick the line that matches your badge:

| Badge | Build command |
|-------|---------------|
| First-gen (Micro USB), 4 keys | `HARDWARE_REV1=1 make` |
| First-gen (Micro USB), 2 keys | `HARDWARE_REV1=1 KEY_COUNT=2 make` |
| Second-gen (USB-C), 4 keys (default) | `make` |
| Second-gen (USB-C), 2 keys | `KEY_COUNT=2 make` |
| Second-gen (USB-C), 2 keys, alternate wiring | `KEY_COUNT=2 LED_T_PB6=1 KEY1_ACTIVE_LOW=1 SWAP_KEYS=1 make` |
| Third-gen (USB-C), 4 keys | `HARDWARE_REV3=1 make` |
| Third-gen (USB-C), 2 keys | `HARDWARE_REV3=1 KEY_COUNT=2 make` |

Add `BUILD_DIR=custom-dir` in front of any of them to keep the variants in
separate directories.

All build flags:

| Flag | Values | Meaning |
|------|--------|---------|
| `HARDWARE_REV1` | `1` | first-gen (Micro USB) board |
| `HARDWARE_REV3` | `1` | third-gen (USB-C) board; with neither flag the build is for second-gen |
| `KEY_COUNT` | `4` (default), `2` | number of buttons |
| `LED_T_PB6` | `1` | second-gen board with LED pin T on PB6 instead of PB23 |
| `KEY1_ACTIVE_LOW` | `1` | KEY1 connects PA1 to GND when pressed, instead of to VCC |
| `SWAP_KEYS` | `1` | exchange the roles of KEY1 and KEY2 |
| `DEBUG` | `1` | log over UART, see [Debugging](#debugging) |
| `BUILD_DIR` | directory | where the output goes, `build/` by default |

#### 2-key USB-C badge with alternate wiring

Some 2-key USB-C badges follow the second-gen layout but are wired
differently in up to three places. If the plain `KEY_COUNT=2` build shows one
of these symptoms on your badge, add the matching flag. The flags are
independent, so use only the ones you need:

| Symptom with `KEY_COUNT=2 make` | Flag |
|---------------------------------|------|
| display columns 39 and 40 stay dark | `LED_T_PB6=1` |
| one of the two buttons does nothing | `KEY1_ACTIVE_LOW=1` |
| up and down are the wrong way round | `SWAP_KEYS=1` |

`SWAP_KEYS=1` exchanges the menu roles of KEY1 and KEY2. Two things stay with
the pins and are not swapped: entering ISP mode, by long press or by holding
the button while plugging in USB, is on the PB22 button, because PB22 is the
boot pin of the chip; waking the badge from power-off is on the PA1 button.

> [!NOTE]
> Switching any of these flags requires a clean
> build so the new build doesn't contain the previous build's blob:
> ```sh
> make clean all
> ```
> This only matters if you're reusing the same `BUILD_DIR` for different
> variants. Building each variant into its own `BUILD_DIR` avoids the need
> for `make clean` between builds.

To flash directly after building, enter the bootloader (see
[Installation](#installation) above), then:

```sh
BUILD_DIR=custom-dir-if-needed make isp
```

### Flashing a pre-built release binary

Download the binary matching your hardware from
[releases](https://github.com/fossasia/badgemagic-firmware/releases):

| Badge | File |
|-------|------|
| First-gen (Micro USB), 4 keys | `badgemagic-<version>-micro-usb-gen1-4key.bin` |
| First-gen (Micro USB), 2 keys | `badgemagic-<version>-micro-usb-gen1-2key.bin` |
| Second-gen (USB-C), 4 keys | `badgemagic-<version>-usb-c-gen2-4key.bin` |
| Second-gen (USB-C), 2 keys | `badgemagic-<version>-usb-c-gen2-2key.bin` |
| Second-gen (USB-C), 2 keys, KEY2 at the top | `badgemagic-<version>-usb-c-gen2-2key-key2-top.bin` |
| Third-gen (USB-C), 4 keys | `badgemagic-<version>-usb-c-gen3-4key.bin` |
| Third-gen (USB-C), 2 keys | `badgemagic-<version>-usb-c-gen3-2key.bin` |

See [CH582.md](./CH582.md) to identify your board revision. `SHA256SUMS` in
the release lists the checksum of every file.

These are the single images, which are flashed directly. Each variant is also
published as `...-slotA.bin` and `...-slotB.bin` for the dual-boot layout;
those only work together with the bootloader, see
[Image layout](#image-layout-single-image-or-dual-boot).

Then, same as any firmware update:

```sh
wchisp config reset
wchisp flash badgemagic-<version>-<variant>.bin
```

Long-press KEY2 to enter ISP mode first if the badge isn't already there.
Flashing the wrong `KEY_COUNT` variant won't damage the badge, but menu
navigation will be incomplete or stuck, since some button handlers expect
hardware that isn't present — reflash the correct variant to fix it.

### Making a release

A release is made by pushing a tag `release-X.Y` or `release-X.Y.Z` that
points to a commit on `master`:

```sh
git checkout master && git pull
git tag release-0.2
git push origin release-0.2
```

The [Release workflow](.github/workflows/release.yaml) then builds the
firmware for every hardware variant, in all three image layouts, with
[tools/release/build-release.sh](tools/release/build-release.sh) and publishes
a GitHub release named `vX.Y` with the binaries, their checksums and the list
of changes since the previous release. The firmware reports its version as
`vX.Y`. A tag that has another form, or that is not on `master`, is rejected
and nothing is published.

To build the same set of files locally:

```sh
export PREFIX=../MRS_Toolchain_Linux_x64_V1.92/RISC-V_Embedded_GCC/bin/riscv-none-embed-
tools/release/build-release.sh out-dir
```

### Debugging

#### Logging over UART

Currently, only the UART1 with baudrate=921600 is used for debugging. To
enable the log from UART, set the DEBUG=1 when building the project.

Any USB to UART dongle will work. Use your favorite terminal emulator to see the
log, e.g.:

```sh
picocom -b921600 /dev/ttyUSB0 --imap lfcrlf
```

The [badgemagic-hardware](https://github.com/fossasia/badgemagic-hardware) have
this UART wired over USB-C. So it can be used without opening the case, but
required an [aditional hardware](https://oshwhub.com/mangogeek/typec) to split
the serial lines from USB-C.

#### Logging over USB CDC-ACM

This is convenient as it doesn't require additional hardware, but it may not be
useful for early logging when the USB is not yet initialized, and the user cannot open
the serial port quickly enough.

Use `cdc_tx_poll()` to log to this serial channel.

#### On-chip Debugging

This is a mystery.

### Add a new BLE Profile

To create a new custom data exchange channel, add a new BLE profile to the firmware
by duplicating `/src/ble/profile/legacy.c` and reconfig it. Rename
`xxx_registerService()` function. Call this function after `peripheral_init()` to
register your new profile.

For more detail of how to config a gatt service, see [BLE GATT](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/host/generic-attribute-profile--gatt-.html).

### Add a new USB Composite Device

To add a new custom USB Composite Device (e.g., keyboard, mouse, speaker, etc.), duplicate `src/usb/composite/hiddev.c`. Rename and configure the file according to the Device Class you intend to implement, then call your device's `xxx_init()` function in `usb_start()` to initialize it. Each device class has specific specifications, so be sure to refer to them when implementing your new device.

## Memory layout

The CH582M has 512 KiB of flash, split into four areas, and 32 KiB of RAM.
`wchisp flash` only writes the first area; `wchisp eeprom` only writes the second.

| Address range         | Size    | Area         | Written with          | Contents |
|-----------------------|---------|--------------|-----------------------|----------|
| `0x00000`–`0x6FFFF`   | 448 KiB | Code flash   | `wchisp flash`        | The firmware itself |
| `0x70000`–`0x77FFF`   | 32 KiB  | Data flash (EEPROM) | `wchisp eeprom write` | Settings and saved state |
| `0x78000`–`0x7DFFF`   | 24 KiB  | Bootloader   | not writable          | WCH ISP bootloader (`BTVER 02.40`), the part that answers `wchisp` |
| `0x7E000`–`0x7FFFF`   | 8 KiB   | Info         | `wchisp config`       | Chip configuration word and unique ID |
| `0x20000000`–`0x20007FFF` | 32 KiB | RAM       | –                     | |

The bootloader and the info area survive any `wchisp flash`, which is why a
badge can always be brought back into ISP mode and flashed again.

## Original (OEM) firmware builds

During our testing we came across two different manufacturer builds on 11×44 badges.
Neither contains a version string; they are told apart by the Bluetooth library
string inside the image and by their behaviour.

| | Build A (older) | Build B (newer) |
|---|---|---|
| Bluetooth library string | `CH58x_BLE_LIB_V2.00` | `CH58x_BLE_LIB_V2.13` |
| Came on, during our testing | a badge with red LEDs | badges with green LEDs |
| Image in code flash | `0x00000`–`0x30B7F` | `0x00000`–`0x34FBF` |
| Message bitmaps | code flash at `0x30000` | code flash at `0x30000` |
| Data flash | one page at `0x7E00` | header starting with `WAN` at `0x0000`, settings pages up to `0x03FF`, one page at `0x7E00` |
| Boards | one | several; the board is detected at first start and stored in data flash at `0x300` as `<id> 00 00 aa` |
| Longest message | full 16-bit length | 255 byte columns (2040 pixels) |
| Animation mode, 48-pixel frames | 44 and 88 frames play completely | at most 42 frames; a longer one is cut to a sixth of its length |

To find out which build a badge runs without opening it, read its data flash in
ISP mode with `wchisp eeprom dump`: build B starts with `57 41 4e 00` (`WAN`),
build A with `ff ff ff ff`.

This only works while the badge still has its original data flash. This
firmware writes its own header at the same place, so do the check and note the
result **before** installing it. Afterwards the first bytes say nothing about
which original build the badge had.

### Boards

Build B sets up the display and the buttons according to the board ID. The
display sizes below are the values the firmware uses for each ID; during our
testing we only came across ID `0x01`.

| Board ID | Display |
|---|---|
| `0x01` | 44 × 11 |
| `0x02` | 55 × 11 |
| `0x03` | 66 × 11 |
| `0x10`, `0x11`, `0x12` | 48 × 12 |
| `0x20` | 64 × 16 |
| `0x21` | 96 × 16 |
| `0x22` | 128 × 16 |

The two 44 × 11 boards we came across during our testing are wired differently, so a build A image
does not work unchanged on a build B board. This is taken from how each
firmware reads the pins, not from measurements:

| | Build A board (red LEDs) | Board `0x01` (green LEDs) |
|---|---|---|
| Button 1 | PB22, low when pressed | PA1, low when pressed |
| Button 2 | PA1, high when pressed | PB22, low when pressed |
| USB / charging detection | PA2 | PA0 and PA3 |

## Restoring the original firmware

Flashing this firmware overwrites the code flash, and running it writes its own
settings to the data flash. To go back to the manufacturer's firmware both
areas have to be put back, with the code flash and data flash image of the same
build.

> **Note:** These images are not built or hosted by this project. They are
> copies of the manufacturer's firmware for 2-key USB-C CH582M badges (11×44
> LEDs, bootloader `02.40`), shared by a community member on a file host. The
> SHA-256 values below are from our own copies: we downloaded every linked file
> and verified that it matches. The links can disappear or change, and several
> files have the same name, so compare the SHA-256 of your download before
> flashing, and do not flash these images on any other badge.

If you still have the original firmware on your badge, read it out and keep it
before flashing anything: see [tools/oem-dump](tools/oem-dump/README.md). That
gives you images of your own badge instead of someone else's.

Pick the set that matches the build and board your badge came with. Each set is
one code flash image and one data flash image that belong together.

**Set 1: build B, for board `0x01`.** Verified: flashed and run during our
testing.

| File | Area | Size | SHA-256 |
|------|------|------|---------|
| [`oem_firmware_badge1.bin`](https://anondrop.net/zdxgyk5bny5f6j7axpba) | Code flash  | 217088 bytes | `d214f2b0481c850c482d0dfe9aa88aa3a493be03685d40f7e8217dfeb318d08e` |
| [`oem_eeprom.bin`](https://anondrop.net/yzz3josxhiiyqfk5ldna)          | Data flash  | 32768 bytes  | `3991a1e10960a802a030fbc453c23a5d16c67601de5fd1da0d00e50fbd55ace1` |

**Set 2: build A, for the board it came from (red LEDs).** Verified: flashed
and run during our testing.

| File | Area | Size | SHA-256 |
|------|------|------|---------|
| [`firmware.bin`](https://anondrop.net/nrmgli7bh4uglm2nml6q) | Code flash | 200704 bytes | `783fe7f9633d294b37a07601a8e79025ac8751afc1627b219f8eeb94cb78c3b2` |
| [`eeprom.bin`](https://anondrop.net/w7qpxy65yj6nlzqzv3ga)   | Data flash | 32768 bytes  | `4ed86a9102e044d21795e726c4942c1979076b025868644f639701f15e625723` |
| [`full-flash_3c81a7f517c8fa3e.bin`](https://anondrop.net/lxdmjrynyzre55y7fmpa) | Whole flash, for reference only | 524288 bytes | `a6248cd60b217b602152459067c9eb35689a5cc540942b30fea230f3df0c0a17` |

**Set 3: build A with its button handling changed for board `0x01`** (43 bytes
differ from set 2). The button routine was compared with the original in an
emulator; the image has not been confirmed on a badge, and USB / charging
detection is unchanged, so it may not work on this board.

| File | Area | Size | SHA-256 |
|------|------|------|---------|
| [`firmware.bin`](https://anondrop.net/woeju6ezmkdvke264usq) | Code flash | 200704 bytes | `eb0ac7d0c42c148a1ff807c09cc2839a3b3f13ef77e3e98b6059b3cf373d5bbb` |
| [`eeprom.bin`](https://anondrop.net/kqx7huubskbhardex34q)   | Data flash | 32768 bytes  | `4ed86a9102e044d21795e726c4942c1979076b025868644f639701f15e625723` |

Sets 2 and 3 use the same file names, so keep each set in its own directory.
In the commands below, replace `FIRMWARE` and `EEPROM` with the two file names
of the set you picked.

Check the downloads against the table of your set:

```sh
sha256sum FIRMWARE EEPROM
```

Put the badge in ISP mode (see [Installation](#installation)) and write the
code flash:

```sh
wchisp flash FIRMWARE
```

`wchisp` erases, writes, verifies and then resets the badge, so enter ISP mode
again and write the data flash:

```sh
wchisp eeprom erase
wchisp eeprom write EEPROM
```

Do not skip the data flash. During our testing, a badge put back to build B
without it showed the first stored messages fine and later ones as garbage.

What this does not put back:

- **The chip configuration.** [Installation](#installation) runs
  `wchisp config reset`, which replaces the configuration the badge was sold
  with (read protection on, debug off, see [CH582.md](CH582.md)) by `wchisp`'s
  defaults. The steps above leave the configuration as it is, so a restored
  badge runs the original firmware but does not get those settings back.
- **Code flash above the image.** `wchisp flash` only erases as much as the
  image needs. Anything this firmware placed higher up, such as the wireless
  update bootloader at `0x6D000`, stays there; the original firmware does not
  use it.

To return to this firmware afterwards, flash it again as described in
[Installation](#installation).

## Hardware Information

BadgeMagic target hardware features a custom 11x44 LED matrix display, 
Bluetooth LE and low power consumption.

### Chipset

The design relies on a single MCU. 
MCU type has changed depending on manufacturer batches.

* ARM M0 variant based on [MM32L062PF](http://www.mindmotion.com.cn/en/download.aspx?cid=2564)
* ARM M0 variant based on [MM32W062](http://www.mindmotion.com.cn/en/download.aspx?cid=2564)
* RISC-V variant based on [CH582M](https://www.wch.cn/products/CH583.html)

See specific pages regarding each version of the hardware below

### Display

The custom 11x44 LED dot matrix displays using persistence of vision.

Bitmaps are drawn using 24 pins in [charlieplexing](https://en.wikipedia.org/wiki/Charlieplexing) technique.

<img src="/assets/CharlieplexedArray4.png" alt="charlieplexing Original at https://en.wikipedia.org/wiki/Charlieplexing#/media/File:CharlieplexedArray4.png" style="height: width:700px;"/>

## Firmware

Manufacturer firmware is closed source. Creating an open source compatible firmware is the goal of this project.

### Functionalities

The badge stores bitmaps with preconfigured animation sequences.
It uses 8 memory banks that can be used alternatively.

The 2 buttons configuration:

* Top button
    * Switches device on or off (long press)
    * Changes to Bluetooth upload mode (short press when on)
* Bottom button
    * Switches to badge display instead of charging screen when plugged with USB
    * Switches memory bank when displayed
    * Changes brightness level (long press)

## New: Full menu firmware now available for 2-key badges

Previously, 2-key badges could only run the simple button scheme described
above (power on/off, Bluetooth upload, brightness, bank switch). This release
brings the full menu-driven firmware — until now only available on 4-key
badges to 2-key hardware as well.

### What's new for 2-key badge owners

- **Menu system** — scroll and select between Animation, Bluetooth Pairing,
  Clock, Snake, and Off, instead of the old fixed on/off behaviour
- **Clock mode with Stopwatch** — a full clock submenu (Time / Stopwatch),
  previously exclusive to 4-key hardware.
- **Snake** — the game uses relative turning (turn left / turn right)
  rather than absolute directions, so it works identically on 2-key
  hardware with no loss of functionality.
- Everything else the 2-key firmware already had — animations, BLE pairing
  toggle, USB HID/CDC control

Every menu feature from the 4-key firmware is now fully available on 2-key
hardware. Nothing is missing in this release.

### How the buttons work differently

The 4-key firmware uses two extra auxiliary buttons (KEY3/KEY4) for menu
selection and returning to the menu. 2-key hardware doesn't have those
buttons, so those actions are remapped onto **long-presses** of the two
buttons you already have:

| Action | 4-key badges | 2-key badges |
|---|---|---|
| Scroll menu / clock submenu | KEY1/KEY2 short-press | KEY1/KEY2 short-press (unchanged) |
| Select menu item / enter clock submenu item | KEY3 short-press, or KEY1 long-press | KEY1 long-press |
| Return to menu (from Animation/BLE mode) | KEY4 short-press | KEY2 long-press |
| Return to menu / back (from Clock submenu) | KEY4 short-press | KEY2 long-press |
| Stopwatch start/stop, reset | KEY1 / KEY2 short-press | KEY1 / KEY2 short-press (unchanged) |
| Snake | KEY3/KEY4 for movement | Not available |

Menu scrolling, the clock submenu, and the stopwatch behave exactly the same
either way — the only change is that KEY1 long-press and KEY2 long-press now
do the job KEY3 and KEY4 used to do.

When OFF is selected, the display goes dark right away and the badge powers off
once the button is released.

### Upload Protocol

Here is some documentation on the [BLE package format](BadgeBLE.md). There still are some unclear parts, but it seems to work.

See original [led-name-badge-ls32](https://github.com/fossasia/led-name-badge-ls32) for USB update protocol reverse engineering

See [Badge Magic app](https://github.com/fossasia/badgemagic-app) for Bluetooth update protocol

#### Bluetooth Stack

```
Address 38:3B:26:CC:03:C1
Name LSLED
Class 0x0
Appearance 0x0
Device UUID 0000fee0-0000-1000-8000-00805f9b34fb
or 0000fee1-0000-1000-8000-00805f9b34fb
```

## Variant Specific Instructions

Currently, only the RISC-V version is targeted as it seems the only one produced at the moment.

### RISC-V CH582 Instructions 

Please go to [CH582 Badge Instructions and Reverse Engineering](CH582.md)


