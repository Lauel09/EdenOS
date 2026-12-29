#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-phase5-swift-gate.sh: Swift 6 differential runtime + dyld gate for EdenOS (arm64 + amd64)
#
# Host mode (default on macOS):
#   tools/tests/HB-phase5-swift-gate.sh [--arch arm64|amd64|both] [--no-stage]
#   Compiles unmodified tools/tests/HB-phase5-swift-probe.swift for each target arch,
#   stages into ../build/sysroot-arm64 (under ../coord/buildlock) and/or ../build/sysroot-amd64,
#   builds cold boot images via tools/mkimage.sh, boots cold QEMU, and verifies exit 0,
#   zero diffs vs macOS host golden output, and zero runtime/dyld crashes.
#
# Guest mode (--guest or auto-detected when running inside EdenOS):
#   Runs /usr/local/bin/HB-phase5-swift-probe and diffs against
#   /usr/local/share/HB-phase5-swift/HB-phase5-swift-probe.host.txt.

set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-phase5-swift-probe}"
    GOLDEN="${GOLDEN:-/usr/local/share/HB-phase5-swift/HB-phase5-swift-probe.host.txt}"
    OUT="/tmp/hb-phase5-swift-guest.txt"
    ERR="/tmp/hb-phase5-swift-guest.err"
    DIFF_OUT="/tmp/hb-phase5-swift-diff.txt"

    if [ ! -x "$PROBE" ]; then
        echo "HB-PHASE5-SWIFT-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi
    if [ ! -f "$GOLDEN" ]; then
        echo "HB-PHASE5-SWIFT-FAIL reason=missing_golden path=$GOLDEN"
        exit 1
    fi

    START_TS=$(date +%s 2>/dev/null || echo 0)
    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    END_TS=$(date +%s 2>/dev/null || echo 0)
    ELAPSED=$((END_TS - START_TS))

    if [ "$RC" -ne 0 ]; then
        echo "HB-PHASE5-SWIFT-FAIL reason=nonzero_exit rc=$RC elapsed=${ELAPSED}s"
        echo "--- stderr ---"
        cat "$ERR"
        echo "--- stdout ---"
        cat "$OUT"
        exit 1
    fi

    if [ -s "$ERR" ]; then
        echo "--- stderr (non-fatal) ---"
        cat "$ERR"
    fi

    if diff -u "$GOLDEN" "$OUT" >"$DIFF_OUT" 2>&1; then
        echo "HB-PHASE5-SWIFT-PASS elapsed=${ELAPSED}s diffs=0"
        exit 0
    else
        DIFF_LINES=$(wc -l <"$DIFF_OUT" | tr -d ' ')
        echo "HB-PHASE5-SWIFT-FAIL reason=output_mismatch elapsed=${ELAPSED}s diff_lines=$DIFF_LINES"
        cat "$DIFF_OUT"
        exit 1
    fi
}

# Auto-detect guest mode or explicit --guest
MODE="host"
ARCH_MODE="both"
DO_STAGE=1

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        MODE="guest"
    fi
done

if [ "$MODE" = "guest" ] || [ ! -d "/System/Library/CoreServices" ] && [ -x "/usr/local/bin/HB-phase5-swift-probe" ]; then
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
. "$ROOT/tools/lib/qemu.sh"
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
OUT_ROOT="${SWIFT_GATE_OUT:-$PARENT/out/hb-phase5-swift-gate}"
PROBE_SRC="$ROOT/tools/tests/HB-phase5-swift-probe.swift"
GOLDEN_REPO="$ROOT/tools/tests/HB-phase5-swift-probe.host.txt"

mkdir -p "$OUT_ROOT"

[ -f "$PROBE_SRC" ] || { echo "FAIL: missing $PROBE_SRC" >&2; exit 2; }

# Compile host binary and capture fresh golden reference
HOST_ARCH=$(uname -m)
HOST_BIN_DIR="$OUT_ROOT/host-bin"
mkdir -p "$HOST_BIN_DIR"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macos13.0" \
    "$PROBE_SRC" -o "$HOST_BIN_DIR/HB-phase5-swift-probe"
"$HOST_BIN_DIR/HB-phase5-swift-probe" > "$OUT_ROOT/HB-phase5-swift-probe.host.txt"
cp -f "$OUT_ROOT/HB-phase5-swift-probe.host.txt" "$GOLDEN_REPO"

grep -q "^OSLOG ok=true$" "$GOLDEN_REPO" || { echo "FAIL: golden missing OSLOG ok=true" >&2; exit 1; }
grep -q "^HB-PHASE5-SWIFT-PROBE-DONE$" "$GOLDEN_REPO" || { echo "FAIL: golden missing PROBE-DONE" >&2; exit 1; }

acquire_lock() {
    local i=0
    while ! mkdir "$LOCK" 2>/dev/null; do
        i=$((i + 1))
        if [ "$i" -gt 120 ]; then
            echo "FAIL: timeout waiting for buildlock $LOCK" >&2
            exit 1
        fi
        sleep 1
    done
}

release_lock() {
    rmdir "$LOCK" 2>/dev/null || true
}

run_qemu_swift_gate() {
    local arch="$1"
    local esp="$2"
    local hfs="$3"
    local outdir="$4"
    local timeout_s="$5"
    local serial_log="$outdir/serial.log"
    local clean_log="$outdir/serial.clean.log"
    local qerr_log="$outdir/qemu.stderr"

    eden_qemu_select "$arch" --firmware
    python3 - "$arch" "$esp" "$hfs" "$serial_log" "$clean_log" "$qerr_log" "$timeout_s" <<'PY'
import os, re, select, subprocess, sys, time

arch, esp, hfs, serial_path, clean_path, qerr_path, timeout_s = sys.argv[1:8]
timeout = float(timeout_s)

if arch == "arm64":
    cmd = [
        os.environ["EDEN_QEMU_BIN"],
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "1",
        "-bios", os.environ["EDEN_QEMU_FW"],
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
        os.environ["EDEN_QEMU_BIN"],
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "uname -a",
    "sh /usr/local/bin/HB-phase5-swift-gate.sh --guest",
    "echo SWIFT6_GATE_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
start = time.monotonic()
done = False
end_re = re.compile(r"SWIFT6_GATE_END_RC=(\d+)")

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
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[-200:] or "~ #" in text[-200:] or "~#" in text[-200:]):
                sent_cmds = True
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

passed = ("HB-PHASE5-SWIFT-PASS" in clean) and ("SWIFT6_GATE_END_RC=0" in clean)
crashed = any(tok in clean for tok in [
    "panic(", "Segmentation fault", "Bus error", "Abort trap",
    "dyld: Symbol not found", "dyld: Library not loaded", "HB-PHASE5-SWIFT-FAIL"
])
elapsed = time.monotonic() - start

for line in clean.splitlines():
    if any(k in line for k in ("HB-PHASE5-SWIFT-", "SWIFT6_GATE_END_RC=", "Darwin ", "dyld:", "Symbol not found", "Library not loaded", "Segmentation fault", "Abort trap", "panic(")):
        print(f"  [{arch}] {line}")

if not done:
    print(f"HB-PHASE5-SWIFT-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if crashed or not passed:
    print(f"HB-PHASE5-SWIFT-FAIL [{arch}] reason=runtime_or_diff_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-PHASE5-SWIFT-GATE-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    local arch="$1"
    local swift_target mkimage_arch sysroot expected_lipo timeout_s
    if [ "$arch" = "arm64" ]; then
        swift_target="arm64-apple-macos13.0"
        mkimage_arch="arm64"
        sysroot="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
        expected_lipo="arm64"
        timeout_s="${ARM64_SWIFT_TIMEOUT:-180}"
    else
        swift_target="x86_64-apple-macos13.0"
        mkimage_arch="x86_64"
        sysroot="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
        expected_lipo="x86_64"
        timeout_s="${AMD64_SWIFT_TIMEOUT:-360}"
    fi

    local outdir="$OUT_ROOT/$arch"
    mkdir -p "$outdir"
    local bin="$outdir/HB-phase5-swift-probe"

    echo "==> [HB-phase5-swift-gate][$arch] Compiling unmodified Swift 6 probe ($swift_target)"
    xcrun swiftc -O -parse-as-library -target "$swift_target" "$PROBE_SRC" -o "$bin"
    local got_arch
    got_arch=$(lipo -archs "$bin")
    [ "$got_arch" = "$expected_lipo" ] || { echo "FAIL: [$arch] probe arch mismatch: $got_arch != $expected_lipo" >&2; exit 1; }

    if [ "$DO_STAGE" = "1" ]; then
        echo "==> [HB-phase5-swift-gate][$arch] Staging probe + golden + guest script into $sysroot"
        if [ "$arch" = "arm64" ]; then
            acquire_lock
            trap release_lock EXIT
        fi
        mkdir -p "$sysroot/usr/local/bin" "$sysroot/usr/local/share/HB-phase5-swift"
        cp -f "$bin" "$sysroot/usr/local/bin/HB-phase5-swift-probe"
        chmod +x "$sysroot/usr/local/bin/HB-phase5-swift-probe"
        cp -f "$ROOT/tools/tests/HB-phase5-swift-gate.sh" "$sysroot/usr/local/bin/HB-phase5-swift-gate.sh"
        chmod +x "$sysroot/usr/local/bin/HB-phase5-swift-gate.sh"
        cp -f "$GOLDEN_REPO" "$sysroot/usr/local/share/HB-phase5-swift/HB-phase5-swift-probe.host.txt"
        if [ "$arch" = "arm64" ]; then
            release_lock
            trap - EXIT
        fi
    fi

    # Verify strict arch isolation of Swift runtime + probe in target sysroot
    for f in "$sysroot/usr/lib/swift/"*.dylib "$sysroot/usr/local/bin/HB-phase5-swift-probe"; do
        [ -f "$f" ] || { echo "FAIL: [$arch] missing $f in $sysroot" >&2; exit 1; }
        local fa
        fa=$(lipo -archs "$f")
        [ "$fa" = "$expected_lipo" ] || { echo "FAIL: [$arch] cross-arch contamination in $f ($fa != $expected_lipo)" >&2; exit 1; }
    done

    echo "==> [HB-phase5-swift-gate][$arch] Building cold boot image from $sysroot"
    if [ "$arch" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" --boot-args "serial=3" \
            -o "$outdir/gate.img" --verify > "$outdir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" \
            -o "$outdir/gate.img" > "$outdir/mkimage.log" 2>&1
    fi

    echo "==> [HB-phase5-swift-gate][$arch] Booting cold QEMU ($arch)"
    run_qemu_swift_gate "$arch" "$outdir/gate.esp.img" "$outdir/gate.hfs.img" "$outdir" "$timeout_s"
}

case "$ARCH_MODE" in
    arm64) run_arch arm64 ;;
    amd64) run_arch amd64 ;;
    both)
        run_arch arm64
        run_arch amd64
        echo "HB-PHASE5-SWIFT-GATE-ALL-PASS arches=arm64,amd64"
        ;;
esac
