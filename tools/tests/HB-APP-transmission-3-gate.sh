#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-transmission-3-gate.sh
# Differential parity gate for APP-TRANSMISSION-3 (Transmission 4.1.5 tr_sessionInit fix):
#   - launch_activate_socket() in libxpc.dylib (ESRCH when unmanaged; adopts launchd
#     listening FDs when invoked by a launchd-activated daemon).
#   - mDNSResponder on-demand launchd socket adoption (preserves /var/run/mDNSResponder
#     inode across cold activation; eliminates 60s DNSSD_CLIENT_TIMEOUT stall).
#   - Worker-thread DNSServiceCreateConnection + getaddrinfo with pthread_cond_wait handoff.
#
# Usage:
#   sh tools/tests/HB-APP-transmission-3-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-transmission-3-probe}"
    OUT="/tmp/hb-app-transmission-3.out"
    ERR="/tmp/hb-app-transmission-3.err"
    DNSSD_OUT="/tmp/hb-app-transmission-3-dnssd.out"
    DNSSD_ERR="/tmp/hb-app-transmission-3-dnssd.err"

    if [ ! -x "$PROBE" ]; then
        echo "APP-TRANSMISSION-3-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    INODE_BEFORE=$(stat -f %i /var/run/mDNSResponder 2>/dev/null || echo "missing")

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    DNSSD_RC=0
    "$PROBE" --check-dnssd >"$DNSSD_OUT" 2>"$DNSSD_ERR" || DNSSD_RC=$?
    sed 's/^/GUEST_DNSSD /' "$DNSSD_OUT"
    if [ -s "$DNSSD_ERR" ]; then
        echo "--- DNSSD STDERR ---"
        cat "$DNSSD_ERR"
    fi

    INODE_AFTER=$(stat -f %i /var/run/mDNSResponder 2>/dev/null || echo "missing")
    echo "MDNS_SOCKET_INODE before=$INODE_BEFORE after=$INODE_AFTER"

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-transmission-3|mDNSResponder|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^APP-TRANSMISSION-3-PROBE-DONE$" "$OUT"; then
        echo "APP-TRANSMISSION-3-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$DNSSD_RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$DNSSD_OUT" || ! grep -q "^CHECK dnssd_create_connection_fast: OK$" "$DNSSD_OUT"; then
        echo "APP-TRANSMISSION-3-FAIL reason=dnssd_activation_failed rc=$DNSSD_RC"
        exit 1
    fi
    if [ "$INODE_BEFORE" = "missing" ] || [ "$INODE_BEFORE" != "$INODE_AFTER" ]; then
        echo "APP-TRANSMISSION-3-FAIL reason=mdns_socket_unlinked before=$INODE_BEFORE after=$INODE_AFTER"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "APP-TRANSMISSION-3-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "APP-TRANSMISSION-3-PASS fails=0 crashes=0 inode=$INODE_AFTER"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-transmission-3"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-TRANSMISSION-3" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/posix/app_transmission_3_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -isysroot "$HOST_SDK" -framework Foundation -framework CoreFoundation
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^APP-TRANSMISSION-3-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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
    "-netdev", "user,id=net0",
    "-device", "virtio-net-device,netdev=net0",
    "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
    "-serial", "stdio",
]

guest_cmds = [
    "sh /usr/local/bin/HB-APP-transmission-3-gate.sh --guest",
    "printf 'APP_TRANSMISSION_3_END_RC=%s\\n' \"$?\"",
]

def send_line(proc, line):
    data = (line + "\n").encode("utf-8")
    for i in range(0, len(data), 10):
        proc.stdin.write(data[i:i+10])
        proc.stdin.flush()
        time.sleep(0.02)

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"^APP_TRANSMISSION_3_END_RC=(\d+)$", re.M)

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
                send_line(proc, "root")
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]):
                sent_cmds = True
                time.sleep(0.8)
                for c in guest_cmds:
                    send_line(proc, c)
                    time.sleep(0.3)
            if sent_cmds and end_re.search(text[login_pos:].replace("\r", "")):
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
    if line.startswith(("CHECK ", "FAILS=", "FAIL:", "APP-TRANSMISSION-3-PROBE-DONE")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"APP-TRANSMISSION-3-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "APP-TRANSMISSION-3-PASS" not in clean or "APP_TRANSMISSION_3_END_RC=0" not in clean:
    print(f"APP-TRANSMISSION-3-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"APP-TRANSMISSION-3-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "APP-TRANSMISSION-3 gate is arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-transmission-3-probe"

    _slice_arch="$_arch"
    [ "$_arch" = "amd64" ] && _slice_arch="x86_64"

    gate_info "[$_arch] Verifying libxpc.dylib, mDNSResponder & Foundation binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/lib/system/libxpc.dylib"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/sbin/mDNSResponder"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"

    gate_info "[$_arch] Cross-compiling stock-SDK probe binary"
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -framework Foundation -framework CoreFoundation \
        -O2 "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-transmission-3-probe"
    cp -f "$SCRIPT_DIR/HB-APP-transmission-3-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-transmission-3-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-transmission-3-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-transmission-3-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_slice_arch" --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running APP-TRANSMISSION-3 parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-TRANSMISSION-3-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
