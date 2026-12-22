#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-FND-corelocation-gate.sh
# Differential parity + privacy gate for FND-CORELOCATION-1 (CoreLocation.framework).
#
# Usage:
#   sh tools/tests/HB-FND-corelocation-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-FND-CORELOCATION-probe}"
    PRIVACY_PROBE="${PRIVACY_PROBE:-/usr/local/bin/HB-FND-CORELOCATION-privacy}"
    OUT="/tmp/hb-fnd-corelocation.out"
    ERR="/tmp/hb-fnd-corelocation.err"
    POUT="/tmp/hb-fnd-corelocation-privacy.out"
    PERR="/tmp/hb-fnd-corelocation-privacy.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-FND-CORELOCATION-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
        exit 1
    fi
    if [ ! -x "$PRIVACY_PROBE" ]; then
        echo "HB-FND-CORELOCATION-FAIL reason=missing_privacy_probe path=$PRIVACY_PROBE"
        exit 1
    fi

    RC=0
    "$PARITY_PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PARITY STDERR ---"
        cat "$ERR"
    fi

    PRC=0
    "$PRIVACY_PROBE" >"$POUT" 2>"$PERR" || PRC=$?
    cat "$POUT"
    if [ -s "$PERR" ]; then
        echo "--- PRIVACY STDERR ---"
        cat "$PERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-FND-CORELOCATION|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-FND-CORELOCATION-PROBE-DONE$" "$OUT"; then
        echo "HB-FND-CORELOCATION-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$PRC" -ne 0 ] || ! grep -q "^FAILS=0$" "$POUT" || ! grep -q "^HB-FND-CORELOCATION-PRIVACY-DONE$" "$POUT"; then
        echo "HB-FND-CORELOCATION-FAIL reason=privacy_probe_failed rc=$PRC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-FND-CORELOCATION-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-FND-CORELOCATION-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-FND-CORELOCATION"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "FND-CORELOCATION" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/corelocation/corelocation_parity_test.m"
PRIVACY_SRC="$GATE_ROOT/tools/tests/unittests/corelocation/corelocation_privacy_test.m"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"
[ -f "$PRIVACY_SRC" ] || gate_die "Missing privacy probe source: $PRIVACY_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -fobjc-arc -Wall -Wextra -isysroot "$HOST_SDK" \
    -framework CoreLocation -framework Foundation
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-FND-CORELOCATION-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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
    "sh /usr/local/bin/HB-FND-corelocation-gate.sh --guest",
    "echo FND_CORELOCATION_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"FND_CORELOCATION_END_RC=(\d+)")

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

# Extract only parity probe output (up through HB-FND-CORELOCATION-PROBE-DONE) for diff-oracle
parity_lines = []
in_privacy = False
for line in clean.splitlines():
    if line.startswith("CHECK privacy."):
        in_privacy = True
    if not in_privacy and line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-FND-CORELOCATION-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-FND-CORELOCATION-PROBE-DONE":
            in_privacy = True
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-FND-CORELOCATION-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-FND-CORELOCATION-PASS" not in clean or "FND_CORELOCATION_END_RC=0" not in clean:
    print(f"HB-FND-CORELOCATION-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-FND-CORELOCATION-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

check_app_audit() {
    _arch="$1"
    _audit_dir="$GATE_ROOT/../build/app-corpus/audit-$_arch"
    _scoreboard="$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py"
    if [ ! -f "$_scoreboard" ] || [ ! -d "$_audit_dir" ]; then
        gate_info "[$_arch] Skipping static app audit (scoreboard or audit dir unavailable)"
        return 0
    fi
    gate_info "[$_arch] Running firefox/iterm2/vscodium static audit"
    for _app in firefox iterm2 vscodium; do
        /usr/bin/python3 "$_scoreboard" audit --app "$_app" || true
    done
    /usr/bin/python3 - "$_audit_dir" <<'PY'
import json, os, sys

audit_dir = sys.argv[1]
for app in ("firefox", "iterm2", "vscodium"):
    with open(os.path.join(audit_dir, f"{app}.json")) as f:
        d = json.load(f)
    bad_libs = [k for k in d.get("missing_libs", {}) if "CoreLocation.framework" in k]
    if bad_libs:
        print(f"AUDIT-FAIL {app}: missing CoreLocation libs={bad_libs}", file=sys.stderr)
        sys.exit(1)
    cl_syms = d.get("missing_by_library", {}).get("CoreLocation", [])
    if cl_syms:
        print(f"AUDIT-FAIL {app}: missing CoreLocation syms={cl_syms}", file=sys.stderr)
        sys.exit(1)

print("AUDIT-PASS firefox=(0 CoreLocation gaps) iterm2=(0 CoreLocation gaps) vscodium=(0 CoreLocation gaps)")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-FND-CORELOCATION-probe"
    _privacy_bin="$_outdir/HB-FND-CORELOCATION-privacy"

    gate_info "[$_arch] Verifying CoreLocation.framework binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreLocation.framework/Versions/A/CoreLocation"

    gate_info "[$_arch] Cross-compiling stock-SDK parity and privacy probes"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -fobjc-arc -O2 -Wall -Wextra $_cc_extra \
        -framework CoreLocation -framework Foundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -fobjc-arc -O2 -Wall -Wextra $_cc_extra \
        -framework CoreLocation -framework CoreFoundation -framework Foundation \
        "$PRIVACY_SRC" -o "$_privacy_bin"
    gate_verify_bin "$_arch" "$_privacy_bin"

    gate_info "[$_arch] Staging probes & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-FND-CORELOCATION-probe"
    cp -f "$_privacy_bin" "$EDEN_SYSROOT/usr/local/bin/HB-FND-CORELOCATION-privacy"
    cp -f "$SCRIPT_DIR/HB-FND-corelocation-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-FND-corelocation-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-FND-CORELOCATION-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-FND-CORELOCATION-privacy" \
        "$EDEN_SYSROOT/usr/local/bin/HB-FND-corelocation-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running CoreLocation parity + privacy probes"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "FND-CORELOCATION-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
