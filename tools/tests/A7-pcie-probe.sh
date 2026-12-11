#!/bin/sh
# A7 gate: PCIe ECAM enumeration probe stub under HVF (lane A7).
#
#   sh tools/tests/A7-pcie-probe.sh
#
# Builds BOOTAA64.EFI + the pci_ecam_probe_arm64 stub kernel, boots
# QEMU virt (GICv3, HVF) with an AHCI controller + ide-hd disk attached
# to PCIe, and checks PL011 serial for the probe markers
# (RAVYNOS-PCIE-PROBE-OK64 = ECAM bus0 dev0 host bridge responsive,
#  PCIPROBE AHCI-FOUND64 = an AHCI class 0x010601 function enumerated).
# A7b: also requires RAVYNOS-AHCI-IDENTIFY64 + RAVYNOS-AHCI-SECTOR064
# (stub-kernel AHCI DMA IDENTIFY + LBA0 read proofs under HVF).
# Prints PASS or a specific observed reason.
#
# Env: TIMEOUT_S (default 120).
set -u

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=/Users/solus/Documents/eden/coord
OUT="$ROOT/out/arm64-A7"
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
echo "A7-pcie-probe $$" > "$L/owner"
sh tools/bootloader/build-arm64.sh -o "$OUT/BOOTAA64.EFI" > "$OUT/build.log" 2>&1 \
    || { cat "$OUT/build.log"; rm -rf "$L"; fail "loader build failed (see $OUT/build.log)"; }
zig cc -target aarch64-macos -nostdlib -ffreestanding -fno-builtin -Wl,-e,_start -O1 \
    -o "$OUT/KERNEL" tools/bootloader/test/pci_ecam_probe_arm64.c \
    > "$OUT/probe-build.log" 2>&1 \
    || { cat "$OUT/probe-build.log"; rm -rf "$L"; fail "probe build failed (see $OUT/probe-build.log)"; }
rm -rf "$L"

# --- ESP image + dummy AHCI root disk ---
ESP="$OUT/esp.img"; rm -f "$ESP"
mformat -C -i "$ESP" -T 2048 -h 64 -s 32 :: >/dev/null 2>&1 || fail "mformat failed"
mmd -i "$ESP" ::/EFI ::/EFI/BOOT >/dev/null 2>&1 || fail "mmd EFI failed"
mcopy -i "$ESP" "$OUT/BOOTAA64.EFI" ::/EFI/BOOT/BOOTAA64.EFI || fail "mcopy loader failed"
mcopy -i "$ESP" "$OUT/KERNEL" ::/EFI/KERNEL || fail "mcopy kernel failed"
ROOTIMG="$OUT/root.img"
[ -s "$ROOTIMG" ] || dd if=/dev/zero of="$ROOTIMG" bs=1m count=16 2>/dev/null || fail "root image create failed"
# A7b: stamp an MBR signature so the probe's LBA0 DMA read has a known
# expected value (0xaa55) on an otherwise blank test disk.
printf '\125\252' | dd of="$ROOTIMG" bs=1 seek=510 conv=notrunc 2>/dev/null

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
echo "A7-pcie-probe $$" > "$COORD/bootslot.$slot/owner"
cleanup() {
    [ -n "${QPID:-}" ] && kill "$QPID" 2>/dev/null
    rm -rf "$COORD/bootslot.$slot"
}
trap cleanup EXIT INT TERM

# --- boot: ESP on virtio-blk (MMIO, firmware boots it), root on AHCI/PCIe ---
SERIAL="$OUT/serial.log"; : > "$SERIAL"
qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
    -m 2G -bios "$FW" \
    -drive if=none,id=esp,format=raw,file="$ESP" \
    -device virtio-blk-device,drive=esp \
    -device ahci,id=ahci0 \
    -drive if=none,id=root,format=raw,file="$ROOTIMG" \
    -device ide-hd,drive=root,bus=ahci0.0 \
    -display none -serial "file:$SERIAL" -monitor none \
    -d guest_errors,unimp -D "$OUT/qemu-guest.log" \
    > "$OUT/qemu.log" 2>&1 &
QPID=$!

deadline=$(( $(date +%s) + TIMEOUT_S ))
ok=1
while [ "$(date +%s)" -lt $deadline ]; do
    if ! kill -0 "$QPID" 2>/dev/null; then ok=0; break; fi
    grep -q "PCIPROBE-DONE64" "$SERIAL" 2>/dev/null && break
    grep -q "PCIPROBE FAIL" "$SERIAL" 2>/dev/null && { ok=0; break; }
    sleep 2
done
kill "$QPID" 2>/dev/null; wait "$QPID" 2>/dev/null; QPID=

all=1
grep -q "RAVYNOS-PCIE-PROBE-OK64" "$SERIAL" || { echo "missing marker: RAVYNOS-PCIE-PROBE-OK64"; all=0; }
grep -q "PCIPROBE AHCI-FOUND64" "$SERIAL" || { echo "missing marker: PCIPROBE AHCI-FOUND64"; all=0; }
grep -q "RAVYNOS-AHCI-IDENTIFY64" "$SERIAL" || { echo "missing marker: RAVYNOS-AHCI-IDENTIFY64 (AHCI DMA IDENTIFY failed)"; all=0; }
grep -q "RAVYNOS-AHCI-SECTOR064" "$SERIAL" || { echo "missing marker: RAVYNOS-AHCI-SECTOR064 (AHCI DMA LBA0 read failed)"; all=0; }
grep -q "RAVYNOS-AHCI-PROBE-OK64" "$SERIAL" || { echo "missing marker: RAVYNOS-AHCI-PROBE-OK64"; all=0; }

if [ $all -eq 1 ] && [ $ok -eq 1 ]; then
    echo "PASS: PCIe ECAM probe markers on PL011 serial (log: $SERIAL)"
    grep "PCIFUNC\|PCIBAR\|PCIPROBE\|AHCIPROBE\|RAVYNOS-PCIE\|RAVYNOS-AHCI" "$SERIAL" | head -40
    exit 0
fi
echo "FAIL: PCIe probe did not reach markers; serial:"
grep "PCIPROBE\|PCIFUNC\|RAVYNOS\|FAIL\|panic\|ERROR" "$SERIAL" | head -40
exit 1
