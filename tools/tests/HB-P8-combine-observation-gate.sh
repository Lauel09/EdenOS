#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-combine-observation-gate.sh: Dual-arch host-first + live QEMU verification gate
# for P8-SUI-1 (libswiftObservation.dylib + Combine.framework).
#
# Usage:
#   tools/tests/HB-P8-combine-observation-gate.sh [--arch arm64|amd64|both] [--no-stage]
#
# Verifies:
#   1. Unmodified stock-MacOSX.sdk compilation (arm64-apple-macosx14.0 + x86_64-apple-macosx14.0)
#   2. Host macOS golden baseline (FAILS=0)
#   3. Static binary hygiene & symbol parity (lipo, otool -D/-L, 8 Observation + 24 Combine symbols)
#   4. Live arm64 HVF + amd64 TCG QEMU execution of exact unmodified stock-SDK binaries
#      with exact per-check parity against Host, FAILS=0, CORPSES=0, 0 panics.

set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-P8-combine-observation-probe}"
    OUT="/tmp/hb-p8-combine-observation-guest.txt"
    ERR="/tmp/hb-p8-combine-observation-guest.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-P8-COMBINE-OBSERVATION-FAIL reason=missing_probe path=$PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-P8-combine-observation-probe|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-P8-COMBINE-OBSERVATION-PROBE-DONE$" "$OUT"; then
        echo "HB-P8-COMBINE-OBSERVATION-FAIL reason=probe_failed rc=$RC crashes=$CRASHES elapsed=${ELAPSED}s"
        exit 1
    fi

    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-P8-COMBINE-OBSERVATION-FAIL reason=reportcrash_corpses crashes=$CRASHES elapsed=${ELAPSED}s"
        ls -la /Library/Logs/DiagnosticReports 2>/dev/null || true
        exit 1
    fi

    echo "HB-P8-COMBINE-OBSERVATION-PASS elapsed=${ELAPSED}s fails=0 crashes=0"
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
OUT_ROOT="${COMBINE_OBS_GATE_OUT:-$PARENT/out/hb-p8-combine-observation-gate}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-combine-observation-probe.swift"

mkdir -p "$OUT_ROOT"
[ -f "$PROBE_SRC" ] || { echo "FAIL: missing $PROBE_SRC" >&2; exit 2; }

# ----------------------------------------------------------------------
# 1. Host macOS Baseline (unmodified stock MacOSX.sdk)
# ----------------------------------------------------------------------
HOST_ARCH=$(uname -m)
HOST_BIN="$OUT_ROOT/host-probe"
echo "==> [HB-P8-combine-observation-gate][host] Compiling & running stock-SDK probe (${HOST_ARCH}-apple-macosx14.0)"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macosx14.0" \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$OUT_ROOT/host.out"
cat "$OUT_ROOT/host.out"
grep -q "^FAILS=0$" "$OUT_ROOT/host.out" || { echo "FAIL: host probe did not report FAILS=0" >&2; exit 1; }
grep -q "^HB-P8-COMBINE-OBSERVATION-PROBE-DONE$" "$OUT_ROOT/host.out" || { echo "FAIL: host probe missing DONE" >&2; exit 1; }
grep "^CHECK " "$OUT_ROOT/host.out" > "$OUT_ROOT/host.checks"
echo "HB-P8-COMBINE-OBSERVATION-HOST-PASS"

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

verify_static_hygiene() {
    local arch="$1"
    local expected_lipo="$2"
    local sysroot="$3"

    local obs_dylib="$sysroot/usr/lib/swift/libswiftObservation.dylib"
    local comb_bin="$sysroot/System/Library/Frameworks/Combine.framework/Versions/A/Combine"
    local disp_dylib="$sysroot/usr/lib/swift/libswiftDispatch.dylib"

    echo "==> [HB-P8-combine-observation-gate][$arch] Static binary hygiene & symbol parity audit"
    for entry in \
        "$obs_dylib|/usr/lib/swift/libswiftObservation.dylib" \
        "$comb_bin|/System/Library/Frameworks/Combine.framework/Versions/A/Combine" \
        "$disp_dylib|/usr/lib/swift/libswiftDispatch.dylib"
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

    local obs_ok=0 comb_ok=0
    for sym in \
        '_$s11Observation0A9RegistrarV12withMutation2of7keyPath_q0_x_s03KeyG0Cyxq_Gq0_yKXEtKAA10ObservableRzr1_lF' \
        '_$s11Observation0A9RegistrarV6access_7keyPathyx_s03KeyE0Cyxq_GtAA10ObservableRzr0_lF' \
        '_$s11Observation0A9RegistrarV6didSet_7keyPathyx_s03KeyF0Cyxq_GtAA10ObservableRzr0_lF' \
        '_$s11Observation0A9RegistrarV7willSet_7keyPathyx_s03KeyF0Cyxq_GtAA10ObservableRzr0_lF' \
        '_$s11Observation0A9RegistrarVACycfC' \
        '_$s11Observation0A9RegistrarVMa' \
        '_$s11Observation0A9RegistrarVMn' \
        '_$s11Observation10ObservableMp'
    do
        nm -gU "$obs_dylib" | grep -qF " $sym" || { echo "FAIL: [$arch] Observation missing $sym" >&2; exit 1; }
        obs_ok=$((obs_ok + 1))
    done

    for sym in \
        '_$s25ObjectWillChangePublisher7Combine010ObservableA0PTl' \
        '_$s7Combine10PublishersO11AutoconnectC8upstreamxvg' \
        '_$s7Combine10PublishersO11AutoconnectCMn' \
        '_$s7Combine11CancellableP6cancelyyFTj' \
        '_$s7Combine14AnyCancellableC5store2inyShyACGz_tF' \
        '_$s7Combine14AnyCancellableCMn' \
        '_$s7Combine16ObservableObjectMp' \
        '_$s7Combine16ObservableObjectP0C19WillChangePublisherAC_AA0F0Tn' \
        '_$s7Combine16ObservableObjectP16objectWillChange0ceF9PublisherQzvgTq' \
        '_$s7Combine16ObservableObjectPA2A0bC9PublisherC0c10WillChangeD0RtzrlE06objecteF0AEvg' \
        '_$s7Combine18PassthroughSubjectCMn' \
        '_$s7Combine20ConnectablePublisherPAAE11autoconnectAA10PublishersO11AutoconnectCy_xGyF' \
        '_$s7Combine25ObservableObjectPublisherC4sendyyF' \
        '_$s7Combine25ObservableObjectPublisherCAA0D0AAWP' \
        '_$s7Combine25ObservableObjectPublisherCMa' \
        '_$s7Combine25ObservableObjectPublisherCMn' \
        '_$s7Combine9PublishedV12initialValueACyxGx_tcfC' \
        '_$s7Combine9PublishedV18_enclosingInstance7wrapped7storagexqd___s24ReferenceWritableKeyPathCyqd__xGAHyqd__ACyxGGtcRld__CluiMZ' \
        '_$s7Combine9PublishedV18_enclosingInstance7wrapped7storagexqd___s24ReferenceWritableKeyPathCyqd__xGAHyqd__ACyxGGtcRld__CluigZ' \
        '_$s7Combine9PublishedV18_enclosingInstance7wrapped7storagexqd___s24ReferenceWritableKeyPathCyqd__xGAHyqd__ACyxGGtcRld__CluisZ' \
        '_$s7Combine9PublishedV9PublisherVMn' \
        '_$s7Combine9PublishedVMa' \
        '_$s7Combine9PublishedVMn' \
        '_$s7Combine9PublisherPAAs5NeverO7FailureRtzrlE4sink12receiveValueAA14AnyCancellableCy6OutputQzc_tF'
    do
        nm -gU "$comb_bin" | grep -qF " $sym" || { echo "FAIL: [$arch] Combine missing $sym" >&2; exit 1; }
        comb_ok=$((comb_ok + 1))
    done

    echo "HB-P8-COMBINE-OBSERVATION-HYGIENE-PASS [$arch] observation=${obs_ok}/8 combine=${comb_ok}/24 host_leaks=0"
}

run_qemu_gate() {
    local arch="$1"
    local esp="$2"
    local hfs="$3"
    local outdir="$4"
    local timeout_s="$5"
    local host_checks="$6"
    local serial_log="$outdir/serial.log"
    local clean_log="$outdir/serial.clean.log"
    local qerr_log="$outdir/qemu.stderr"

    eden_qemu_select "$arch" --firmware
    python3 - "$arch" "$esp" "$hfs" "$serial_log" "$clean_log" "$qerr_log" "$timeout_s" "$host_checks" <<'PY'
import os, re, select, subprocess, sys, time

arch, esp, hfs, serial_path, clean_path, qerr_path, timeout_s, host_checks_path = sys.argv[1:9]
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
    "sh /usr/local/bin/HB-P8-combine-observation-gate.sh --guest",
    "echo COMBINE_OBS_GATE_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
start = time.monotonic()
done = False
end_re = re.compile(r"COMBINE_OBS_GATE_END_RC=(\d+)")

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

passed = ("HB-P8-COMBINE-OBSERVATION-PASS" in clean) and ("COMBINE_OBS_GATE_END_RC=0" in clean)
crashed = any(tok in clean for tok in [
    "panic(", "Segmentation fault", "Bus error", "Abort trap", "Illegal instruction",
    "dyld: Symbol not found", "dyld: Library not loaded", "HB-P8-COMBINE-OBSERVATION-FAIL"
])
elapsed = time.monotonic() - start

guest_checks = []
for line in clean.splitlines():
    if line.startswith("CHECK "):
        guest_checks.append(line.strip())
    if any(k in line for k in ("CHECK ", "FAILS=", "HB-P8-COMBINE-OBSERVATION-", "COMBINE_OBS_GATE_END_RC=", "Darwin ", "dyld:", "Symbol not found", "Library not loaded", "Segmentation fault", "Abort trap", "Illegal instruction", "panic(")):
        print(f"  [{arch}] {line}")

host_checks = [l.strip() for l in open(host_checks_path).read().splitlines() if l.strip()]
parity_ok = (guest_checks == host_checks)
if not parity_ok:
    print(f"HB-P8-COMBINE-OBSERVATION-FAIL [{arch}] reason=host_parity_mismatch host={len(host_checks)} guest={len(guest_checks)}", file=sys.stderr)
    sys.exit(1)

if not done:
    print(f"HB-P8-COMBINE-OBSERVATION-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if crashed or not passed:
    print(f"HB-P8-COMBINE-OBSERVATION-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-P8-COMBINE-OBSERVATION-GATE-PASS [{arch}] checks={len(guest_checks)}/{len(host_checks)} parity=exact elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    local arch="$1"
    local swift_target mkimage_arch sysroot expected_lipo timeout_s
    if [ "$arch" = "arm64" ]; then
        swift_target="arm64-apple-macosx14.0"
        mkimage_arch="arm64"
        sysroot="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
        expected_lipo="arm64"
        timeout_s="${ARM64_COMBINE_TIMEOUT:-180}"
    else
        swift_target="x86_64-apple-macosx14.0"
        mkimage_arch="x86_64"
        sysroot="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
        expected_lipo="x86_64"
        timeout_s="${AMD64_COMBINE_TIMEOUT:-360}"
    fi

    verify_static_hygiene "$arch" "$expected_lipo" "$sysroot"

    local outdir="$OUT_ROOT/$arch"
    mkdir -p "$outdir"
    local bin="$outdir/HB-P8-combine-observation-probe"

    echo "==> [HB-P8-combine-observation-gate][$arch] Compiling unmodified stock-SDK probe ($swift_target)"
    xcrun swiftc -O -parse-as-library -target "$swift_target" "$PROBE_SRC" -o "$bin"
    local got_arch
    got_arch=$(lipo -archs "$bin")
    [ "$got_arch" = "$expected_lipo" ] || { echo "FAIL: [$arch] probe arch mismatch: $got_arch != $expected_lipo" >&2; exit 1; }

    if [ "$DO_STAGE" = "1" ]; then
        echo "==> [HB-P8-combine-observation-gate][$arch] Staging probe + guest script into $sysroot"
        if [ "$arch" = "arm64" ]; then
            acquire_lock
            trap release_lock EXIT
        fi
        mkdir -p "$sysroot/usr/local/bin"
        cp -f "$bin" "$sysroot/usr/local/bin/HB-P8-combine-observation-probe"
        chmod +x "$sysroot/usr/local/bin/HB-P8-combine-observation-probe"
        cp -f "$ROOT/tools/tests/HB-P8-combine-observation-gate.sh" "$sysroot/usr/local/bin/HB-P8-combine-observation-gate.sh"
        chmod +x "$sysroot/usr/local/bin/HB-P8-combine-observation-gate.sh"
        if [ "$arch" = "arm64" ]; then
            release_lock
            trap - EXIT
        fi
    fi

    echo "==> [HB-P8-combine-observation-gate][$arch] Building cold boot image from $sysroot"
    if [ "$arch" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" --boot-args "serial=3" \
            -o "$outdir/gate.img" --verify > "$outdir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch "$mkimage_arch" --format real \
            --root "$sysroot" \
            -o "$outdir/gate.img" > "$outdir/mkimage.log" 2>&1
    fi

    echo "==> [HB-P8-combine-observation-gate][$arch] Booting cold QEMU ($arch)"
    run_qemu_gate "$arch" "$outdir/gate.esp.img" "$outdir/gate.hfs.img" "$outdir" "$timeout_s" "$OUT_ROOT/host.checks"
}

case "$ARCH_MODE" in
    arm64) run_arch arm64 ;;
    amd64) run_arch amd64 ;;
    both)
        run_arch arm64
        run_arch amd64
        echo "HB-P8-COMBINE-OBSERVATION-GATE-ALL-PASS arches=arm64,amd64"
        ;;
esac
