# Reading the original firmware from a badge

`read_flash.py` reads the complete flash of a CH582 badge whose firmware is
read-protected, through the badge's own WCH ISP bootloader. Use it to keep a
copy of the manufacturer's firmware **before** flashing anything else, so the
badge can be put back later (see
[Restoring the original firmware](../../README.md#restoring-the-original-firmware)).

It only works on a **CH582 with bootloader `02.40`** (`wchisp info` shows
`BTVER(bootloader ver): 02.40`). On any other chip or bootloader version it
stops before changing anything.

## What it does to the badge

- It never erases or programs code flash; the script is unable to send the
  bootloader commands that do.
- It saves the data flash first, then writes one 256-byte page into a blank
  4 KiB block of the data flash and erases that block again at the end.
- Everything else happens in the bootloader's RAM and is gone when the badge
  restarts.

## Usage

Needs Python 3 with [pyusb](https://pypi.org/project/pyusb/), and permission to
talk to the USB device (run it as root, or add a udev rule for `4348:55e0`).

1. Put the badge in ISP mode, as for flashing (see
   [Installation](../../README.md#installation)).
2. Run the script from the directory where the files should go:

   ```sh
   sudo python3 /path/to/tools/oem-dump/read_flash.py
   ```

3. It reads the flash twice, which takes a few seconds per pass, and only
   writes the files if both passes agree:

   | File | Content | Use |
   |------|---------|-----|
   | `eeprom_<uid>.bin`   | Data flash, 32 KiB | `wchisp eeprom write` |
   | `firmware_<uid>.bin` | Code flash up to the end of the firmware | `wchisp flash` |
   | `flash_<uid>.bin`    | The whole 512 KiB: code flash, data flash, bootloader, info | reference |

   `<uid>` is the chip's unique ID, so reads of different badges do not
   overwrite each other. The script prints the SHA-256 of each file and the
   Bluetooth library string found in the firmware, which tells the known
   manufacturer builds apart.
4. Unplug the badge or press reset. It starts its unchanged firmware.

Keep all three files. To put the badge back later:

```sh
wchisp flash firmware_<uid>.bin
# enter ISP mode again
wchisp eeprom erase
wchisp eeprom write eeprom_<uid>.bin
```

## If something goes wrong

- **"the read command did not answer"**: unplug the badge, enter ISP mode and
  run the script again. It erases the page left in the data flash first.
- **"the two passes differ"**: no files are written. Run it again.
- **"no blank 4 KiB block in the data flash"**: the script needs one unused
  block and found none; nothing was changed.

## How it works

The bootloader refuses to read code flash while read protection is on, but its
command for reading the *data* flash does not check the requested length
against its 64-byte reply buffer. A 226-byte read therefore copies bytes from
the data flash over the bootloader's own variables in RAM. The script first
stores a page in the data flash that reproduces those variables unchanged,
except for the pointer the reply is written through. That redirects the
handler of an unused command into the buffer each received packet is copied
to. From then on, every packet for that command carries 34 bytes of code
([`readmem.S`](readmem.S)) that call the bootloader's own flash-read routine
and return 56 bytes.

The routine returns flash words in the form the chip stores them, which is a
fixed bit mapping of what the CPU sees; the script converts them back.

`build-readmem.sh` rebuilds the packet embedded in `read_flash.py` from
`readmem.S` (needs clang and lld with RISC-V support).
