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
mkdir -p "$OUT" "$OUT/evidence" "$WORK"

fail() {
    printf 'FAIL: %s\n' "$*" >&2
    exit 1
}

echo "=== [1/4] Host unit tests: loader GPT/MBR root probe ==="
ROOTPROBE_CC="${CC:-clang}"
ROOTPROBE_ARGS=""
ROOTPROBE_RUN=""
if [ "$(uname -s)" = Darwin ] && [ "$(uname -m)" != x86_64 ]; then
    command -v arch >/dev/null 2>&1 && arch -x86_64 /usr/bin/true >/dev/null 2>&1 ||
        fail "arm64 macOS host needs Rosetta to run the x86_64 loader probe test"
    ROOTPROBE_ARGS="-target x86_64-apple-darwin -arch x86_64"
    ROOTPROBE_RUN="arch -x86_64"
fi
# shellcheck disable=SC2086
"$ROOTPROBE_CC" $ROOTPROBE_ARGS -std=gnu11 -ffreestanding -fno-builtin \
    -fno-stack-protector -mno-red-zone -mno-avx -mno-avx2 -mno-fma \
    -fshort-wchar -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function \
    -I "$ROOT/tools/bootloader" \
    "$ROOT/tools/tests/HB-P1-HW-1-loader-root-probe-test.c" \
    "$ROOT/tools/bootloader/edenboot_common.c" \
    -o "$WORK/loader-root-probe-test" > "$OUT/loader-root-probe-build.log" 2>&1 ||
    fail "loader root-probe test build failed (see $OUT/loader-root-probe-build.log)"
if [ -n "$ROOTPROBE_RUN" ]; then
    # shellcheck disable=SC2086
    $ROOTPROBE_RUN "$WORK/loader-root-probe-test" > "$OUT/loader-root-probe.log" 2>&1 ||
        fail "loader root-probe tests failed (see $OUT/loader-root-probe.log)"
else
    "$WORK/loader-root-probe-test" > "$OUT/loader-root-probe.log" 2>&1 ||
        fail "loader root-probe tests failed (see $OUT/loader-root-probe.log)"
fi
cat "$OUT/loader-root-probe.log"

echo "=== [2/4] Build default partition-root usb.img (no QEMU) ==="
sh "$ROOT/tools/xnu-boot.sh" --arch x86_64 --laptop --build-only \
    --out "$OUT/partition" > "$OUT/partition-build.log" 2>&1 ||
    fail "partition-root image build failed (see $OUT/partition-build.log)"
python3 "$ROOT/tools/image/usbdisk.py" verify "$OUT/partition/usb.img" ||
    fail "partition-root usb.img verify failed"
grep -q 'Apple_HFS root partition' "$OUT/partition-build.log" ||
    fail "partition-root build did not report an Apple_HFS root partition"

echo "=== [3/4] Build --ramdisk usb.img (no QEMU) ==="
sh "$ROOT/tools/xnu-boot.sh" --arch x86_64 --laptop --ramdisk --build-only \
    --out "$OUT/ramdisk" > "$OUT/ramdisk-build.log" 2>&1 ||
    fail "ramdisk image build failed (see $OUT/ramdisk-build.log)"
python3 "$ROOT/tools/image/usbdisk.py" verify "$OUT/ramdisk/usb.img" ||
    fail "ramdisk usb.img verify failed"
grep -q 'boot-args rd=md0' "$OUT/ramdisk-build.log" ||
    fail "ramdisk build did not report boot-args rd=md0"

echo "=== [4/4] Boot both modes, persistence, dummy NVMe, missing root ==="
python3 "$ROOT/tools/tests/HB-P1-HW-1-rootfs-usb-proof.py" \
    --part-img "$OUT/partition/usb.img" \
    --ram-img "$OUT/ramdisk/usb.img" \
    --work "$WORK" \
    --evidence "$OUT/evidence" ||
    fail "rootfs USB proof failed (see $OUT/evidence/rootfs-usb-proof.json)"

echo "GATE-OK [HB-P1-HW-1-rootfs-usb]: partition-root persistence, ramdisk option, dummy NVMe unchanged, missing-root message"
