#!/bin/sh
# Build the firmware images of a release into one directory.
#
#   PREFIX=<toolchain prefix> tools/release/build-release.sh [output-dir]
#
# Builds every hardware variant listed in the README in all three image
# layouts, names each file after the version, the variant and the layout, and
# writes SHA256SUMS next to them:
#
#   badgemagic-<version>-<variant>.bin        single image, flashed directly
#   badgemagic-<version>-<variant>-slotA.bin  dual boot, slot A
#   badgemagic-<version>-<variant>-slotB.bin  dual boot, slot B
set -eu

OUT=${1:-release}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"

: "${PREFIX:?set PREFIX to the toolchain prefix, see README.md}"

# The key2-top image is only correct if the Makefile knows its flags.
for flag in LED_T_PB6 KEY1_ACTIVE_LOW SWAP_KEYS; do
	grep -q "$flag" Makefile || {
		echo "error: Makefile has no $flag option" >&2
		exit 1
	}
done

# Same version the Makefile puts into the firmware, e.g. v0.2
VERSION=$(make -s print-version-abbr)

JOBS=$(nproc 2>/dev/null || echo 2)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

rm -rf "$OUT"
mkdir -p "$OUT"

# build_one <variant name> <slot: "", A or B> [make variables...]
build_one() {
	name=$1
	slot=$2
	shift 2
	if [ -n "$slot" ]; then
		dir=$WORK/$name-slot$slot
		built=badgemagic-ch582-slot$slot.bin
		file=badgemagic-$VERSION-$name-slot$slot.bin
	else
		dir=$WORK/$name
		built=badgemagic-ch582.bin
		file=badgemagic-$VERSION-$name.bin
	fi
	echo "== $file"
	env BUILD_DIR="$dir" SLOT="$slot" "$@" make -j"$JOBS" >"$dir.log" 2>&1 || {
		tail -n 30 "$dir.log" >&2
		echo "error: build of $file failed" >&2
		exit 1
	}
	cp "$dir/$built" "$OUT/$file"
}

# build <variant name> [make variables...]: all three layouts
build() {
	name=$1
	shift
	build_one "$name" "" "$@"
	build_one "$name" A "$@"
	build_one "$name" B "$@"
}

build micro-usb-gen1-4key          HARDWARE_REV1=1 KEY_COUNT=4
build micro-usb-gen1-2key          HARDWARE_REV1=1 KEY_COUNT=2
build usb-c-gen2-4key              KEY_COUNT=4
build usb-c-gen2-2key              KEY_COUNT=2
build usb-c-gen2-2key-key2-top     KEY_COUNT=2 LED_T_PB6=1 KEY1_ACTIVE_LOW=1 SWAP_KEYS=1
build usb-c-gen3-4key              HARDWARE_REV3=1 KEY_COUNT=4
build usb-c-gen3-2key              HARDWARE_REV3=1 KEY_COUNT=2

(cd "$OUT" && sha256sum badgemagic-*.bin >SHA256SUMS)

echo
echo "Version $VERSION, files in $OUT:"
ls -l "$OUT"
