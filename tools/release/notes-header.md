## Which file do I need?

Files are named `badgemagic-<version>-<variant>[-slotA|-slotB].bin`.

Most badges are the 2-key USB-C version, so `usb-c-gen2-2key` is probably the
one you need unless you have an older badge or develop hardware.

| Your badge | Variant |
|---|---|
| USB-C, 2 keys | `usb-c-gen2-2key` |
| USB-C, 2 keys, KEY2 at the top | `usb-c-gen2-2key-key2-top` |
| USB-C, 4 keys | `usb-c-gen2-4key` |
| USB-C, third generation, 2 or 4 keys | `usb-c-gen3-2key`, `usb-c-gen3-4key` |
| Micro USB, 2 or 4 keys | `micro-usb-gen1-2key`, `micro-usb-gen1-4key` |

| File ends in | Use |
|---|---|
| `<variant>.bin` | Flash over USB with `wchisp flash`, see the [flashing instructions](https://github.com/fossasia/badgemagic-firmware#installation). The one for almost everybody. |
| `<variant>-slotA.bin` | Dual boot, slot A: for provisioning with the bootloader, or a Bluetooth update of a badge running slot B. |
| `<variant>-slotB.bin` | Dual boot, slot B: for a Bluetooth update of a badge running slot A. |

Slot images do not boot when flashed on their own, see
[bootloader/README.md](https://github.com/fossasia/badgemagic-firmware/blob/master/bootloader/README.md).
