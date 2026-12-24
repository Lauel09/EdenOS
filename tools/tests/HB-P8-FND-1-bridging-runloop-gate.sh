#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# HB-P8-FND-1-bridging-runloop-gate.sh:
# Dual-arch headless verification gate for P8-FND-1 (Host macOS + arm64 HVF + amd64 TCG -cpu Penryn).
#
# Usage:
#   sh tools/tests/HB-P8-FND-1-bridging-runloop-gate.sh [--arch arm64|amd64|both] [--host-only] [--no-stage] [--guest]

set -eu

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

DO_STAGE=1
PASS_ARGS=""
for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

# Filter --no-stage before delegating standard flags to gate_init
set -- "$@"
_filtered=""
for _arg in "$@"; do
    case "$_arg" in
        --no-stage)
            DO_STAGE=0
            ;;
        *)
            _filtered="${_filtered:+$_filtered }$_arg"
            ;;
    esac
done

GATE_OUT="${P8_FND1_GATE_OUT:-${GATE_OUT:-/tmp/eden-gate-P8-FND-1}}"
# shellcheck disable=SC2086
gate_init "P8-FND-1" $_filtered

OBJC_SRC="$GATE_ROOT/tools/tests/HB-P8-FND-1-bridging-runloop-gate.m"
SWIFT_SRC="$GATE_ROOT/tools/tests/HB-P8-FND-1-bridging-runloop-gate.swift"
HOST_REF="$GATE_OUT/host-ref.txt"
HOST_CHECKS="$GATE_OUT/host-checks.txt"
SDK=$(xcrun --show-sdk-path)

[ -f "$OBJC_SRC" ] || gate_die "Missing $OBJC_SRC"
[ -f "$SWIFT_SRC" ] || gate_die "Missing $SWIFT_SRC"

# 1. Host macOS reference first
HOST_ARCH=$(uname -m)
gate_info "[host] Compiling & running stock-SDK ObjC + Swift probes (${HOST_ARCH}-apple-macos15.0)"
xcrun clang -arch "$HOST_ARCH" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 -fobjc-arc \
    -framework Foundation -framework CoreFoundation \
    "$OBJC_SRC" -o "$GATE_OUT/host-objc-probe"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macos15.0" \
    "$SWIFT_SRC" -o "$GATE_OUT/host-swift-probe"

{
    echo "# HB-P8-FND-1 Host macOS Reference Output (${HOST_ARCH})"
    echo "=== OBJC ==="
    "$GATE_OUT/host-objc-probe"
    echo "=== SWIFT ==="
    "$GATE_OUT/host-swift-probe"
} > "$HOST_REF"

cat "$HOST_REF"
grep -q "^HB-P8-FND-1-OBJC-PROBE-DONE$" "$HOST_REF" || gate_die "host objc probe missing DONE"
grep -q "^HB-P8-FND-1-SWIFT-PROBE-DONE$" "$HOST_REF" || gate_die "host swift probe missing DONE"
if grep -q "^CHECK FAIL " "$HOST_REF"; then
    gate_die "host reference had failures"
fi
grep -E '^CHECK ' "$HOST_REF" > "$HOST_CHECKS"
echo "HB-P8-FND-1-HOST-PASS ref=$HOST_REF"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

ensure_swift_foundation() {
    _arch="$1"
    _sysroot="$2"
    _fdn_fw="$_sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    _swift_fdn="$_sysroot/usr/lib/swift/libswiftFoundation.dylib"
    _notif_sym='_$s10Foundation12NotificationV36_unconditionallyBridgeFromObjectiveCyACSo14NSNotificationCSgFZ'

    _need_build=0
    if [ ! -f "$_fdn_fw" ] || [ ! -f "$_swift_fdn" ]; then
        _need_build=1
    elif ! nm -gU "$_fdn_fw" 2>/dev/null | grep -qF " $_notif_sym"; then
        _need_build=1
    fi

    if [ "$_need_build" -eq 1 ]; then
        gate_info "[$_arch] Building/ensuring Foundation.framework + libswiftFoundation.dylib in $_sysroot"
        EDEN_SYSROOT="$_sysroot" sh "$GATE_ROOT/tools/build-swift-foundation-overlay.sh" --arch "$_arch" \
            || gate_die "[$_arch] build-swift-foundation-overlay.sh failed"
    fi
}

verify_sysroot_hygiene() {
    _arch="$1"
    _sysroot="$2"
    _notif_sym='_$s10Foundation12NotificationV36_unconditionallyBridgeFromObjectiveCyACSo14NSNotificationCSgFZ'
    _cf_fw="$_sysroot/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    _fdn_fw="$_sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    _swift_fdn="$_sysroot/usr/lib/swift/libswiftFoundation.dylib"

    gate_info "[$_arch] Verifying sysroot hygiene (verify-bin + Swift Foundation exports)"
    for _lib in "$_cf_fw" "$_fdn_fw" "$_swift_fdn"; do
        [ -f "$_lib" ] || gate_die "[$_arch] missing $_lib"
        gate_verify_bin "$_arch" "$_lib"
    done

    if ! nm -gU "$_fdn_fw" | grep -qF " $_notif_sym"; then
        gate_die "[$_arch] Foundation.framework missing $_notif_sym"
    fi
    if ! otool -l "$_swift_fdn" | awk '/cmd LC_REEXPORT_DYLIB/{f=1} f && /name \/System\/Library\/Frameworks\/Foundation\.framework\/Versions\/C\/Foundation/{found=1; exit} END{exit !found}'; then
        gate_die "[$_arch] libswiftFoundation.dylib missing LC_REEXPORT_DYLIB to Foundation.framework"
    fi
}

run_qemu_gate() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout_s="$5"
    _serial_log="$_outdir/serial.log"
    _clean_log="$_outdir/serial.clean.log"
    _qerr_log="$_outdir/qemu.stderr"
    _guest_checks="$_outdir/guest-checks.txt"

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial_log" "$_clean_log" "$_qerr_log" "$_guest_checks" "$_timeout_s" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, guest_checks_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

if arch == "arm64":
    cmd = [
        qemu,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "1",
        "-bios", bios,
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
        qemu,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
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
login_pos = 0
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

check_lines = [line for line in clean.splitlines() if line.startswith("CHECK ")]
with open(guest_checks_path, "w") as f:
    f.write("\n".join(check_lines) + ("\n" if check_lines else ""))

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
    _arch="$1"
    gate_arch_vars "$_arch"

    if [ "$_arch" = "arm64" ]; then
        _slice_arch="arm64"
        _swift_target="arm64-apple-macos15.0"
        _mkimage_arch="arm64"
        _sysroot="${GATE_SYSROOT_ARM64:-$EDEN_SYSROOT}"
        _timeout_s="${ARM64_GATE_TIMEOUT:-180}"
        _cc_extra=""
        _swift_extra=""
    else
        _slice_arch="x86_64"
        _swift_target="x86_64-apple-macos15.0"
        _mkimage_arch="x86_64"
        _sysroot="${GATE_SYSROOT_AMD64:-$EDEN_SYSROOT}"
        _timeout_s="${AMD64_GATE_TIMEOUT:-360}"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        _swift_extra="-Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    ensure_swift_foundation "$_arch" "$_sysroot"
    verify_sysroot_hygiene "$_arch" "$_sysroot"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _objc_bin="$_outdir/HB-P8-FND-1-objc-probe"
    _swift_bin="$_outdir/HB-P8-FND-1-swift-probe"

    gate_info "[$_arch] Compiling unmodified stock-SDK ObjC + Swift probes ($_swift_target)"
    # shellcheck disable=SC2086
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$SDK" -O2 $_cc_extra -fobjc-arc \
        -framework Foundation -framework CoreFoundation \
        "$OBJC_SRC" -o "$_objc_bin"
    # shellcheck disable=SC2086
    xcrun swiftc -O -parse-as-library -target "$_swift_target" $_swift_extra \
        "$SWIFT_SRC" -o "$_swift_bin"

    for _b in "$_objc_bin" "$_swift_bin"; do
        gate_verify_bin "$_arch" "$_b"
    done

    if [ "$DO_STAGE" = "1" ]; then
        gate_info "[$_arch] Staging probes + guest script into $_sysroot"
        gate_acquire_lock
        mkdir -p "$_sysroot/usr/local/bin"
        cp -f "$_objc_bin" "$_sysroot/usr/local/bin/HB-P8-FND-1-objc-probe"
        cp -f "$_swift_bin" "$_sysroot/usr/local/bin/HB-P8-FND-1-swift-probe"
        cp -f "$GATE_ROOT/tools/tests/HB-P8-FND-1-bridging-runloop-gate.sh" "$_sysroot/usr/local/bin/HB-P8-FND-1-bridging-runloop-gate.sh"
        chmod +x \
            "$_sysroot/usr/local/bin/HB-P8-FND-1-objc-probe" \
            "$_sysroot/usr/local/bin/HB-P8-FND-1-swift-probe" \
            "$_sysroot/usr/local/bin/HB-P8-FND-1-bridging-runloop-gate.sh"
        gate_release_lock
    fi

    gate_info "[$_arch] Building cold boot image from $_sysroot"
    gate_acquire_lock
    if [ "$_arch" = "arm64" ]; then
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkimage_arch" --format real \
            --root "$_sysroot" --boot-args "serial=3" \
            -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    else
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkimage_arch" --format real \
            --root "$_sysroot" \
            -o "$_outdir/gate.img" > "$_outdir/mkimage.log" 2>&1
    fi
    gate_release_lock

    gate_info "[$_arch] Booting cold QEMU ($_arch)"
    run_qemu_gate "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout_s"
    gate_assert_serial_clean "$_outdir/serial.clean.log"

    if ! diff -u "$HOST_CHECKS" "$_outdir/guest-checks.txt"; then
        gate_die "[$_arch] Host macOS vs EdenOS differential parity mismatch"
    fi
    gate_info "[$_arch] Host macOS vs EdenOS differential parity: PASS"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

if [ "$GATE_ARCH_MODE" = "both" ]; then
    echo "HB-P8-FND-1-GATE-ALL-PASS arches=arm64,amd64"
fi
