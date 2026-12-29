#!/bin/sh
# A2b gate: GICv3 + ARM generic timer probe stub under HVF.
#
#   sh tools/tests/A2b-gic-probe.sh
#
# Builds BOOTAA64.EFI + the gic_timer_probe_arm64 stub kernel, boots
# QEMU virt (GICv3, HVF) and checks PL011 serial for the probe markers
# (RAVYNOS-GIC-TIMER-OK64 = CNTP PPI acked via ICC_IAR1/EOIR1/DIR,
#  RAVYNOS-GIC-SGI-OK64 = self-SGI via ICC_SGI1R_EL1,
#  RAVYNOS-GIC-TVAL-OK64 = deadline via CNTP_TVAL_EL0, kernel shape).
# Prints PASS or a specific observed reason.
#
# Env: TIMEOUT_S (default 120), KEEP=1 (keep ESP/serial artifacts),
# SMP (default 1; lane A2d: >1 also requires RAVYNOS-SMP-OK64).
set -u

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
. "$ROOT/tools/lib/qemu.sh"
COORD=/Users/solus/Documents/eden/coord
OUT="$ROOT/out/arm64-A2b"
TIMEOUT_S=${TIMEOUT_S:-120}

mkdir -p "$OUT"
cd "$ROOT"

fail() { echo "FAIL: $*"; exit 1; }

# --- build lock (bounded) ---
L="$COORD/buildlock"; n=0
while ! mkdir "$L" 2>/dev/null; do
    n=$((n+1)); [ $n -gt 300 ] && fail "buildlock wait exceeded"
    sleep 2
done
echo "A2b-gic-probe $$" > "$L/owner"
sh tools/bootloader/build-arm64.sh -o "$OUT/BOOTAA64.EFI" > "$OUT/build.log" 2>&1 \
    || { cat "$OUT/build.log"; rm -rf "$L"; fail "loader build failed (see $OUT/build.log)"; }
zig cc -target aarch64-macos -nostdlib -Wl,-e,_start -O1 \
    -o "$OUT/KERNEL" tools/bootloader/test/gic_timer_probe_arm64.c \
    > "$OUT/probe-build.log" 2>&1 \
    || { cat "$OUT/probe-build.log"; rm -rf "$L"; fail "probe build failed (see $OUT/probe-build.log)"; }
rm -rf "$L"

# --- ESP image ---
ESP="$OUT/esp.img"; rm -f "$ESP"
mformat -C -i "$ESP" -T 2048 -h 64 -s 32 :: >/dev/null 2>&1 || fail "mformat failed"
mmd -i "$ESP" ::/EFI ::/EFI/BOOT >/dev/null 2>&1 || fail "mmd EFI failed"
mcopy -i "$ESP" "$OUT/BOOTAA64.EFI" ::/EFI/BOOT/BOOTAA64.EFI || fail "mcopy loader failed"
mcopy -i "$ESP" "$OUT/KERNEL" ::/EFI/KERNEL || fail "mcopy kernel failed"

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
echo "A2b-gic-probe $$" > "$COORD/bootslot.$slot/owner"
cleanup() {
    [ -n "${QPID:-}" ] && kill "$QPID" 2>/dev/null
    rm -rf "$COORD/bootslot.$slot"
}
trap cleanup EXIT INT TERM

# --- boot ---
SERIAL="$OUT/serial.log"; : > "$SERIAL"
SMP=${SMP:-1}
# Lane A2e: trace HVF exception/GIC delivery so qemu.log shows whether an
# IRQ is ever injected and which sysregs/MMIO are unhandled when the probe
# freezes right after the timer expires.
TRACE_EVENTS="hvf_exit hvf_inject_irq hvf_inject_fiq hvf_unhandled_sysreg_read hvf_unhandled_sysreg_write hvf_data_abort hvf_illegal_guest_state hvf_psci_call"
TRACE_ARGS=""
for t in $TRACE_EVENTS; do TRACE_ARGS="$TRACE_ARGS -trace $t"; done
eden_qemu_select arm64 --firmware
"$EDEN_QEMU_BIN" -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
    -m 2G -smp "$SMP" -bios "$EDEN_QEMU_FW" \
    -drive if=none,id=esp,format=raw,file="$ESP" \
    -device virtio-blk-device,drive=esp \
    -display none -serial "file:$SERIAL" -monitor none \
    $TRACE_ARGS \
    -d guest_errors,unimp -D "$OUT/qemu-guest.log" \
    > "$OUT/qemu.log" 2>&1 &
QPID=$!

MARKERS="RAVYNOS-GIC-TIMER-OK64 RAVYNOS-GIC-SGI-OK64 RAVYNOS-GIC-TVAL-OK64"
[ "${SMP:-1}" != "1" ] && MARKERS="$MARKERS RAVYNOS-SMP-OK64"
deadline=$(( $(date +%s) + TIMEOUT_S ))
ok=1
while [ "$(date +%s)" -lt $deadline ]; do
    if ! kill -0 "$QPID" 2>/dev/null; then ok=0; break; fi
    grep -q "GICPROBE-DONE64" "$SERIAL" 2>/dev/null && break
    grep -q "GICPROBE FAIL" "$SERIAL" 2>/dev/null && { ok=0; break; }
    sleep 2
done
kill "$QPID" 2>/dev/null; wait "$QPID" 2>/dev/null; QPID=

all=1
for m in $MARKERS; do
    grep -q "$m" "$SERIAL" || { echo "missing marker: $m"; all=0; }
done

if [ $all -eq 1 ] && [ $ok -eq 1 ]; then
    echo "PASS: GICv3+CNTP probe markers on PL011 serial (log: $SERIAL)"
    grep "GICPROBE" "$SERIAL" | head -20
    exit 0
fi
echo "FAIL: GIC probe did not reach markers; serial:"
grep "GICPROBE\|RAVYNOS\|FAIL\|panic\|ERROR" "$SERIAL" | head -30
exit 1
