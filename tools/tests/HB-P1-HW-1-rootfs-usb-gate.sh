#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-HW-1 rootfs USB gate: build the default partition-root laptop image
# and the --ramdisk image, then boot them in QEMU with a dummy NVMe disk.
# Checks: login, a file written on the USB root survives a clean restart,
# the dummy NVMe hash never changes, the --ramdisk image still mounts md0, and
# an image without RAVYNROOT refuses to fall back with a clear message.
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)"
OUT="${P1_HW_1_ROOTFS_OUT:-$ROOT/out/HB-P1-HW-1-rootfs-usb}"
WORK="/tmp/eden-rootfs-usb-$$"
trap 'rm -rf "$WORK"' EXIT INT TERM
mkdir -p "$OUT" "$OUT/evidence"

fail() {
    printf 'FAIL: %s\n' "$*" >&2
    exit 1
}

echo "=== [1/3] Build default partition-root usb.img (no QEMU) ==="
sh "$ROOT/tools/xnu-boot.sh" --arch x86_64 --laptop --build-only \
    --out "$OUT/partition" > "$OUT/partition-build.log" 2>&1 ||
    fail "partition-root image build failed (see $OUT/partition-build.log)"
python3 "$ROOT/tools/image/usbdisk.py" verify "$OUT/partition/usb.img" ||
    fail "partition-root usb.img verify failed"
grep -q 'Apple_HFS root partition' "$OUT/partition-build.log" ||
    fail "partition-root build did not report an Apple_HFS root partition"

echo "=== [2/3] Build --ramdisk usb.img (no QEMU) ==="
sh "$ROOT/tools/xnu-boot.sh" --arch x86_64 --laptop --ramdisk --build-only \
    --out "$OUT/ramdisk" > "$OUT/ramdisk-build.log" 2>&1 ||
    fail "ramdisk image build failed (see $OUT/ramdisk-build.log)"
python3 "$ROOT/tools/image/usbdisk.py" verify "$OUT/ramdisk/usb.img" ||
    fail "ramdisk usb.img verify failed"
grep -q 'boot-args rd=md0' "$OUT/ramdisk-build.log" ||
    fail "ramdisk build did not report boot-args rd=md0"

echo "=== [3/3] Boot both modes, persistence, dummy NVMe, missing root ==="
python3 "$ROOT/tools/tests/HB-P1-HW-1-rootfs-usb-proof.py" \
    --part-img "$OUT/partition/usb.img" \
    --ram-img "$OUT/ramdisk/usb.img" \
    --work "$WORK" \
    --evidence "$OUT/evidence" ||
    fail "rootfs USB proof failed (see $OUT/evidence/rootfs-usb-proof.json)"

echo "GATE-OK [HB-P1-HW-1-rootfs-usb]: partition-root persistence, ramdisk option, dummy NVMe unchanged, missing-root message"
