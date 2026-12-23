#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-FND-swift-darwin-os-gate.sh
# Differential parity + static symbol/audit gate for FND-SWIFT-DARWIN-OS-1
# (libswiftDarwin.dylib + libswiftos.dylib overlays for hex-fiend, iterm2, coteditor).
#
# Usage:
#   sh tools/tests/HB-FND-swift-darwin-os-gate.sh [--arch arm64|amd64|both] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-FND-SWIFT-DARWIN-OS-probe}"
    OUT="/tmp/hb-fnd-swift-darwin-os.out"
    ERR="/tmp/hb-fnd-swift-darwin-os.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-FND-SWIFT-DARWIN-OS-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    TMPDIR=/tmp "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-FND-SWIFT-DARWIN-OS|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-FND-SWIFT-DARWIN-OS-PROBE-DONE$" "$OUT"; then
        echo "HB-FND-SWIFT-DARWIN-OS-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-FND-SWIFT-DARWIN-OS-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-FND-SWIFT-DARWIN-OS-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-fnd-swift-darwin-os"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "FND-SWIFT-DARWIN-OS" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/swift/fnd_swift_darwin_os_test.swift"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_ARCH=$(uname -m)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle (stock MacOSX.sdk)
gate_info "Compiling & running host macOS differential oracle (${HOST_ARCH}-apple-macosx14.0)"
HOST_BIN="$GATE_OUT/host-probe"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macosx14.0" -sdk "$HOST_SDK" \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-FND-SWIFT-DARWIN-OS-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
gate_info "Host macOS oracle PASS"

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

verify_darwin_os_exports() {
    _arch="$1"
    _darwin_bin="$2"
    _os_bin="$3"

    for _sym in \
        '_$s6Darwin10MAP_FAILEDSvSgvg' \
        '_$s6Darwin14POSIXErrorCodeOMn' \
        '_$s6Darwin5errnos5Int32Vvg' \
        '_$s6Darwin10TIOCGWINSZSuvg' \
        '_$s6Darwin6stderrSpySo7__sFILEVGvg' \
        '_$s6Darwin6stdoutSpySo7__sFILEVGvg' \
        '_$s6Darwin7SIG_IGNyys5Int32VXCvg' \
        '_$s6Darwin7environSpySpys4Int8VGSgGvg' \
        '_$s6Darwin7S_IRGRPs6UInt16Vvg' \
        '_$s6Darwin7S_IROTHs6UInt16Vvg' \
        '_$s6Darwin7S_IRUSRs6UInt16Vvg' \
        '_$s6Darwin7S_IRWXUs6UInt16Vvg' \
        '_$s6Darwin7S_IXGRPs6UInt16Vvg' \
        '_$s6Darwin7S_IXOTHs6UInt16Vvg' \
        '_$s6Darwin7S_IXUSRs6UInt16Vvg' \
        '_$s6Darwin5ioctlys5Int32VAD_SuSvtF' \
        '_$s6Darwin5fcntlys5Int32VAD_ADtF' \
        '_$s6Darwin5fcntlys5Int32VAD_ADSvtF' \
        '_$s6Darwin6openatys5Int32VAD_SPys4Int8VGADs6UInt16VtF' \
        '__swift_FORCE_LOAD_$_swiftDarwin'; do
        nm -gU "$_darwin_bin" | grep -qF " ${_sym}" || gate_die "[$_arch] Missing exported symbol $_sym in $_darwin_bin"
    done

    for _sym in \
        '_$s2os6LoggerVMn' \
        '_$s2os21OSAllocatedUnfairLockVMn' \
        '_$s2os0A4_log_3dso0B04type_ys12StaticStringV_SVSgSo03OS_a1_B0CSo0a1_b1_D2_tas7CVarArg_pdtF' \
        '_$s2os0A4_log_3dso0B0__ySo0a1_B7_type_ta_SVSo03OS_a1_B0Cs12StaticStringVs7CVarArg_pdtF' \
        '__swift_FORCE_LOAD_$_swiftos'; do
        nm -gU "$_os_bin" | grep -qF " ${_sym}" || gate_die "[$_arch] Missing exported symbol $_sym in $_os_bin"
    done
    gate_info "[$_arch] Verified libswiftDarwin.dylib + libswiftos.dylib exports"
}

run_qemu_probe() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="$5"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _eden_out="$_outdir/eden.out"

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

if arch == "arm64":
    cmd = [
        qemu,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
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
    "sh /usr/local/bin/HB-FND-swift-darwin-os-gate.sh --guest",
    "echo FND_SWIFT_DARWIN_OS_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"FND_SWIFT_DARWIN_OS_END_RC=(\d+)")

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
                time.sleep(0.8)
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

parity_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-FND-SWIFT-DARWIN-OS-PROBE-DONE")):
        parity_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-FND-SWIFT-DARWIN-OS-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-FND-SWIFT-DARWIN-OS-PASS" not in clean or "FND_SWIFT_DARWIN_OS_END_RC=0" not in clean:
    print(f"HB-FND-SWIFT-DARWIN-OS-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-FND-SWIFT-DARWIN-OS-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

check_app_audit() {
    _arch="$1"
    _audit_dir="$GATE_BUILD/app-corpus/audit-$_arch"
    _scoreboard="$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py"
    if [ ! -f "$_scoreboard" ] || [ ! -d "$_audit_dir" ]; then
        gate_info "[$_arch] Skipping static app audit (scoreboard or audit dir unavailable)"
        return 0
    fi
    gate_info "[$_arch] Running hex-fiend + iterm2 + coteditor static audit"
    for _app in hex-fiend iterm2 coteditor; do
        /usr/bin/python3 "$_scoreboard" audit --app "$_app" --arch "$_arch" || true
    done
    /usr/bin/python3 - "$_audit_dir" <<'PY'
import json, os, sys

audit_dir = sys.argv[1]
for app in ("hex-fiend", "iterm2", "coteditor"):
    with open(os.path.join(audit_dir, f"{app}.json")) as f:
        d = json.load(f)
    mbl = d.get("missing_by_library", {})
    darwin_syms = mbl.get("libswiftDarwin", [])
    os_syms = mbl.get("libswiftos", [])
    if darwin_syms or os_syms:
        print(f"AUDIT-FAIL {app}: libswiftDarwin={darwin_syms} libswiftos={os_syms}", file=sys.stderr)
        sys.exit(1)

print("AUDIT-PASS hex-fiend=(0 Darwin, 0 os) iterm2=(0 Darwin, 0 os) coteditor=(0 Darwin, 0 os)")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-FND-SWIFT-DARWIN-OS-probe"
    _darwin_bin="$EDEN_SYSROOT/usr/lib/swift/libswiftDarwin.dylib"
    _os_bin="$EDEN_SYSROOT/usr/lib/swift/libswiftos.dylib"

    gate_info "[$_arch] Verifying libswiftDarwin.dylib + libswiftos.dylib binary hygiene & exports"
    gate_verify_bin "$_arch" "$_darwin_bin"
    gate_verify_bin "$_arch" "$_os_bin"
    verify_darwin_os_exports "$_arch" "$_darwin_bin" "$_os_bin"

    gate_info "[$_arch] Cross-compiling stock-SDK Darwin+os overlay probe"
    _swift_target="arm64-apple-macosx14.0"
    _swift_extra=""
    if [ "$_arch" = "amd64" ]; then
        _swift_target="x86_64-apple-macosx14.0"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2"
    fi
    xcrun swiftc -O -parse-as-library -target "$_swift_target" -sdk "$HOST_SDK" $_swift_extra \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-FND-SWIFT-DARWIN-OS-probe"
    cp -f "$SCRIPT_DIR/HB-FND-swift-darwin-os-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-FND-swift-darwin-os-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-FND-SWIFT-DARWIN-OS-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-FND-swift-darwin-os-gate.sh"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=240
    [ "$_arch" = "amd64" ] && _timeout=420

    gate_info "[$_arch] Building cold boot image"
    if [ "$_arch" = "arm64" ]; then
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" --boot-args "serial=3" \
            -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    else
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" \
            -o "$_outdir/gate.img" > "$_outdir/mkimage.log" 2>&1
    fi
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running Darwin+os overlay parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "FND-SWIFT-DARWIN-OS-$_arch"
    check_app_audit "$_arch"

    if [ "${KEEP_IMAGES:-0}" != "1" ]; then
        rm -f "$_outdir/gate.img" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
