#!/bin/sh
# Build the firmware images of a release into one directory.
#
#   PREFIX=<toolchain prefix> tools/release/build-release.sh [output-dir]
#
# With RELEASE_VERSION=vX.Y in the environment, that version goes into the
# file names and into the firmware. Without it, the version comes from the
# nearest git tag, as in a normal build, and the file names say so when the
# checkout is not exactly that tag: badgemagic-v0.2-3-g1a2b3c4-dirty-....
#
# Builds every hardware variant listed in the README in all three image
# layouts, names each file after the version, the variant and the layout, and
# writes SHA256SUMS next to them:
#
#   badgemagic-<version>-<variant>.bin        single image, flashed directly
#   badgemagic-<version>-<variant>-slotA.bin  dual boot, slot A
#   badgemagic-<version>-<variant>-slotB.bin  dual boot, slot B
#
# The files are built in a temporary directory and only moved to the output
# directory once all of them are there. In the output directory only files
# named badgemagic-*.bin and SHA256SUMS are replaced.
set -eu

: "${PREFIX:?set PREFIX to the toolchain prefix, see README.md}"

# The output directory is relative to where the script was called from
OUT=${1:-release}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"

# Each build gets exactly the flags of its variant, not what the caller exported
unset HARDWARE_REV1 HARDWARE_REV3 KEY_COUNT LED_T_PB6 KEY1_ACTIVE_LOW \
	SWAP_KEYS SLOT DEBUG BUILD_DIR TARGET

# The key2-top image is only correct if the Makefile knows its flags.
for flag in LED_T_PB6 KEY1_ACTIVE_LOW SWAP_KEYS; do
	grep -q "$flag" Makefile || {
		echo "error: Makefile has no $flag option" >&2
		exit 1
	}
done

if [ -n "${RELEASE_VERSION:-}" ]; then
	# Given by the caller: build exactly this version, whatever other tags
	# the commit has. Same form as "git describe --long" gives on the tag.
	VERSION=$RELEASE_VERSION
	set -- "VERSION=$VERSION-0-g$(git rev-parse --short=7 HEAD)" "VERSION_ABBR=$VERSION"
else
	# Same version the Makefile puts into the firmware. Exactly on a tag
	# and without local changes that is v0.2-0-g<sha>, named v0.2 here.
	# Anything else keeps its full name, e.g. v0.2-3-g<sha>-dirty, so
	# that it is not taken for the release.
	VERSION=$(make -s print-version | sed 's/-0-g[0-9a-f]*$//')
	set --
fi
case $VERSION in
v[0-9]*) ;;
*)
	echo "error: unexpected version '$VERSION'" >&2
	exit 1
	;;
esac
case $VERSION in
*[!A-Za-z0-9._-]*)
	echo "error: unexpected version '$VERSION'" >&2
	exit 1
	;;
esac
# Passed to every make call; empty unless RELEASE_VERSION is set
VERSION_ARGS=$*

JOBS=$(nproc 2>/dev/null || echo 2)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
STAGE=$WORK/stage
mkdir "$STAGE"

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
	# shellcheck disable=SC2086 # VERSION_ARGS is two words without spaces, or empty
	env BUILD_DIR="$dir" SLOT="$slot" "$@" make -j"$JOBS" $VERSION_ARGS >"$dir.log" 2>&1 || {
		tail -n 30 "$dir.log" >&2
		echo "error: build of $file failed" >&2
		exit 1
	}
	cp "$dir/$built" "$STAGE/$file"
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

(cd "$STAGE" && sha256sum badgemagic-*.bin >SHA256SUMS)

# Everything was built: replace what an earlier run left in the output directory
rm -f "$OUT"/badgemagic-*.bin "$OUT"/SHA256SUMS
mv "$STAGE"/* "$OUT"/

echo
echo "Version $VERSION, files in $OUT:"
ls -l "$OUT"
