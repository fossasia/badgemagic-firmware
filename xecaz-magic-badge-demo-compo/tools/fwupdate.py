#!/usr/bin/env python3
"""Put a new firmware on the badge over USB, without the bootloader (no short on C3).

  fwupdate.py [IMAGE.bin]                     dry run: size, checksum, build mark
  fwupdate.py [IMAGE.bin] --send /dev/hidrawN send it, let the badge check and install it, wait for it to return
  fwupdate.py --erase --send /dev/hidrawN     throw away an image that waits on the badge

Needs a firmware on the badge that knows the "xupd" command (built 2026-12-29 or later). The image first goes to
a waiting area in the badge's flash (0x38000-0x70000). Only when its length and CRC-32 are right does the badge
copy it over the running firmware and restart; that copy takes a few seconds and is the one moment that must not
be interrupted. A transfer that was cut off or damaged changes nothing.

The badge answers each report when asked to (bit 7 of the op). If no answer comes to the first report, the rest
is sent without waiting for answers, 30 ms apart; the badge's own check of the CRC still decides.
"""
import argparse, glob, os, select, struct, sys, time, zlib

AREA = 0x70000 - 0x38000 - 8
LIMIT = 0x34000          # the firmware must end below the scene store
PIECE = 52
STATUS = {0: "done", 1: "refused", 2: "erase failed", 3: "write failed", 4: "read back differs",
          5: "length or CRC of the image wrong", 6: "not an image"}


def stamp_of(image):
    i = image.find(b"XBLD:")
    if i < 0:
        return None, None
    mark = image[i:image.index(b"\0", i)]
    return mark.decode(), zlib.crc32(mark) & 0xFFFF


def badge_release():
    """the release number (bcdDevice) of the badge on USB, or None"""
    for d in glob.glob("/sys/bus/usb/devices/*/idVendor"):
        d = os.path.dirname(d)
        try:
            if open(d + "/idVendor").read().strip() == "0416" and open(d + "/idProduct").read().strip() == "5020":
                return int(open(d + "/bcdDevice").read().strip(), 16)
        except OSError:
            pass
    return None


def badge_hidraw():
    for h in glob.glob("/sys/class/hidraw/hidraw*"):
        try:
            if "0416" in open(h + "/device/uevent").read().upper() and "5020" in open(h + "/device/uevent").read():
                return "/dev/" + os.path.basename(h)
        except OSError:
            pass
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("image", nargs="?", default=os.path.join(os.path.dirname(__file__), "..", "fw", "build-xecaz",
                                                             "badgemagic-ch582.bin"))
    ap.add_argument("--send", metavar="HIDRAW")
    ap.add_argument("--erase", action="store_true")
    ap.add_argument("--blind", action="store_true", help="do not ask the badge for answers")
    a = ap.parse_args()

    image, crc, mark, stamp = b"", 0, None, 0
    if not a.erase:  # erasing a waiting image needs no image file
        image = open(a.image, "rb").read()
        if len(image) % 256:
            image += b"\xff" * (256 - len(image) % 256)
        crc = zlib.crc32(image)
        mark, stamp = stamp_of(image)
        print(f"{a.image}: {len(image)} bytes with padding, CRC-32 {crc:08x}")
        print(f"build mark: {mark!r}, shows on USB as release {stamp:04x}" if mark else "no build mark in this image")
        if len(image) > LIMIT:
            sys.exit(f"too big: the firmware must stay below 0x{LIMIT:x}")
        if image[0] & 0x7F != 0x6F:
            sys.exit("this does not begin with a jump: not a firmware image for this badge")
        if not mark:
            sys.exit("an image without the build mark has no \"xupd\" command: after it, updates need the short again. "
                     "Not sending.")
    if not a.send:
        print("dry run; add --send /dev/hidrawN")
        return

    before = badge_release()
    print(f"badge on USB now: release {before:04x}" if before is not None else "badge not found on USB")
    fd = os.open(a.send, os.O_RDWR)
    ask = not a.blind

    def report(op, body=b"", wait=0.5):
        """send one report; the status the badge answers, or None"""
        nonlocal ask
        r = b"xupd" + bytes([op | (0x80 if ask else 0)]) + body
        assert len(r) <= 64
        while ask and select.select([fd], [], [], 0)[0]:
            os.read(fd, 64)  # old answers
        for attempt in range(5):
            try:
                os.write(fd, b"\0" + r.ljust(64, b"\0"))
                break
            except OSError:  # the badge was busy with its flash; the same report again is harmless
                if attempt == 4:
                    raise
                time.sleep(0.2)
        if not ask:
            time.sleep(0.03)
            return None
        end = time.monotonic() + wait
        try:
            while time.monotonic() < end:
                if select.select([fd], [], [], max(0, end - time.monotonic()))[0]:
                    ans = os.read(fd, 64)
                    if ans[:4] == b"xupd" and ans[4] == op:
                        return ans[5]
        except OSError:
            pass  # the badge left USB: it is restarting
        return None

    if a.erase:
        st = report(3)
        print("erase sent" + (f": {STATUS.get(st, st)}" if st is not None else " (no answer)"))
        return

    st = None
    for attempt in range(3):  # the first answer after a restart has been seen to go missing
        st = report(0, wait=1.0)
        if st is not None or not ask:
            break
    if st is None and ask:
        print("no answer from the badge: sending the rest without answers, 30 ms apart")
        ask = False
        time.sleep(0.2)
    elif st:
        sys.exit(f"begin: {STATUS.get(st, st)}")
    t0 = time.monotonic()
    for off in range(0, len(image), PIECE):
        piece = image[off:off + PIECE]
        for attempt in range(3):
            st = report(1, struct.pack("<I", off)[:3] + bytes([len(piece)]) + piece)
            if ask and st is None and attempt < 2:
                continue  # answer lost: the same piece again is harmless
            break
        if ask and st:
            sys.exit(f"data at {off}: {STATUS.get(st, st) if st is not None else 'no answer'}; nothing was installed")
        if off % (PIECE * 400) == 0:
            print(f"  {off * 100 // len(image)} %", flush=True)
    print(f"image sent in {time.monotonic() - t0:.0f} s; asking the badge to check and install it")
    st = report(2, struct.pack("<II", len(image), crc), wait=4.0)
    if st:
        sys.exit(f"the badge refused the image: {STATUS.get(st, st)}; nothing was installed")
    try:
        os.close(fd)
    except OSError:
        pass

    # the badge now copies (display dark, a few seconds) and restarts
    gone = False
    end = time.monotonic() + 40
    while time.monotonic() < end:
        now = badge_release()
        if now is None:
            gone = True
        elif gone or now != before:
            time.sleep(1.5)
            now = badge_release()
            if now == stamp:
                print(f"badge is back with release {now:04x}: the new firmware runs")
                return
            sys.exit(f"badge is back with release {now:04x}, expected {stamp:04x}: NOT the new firmware")
        time.sleep(0.2)
    now = badge_release()
    if now is None:
        sys.exit("the badge has not come back on USB within 40 s")
    if now == stamp and before == stamp:
        sys.exit("the badge never left USB and shows the same release as before: cannot tell whether it installed "
                 "(same build sent twice?)")
    sys.exit(f"the badge did not restart (release {now:04x}): the image was not installed")


if __name__ == "__main__":
    main()
