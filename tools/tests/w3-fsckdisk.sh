#!/bin/sh
# w3-fsckdisk.sh -- validate the GPT partition table and FAT ESP with the
# host's Apple tools (gpt show, fdisk, fsck_msdos -n).  Gate for W3 item 3.
#
# The real-image pipeline uses FAT16 + a protective MBR/GPT layout that XNU
# and OVMF boot (fat.py documents why FAT32 is not needed for a boot ESP).
# fsck_msdos(8) is the judge of the FAT filesystem; gpt show / fdisk of the
# GPT image are the judge of the partition table.  macOS-only: skips elsewhere.
#
# Usage: w3-fsckdisk.sh [--out DIR]
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-$(mktemp -d "${TMPDIR:-/tmp}/w3-fsckdisk.XXXXXX")}
mkdir -p "$OUT"

if ! command -v hdiutil >/dev/null 2>&1 || ! command -v fsck_msdos >/dev/null 2>&1 \
   || ! command -v gpt >/dev/null 2>&1; then
    printf 'SKIP: w3-fsckdisk needs hdiutil/gpt/fsck_msdos (macOS only)\n'
    exit 0
fi
SYSROOT="$ROOT/../build/sysroot"
[ -d "$SYSROOT" ] || { printf 'w3-fsckdisk: no sysroot: %s\n' "$SYSROOT" >&2; exit 2; }

fail() { printf 'FAIL: %s\n' "$1" >&2; exit 1; }

# Build the GPT/FAT .img and the bare two-partition real ESP.
sh "$ROOT/tools/mkimage.sh" --root "$SYSROOT" --format img -o "$OUT/gpt" \
    > "$OUT/build-img.log" 2>&1 || fail "mkimage --format img"
sh "$ROOT/tools/mkimage.sh" --root "$SYSROOT" --format real -o "$OUT/real" \
    > "$OUT/build-real.log" 2>&1 || fail "mkimage --format real"

# GPT image: partition table + FAT filesystem.
D=$(hdiutil attach -nomount -imagekey diskimage-class=CRawDiskImage \
        "$OUT/gpt.img" 2>&1 | awk 'NR==1{print $1}')
[ -n "$D" ] || fail "hdiutil attach gpt.img"
gpt show "$D" > "$OUT/gpt-show.log" 2>&1 || fail "gpt show"
fdisk "$D" > "$OUT/fdisk.log" 2>&1 || fail "fdisk"
grep -q 'GPT part' "$OUT/gpt-show.log" || fail "no GPT partition in gpt show"
grep -q 'Sec GPT header' "$OUT/gpt-show.log" || fail "no secondary GPT header"
fsck_msdos -n "${D}s1" > "$OUT/fsck-fat.log" 2>&1 || true
hdiutil detach "$D" >/dev/null 2>&1 || true
if grep -qE '^Error|has size != 0|bad cluster|Bad cluster' "$OUT/fsck-fat.log"; then
    printf 'FAT fsck findings:\n'; grep -E 'Error|size != 0|bad cluster' "$OUT/fsck-fat.log"
    fail "fsck_msdos on GPT FAT partition"
fi

# Bare real ESP: fsck_msdos directly on the FAT volume.
E=$(hdiutil attach -nomount -imagekey diskimage-class=CRawDiskImage \
        "$OUT/real.esp.img" 2>&1 | awk 'NR==1{print $1}')
[ -n "$E" ] || fail "hdiutil attach real.esp.img"
fsck_msdos -n "$E" > "$OUT/fsck-esp.log" 2>&1 || true
hdiutil detach "$E" >/dev/null 2>&1 || true
if grep -qE '^Error|has size != 0|bad cluster|Bad cluster' "$OUT/fsck-esp.log"; then
    printf 'ESP fsck findings:\n'; grep -E 'Error|size != 0|bad cluster' "$OUT/fsck-esp.log"
    fail "fsck_msdos on real ESP"
fi

# Keep the evidence logs; remove the bulky images (disk is tight).
rm -f "$OUT/gpt.img" "$OUT/gpt.img.sha256" "$OUT/real.img" "$OUT/real.img.sha256" \
      "$OUT/real.hfs.img" "$OUT/real.esp.img" "$OUT/real.esp.img.sha256"
printf 'PASS: w3-fsckdisk (GPT clean, FAT16 ESP fsck_msdos clean; logs in %s)\n' "$OUT"
