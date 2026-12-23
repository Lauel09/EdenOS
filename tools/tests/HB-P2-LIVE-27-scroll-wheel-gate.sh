#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-27-scroll-wheel-gate.sh -- P2-LIVE-27 non-AppKit scroll-wheel
# pipeline gate (hidd + SkyLightServer + CoreGraphics CGEvent).
#
# Modes:
#   --host-only | --self-test: zero-VM host verification. Runs:
#     1. Host ASan/UBSan unit test on production CGEventScrollMath.h (p2_live27_scroll_wheel_test.c)
#     2. Static analysis (verify-code.sh) on CGEventScrollMath.h + CGEvent.m
#     3. Host macOS CoreGraphics oracle test (p2_live27_cgevent_scroll_test.m)
#     4. Dual-arch (arm64 + amd64) CoreGraphics.framework verify-bin.sh checks
#   --arch arm64: nightly arm64 HVF guest gate. Runs host checks, cross-compiles
#     p2_live27_cgevent_scroll_test.m for arm64, boots arm64 HVF guest, runs
#     the test in-guest, and compares every CHECK line 1:1 against host macOS.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

HOST_ONLY=0
ARCH_ARG="arm64"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --host-only|--self-test)
            HOST_ONLY=1
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64|amd64|both"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [--host-only|--self-test] [--arch arm64]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$HOST_ONLY" -eq 1 ]; then
    gate_init "P2-LIVE-27-scroll-wheel" --arch both --host-only
else
    gate_init "P2-LIVE-27-scroll-wheel" --arch "$ARCH_ARG"
fi

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/skylight/p2_live27_scroll_wheel_test.c"
API_SRC="$GATE_ROOT/tools/tests/apitests/coregraphics/p2_live27_cgevent_scroll_test.m"
SCROLL_MATH_HDR="$GATE_ROOT/Frameworks/CoreGraphics/CGEventScrollMath.h"
CGEVENT_SRC="$GATE_ROOT/Frameworks/CoreGraphics/CGEvent.m"
[ -f "$UNIT_SRC" ] || gate_die "missing unit test: $UNIT_SRC"
[ -f "$API_SRC" ] || gate_die "missing API test: $API_SRC"
[ -f "$SCROLL_MATH_HDR" ] || gate_die "missing CGEventScrollMath.h: $SCROLL_MATH_HDR"
[ -f "$CGEVENT_SRC" ] || gate_die "missing CGEvent.m: $CGEVENT_SRC"

HOST_OUT="$GATE_OUT/host"
mkdir -p "$HOST_OUT"

run_host_checks() {
    gate_info "[host] Running ASan/UBSan scroll-wheel unit test on production CGEventScrollMath.h"
    sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_SRC" \
        || gate_die "[host] ASan unit test failed"

    gate_info "[host] Running verify-code.sh on CGEventScrollMath.h + CGEvent.m"
    sh "$GATE_ROOT/tools/fleet/verify-code.sh" "$SCROLL_MATH_HDR" "$CGEVENT_SRC" \
        || gate_die "[host] verify-code.sh failed on CGEventScrollMath.h + CGEvent.m"

    gate_info "[host] Running macOS CoreGraphics scroll-wheel oracle test"
    clang -Wall -Wextra -fobjc-arc "$API_SRC" \
        -framework CoreGraphics -framework CoreFoundation \
        -o "$HOST_OUT/p2_live27_cgevent_scroll_host" \
        || gate_die "[host] failed to compile macOS oracle test"
    "$HOST_OUT/p2_live27_cgevent_scroll_host" > "$HOST_OUT/oracle.log" \
        || gate_die "[host] macOS oracle test failed"
    grep -q "PASS: p2_live27_cgevent_scroll_test (FAILS=0)" "$HOST_OUT/oracle.log" \
        || gate_die "[host] macOS oracle missing PASS marker"
    grep '^CHECK ' "$HOST_OUT/oracle.log" > "$HOST_OUT/oracle.checks"
    _nchecks=$(wc -l < "$HOST_OUT/oracle.checks" | tr -d ' ')
    [ "$_nchecks" -ge 35 ] || gate_die "[host] expected >= 35 oracle checks, got $_nchecks"
    gate_info "[host] macOS oracle PASS ($_nchecks CHECK lines)"

    gate_info "[host] Verifying dual-arch CoreGraphics.framework binaries"
    for _a in arm64 amd64; do
        gate_arch_vars "$_a"
        _cgbin="$EDEN_SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
        [ -f "$_cgbin" ] || gate_die "[$_a] missing staged CoreGraphics binary: $_cgbin"
        gate_verify_bin "$_a" "$_cgbin"
    done
    echo "CHECK p2-live-27-host-selftest: PASS"
}

run_host_checks

if [ "$HOST_ONLY" -eq 1 ]; then
    echo "PASS: HB-P2-LIVE-27-scroll-wheel-gate --host-only (FAILS=0)"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

_out="$GATE_OUT/arm64"
mkdir -p "$_out"
gate_arch_vars "arm64"
_sys="$EDEN_SYSROOT"
_host_sdk=$(xcrun --show-sdk-path)
_guest_bin="$_out/p2_live27_cgevent_scroll_arm64"

gate_info "[arm64] Cross-compiling p2_live27_cgevent_scroll_test.m for EdenOS arm64"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$_host_sdk" \
    -fobjc-arc -Wall -Wextra \
    "$API_SRC" \
    -framework CoreGraphics -framework CoreFoundation \
    -o "$_guest_bin" \
    || gate_die "[arm64] cross-compile failed"
codesign -f -s - "$_guest_bin" 2>/dev/null || true
gate_verify_bin "arm64" "$_guest_bin"

find_edk2() {
    _qbin="$1"
    _fname="$2"
    _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "$_qdir/../share/qemu/$_fname" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -r "$_cand" ]; then
            echo "$_cand"
            return 0
        fi
    done
    return 1
}

BOOTSLOT=""
acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}

release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

cleanup_gate() {
    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
    release_bootslot
}
trap cleanup_gate INT TERM EXIT
[ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
rm -f "$_out/qemu.pid" "$_out/serial.log" "$_out/qemu.log"

gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -cR "$_sys" "$_stage"
mkdir -p "$_stage/usr/local/bin"
cp "$_guest_bin" "$_stage/usr/local/bin/p2_live27_cgevent_scroll_arm64"
chmod 755 "$_stage/usr/local/bin/p2_live27_cgevent_scroll_arm64"
rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
       "$_stage/var/db/dyld/dyld_shared_cache_"*
sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
    --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 60 "$_out/mkimage.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock
trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Cold-booting QEMU HVF to run in-guest CGEvent scroll oracle (slot=$BOOTSLOT)"
python3 - "$_out" "$_qbin" "$_edk2" << 'PYEOF'
import os, select, subprocess, sys, time

out, qbin, edk2 = sys.argv[1], sys.argv[2], sys.argv[3]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

argv = [
    qbin, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", edk2,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
ran_test = False
t0 = time.time()

try:
    while time.time() - t0 < 240:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n")
                p.stdin.flush()
                sent_login = True
            if sent_login and not ran_test and ("#" in txt[-120:] or "$" in txt[-120:]):
                p.stdin.write(b'/usr/local/bin/p2_live27_cgevent_scroll_arm64; echo GUEST_RC=$?; echo "GATE""-OK"\n')
                p.stdin.flush()
                ran_test = True
            if "\nGATE-OK" in txt.replace("\r", "") or "panic(" in txt:
                break
finally:
    try:
        p.terminate()
        p.wait(timeout=5)
    except Exception:
        try:
            p.kill()
            p.wait(timeout=5)
        except Exception:
            pass
    ser.close()
PYEOF

cleanup_gate
trap - INT TERM EXIT

gate_assert_serial_clean "$_out/serial.log"
grep -q "GUEST_RC=0" "$_out/serial.log" || gate_die "[arm64] in-guest test returned non-zero"
grep -q "GATE-OK" "$_out/serial.log" || gate_die "[arm64] missing GATE-OK"

tr -d '\r' < "$_out/serial.log" | grep '^CHECK ' > "$_out/guest.checks"
diff -u "$HOST_OUT/oracle.checks" "$_out/guest.checks" \
    || gate_die "[arm64] host vs guest CGEvent scroll oracle mismatch"

_matched=$(wc -l < "$_out/guest.checks" | tr -d ' ')
echo "PASS: HB-P2-LIVE-27-scroll-wheel-gate (DIFF-ORACLE arm64 matched=$_matched/$_matched, FAILS=0)"
