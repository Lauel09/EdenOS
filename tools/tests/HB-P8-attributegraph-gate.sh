#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-attributegraph-gate.sh: Dual-arch host-first + live QEMU verification gate
# for P8-SUI-2:
#   - AttributeGraph.framework (OpenAttributeGraph MIT C++20 + Swift engine)
#   - CADisplayLink (QuartzCore.framework backed by CoreVideo CVDisplayLink)
#   - AppKit NSView & NSViewController hosting/layout lifecycle hooks
#
# Usage:
#   tools/tests/HB-P8-attributegraph-gate.sh [--arch arm64|amd64|both] [--no-stage] [--guest]

set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-P8-attributegraph-probe}"
    OUT="/tmp/hb-p8-attributegraph-guest.txt"
    ERR="/tmp/hb-p8-attributegraph-guest.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-P8-ATTRIBUTEGRAPH-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    START_TS=$(date +%s 2>/dev/null || echo 0)
    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    END_TS=$(date +%s 2>/dev/null || echo 0)
    ELAPSED=$((END_TS - START_TS))

    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- stderr ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-P8-attributegraph-probe|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-P8-ATTRIBUTEGRAPH-PROBE-DONE$" "$OUT"; then
        echo "HB-P8-ATTRIBUTEGRAPH-FAIL reason=probe_failed rc=$RC crashes=$CRASHES elapsed=${ELAPSED}s"
        exit 1
    fi

    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-P8-ATTRIBUTEGRAPH-FAIL reason=reportcrash_corpses crashes=$CRASHES elapsed=${ELAPSED}s"
        ls -la /Library/Logs/DiagnosticReports 2>/dev/null || true
        exit 1
    fi

    echo "HB-P8-ATTRIBUTEGRAPH-PASS elapsed=${ELAPSED}s fails=0 crashes=0"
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
. "$ROOT/tools/lib/qemu.sh"
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
LOCK="${EDEN_BUILDLOCK:-$PARENT/coord/buildlock}"
OUT_ROOT="${ATTRIBUTEGRAPH_GATE_OUT:-$PARENT/out/hb-p8-attributegraph-gate}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-attributegraph-probe.swift"
OAG_SRC="$ROOT/Frameworks/AttributeGraph/OpenAttributeGraph/Sources"
SDK=$(xcrun --show-sdk-path)

mkdir -p "$OUT_ROOT"
[ -f "$PROBE_SRC" ] || { echo "FAIL: missing $PROBE_SRC" >&2; exit 2; }

# ----------------------------------------------------------------------
# 1. Host macOS Baseline (real macOS AppKit/CADisplayLink + MIT OpenAttributeGraph)
# ----------------------------------------------------------------------
HOST_ARCH=$(uname -m)
HOST_BIN="$OUT_ROOT/host-probe"
HOST_OBJ="$BUILD/obj-attributegraph-arm64"
[ -d "$HOST_OBJ" ] || { echo "FAIL: run tools/build-attributegraph.sh first (missing $HOST_OBJ)" >&2; exit 1; }

echo "==> [HB-P8-attributegraph-gate][host] Compiling & running host baseline (${HOST_ARCH}-apple-macosx14.0)"
xcrun swiftc -O -parse-as-library \
    -target "${HOST_ARCH}-apple-macosx14.0" -sdk "$SDK" \
    -cxx-interoperability-mode=default \
    -I "$HOST_OBJ/swift" \
    -I "$OAG_SRC/Platform/include" \
    -I "$OAG_SRC/Utilities/include" \
    -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
    -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -std=c++20 \
    "$PROBE_SRC" \
    "$HOST_OBJ/swift/AttributeGraph.o" \
    -Xlinker -force_load -Xlinker "$HOST_OBJ/libOpenAttributeGraphCxx.a" \
    -lz -lc++ -framework QuartzCore -framework AppKit -framework Foundation \
    -o "$HOST_BIN"

EDEN_HOST_BASELINE=1 "$HOST_BIN" > "$OUT_ROOT/host.out"
cat "$OUT_ROOT/host.out"
grep -q "^FAILS=0$" "$OUT_ROOT/host.out" || { echo "FAIL: host probe did not report FAILS=0" >&2; exit 1; }
grep -q "^HB-P8-ATTRIBUTEGRAPH-PROBE-DONE$" "$OUT_ROOT/host.out" || { echo "FAIL: host probe missing DONE" >&2; exit 1; }
echo "HB-P8-ATTRIBUTEGRAPH-HOST-PASS"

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

verify_static_hygiene() {
    local arch="$1"
    local expected_lipo="$2"
    local sysroot="$3"

    local ag_bin="$sysroot/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph"
    local qc_bin="$sysroot/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore"
    local ak_bin="$sysroot/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"

    echo "==> [HB-P8-attributegraph-gate][$arch] Static binary hygiene & exported symbol audit"
    for entry in \
        "$ag_bin|/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph" \
        "$qc_bin|/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore" \
        "$ak_bin|/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    do
        local path="${entry%%|*}"
        local exp_id="${entry#*|}"
        [ -f "$path" ] || { echo "FAIL: [$arch] missing $path" >&2; exit 1; }
        local got_arch got_id
        got_arch=$(lipo -archs "$path")
        [ "$got_arch" = "$expected_lipo" ] || { echo "FAIL: [$arch] $path arch=$got_arch != $expected_lipo" >&2; exit 1; }
        got_id=$(otool -D "$path" | tail -n +2 | head -n 1)
        [ "$got_id" = "$exp_id" ] || { echo "FAIL: [$arch] $path id=$got_id != $exp_id" >&2; exit 1; }
        if otool -L "$path" | tail -n +2 | grep -qE "/opt/homebrew|/usr/local|@rpath|/Users/|/Library/Developer|/Applications/Xcode"; then
            echo "FAIL: [$arch] $path has host path leak:" >&2
            otool -L "$path" >&2
            exit 1
        fi
    done

    # Check exported symbols: AGGraph*, AGSubgraph*, OAGGraph*, OAGSubgraph*
    for sym in _AGGraphCreate _AGGraphInvalidate _AGSubgraphCreate _AGSubgraphInvalidate _AGSubgraphUpdate _OAGGraphCreate _OAGSubgraphCreate; do
        nm -gU "$ag_bin" | grep -qF " $sym" || { echo "FAIL: [$arch] AttributeGraph missing $sym" >&2; exit 1; }
    done

    # Check exported OBJ_CLASS_$_CADisplayLink in QuartzCore
    nm -gU "$qc_bin" | grep -qF "_OBJC_CLASS_\$_CADisplayLink" || { echo "FAIL: [$arch] QuartzCore missing OBJC_CLASS_\$_CADisplayLink" >&2; exit 1; }

    # Check AppKit NSView / NSViewController hosting selectors
    for sel in "displayLinkWithTarget:selector:" "layoutSubtreeIfNeeded" "intrinsicContentSize" "viewDidChangeEffectiveAppearance" "addChildViewController:" "preferredContentSize" "viewWillLayout" "viewDidLayout"; do
        nm "$ak_bin" | grep -qF "$sel" || { echo "FAIL: [$arch] AppKit missing selector $sel" >&2; exit 1; }
    done

    echo "HB-P8-ATTRIBUTEGRAPH-HYGIENE-PASS [$arch] arch=$expected_lipo host_leaks=0"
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
    "sleep 3",
    "sh /usr/local/bin/HB-P8-attributegraph-gate.sh --guest",
    "echo ATTRIBUTEGRAPH_GATE_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
start = time.monotonic()
done = False
end_re = re.compile(r"ATTRIBUTEGRAPH_GATE_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text[-2000:]):
                logged_in = True
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text or "~ #" in text or "~#" in text or "\n# " in text):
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

passed = ("HB-P8-ATTRIBUTEGRAPH-PASS" in clean) and ("ATTRIBUTEGRAPH_GATE_END_RC=0" in clean)
crashed = any(tok in clean for tok in [
    "panic(", "Segmentation fault", "Bus error", "Abort trap", "Illegal instruction",
    "dyld: Symbol not found", "dyld: Library not loaded", "HB-P8-ATTRIBUTEGRAPH-FAIL"
])
elapsed = time.monotonic() - start

for line in clean.splitlines():
    if any(k in line for k in ("CHECK ", "FAILS=", "HB-P8-ATTRIBUTEGRAPH-", "ATTRIBUTEGRAPH_GATE_END_RC=", "Darwin ", "dyld:", "Symbol not found", "Library not loaded", "Segmentation fault", "Abort trap", "Illegal instruction", "panic(")):
        print(f"  [{arch}] {line}")

if not done:
    print(f"HB-P8-ATTRIBUTEGRAPH-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if crashed or not passed:
    print(f"HB-P8-ATTRIBUTEGRAPH-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-P8-ATTRIBUTEGRAPH-GATE-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    local arch="$1"
    local swift_target mkimage_arch sysroot sdk_stage expected_lipo timeout_s swift_extra
    if [ "$arch" = "arm64" ]; then
        swift_target="arm64-apple-macosx14.0"
        mkimage_arch="arm64"
        sysroot="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
        sdk_stage="$BUILD/sdk-edenos-arm64"
        expected_lipo="arm64"
        timeout_s="${ARM64_AG_TIMEOUT:-180}"
        swift_extra=""
    else
        swift_target="x86_64-apple-macosx14.0"
        mkimage_arch="x86_64"
        sysroot="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
        sdk_stage="$BUILD/sdk-edenos-amd64"
        expected_lipo="x86_64"
        timeout_s="${AMD64_AG_TIMEOUT:-360}"
        swift_extra="-Xcc -mno-avx -Xcc -mno-avx2"
    fi

    verify_static_hygiene "$arch" "$expected_lipo" "$sysroot"

    local outdir="$OUT_ROOT/$arch"
    mkdir -p "$outdir"
    local bin="$outdir/HB-P8-attributegraph-probe"
    local ag_fw="$sysroot/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph"

    echo "==> [HB-P8-attributegraph-gate][$arch] Compiling guest probe ($swift_target)"
    xcrun swiftc -O -parse-as-library \
        -target "$swift_target" -sdk "$SDK" $swift_extra \
        -cxx-interoperability-mode=default \
        -F "$sdk_stage/System/Library/PrivateFrameworks" \
        -I "$sdk_stage/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules" \
        -I "$OAG_SRC/Platform/include" \
        -I "$OAG_SRC/Utilities/include" \
        -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -std=c++20 \
        "$PROBE_SRC" \
        "$ag_fw" \
        -framework QuartzCore -framework AppKit -framework Foundation \
        -o "$bin"

    local got_arch
    got_arch=$(lipo -archs "$bin")
    [ "$got_arch" = "$expected_lipo" ] || { echo "FAIL: [$arch] probe arch mismatch: $got_arch != $expected_lipo" >&2; exit 1; }

    if [ "$DO_STAGE" = "1" ]; then
        echo "==> [HB-P8-attributegraph-gate][$arch] Staging probe + guest script into $sysroot"
        if [ "$arch" = "arm64" ]; then
            acquire_lock
            trap release_lock EXIT
        fi
        mkdir -p "$sysroot/usr/local/bin"
        cp -f "$bin" "$sysroot/usr/local/bin/HB-P8-attributegraph-probe"
        chmod +x "$sysroot/usr/local/bin/HB-P8-attributegraph-probe"
        cp -f "$ROOT/tools/tests/HB-P8-attributegraph-gate.sh" "$sysroot/usr/local/bin/HB-P8-attributegraph-gate.sh"
        chmod +x "$sysroot/usr/local/bin/HB-P8-attributegraph-gate.sh"
        if [ "$arch" = "arm64" ]; then
            release_lock
            trap - EXIT
        fi
    fi

    echo "==> [HB-P8-attributegraph-gate][$arch] Building cold boot image from $sysroot"
    if [ "$arch" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" --boot-args "serial=3" \
            -o "$outdir/gate.img" --verify > "$outdir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" \
            -o "$outdir/gate.img" > "$outdir/mkimage.log" 2>&1
    fi

    echo "==> [HB-P8-attributegraph-gate][$arch] Booting cold QEMU ($arch)"
    run_qemu_gate "$arch" "$outdir/gate.esp.img" "$outdir/gate.hfs.img" "$outdir" "$timeout_s"
}

case "$ARCH_MODE" in
    arm64) run_arch arm64 ;;
    amd64) run_arch amd64 ;;
    both)
        run_arch arm64
        run_arch amd64
        echo "HB-P8-ATTRIBUTEGRAPH-GATE-ALL-PASS arches=arm64,amd64"
        ;;
esac
