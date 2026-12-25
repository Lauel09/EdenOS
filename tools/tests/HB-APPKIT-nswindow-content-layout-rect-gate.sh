#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APPKIT-nswindow-content-layout-rect-gate.sh
# Differential parity gate for APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT (found by ticket APP-FIREFOX-10):
#   - -[NSWindow contentLayoutRect] selector presence & NSRect signature
#   - Borderless, standard titled, full-size-content-view, transparent/hidden titlebar
#   - Fullscreen styleMask, toolbar overlap (visible & hidden), resize, KVC, subclass
#
# Usage:
#   sh tools/tests/HB-APPKIT-nswindow-content-layout-rect-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APPKIT-nswindow-content-layout-rect-probe}"
    OUT="/tmp/hb-appkit-nswindow-content-layout-rect.out"
    ERR="/tmp/hb-appkit-nswindow-content-layout-rect.err"

    if [ ! -x "$PROBE" ]; then
        echo "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    UNCAUGHT=$(grep -c "EDEN-UNCAUGHT\|unrecognized selector" "$ERR" 2>/dev/null || true)

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APPKIT-nswindow-content-layout-rect|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-PROBE-DONE$" "$OUT"; then
        echo "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$UNCAUGHT" -ne 0 ]; then
        echo "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-FAIL reason=stderr_regression uncaught=$UNCAUGHT"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-appkit-nswindow-content-layout-rect"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/nswindow_content_layout_rect_test.m"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -fobjc-arc -Wall -Wextra -Werror -Wno-deprecated-declarations -isysroot "$HOST_SDK" -framework AppKit -framework Foundation
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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

    if [ "$_arch" != "arm64" ]; then
        gate_die "Refusing to boot non-arm64 VM (got --arch $_arch)"
    fi

    _qemu=$(find_qemu qemu-system-aarch64)
    _bios=$(find_edk2 edk2-aarch64-code.fd)

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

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

guest_cmds = [
    "sh /usr/local/bin/HB-APPKIT-nswindow-content-layout-rect-gate.sh --guest",
    "echo APPKIT_NSWINDOW_CONTENT_LAYOUT_RECT_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APPKIT_NSWINDOW_CONTENT_LAYOUT_RECT_END_RC=(\d+)")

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

probe_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "FAILS=", "FAIL:", "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-PROBE-DONE")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-PASS" not in clean or "APPKIT_NSWINDOW_CONTENT_LAYOUT_RECT_END_RC=0" not in clean:
    print(f"APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT gate is arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APPKIT-nswindow-content-layout-rect-probe"

    _slice_arch="$_arch"
    [ "$_arch" = "amd64" ] && _slice_arch="x86_64"

    gate_info "[$_arch] Verifying AppKit.framework binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"

    gate_info "[$_arch] Cross-compiling stock-SDK probe binary"
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -fobjc-arc -Wall -Wextra -Werror -Wno-deprecated-declarations \
        -framework AppKit -framework Foundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APPKIT-nswindow-content-layout-rect-probe"
    cp -f "$SCRIPT_DIR/HB-APPKIT-nswindow-content-layout-rect-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APPKIT-nswindow-content-layout-rect-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APPKIT-nswindow-content-layout-rect-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APPKIT-nswindow-content-layout-rect-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_slice_arch" --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APPKIT-NSWINDOW-CONTENT-LAYOUT-RECT-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
