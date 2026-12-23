#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-55-57-45-appkit-gate.sh
# Differential parity gate for P2-LIVE-55, P2-LIVE-57, and P2-LIVE-45:
#   - P2-LIVE-55: mouse_event_order_test.m (19/19, 0 SIGSEGV) + synthetic
#                 mouseEventWithType, titled-window coords, otherMouse*, queue
#   - P2-LIVE-57: NSOpenPanel regular-file listing (UTTypeData/public.item/*)
#                 + Esc / Cancel modal dismissal
#   - P2-LIVE-45: Live Dark -> Light effectiveAppearance + NSThemeFrame titlebar
#                 repaint luminance flip
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-55-57-45-appkit-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    MOUSE_PROBE="${MOUSE_PROBE:-/usr/local/bin/HB-P2-LIVE-55-mouse-probe}"
    BATCH_PROBE="${BATCH_PROBE:-/usr/local/bin/HB-P2-LIVE-55-57-45-probe}"
    MOUSE_OUT="/tmp/hb-p2-live-55-mouse.out"
    MOUSE_ERR="/tmp/hb-p2-live-55-mouse.err"
    BATCH_OUT="/tmp/hb-p2-live-55-57-45.out"
    BATCH_ERR="/tmp/hb-p2-live-55-57-45.err"

    if [ ! -x "$MOUSE_PROBE" ]; then
        echo "P2-LIVE-55-57-45-FAIL reason=missing_mouse_probe path=$MOUSE_PROBE"
        exit 1
    fi
    if [ ! -x "$BATCH_PROBE" ]; then
        echo "P2-LIVE-55-57-45-FAIL reason=missing_batch_probe path=$BATCH_PROBE"
        exit 1
    fi

    : >"$MOUSE_OUT"
    : >"$MOUSE_ERR"
    : >"$BATCH_OUT"
    : >"$BATCH_ERR"

    MRC=0
    "$MOUSE_PROBE" >>"$MOUSE_OUT" 2>>"$MOUSE_ERR" || MRC=$?
    echo "=== MOUSE PROBE OUTPUT (rc=$MRC) ==="
    cat "$MOUSE_OUT"
    if [ -s "$MOUSE_ERR" ]; then
        echo "--- MOUSE PROBE STDERR ---"
        cat "$MOUSE_ERR"
    fi

    BRC=0
    "$BATCH_PROBE" >>"$BATCH_OUT" 2>>"$BATCH_ERR" || BRC=$?
    echo "=== BATCH PROBE OUTPUT (rc=$BRC) ==="
    cat "$BATCH_OUT"
    if [ -s "$BATCH_ERR" ]; then
        echo "--- BATCH PROBE STDERR ---"
        cat "$BATCH_ERR"
    fi

    UNCAUGHT=$(grep -c "EDEN-UNCAUGHT\|unrecognized selector\|NSInvalidAbstractInvocation" "$MOUSE_ERR" "$BATCH_ERR" 2>/dev/null | awk -F: '{s+=$NF} END {print s+0}')

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-P2-LIVE-55|\.crash$|\.ips$' || true)
    fi

    if [ "$MRC" -ne 0 ] || ! grep -q "^NSEVENT-DONE$" "$MOUSE_OUT"; then
        echo "P2-LIVE-55-57-45-FAIL reason=mouse_probe_failed rc=$MRC crashes=$CRASHES"
        exit 1
    fi
    if [ "$BRC" -ne 0 ] || \
       ! grep -q "^P2-LIVE-55-57-45-APPKIT-PROBE-DONE$" "$BATCH_OUT" || \
       grep -q "^FAILS=[1-9]" "$BATCH_OUT"; then
        echo "P2-LIVE-55-57-45-FAIL reason=batch_probe_failed rc=$BRC crashes=$CRASHES"
        exit 1
    fi
    if [ "$UNCAUGHT" -ne 0 ]; then
        echo "P2-LIVE-55-57-45-FAIL reason=stderr_regression uncaught=$UNCAUGHT"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "P2-LIVE-55-57-45-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "P2-LIVE-55-57-45-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-p2-live-55-57-45-appkit"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "P2-LIVE-55-57-45" "$@"

MOUSE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/mouse_event_order_test.m"
BATCH_SRC="$GATE_ROOT/tools/tests/apitests/appkit/p2_live_55_57_45_appkit_test.m"
HOST_MOUSE_OUT="$GATE_OUT/host.mouse.out"
HOST_BATCH_OUT="$GATE_OUT/host.batch.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$MOUSE_SRC" ] || gate_die "Missing mouse probe source: $MOUSE_SRC"
[ -f "$BATCH_SRC" ] || gate_die "Missing batch probe source: $BATCH_SRC"

# 1. Host macOS ground-truth oracles (both probes must pass 100% on macOS first)
gate_info "Running host macOS differential oracles"
HOST_MOUSE_BIN="$GATE_OUT/host_mouse_probe"
HOST_BATCH_BIN="$GATE_OUT/host_batch_probe"

xcrun clang -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" -Wno-deprecated-declarations \
    -framework AppKit -framework Foundation "$MOUSE_SRC" -o "$HOST_MOUSE_BIN"
xcrun clang -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" -Wno-deprecated-declarations \
    -framework AppKit -framework Foundation -framework UniformTypeIdentifiers \
    "$BATCH_SRC" -o "$HOST_BATCH_BIN"

: >"$HOST_MOUSE_OUT"
"$HOST_MOUSE_BIN" >>"$HOST_MOUSE_OUT"
grep -q "^NSEVENT-DONE$" "$HOST_MOUSE_OUT" || gate_die "Host mouse oracle missing NSEVENT-DONE"
HOST_MOUSE_CHECKS=$(grep -c "^CHECK " "$HOST_MOUSE_OUT" || true)
[ "$HOST_MOUSE_CHECKS" -eq 19 ] || gate_die "Host mouse oracle expected 19 CHECK lines, got $HOST_MOUSE_CHECKS"
gate_info "Host mouse oracle PASS ($HOST_MOUSE_CHECKS/19 CHECK lines)"

: >"$HOST_BATCH_OUT"
P2_HOST_SANDBOX=1 "$HOST_BATCH_BIN" >>"$HOST_BATCH_OUT"
grep -q "^P2-LIVE-55-57-45-APPKIT-PROBE-DONE$" "$HOST_BATCH_OUT" || gate_die "Host batch oracle missing DONE marker"
if grep -q "^FAILS=[1-9]" "$HOST_BATCH_OUT"; then
    cat "$HOST_BATCH_OUT" >&2
    gate_die "Host batch oracle reported non-zero FAILS"
fi
HOST_BATCH_CHECKS=$(grep -c "^CHECK " "$HOST_BATCH_OUT" || true)
gate_info "Host batch oracle PASS ($HOST_BATCH_CHECKS CHECK lines, FAILS=0)"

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
    _eden_mouse="$_outdir/eden.mouse.out"
    _eden_batch="$_outdir/eden.batch.out"

    if [ "$_arch" != "arm64" ]; then
        gate_die "Refusing to boot non-arm64 VM (got --arch $_arch)"
    fi

    _qemu=$(find_qemu qemu-system-aarch64)
    _bios=$(find_edk2 edk2-aarch64-code.fd)

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_mouse" "$_eden_batch" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_mouse_path, eden_batch_path, timeout_s = sys.argv[1:12]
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
    "sh /usr/local/bin/HB-P2-LIVE-55-57-45-appkit-gate.sh --guest",
    "echo P2_LIVE_55_57_45_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"P2_LIVE_55_57_45_END_RC=(\d+)")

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

mouse_lines = []
batch_lines = []
mode = None
for line in clean.splitlines():
    if line.startswith("=== MOUSE PROBE OUTPUT"):
        mode = "mouse"
        continue
    if line.startswith("=== BATCH PROBE OUTPUT"):
        mode = "batch"
        continue
    if line.startswith("--- ") or line.startswith("P2-LIVE-55-57-45-"):
        if line.startswith("P2-LIVE-55-57-45-APPKIT-PROBE-DONE"):
            batch_lines.append(line)
        else:
            mode = None
        continue
    if mode == "mouse" and (line.startswith("CHECK ") or line == "NSEVENT-DONE"):
        mouse_lines.append(line)
    elif mode == "batch" and line.startswith(("CHECK ", "FAILS=", "FAIL:")):
        batch_lines.append(line)

with open(eden_mouse_path, "w") as f:
    f.write("\n".join(mouse_lines) + "\n")
with open(eden_batch_path, "w") as f:
    f.write("\n".join(batch_lines) + "\n")

elapsed = time.monotonic() - start
for line in mouse_lines:
    print(f"  [{arch}][mouse] {line}")
for line in batch_lines:
    print(f"  [{arch}][batch] {line}")

if not done:
    print(f"P2-LIVE-55-57-45-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "P2-LIVE-55-57-45-PASS" not in clean or "P2_LIVE_55_57_45_END_RC=0" not in clean:
    print(f"P2-LIVE-55-57-45-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"P2-LIVE-55-57-45-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "P2-LIVE-55-57-45 gate is arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _mouse_bin="$_outdir/HB-P2-LIVE-55-mouse-probe"
    _batch_bin="$_outdir/HB-P2-LIVE-55-57-45-probe"

    _slice_arch="$_arch"
    [ "$_arch" = "amd64" ] && _slice_arch="x86_64"

    gate_info "[$_arch] Verifying AppKit.framework binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"

    gate_info "[$_arch] Cross-compiling stock-SDK probes"
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wno-deprecated-declarations -DEDEN_GUEST_BUILD=1 \
        -framework AppKit -framework Foundation \
        "$MOUSE_SRC" -o "$_mouse_bin"
    gate_verify_bin "$_arch" "$_mouse_bin"

    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wno-deprecated-declarations \
        -framework AppKit -framework Foundation -framework UniformTypeIdentifiers \
        "$BATCH_SRC" -o "$_batch_bin"
    gate_verify_bin "$_arch" "$_batch_bin"

    gate_info "[$_arch] Staging probes & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_mouse_bin" "$EDEN_SYSROOT/usr/local/bin/HB-P2-LIVE-55-mouse-probe"
    cp -f "$_batch_bin" "$EDEN_SYSROOT/usr/local/bin/HB-P2-LIVE-55-57-45-probe"
    cp -f "$SCRIPT_DIR/HB-P2-LIVE-55-57-45-appkit-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-P2-LIVE-55-57-45-appkit-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-P2-LIVE-55-mouse-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-P2-LIVE-55-57-45-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-P2-LIVE-55-57-45-appkit-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_slice_arch" --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running P2-LIVE-55/57/45 AppKit probes"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"

    # Compare mouse_event_order_test.m (19/19 exact CHECK lines).
    # In a headless/sandboxed host shell without macOS WindowServer, host NSWindow
    # cannot allocate a windowNumber (ns-window-has-number: 0, ns-event-window: another).
    # Verify EdenOS produces the real WindowServer values (1 / the window) and normalize
    # those two host lines only when the host ran headless.
    _host_mouse_cmp="$HOST_MOUSE_OUT"
    if grep -q "^CHECK ns-window-has-number: 0$" "$HOST_MOUSE_OUT"; then
        grep -q "^CHECK ns-window-has-number: 1$" "$_outdir/eden.mouse.out" || \
            gate_die "EdenOS mouse probe missing ns-window-has-number: 1"
        grep -q "^CHECK ns-event-window: the window$" "$_outdir/eden.mouse.out" || \
            gate_die "EdenOS mouse probe missing ns-event-window: the window"
        sed -e 's/^CHECK ns-window-has-number: 0$/CHECK ns-window-has-number: 1/' \
            -e 's/^CHECK ns-event-window: another$/CHECK ns-event-window: the window/' \
            "$HOST_MOUSE_OUT" > "$_outdir/host.mouse.norm.out"
        _host_mouse_cmp="$_outdir/host.mouse.norm.out"
    fi
    gate_diff_compare "$_host_mouse_cmp" "$_outdir/eden.mouse.out" "P2-LIVE-55-mouse-$_arch"

    # Compare non-live CHECK lines for p2_live_55_57_45_appkit_test.m
    grep -v "^CHECK live_" "$HOST_BATCH_OUT" > "$_outdir/host.batch.norm.out"
    grep -v "^CHECK live_" "$_outdir/eden.batch.out" > "$_outdir/eden.batch.norm.out"
    gate_diff_compare "$_outdir/host.batch.norm.out" "$_outdir/eden.batch.norm.out" "P2-LIVE-55-57-45-batch-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
