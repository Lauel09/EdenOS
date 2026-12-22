#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-VLC-cfnetwork-gate.sh
# Differential parity gate + EdenOS unit test for APP-VLC-CFNETWORK:
#   - 5 exported kCFStreamSSL* CFStringRef constants:
#       kCFStreamSSLAllowsAnyRoot
#       kCFStreamSSLAllowsExpiredCertificates
#       kCFStreamSSLAllowsExpiredRoots
#       kCFStreamSSLCertificates
#       kCFStreamSSLIsServer
#   - CFNetworkExecuteProxyAutoConfigurationURL:
#       - 100% macOS-clean differential parity (diff-oracle.sh, 0 FREEDOM overrides)
#       - EdenOS unit test for local file:// PAC evaluation & deterministic clientContext release
#
# Usage:
#   sh tools/tests/HB-APP-VLC-cfnetwork-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-VLC-cfnetwork-probe}"
    UNIT="${UNIT:-/usr/local/bin/HB-APP-VLC-cfnetwork-unit}"
    OUT="/tmp/hb-app-vlc-cfnetwork.out"
    ERR="/tmp/hb-app-vlc-cfnetwork.err"
    UOUT="/tmp/hb-app-vlc-cfnetwork-unit.out"
    UERR="/tmp/hb-app-vlc-cfnetwork-unit.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-VLC-CFNETWORK-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi
    if [ ! -x "$UNIT" ]; then
        echo "HB-APP-VLC-CFNETWORK-FAIL reason=missing_unit path=$UNIT"
        exit 1
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    URC=0
    "$UNIT" >"$UOUT" 2>"$UERR" || URC=$?
    cat "$UOUT"
    if [ -s "$UERR" ]; then
        echo "--- UNIT STDERR ---"
        cat "$UERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-VLC-cfnetwork|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-VLC-CFNETWORK-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-VLC-CFNETWORK-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if ! grep -q "^CHECK ssl_allows_any_root: .*ok=1$" "$OUT" || \
       ! grep -q "^CHECK ssl_allows_expired_certs: .*ok=1$" "$OUT" || \
       ! grep -q "^CHECK ssl_allows_expired_roots: .*ok=1$" "$OUT" || \
       ! grep -q "^CHECK ssl_certificates: .*ok=1$" "$OUT" || \
       ! grep -q "^CHECK ssl_is_server: .*ok=1$" "$OUT" || \
       ! grep -q "^CHECK pac_dispatch_and_retain: .*ok=1$" "$OUT" || \
       ! grep -q "^CHECK pac_missing_file_error: .*err=1 proxies_null=1 ok=1$" "$OUT" || \
       ! grep -q "^CHECK pac_cancel_safe: .*ok=1$" "$OUT"; then
        echo "HB-APP-VLC-CFNETWORK-FAIL reason=missing_required_probe_check crashes=$CRASHES"
        exit 1
    fi

    if [ "$URC" -ne 0 ] || ! grep -q "^FAILS=0$" "$UOUT" || ! grep -q "^HB-APP-VLC-CFNETWORK-UNIT-DONE$" "$UOUT"; then
        echo "HB-APP-VLC-CFNETWORK-FAIL reason=unit_failed rc=$URC crashes=$CRASHES"
        exit 1
    fi
    if ! grep -q "^UNIT pac_file_proxy_match: err=0 count=2 p0=kCFProxyTypeHTTP:127\.0\.0\.1:8080 p1=kCFProxyTypeNone ok=1$" "$UOUT" || \
       ! grep -q "^UNIT pac_file_direct_match: err=0 count=1 p0=kCFProxyTypeNone ok=1$" "$UOUT" || \
       ! grep -q "^UNIT pac_client_context_release: retained=1 released=1 ok=1$" "$UOUT"; then
        echo "HB-APP-VLC-CFNETWORK-FAIL reason=missing_required_unit_check crashes=$CRASHES"
        exit 1
    fi

    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-VLC-CFNETWORK-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-VLC-CFNETWORK-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-VLC-CFNETWORK"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-VLC-CFNETWORK" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/cfnetwork/cfnetwork_ssl_pac_test.c"
UNIT_SRC="$GATE_ROOT/tools/tests/unittests/cfnetwork/cfnetwork_pac_freedom_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
[ -f "$UNIT_SRC" ] || gate_die "Missing unit test source: $UNIT_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -isysroot "$HOST_SDK" \
    -Wno-deprecated-declarations -framework CFNetwork -framework CoreFoundation
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-VLC-CFNETWORK-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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
    "sh /usr/local/bin/HB-APP-VLC-cfnetwork-gate.sh --guest",
    "echo APP_VLC_CFN_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_VLC_CFN_END_RC=(\d+)")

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
unit_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-VLC-CFNETWORK-PROBE-DONE")):
        if not any(l == "HB-APP-VLC-CFNETWORK-PROBE-DONE" for l in probe_lines):
            probe_lines.append(line)
    if line.startswith(("UNIT ", "HB-APP-VLC-CFNETWORK-UNIT-DONE")):
        unit_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")
for line in unit_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-VLC-CFNETWORK-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-VLC-CFNETWORK-PASS" not in clean or "APP_VLC_CFN_END_RC=0" not in clean:
    print(f"HB-APP-VLC-CFNETWORK-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-VLC-CFNETWORK-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-VLC-cfnetwork-probe"
    _unit_bin="$_outdir/HB-APP-VLC-cfnetwork-unit"

    gate_info "[$_arch] Verifying CFNetwork binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork"

    gate_info "[$_arch] Cross-compiling stock-SDK probe & unit binaries"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 $_cc_extra -Wno-deprecated-declarations \
        -framework CFNetwork -framework CoreFoundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 $_cc_extra -Wno-deprecated-declarations \
        -framework CFNetwork -framework CoreFoundation \
        "$UNIT_SRC" -o "$_unit_bin"
    gate_verify_bin "$_arch" "$_unit_bin"

    gate_info "[$_arch] Staging probe, unit test & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-VLC-cfnetwork-probe"
    cp -f "$_unit_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-VLC-cfnetwork-unit"
    cp -f "$SCRIPT_DIR/HB-APP-VLC-cfnetwork-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-VLC-cfnetwork-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-VLC-cfnetwork-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-VLC-cfnetwork-unit" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-VLC-cfnetwork-gate.sh"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=180
    [ "$_arch" = "amd64" ] && _timeout=360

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

    gate_info "[$_arch] Booting QEMU and running CFNetwork parity probe + unit test"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-VLC-CFNETWORK-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
