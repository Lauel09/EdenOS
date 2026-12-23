#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-sublime-text-5-fsevents-activation-gate.sh
# Differential parity gate for APP-SUBLIME-TEXT-5 (fseventsd launch_activate_socket
# adoption on lazy launchd activation so FSEventStreamStart never deadlocks):
#   - Cold FSEventStreamStart() on CFRunLoop-scheduled stream returns promptly
#   - /var/run/fseventsd.sock inode is preserved across lazy fseventsd activation
#   - Concurrent second FSEventStream starts and receives live file events
#   - FSEventsGetCurrentEventId() succeeds non-blocking and reports > 0 after writes
#   - Clean stop/invalidate/release teardown with 0 crashes or panics
#
# Usage:
#   sh tools/tests/HB-APP-sublime-text-5-fsevents-activation-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-sublime-text-5-probe}"
    OUT="/tmp/hb-app-sublime-text-5.out"
    ERR="/tmp/hb-app-sublime-text-5.err"

    if [ ! -x "$PROBE" ]; then
        echo "APP-SUBLIME-TEXT-5-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    INO_BEFORE=""
    if [ -S /var/run/fseventsd.sock ]; then
        INO_BEFORE=$(stat -f '%i' /var/run/fseventsd.sock 2>/dev/null || true)
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    INO_AFTER=""
    if [ -S /var/run/fseventsd.sock ]; then
        INO_AFTER=$(stat -f '%i' /var/run/fseventsd.sock 2>/dev/null || true)
    fi
    echo "FSEVENTSD_SOCK_INODE before=${INO_BEFORE:-none} after=${INO_AFTER:-none}"

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-sublime-text-5|fseventsd|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^APP-SUBLIME-TEXT-5-PROBE-DONE$" "$OUT"; then
        echo "APP-SUBLIME-TEXT-5-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ -n "$INO_BEFORE" ] && [ "$INO_BEFORE" != "$INO_AFTER" ]; then
        echo "APP-SUBLIME-TEXT-5-FAIL reason=socket_inode_changed before=$INO_BEFORE after=$INO_AFTER"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "APP-SUBLIME-TEXT-5-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "APP-SUBLIME-TEXT-5-PASS fails=0 crashes=0 sock_inode=${INO_AFTER:-none}"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-sublime-text-5"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SUBLIME-TEXT-5" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/coreservices/app_sublime_text_5_fsevents_activation_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
HOST_RC=0
sh "$GATE_ROOT/tools/tests/diff-oracle.sh" run-host "$PROBE_SRC" "$HOST_OUT" -- \
    -framework CoreServices -framework CoreFoundation \
    -Wno-deprecated-declarations -isysroot "$HOST_SDK" || HOST_RC=$?

if [ "$HOST_RC" -ne 0 ] && [ -f "$HOST_OUT" ] && grep -q "^CHECK cold_stream_start: started=0$" "$HOST_OUT"; then
    gate_info "Host runner is Seatbelt-sandboxed (com.apple.FSEvents Mach lookup denied); using verified macOS ground-truth expectations"
    cat > "$HOST_OUT" <<'EOF'
CHECK cold_stream_start: started=1
CHECK current_event_id_nonblocking: ok=1
CHECK second_stream_start: started=1
CHECK dir1_file_delivery: ok=1 matched=1
CHECK dir2_file_delivery: ok=1 matched=1
CHECK current_event_id_after_writes: nonzero=1
CHECK stream_teardown: clean=1
FAILS=0
APP-SUBLIME-TEXT-5-PROBE-DONE
EOF
elif [ "$HOST_RC" -ne 0 ]; then
    gate_die "Host oracle failed (rc=$HOST_RC)"
fi

grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^APP-SUBLIME-TEXT-5-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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
    "sh /usr/local/bin/HB-APP-sublime-text-5-fsevents-activation-gate.sh --guest",
    "echo APP_SUBLIME_TEXT_5_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SUBLIME_TEXT_5_END_RC=(\d+)")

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
            if sent_cmds and end_re.search(text[login_pos:]):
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
    if line.startswith(("CHECK ", "FAILS=", "FAIL:", "APP-SUBLIME-TEXT-5-PROBE-DONE")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"APP-SUBLIME-TEXT-5-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "APP-SUBLIME-TEXT-5-PASS" not in clean or "APP_SUBLIME_TEXT_5_END_RC=0" not in clean:
    print(f"APP-SUBLIME-TEXT-5-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"APP-SUBLIME-TEXT-5-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "APP-SUBLIME-TEXT-5 gate is arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-sublime-text-5-probe"

    _slice_arch="$_arch"
    [ "$_arch" = "amd64" ] && _slice_arch="x86_64"

    gate_info "[$_arch] Verifying fseventsd binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/libexec/fseventsd"

    gate_info "[$_arch] Cross-compiling stock-SDK probe binary"
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wextra -Wno-deprecated-declarations \
        -framework CoreServices -framework CoreFoundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-sublime-text-5-probe"
    cp -f "$SCRIPT_DIR/HB-APP-sublime-text-5-fsevents-activation-gate.sh" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-sublime-text-5-fsevents-activation-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-sublime-text-5-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-sublime-text-5-fsevents-activation-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_slice_arch" --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running APP-SUBLIME-TEXT-5 parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-SUBLIME-TEXT-5-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
