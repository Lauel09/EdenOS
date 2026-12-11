#!/bin/sh
# A2 gate: BOOTAA64.EFI under qemu-system-aarch64 -accel hvf.
#
#   sh tools/tests/A2-loader64-boot.sh [--loader-only|--with-stub-kernel]
#
# Builds the loader (and optionally the stub Mach-O kernel), makes a FAT
# ESP image, boots QEMU virt (GICv3, PL011) and checks the serial log for
# the expected marker. Loader-only expects RAVYNOS-LOADER-OK64; the stub
# kernel run additionally expects RAVYNOS-MACHO-OK64 + BAOK64 (proves the
# Mach-O/DT/boot_args handoff). Prints PASS or a specific observed reason.
#
# Env: TIMEOUT_S (default 120), KEEP=1 (keep ESP/serial artifacts).
set -u

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=/Users/solus/Documents/eden/coord
OUT="$ROOT/out/arm64-A2"
MODE=${1:---loader-only}
TIMEOUT_S=${TIMEOUT_S:-120}
FW=/opt/homebrew/share/qemu/edk2-aarch64-code.fd

mkdir -p "$OUT"
cd "$ROOT"

fail() { echo "FAIL: $*"; exit 1; }

# --- build lock (bounded) ---
L="$COORD/buildlock"; n=0
while ! mkdir "$L" 2>/dev/null; do
    n=$((n+1)); [ $n -gt 300 ] && fail "buildlock wait exceeded"
    sleep 2
done
echo "A2-loader64 $$" > "$L/owner"
sh tools/bootloader/build-arm64.sh -o "$OUT/BOOTAA64.EFI" > "$OUT/build.log" 2>&1 \
    || { cat "$OUT/build.log"; rm -rf "$L"; fail "loader build failed (see $OUT/build.log)"; }
if [ "$MODE" = "--with-stub-kernel" ]; then
    zig cc -target aarch64-macos -nostdlib -Wl,-e,_start \
        -o "$OUT/KERNEL" tools/bootloader/test/stub_kernel_arm64.S \
        > "$OUT/stub-build.log" 2>&1 \
        || { cat "$OUT/stub-build.log"; rm -rf "$L"; fail "stub kernel build failed"; }
fi
rm -rf "$L"

# --- ESP image ---
ESP="$OUT/esp.img"; rm -f "$ESP"
mformat -C -i "$ESP" -T 2048 -h 64 -s 32 :: >/dev/null 2>&1 || fail "mformat failed"
mmd -i "$ESP" ::/EFI ::/EFI/BOOT >/dev/null 2>&1 || fail "mmd EFI failed"
mcopy -i "$ESP" "$OUT/BOOTAA64.EFI" ::/EFI/BOOT/BOOTAA64.EFI || fail "mcopy loader failed"
if [ "$MODE" = "--with-stub-kernel" ]; then
    mcopy -i "$ESP" "$OUT/KERNEL" ::/EFI/KERNEL || fail "mcopy kernel failed"
fi

# --- boot slot (bounded) ---
slot=0; n=0
while [ $n -lt 60 ]; do
    for s in 1; do  # BULKTEST: bootslot.1 only
        if mkdir "$COORD/bootslot.$s" 2>/dev/null; then slot=$s; break; fi
    done
    [ $slot -ne 0 ] && break
    n=$((n+1)); sleep 2
done
[ $slot -ne 0 ] || fail "no boot slot available"
echo "A2-loader64 $$" > "$COORD/bootslot.$slot/owner"
cleanup() {
    [ -n "${QPID:-}" ] && kill "$QPID" 2>/dev/null
    rm -rf "$COORD/bootslot.$slot"
}
trap cleanup EXIT INT TERM

# --- boot ---
SERIAL="$OUT/serial.log"; : > "$SERIAL"
qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
    -m 2G -bios "$FW" \
    -drive if=none,id=esp,format=raw,file="$ESP" \
    -device virtio-blk-device,drive=esp \
    -display none -serial "file:$SERIAL" -monitor none \
    > "$OUT/qemu.log" 2>&1 &
QPID=$!

case "$MODE" in
    --with-stub-kernel) MARKERS="RAVYNOS-LOADER-OK64 RAVYNOS-MACHO-OK64 BAOK64" ;;
    *)                  MARKERS="RAVYNOS-LOADER-OK64" ;;
esac

deadline=$(( $(date +%s) + TIMEOUT_S ))
ok=1
while [ "$(date +%s)" -lt $deadline ]; do
    if ! kill -0 "$QPID" 2>/dev/null; then ok=0; break; fi
    all=1
    for m in $MARKERS; do grep -q "$m" "$SERIAL" 2>/dev/null || all=0; done
    [ $all -eq 1 ] && { ok=1; break; }
    [ "$MODE" = "--with-stub-kernel" ] && grep -q "RAVYNOS-MACHO-OK64" "$SERIAL" && { ok=1; break; }
    sleep 2
done
kill "$QPID" 2>/dev/null; wait "$QPID" 2>/dev/null; QPID=

all=1
for m in $MARKERS; do
    grep -q "$m" "$SERIAL" || { echo "missing marker: $m"; all=0; }
done

# loader.log black box should be on the ESP in both modes (flushed pre-return/EBS)
mcopy -i "$ESP" ::/ravyn/loader.log "$OUT/loader.log" >/dev/null 2>&1 \
    && echo "loader.log: present ($(wc -c < "$OUT/loader.log" | tr -d ' ') bytes)" \
    || echo "loader.log: MISSING on ESP"

if [ $all -eq 1 ] && [ $ok -eq 1 ]; then
    echo "PASS: $MODE markers seen on PL011 serial (log: $SERIAL)"
    exit 0
fi
echo "FAIL: $MODE did not reach markers within ${TIMEOUT_S}s; serial tail:"
tail -n 20 "$SERIAL"
exit 1
