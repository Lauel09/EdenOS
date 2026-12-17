#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L1-smp4-gate.sh: Cold -smp 4 -m 4G ARM64 SMP stress gate.
# Compiles tools/tests/HB-L1-smp4-stress.c into ../build/sysroot-arm64 under
# ../coord/buildlock, builds an arm64 image, boots QEMU HVF with -smp 4 -m 4G,
# runs the 60s concurrent workload, and verifies 0 panics, 0 stuck U-state tasks,
# clean fsck_hfs -n, and R1-R9 boot markers.
set -u

export PATH="/opt/homebrew/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1

BUILD="$ROOT/../build"
COORD="$ROOT/../coord"
SYSROOT="${GATE_SYSROOT:-$BUILD/sysroot-arm64}"
TOOLS="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
OUT="${1:-$ROOT/out/hb-l1-smp4-gate}"
DURATION_S="${SMP4_DURATION_S:-60}"
TIMEOUT_S="${SMP4_TIMEOUT_S:-480}"
FW="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L1-SMP4 FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-L1-smp4 %s build\n' "$$" > "$COORD/buildlock/owner"
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L1-SMP4 FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L1-smp4 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-L1-smp4: took bootslot.$SLOT"
}

acquire_buildlock
mkdir -p "$SYSROOT/usr/local/bin"
"$TOOLS/clang" --target=aarch64-apple-darwin -O2 -Wall -Wextra -mmacos-version-min=10.15 \
    --sysroot="$SDK" -o "$SYSROOT/usr/local/bin/HB-L1-smp4-stress" \
    "$ROOT/tools/tests/HB-L1-smp4-stress.c" -lSystem > "$OUT/build.log" 2>&1 || {
    echo "HB-L1-SMP4 FAIL: guest probe compile failed (see $OUT/build.log)" >&2
    cat "$OUT/build.log" >&2
    exit 1
}

ESP_IMG="$OUT/smp4.esp.img"
HFS_IMG="$OUT/smp4.hfs.img"
RAW_IMG="$OUT/smp4.img"
sh "$ROOT/tools/mkimage.sh" \
    --arch arm64 --format real --root "$SYSROOT" \
    --boot-args "serial=3" -o "$RAW_IMG" --verify \
    > "$OUT/mkimage.log" 2>&1 || {
    echo "HB-L1-SMP4 FAIL: mkimage failed (see $OUT/mkimage.log)" >&2
    tail -n 30 "$OUT/mkimage.log" >&2
    exit 1
}
rm -rf "$COORD/buildlock"; BL=0

acquire_bootslot
SERIAL="$OUT/serial.log"
DONE="$OUT/driver.done"
rm -f "$DONE"
: > "$SERIAL"; : > "$OUT/qemu.log"

SCRATCH_IMG="$OUT/scratch.img"
dd if=/dev/zero of="$SCRATCH_IMG" bs=1m count=64 >/dev/null 2>&1

echo "HB-L1-smp4: booting qemu-system-aarch64 -smp 4 -m 4G (duration=${DURATION_S}s)"
python3 -u "$ROOT/tools/tests/HB-L1-smp4-driver.py" \
    "$SERIAL" "$OUT/qemu.log" "$DONE" "$DURATION_S" "$TIMEOUT_S" \
    qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
    -m 4G -smp 4 -bios "$FW" \
    -drive "if=none,id=esp,format=raw,file=$ESP_IMG" \
    -device virtio-blk-device,drive=esp \
    -device ahci,id=ahci0 \
    -drive "if=none,id=root,format=raw,file=$HFS_IMG" \
    -device ide-hd,drive=root,bus=ahci0.0 \
    -drive "if=none,id=scratch,format=raw,file=$SCRATCH_IMG" \
    -device ide-hd,drive=scratch,bus=ahci0.1 \
    -device virtio-rng-device -display none \
    -serial stdio -monitor none -no-reboot \
    > "$OUT/driver.log" 2>&1
RC=$?

echo "=== driver.log ==="
cat "$OUT/driver.log"

if [ "$RC" = 0 ] && [ -f "$DONE" ] && grep -q '^PASS$' "$DONE"; then
    echo "HB-L1-SMP4-GATE: PASS"
    exit 0
fi
echo "HB-L1-SMP4-GATE: FAIL ($(cat "$DONE" 2>/dev/null || echo no-done))"
exit 2
