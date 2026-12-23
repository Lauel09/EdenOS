#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-iterm2-aprutil-gate.sh
# Differential parity gate for APP-ITERM2-APRUTIL-1
# (/usr/lib/libaprutil-1.0.dylib + /usr/lib/libaprutil-1.dylib + /usr/include/apr-1/apr_base64.h).
#
# Usage:
#   sh tools/tests/HB-APP-iterm2-aprutil-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-APP-ITERM2-APRUTIL-probe}"
    OUT="/tmp/hb-app-iterm2-aprutil.out"
    ERR="/tmp/hb-app-iterm2-aprutil.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-APP-ITERM2-APRUTIL-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
        exit 1
    fi

    RC=0
    "$PARITY_PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PARITY STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-ITERM2-APRUTIL|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-ITERM2-APRUTIL-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-ITERM2-APRUTIL-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-ITERM2-APRUTIL-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-ITERM2-APRUTIL-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-iterm2-aprutil"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-ITERM2-APRUTIL" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/libaprutil/app_iterm2_aprutil_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -std=c11 -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" -laprutil-1
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-ITERM2-APRUTIL-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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

check_abi_and_symbols() {
    _lib="$1"
    _symlink="$2"
    _hdr="$3"
    gate_info "Checking libaprutil-1.0.dylib ABI, symlink, header, and 6 exported symbols"
    [ -L "$_symlink" ] || gate_die "Missing libaprutil-1.dylib symlink: $_symlink"
    [ -f "$_hdr" ] || gate_die "Missing apr_base64.h header: $_hdr"
    /usr/bin/python3 - "$_lib" <<'PY'
import re, subprocess, sys

lib = sys.argv[1]
id_out = subprocess.check_output(["otool", "-D", lib], text=True)
if "/usr/lib/libaprutil-1.0.dylib" not in id_out:
    print(f"ABI-FAIL: unexpected install_name:\n{id_out}", file=sys.stderr)
    sys.exit(1)

ot_out = subprocess.check_output(["otool", "-L", lib], text=True)
if "compatibility version 4.0.0" not in ot_out or "current version 4.0.0" not in ot_out:
    print(f"ABI-FAIL: expected compat/current version 4.0.0:\n{ot_out}", file=sys.stderr)
    sys.exit(1)

req = {
    "_apr_base64_decode",
    "_apr_base64_decode_binary",
    "_apr_base64_decode_len",
    "_apr_base64_encode",
    "_apr_base64_encode_binary",
    "_apr_base64_encode_len",
}
nm_out = subprocess.check_output(["nm", "-gU", lib], text=True)
exp = set()
for line in nm_out.splitlines():
    parts = line.split()
    if len(parts) >= 3:
        exp.add(parts[-1])

miss = sorted(req - exp)
if miss:
    print(f"SYMBOL-FAIL: missing={miss}", file=sys.stderr)
    sys.exit(1)
print(f"ABI-SYMBOL-PASS: install_name=/usr/lib/libaprutil-1.0.dylib version=4.0.0/4.0.0 exports={len(exp)} (6 required)")
PY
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
    "sh /usr/local/bin/HB-APP-iterm2-aprutil-gate.sh --guest",
    "echo APP_ITERM2_APRUTIL_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_ITERM2_APRUTIL_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-ITERM2-APRUTIL-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-ITERM2-APRUTIL-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-ITERM2-APRUTIL-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-ITERM2-APRUTIL-PASS" not in clean or "APP_ITERM2_APRUTIL_END_RC=0" not in clean:
    print(f"HB-APP-ITERM2-APRUTIL-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-ITERM2-APRUTIL-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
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
    gate_info "[$_arch] Running iterm2 static audit"
    /usr/bin/python3 "$_scoreboard" audit --app iterm2 || true
    /usr/bin/python3 - "$_audit_dir" <<'PY'
import json, os, sys

audit_dir = sys.argv[1]
with open(os.path.join(audit_dir, "iterm2.json")) as f:
    d = json.load(f)
missing_libs = d.get("missing_libs", {})
missing_by_lib = d.get("missing_by_library", {})
bad_libs = [k for k in missing_libs if "libaprutil" in k]
bad_syms = [k for k in missing_by_lib if "libaprutil" in k]
if bad_libs or bad_syms:
    print(f"AUDIT-FAIL iterm2: still missing libs={bad_libs} syms={bad_syms}", file=sys.stderr)
    sys.exit(1)
print(f"AUDIT-PASS iterm2: missing_libs={len(missing_libs)} (0 libaprutil gaps, 0 libaprutil-1 missing symbols)")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-ITERM2-APRUTIL-probe"

    gate_info "[$_arch] Verifying libaprutil-1.0.dylib hygiene, ABI, and exports"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/lib/libaprutil-1.0.dylib"
    check_abi_and_symbols \
        "$EDEN_SYSROOT/usr/lib/libaprutil-1.0.dylib" \
        "$EDEN_SYSROOT/usr/lib/libaprutil-1.dylib" \
        "$EDEN_SYSROOT/usr/include/apr-1/apr_base64.h"

    gate_info "[$_arch] Cross-compiling parity probe against EdenOS sysroot"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    "$GATE_TC/usr/bin/clang" -target "$EDEN_TRIPLE" -arch "$_slice_arch" \
        -mmacosx-version-min=10.15 -isysroot "$EDEN_SDK" \
        -std=c11 -O2 -Wall -Wextra -Wno-deprecated-declarations $_cc_extra \
        --ld-path="$GATE_TC/usr/bin/ld64" \
        -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SDK/usr/lib" \
        -laprutil-1 \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-ITERM2-APRUTIL-probe"
    cp -f "$SCRIPT_DIR/HB-APP-iterm2-aprutil-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-iterm2-aprutil-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-ITERM2-APRUTIL-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-iterm2-aprutil-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running libaprutil parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-ITERM2-APRUTIL-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
