#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# HB-P8-FND-1-bridging-runloop-gate.sh:
# Dual-arch headless verification gate for P8-FND-1 (Host macOS + arm64 HVF + amd64 TCG -cpu Penryn).
#
# Usage:
#   tools/tests/HB-P8-FND-1-bridging-runloop-gate.sh [--arch arm64|amd64|both] [--no-stage] [--guest]

set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

run_guest_gate() {
    OBJC_PROBE="${OBJC_PROBE:-/usr/local/bin/HB-P8-FND-1-objc-probe}"
    SWIFT_PROBE="${SWIFT_PROBE:-/usr/local/bin/HB-P8-FND-1-swift-probe}"
    OBJC_OUT="/tmp/hb-p8-fnd-1-objc.out"
    OBJC_ERR="/tmp/hb-p8-fnd-1-objc.err"
    SWIFT_OUT="/tmp/hb-p8-fnd-1-swift.out"
    SWIFT_ERR="/tmp/hb-p8-fnd-1-swift.err"

    for p in "$OBJC_PROBE" "$SWIFT_PROBE"; do
        if [ ! -x "$p" ]; then
            echo "HB-P8-FND-1-FAIL reason=missing_probe path=$p"
            exit 1
        fi
    done

    START_TS=$(date +%s 2>/dev/null || echo 0)
    RC1=0
    "$OBJC_PROBE" >"$OBJC_OUT" 2>"$OBJC_ERR" || RC1=$?
    RC2=0
    "$SWIFT_PROBE" >"$SWIFT_OUT" 2>"$SWIFT_ERR" || RC2=$?
    END_TS=$(date +%s 2>/dev/null || echo 0)
    ELAPSED=$((END_TS - START_TS))

    echo "--- OBJC PROBE ---"
    cat "$OBJC_OUT"
    if [ -s "$OBJC_ERR" ]; then
        echo "--- OBJC STDERR ---"
        cat "$OBJC_ERR"
    fi

    echo "--- SWIFT PROBE ---"
    cat "$SWIFT_OUT"
    if [ -s "$SWIFT_ERR" ]; then
        echo "--- SWIFT STDERR ---"
        cat "$SWIFT_ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-P8-FND-1|\.crash$|\.ips$' || true)
    fi

    if [ "$RC1" -ne 0 ] || ! grep -q "^FAILS=0$" "$OBJC_OUT" || ! grep -q "^HB-P8-FND-1-OBJC-PROBE-DONE$" "$OBJC_OUT"; then
        echo "HB-P8-FND-1-FAIL reason=objc_probe_failed rc=$RC1 crashes=$CRASHES elapsed=${ELAPSED}s"
        exit 1
    fi
    if [ "$RC2" -ne 0 ] || ! grep -q "^FAILS=0$" "$SWIFT_OUT" || ! grep -q "^HB-P8-FND-1-SWIFT-PROBE-DONE$" "$SWIFT_OUT"; then
        echo "HB-P8-FND-1-FAIL reason=swift_probe_failed rc=$RC2 crashes=$CRASHES elapsed=${ELAPSED}s"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-P8-FND-1-FAIL reason=reportcrash_corpses crashes=$CRASHES elapsed=${ELAPSED}s"
        ls -la /Library/Logs/DiagnosticReports 2>/dev/null || true
        exit 1
    fi

    echo "HB-P8-FND-1-PASS elapsed=${ELAPSED}s fails=0 crashes=0"
    exit 0
}

MODE="host"
ARCH_MODE="both"
DO_STAGE=1

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        MODE="guest"
    fi
done

if [ "$MODE" = "guest" ]; then
    run_guest_gate
fi

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --no-stage)
            DO_STAGE=0
            ;;
        --guest)
            run_guest_gate
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--no-stage] [--guest]"
            exit 0
            ;;
        *)
            echo "FAIL: unknown argument: $1" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
OUT_ROOT="${P8_FND1_GATE_OUT:-$PARENT/out/hb-p8-fnd-1-gate}"
OBJC_SRC="$ROOT/tools/tests/HB-P8-FND-1-bridging-runloop-gate.m"
SWIFT_SRC="$ROOT/tools/tests/HB-P8-FND-1-bridging-runloop-gate.swift"
HOST_REF="$ROOT/tools/tests/HB-P8-FND-1-host-ref.txt"
SDK=$(xcrun --show-sdk-path)

mkdir -p "$OUT_ROOT"
[ -f "$OBJC_SRC" ] || { echo "FAIL: missing $OBJC_SRC" >&2; exit 2; }
[ -f "$SWIFT_SRC" ] || { echo "FAIL: missing $SWIFT_SRC" >&2; exit 2; }

# 1. Host macOS reference first
HOST_ARCH=$(uname -m)
echo "==> [HB-P8-FND-1][host] Compiling & running stock-SDK ObjC + Swift probes (${HOST_ARCH}-apple-macos15.0)"
xcrun clang -arch "$HOST_ARCH" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 -fobjc-arc \
    -framework Foundation -framework CoreFoundation \
    "$OBJC_SRC" -o "$OUT_ROOT/host-objc-probe"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macos15.0" \
    "$SWIFT_SRC" -o "$OUT_ROOT/host-swift-probe"

{
    echo "# HB-P8-FND-1 Host macOS Reference Output (${HOST_ARCH})"
    echo "=== OBJC ==="
    "$OUT_ROOT/host-objc-probe"
    echo "=== SWIFT ==="
    "$OUT_ROOT/host-swift-probe"
} > "$HOST_REF"

cat "$HOST_REF"
grep -q "^HB-P8-FND-1-OBJC-PROBE-DONE$" "$HOST_REF" || { echo "FAIL: host objc probe missing DONE" >&2; exit 1; }
grep -q "^HB-P8-FND-1-SWIFT-PROBE-DONE$" "$HOST_REF" || { echo "FAIL: host swift probe missing DONE" >&2; exit 1; }
if grep -q "^CHECK FAIL " "$HOST_REF"; then
    echo "FAIL: host reference had failures" >&2
    exit 1
fi
echo "HB-P8-FND-1-HOST-PASS ref=$HOST_REF"

acquire_lock() {
    local i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        i=$((i + 1))
        if [ "$i" -gt 300 ]; then
            echo "FAIL: timeout waiting for buildlock $LOCK" >&2
            exit 1
        fi
        sleep 1
    done
}

release_lock() {
    rmdir "$LOCK" 2>/dev/null || true
}

verify_sysroot_hygiene() {
    local arch="$1"
    local sysroot="$2"
    local expected_lipo="$3"
    echo "==> [HB-P8-FND-1][$arch] Verifying sysroot hygiene (lipo, otool, AVX/FMA)"
    for lib in \
        "$sysroot/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
        "$sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        "$sysroot/usr/lib/swift/libswiftFoundation.dylib"
    do
        [ -f "$lib" ] || { echo "FAIL: missing $lib" >&2; exit 1; }
        local got_arch
        got_arch=$(lipo -archs "$lib")
        [ "$got_arch" = "$expected_lipo" ] || { echo "FAIL: $lib arch=$got_arch != $expected_lipo" >&2; exit 1; }
        if otool -L "$lib" | tail -n +2 | grep -qE "/opt/homebrew|/usr/local|@rpath|/Users/|/Library/Developer|/Applications/Xcode"; then
            echo "FAIL: $lib has forbidden linkage:" >&2
            otool -L "$lib" >&2
            exit 1
        fi
        if [ "$expected_lipo" = "x86_64" ]; then
            local avx_cnt
            avx_cnt=$(objdump -d "$lib" 2>/dev/null | grep -cE '\t(v[a-z0-9]+|.*%ymm|.*%zmm)' || true)
            [ "$avx_cnt" -eq 0 ] || { echo "FAIL: $lib has $avx_cnt AVX/AVX2/FMA instructions" >&2; exit 1; }
        fi
    done
}

run_qemu_gate() {
    local arch="$1"
    local esp="$2"
    local hfs="$3"
    local outdir="$4"
    local timeout_s="$5"
    local serial_log="$outdir/serial.log"
    local clean_log="$outdir/serial.clean.log"
    local qerr_log="$outdir/qemu.stderr"

    python3 - "$arch" "$esp" "$hfs" "$serial_log" "$clean_log" "$qerr_log" "$timeout_s" <<'PY'
import os, re, select, subprocess, sys, time

arch, esp, hfs, serial_path, clean_path, qerr_path, timeout_s = sys.argv[1:8]
timeout = float(timeout_s)

if arch == "arm64":
    cmd = [
        "/opt/homebrew/bin/qemu-system-aarch64",
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "1",
        "-bios", "/opt/homebrew/share/qemu/edk2-aarch64-code.fd",
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        "/opt/homebrew/bin/qemu-system-x86_64",
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=/opt/homebrew/share/qemu/edk2-x86_64-code.fd",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "uname -a",
    "sh /usr/local/bin/HB-P8-FND-1-bridging-runloop-gate.sh --guest",
    "echo P8_FND1_GATE_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
start = time.monotonic()
done = False
end_re = re.compile(r"P8_FND1_GATE_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text[-500:]):
                logged_in = True
                login_pos = len(text)
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]):
                sent_cmds = True
                time.sleep(1.0)
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8"))
                    proc.stdin.flush()
                    time.sleep(0.3)
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
        if proc.poll() is not None:
            break
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    errf.close()

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

passed = ("HB-P8-FND-1-PASS" in clean) and ("P8_FND1_GATE_END_RC=0" in clean)
crashed = any(tok in clean for tok in [
    "panic(", "Segmentation fault", "Bus error", "Abort trap",
    "dyld: Symbol not found", "dyld: Library not loaded", "HB-P8-FND-1-FAIL"
])
elapsed = time.monotonic() - start

for line in clean.splitlines():
    if any(k in line for k in ("CHECK ", "DETAIL ", "CHECKS=", "FAILS=", "HB-P8-FND-1-", "P8_FND1_GATE_END_RC=", "Darwin ", "dyld:", "Symbol not found", "Library not loaded", "Segmentation fault", "Abort trap", "panic(", "Uncaught exception")):
        print(f"  [{arch}] {line}")

if not done:
    print(f"HB-P8-FND-1-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if crashed or not passed:
    print(f"HB-P8-FND-1-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-P8-FND-1-GATE-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    local arch="$1"
    local slice_arch swift_target mkimage_arch sysroot timeout_s cc_extra swift_extra
    if [ "$arch" = "arm64" ]; then
        slice_arch="arm64"
        swift_target="arm64-apple-macos15.0"
        mkimage_arch="arm64"
        sysroot="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
        timeout_s="${ARM64_GATE_TIMEOUT:-180}"
        cc_extra=""
        swift_extra=""
    else
        slice_arch="x86_64"
        swift_target="x86_64-apple-macos15.0"
        mkimage_arch="x86_64"
        sysroot="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
        timeout_s="${AMD64_GATE_TIMEOUT:-360}"
        cc_extra="-mno-avx -mno-avx2 -mno-fma"
        swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    verify_sysroot_hygiene "$arch" "$sysroot" "$slice_arch"

    local outdir="$OUT_ROOT/$arch"
    mkdir -p "$outdir"
    local objc_bin="$outdir/HB-P8-FND-1-objc-probe"
    local swift_bin="$outdir/HB-P8-FND-1-swift-probe"

    echo "==> [HB-P8-FND-1][$arch] Compiling unmodified stock-SDK ObjC + Swift probes ($swift_target)"
    xcrun clang -arch "$slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $cc_extra -fobjc-arc \
        -framework Foundation -framework CoreFoundation \
        "$OBJC_SRC" -o "$objc_bin"
    xcrun swiftc -O -parse-as-library -target "$swift_target" $swift_extra \
        "$SWIFT_SRC" -o "$swift_bin"

    for b in "$objc_bin" "$swift_bin"; do
        local got_arch
        got_arch=$(lipo -archs "$b")
        [ "$got_arch" = "$slice_arch" ] || { echo "FAIL: [$arch] $b arch=$got_arch != $slice_arch" >&2; exit 1; }
    done

    if [ "$DO_STAGE" = "1" ]; then
        echo "==> [HB-P8-FND-1][$arch] Staging probes + guest script into $sysroot"
        if [ "$arch" = "arm64" ]; then
            acquire_lock
            trap release_lock EXIT
        fi
        mkdir -p "$sysroot/usr/local/bin"
        cp -f "$objc_bin" "$sysroot/usr/local/bin/HB-P8-FND-1-objc-probe"
        cp -f "$swift_bin" "$sysroot/usr/local/bin/HB-P8-FND-1-swift-probe"
        cp -f "$ROOT/tools/tests/HB-P8-FND-1-bridging-runloop-gate.sh" "$sysroot/usr/local/bin/HB-P8-FND-1-bridging-runloop-gate.sh"
        chmod +x \
            "$sysroot/usr/local/bin/HB-P8-FND-1-objc-probe" \
            "$sysroot/usr/local/bin/HB-P8-FND-1-swift-probe" \
            "$sysroot/usr/local/bin/HB-P8-FND-1-bridging-runloop-gate.sh"
        if [ "$arch" = "arm64" ]; then
            release_lock
            trap - EXIT
        fi
    fi

    echo "==> [HB-P8-FND-1][$arch] Building cold boot image from $sysroot"
    acquire_lock
    trap release_lock EXIT
    if [ "$arch" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" --boot-args "serial=3" \
            -o "$outdir/gate.img" --verify > "$outdir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" \
            -o "$outdir/gate.img" > "$outdir/mkimage.log" 2>&1
    fi
    release_lock
    trap - EXIT

    echo "==> [HB-P8-FND-1][$arch] Booting cold QEMU ($arch)"
    run_qemu_gate "$arch" "$outdir/gate.esp.img" "$outdir/gate.hfs.img" "$outdir" "$timeout_s"
}

case "$ARCH_MODE" in
    arm64) run_arch arm64 ;;
    amd64) run_arch amd64 ;;
    both)
        run_arch arm64
        run_arch amd64
        echo "HB-P8-FND-1-GATE-ALL-PASS arches=arm64,amd64"
        ;;
esac
