#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-FSEVENTS-flush-gate.sh -- macOS and arm64 VM parity for synchronous
# FSEventStreamFlushSync callback placement, reentrancy, waiting and order.
#
# Usage: sh tools/tests/HB-FSEVENTS-flush-gate.sh [--arch arm64]
set -eu

. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/gate-common.sh"
if [ "$#" -eq 0 ]; then
    set -- --arch arm64
fi
gate_init "FSEVENTS-FLUSH" "$@"
[ "$GATE_ARCH_MODE" = "arm64" ] || [ "$GATE_ARCH_MODE" = "both" ] || \
    gate_die "runtime parity runs on arm64; use --arch arm64"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/coreservices/fsevents_flush_test.c"
FW_SRC="$GATE_ROOT/Frameworks/FSEvents/FSEvents.c"
FAILS=0
check() {
    if [ "$2" = 0 ]; then
        echo "CHECK $1: PASS"
    else
        echo "CHECK $1: FAIL"
        FAILS=$((FAILS + 1))
    fi
}

mkdir -p "$GATE_OUT/arm64"
HOST_BIN="$GATE_OUT/fsevents-flush-host"
HOST_OUT="$GATE_OUT/macos.txt"
if /usr/bin/clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fblocks \
    -framework CoreFoundation -framework CoreServices \
    "$PROBE_SRC" -o "$HOST_BIN" >"$GATE_OUT/build-host.log" 2>&1 &&
   "$HOST_BIN" run-all >"$HOST_OUT" 2>"$GATE_OUT/run-host.err"; then
    HOST_RC=0
else
    HOST_RC=$?
fi
check "host-macos-run-all" "$HOST_RC"

BUILD_ARM="$GATE_BUILD/sysroot-arm64"
SDK_ARM="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
BUILD_X86="$GATE_BUILD/sysroot-amd64"
SDK_X86="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
TC="$GATE_TC/usr/bin"
[ -x "$TC/clang" ] || gate_die "missing toolchain clang"

build_framework() {
    _arch="$1" _out="$2"
    _sdk="$SDK_ARM" _sysroot="$BUILD_ARM"
    if [ "$_arch" = amd64 ]; then
        _sdk="$SDK_X86"
        _sysroot="$BUILD_X86"
    fi
    _obj="$GATE_OUT/FSEvents.$_arch.o"
    if [ "$_arch" = arm64 ]; then
        _flags="-target arm64-apple-darwin19 -arch arm64"
    else
        _flags="-target x86_64-apple-darwin19 -arch x86_64 -march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    "$TC/clang" $_flags -mmacosx-version-min=10.15 \
        -isysroot "$_sdk" --sysroot="$_sdk" -fblocks \
        -I"$GATE_ROOT/Frameworks/FSEvents" -I"$GATE_ROOT/CoreServices/fseventsd" \
        -O2 -Wall -Wextra -Wno-unused-parameter -Wno-nullability-completeness \
        -c "$FW_SRC" -o "$_obj" >>"$GATE_OUT/build-$_arch.log" 2>&1 || return 1
    "$TC/clang" $_flags -mmacosx-version-min=10.15 \
        -isysroot "$_sdk" --sysroot="$_sdk" -shared -dylib \
        -o "$_out" "$_obj" \
        -F"$_sysroot/System/Library/Frameworks" \
        -L"$_sysroot/usr/lib" -L"$_sysroot/usr/lib/system" \
        -Wl,-current_version,1407.0.0 -Wl,-compatibility_version,1.0.0 \
        -framework CoreFoundation -lSystem \
        -Wl,-install_name,/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Versions/A/FSEvents \
        >>"$GATE_OUT/build-$_arch.log" 2>&1
}

compiled=0
if build_framework arm64 "$GATE_OUT/FSEvents.arm64.dylib" &&
   build_framework amd64 "$GATE_OUT/FSEvents.amd64.dylib"; then
    compiled=1
fi
check "build-frameworks-arm64-amd64" "$((1 - compiled))"

if [ "$compiled" = 1 ]; then
    gate_acquire_lock
    FW_PATH="$BUILD_ARM/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Versions/A/FSEvents"
    cp "$GATE_OUT/FSEvents.arm64.dylib" "$FW_PATH"
    mkdir -p "$BUILD_ARM/usr/local/bin"
    if "$TC/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
        --sysroot="$SDK_ARM" -isysroot "$SDK_ARM" \
        -F"$BUILD_ARM/System/Library/Frameworks" \
        -F"$BUILD_ARM/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
        -I"$GATE_ROOT/Frameworks/FSEvents" -L"$BUILD_ARM/usr/lib" \
        -O2 -Wall -Wextra -Wno-deprecated-declarations -fblocks \
        -o "$BUILD_ARM/usr/local/bin/fsevents-flush-test" "$PROBE_SRC" \
        -framework CoreFoundation -framework FSEvents \
        >"$GATE_OUT/build-probe-arm64.log" 2>&1 &&
       "$TC/clang" --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
        -march=penryn -mno-avx -mno-avx2 -mno-fma \
        --sysroot="$SDK_X86" -isysroot "$SDK_X86" \
        -isystem "$SDK_ARM/usr/include" \
        -F"$BUILD_X86/System/Library/Frameworks" \
        -F"$BUILD_X86/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
        -I"$GATE_ROOT/Frameworks/FSEvents" \
        -L"$BUILD_X86/usr/lib" -L"$BUILD_X86/usr/lib/system" \
        -O2 -Wall -Wextra -Wno-deprecated-declarations -fblocks \
        -o "$GATE_OUT/fsevents-flush-test-amd64" "$PROBE_SRC" \
        -framework CoreFoundation -framework FSEvents \
        >"$GATE_OUT/build-probe-amd64.log" 2>&1; then
        PROBES_BUILT=1
    else
        PROBES_BUILT=0
    fi
    check "build-probes-arm64-amd64" "$((1 - PROBES_BUILT))"

    BIN_OK=0
    if [ "$PROBES_BUILT" = 1 ] &&
       sh "$GATE_ROOT/tools/fleet/verify-bin.sh" arm64 "$BUILD_ARM/usr/local/bin/fsevents-flush-test" >"$GATE_OUT/verify-arm64.log" 2>&1 &&
       sh "$GATE_ROOT/tools/fleet/verify-bin.sh" arm64 "$FW_PATH" >>"$GATE_OUT/verify-arm64.log" 2>&1 &&
       sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$GATE_OUT/fsevents-flush-test-amd64" >"$GATE_OUT/verify-amd64.log" 2>&1 &&
       sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$GATE_OUT/FSEvents.amd64.dylib" >>"$GATE_OUT/verify-amd64.log" 2>&1; then
        BIN_OK=1
    fi
    check "verify-bin-arm64-amd64" "$((1 - BIN_OK))"

    IMG="$GATE_OUT/arm64/fsevents-flush.img"
    if [ "$PROBES_BUILT" = 1 ] && sh "$GATE_ROOT/tools/mkimage.sh" \
        --arch arm64 --format real --hfs-free-mb 256 \
        --root "$BUILD_ARM" -o "$IMG" >"$GATE_OUT/arm64/mkimage.log" 2>&1; then
        /usr/bin/python3 - "$IMG" <<'PY'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PY
        IMAGE_OK=1
    else
        IMAGE_OK=0
    fi
    gate_release_lock
    check "image-arm64" "$((1 - IMAGE_OK))"
else
    IMAGE_OK=0
fi

SER="$GATE_OUT/arm64/serial.log"
QLOG="$GATE_OUT/arm64/qemu.log"
GUEST_OUT="$GATE_OUT/arm64.txt"
BOOT_OK=0
if [ "$IMAGE_OK" = 1 ]; then
    QEMU_ARM64="${EDEN_QEMU_ARM64:-}"
    if [ -z "$QEMU_ARM64" ]; then
        for p in "${HOMEBREW_PREFIX:-/opt/homebrew}/bin/qemu-system-aarch64" \
                 /opt/homebrew/bin/qemu-system-aarch64 \
                 /usr/local/bin/qemu-system-aarch64; do
            [ -x "$p" ] && { QEMU_ARM64="$p"; break; }
        done
    fi
    FW_ARM64="${LADDER_FW:-${HOMEBREW_PREFIX:-/opt/homebrew}/share/qemu/edk2-aarch64-code.fd}"
    [ -x "$QEMU_ARM64" ] || gate_die "qemu-system-aarch64 not found (set EDEN_QEMU_ARM64)"
    [ -f "$FW_ARM64" ] || gate_die "arm64 firmware not found (set LADDER_FW)"
    CMD="/usr/local/bin/fsevents-flush-test run-all; sync; echo FSEVENTS-FLUSH-GATE-DONE"
    if lockf -k /tmp/eden-vm.lock /usr/bin/python3 -u - \
        "$SER" "$QLOG" "$CMD" "FSEVENTS-FLUSH-GATE-DONE" "240" \
        "$QEMU_ARM64" "$FW_ARM64" "$IMG" <<'PY'
import os, re, select, subprocess, sys, time

ser_p, qlog_p, cmd, marker, timeout_s, qbin, fw, img = sys.argv[1:9]
argv = [
    qbin, "-M", "virt,gic-version=3,highmem=on", "-accel", "hvf", "-cpu", "host",
    "-m", "2G", "-smp", "4", "-bios", fw,
    "-drive", f"if=none,id=root,format=raw,cache=writeback,file={img}",
    "-device", "virtio-blk-pci,drive=root,disable-legacy=on",
    "-device", "virtio-rng-device", "-display", "none", "-serial", "stdio",
    "-monitor", "none", "-no-reboot",
]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode()
ser_f = open(ser_p, "wb")
err_f = open(qlog_p, "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                        stderr=err_f, start_new_session=True)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            c = os.read(proc.stdout.fileno(), 65536)
            if c:
                ser_f.write(c)
                ser_f.flush()
                buf.extend(c)
                return len(c)
        except BlockingIOError:
            pass
    return 0

def send(s):
    for ch in s:
        proc.stdin.write(ch.encode())
        proc.stdin.flush()
        pump(0.0)
        time.sleep(0.02)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        if re.search(pat, bytes(buf[start:])):
            return len(buf)
        if proc.poll() is not None:
            return -3
    return -1

rc = 1
try:
    pos = wait_for(rb"login:")
    if pos >= 0:
        time.sleep(0.5)
        send("root\n")
        end = min(deadline, time.time() + 40)
        shell = False
        while time.time() < end:
            pump(0.1)
            tail = bytes(buf[pos:])
            if b"Password:" in tail:
                send("\n")
                pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail):
                shell = True
                break
        if shell:
            time.sleep(0.5)
            p0 = len(buf)
            send(cmd + "\n")
            rc = 0 if wait_for(re.escape(marker_b), p0) >= 0 else 1
            time.sleep(0.5)
            pump(0.0)
finally:
    try:
        proc.terminate()
        proc.wait(timeout=3)
    except Exception:
        proc.kill()
        proc.wait()
    ser_f.close()
    err_f.close()
sys.exit(rc)
PY
    then
        BOOT_OK=1
    fi
fi
check "boot-arm64-vm" "$((1 - BOOT_OK))"

: >"$GUEST_OUT"
if [ -f "$SER" ]; then
    tr -d '\r' <"$SER" | LC_ALL=C grep -E '^(queue|runloop)-[a-z0-9]+ ' >"$GUEST_OUT" || true
fi

for m in queue-other queue-inside queue-pending queue-order queue-inside2 queue-wait \
         runloop-other runloop-inside runloop-pending runloop-order runloop-wait runloop-stopped; do
    h=$(LC_ALL=C grep "^$m " "$HOST_OUT" 2>/dev/null || true)
    g=$(LC_ALL=C grep "^$m " "$GUEST_OUT" 2>/dev/null || true)
    if [ -n "$h" ] && [ "$h" = "$g" ]; then
        echo "CHECK parity-$m: PASS"
    else
        echo "CHECK parity-$m: FAIL (host='$h' guest='$g')"
        FAILS=$((FAILS + 1))
    fi
done

if [ ! -f "$SER" ] || LC_ALL=C grep -Eq 'EDEN-FATAL|Kernel panic|Kernel Panic|panic\(' "$SER"; then
    check "serial-clean" 1
else
    check "serial-clean" 0
fi

if [ "$FAILS" = 0 ]; then
    echo "FSEVENTS-FLUSH-GATE: PASS (arch=$GATE_ARCH_MODE)"
    exit 0
fi
echo "FSEVENTS-FLUSH-GATE: FAIL (fails=$FAILS, logs in $GATE_OUT)"
exit 1
