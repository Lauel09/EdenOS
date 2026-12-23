#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-VSCODIUM-sandbox-gate.sh
# Differential parity + FREEDOM policy gate for APP-VSCODIUM-SANDBOX-1
# (/usr/lib/libsandbox.1.dylib).
#
# Usage:
#   sh tools/tests/HB-APP-VSCODIUM-sandbox-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-APP-VSCODIUM-SANDBOX-probe}"
    FREEDOM_TEST="${FREEDOM_TEST:-/usr/local/bin/HB-APP-VSCODIUM-SANDBOX-freedom}"
    OUT="/tmp/hb-app-vscodium-sandbox.out"
    ERR="/tmp/hb-app-vscodium-sandbox.err"
    FOUT="/tmp/hb-app-vscodium-sandbox-freedom.out"
    FERR="/tmp/hb-app-vscodium-sandbox-freedom.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-APP-VSCODIUM-SANDBOX-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
        exit 1
    fi
    if [ ! -x "$FREEDOM_TEST" ]; then
        echo "HB-APP-VSCODIUM-SANDBOX-FAIL reason=missing_freedom_test path=$FREEDOM_TEST"
        exit 1
    fi

    RC=0
    "$PARITY_PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PARITY STDERR ---"
        cat "$ERR"
    fi

    FRC=0
    "$FREEDOM_TEST" >"$FOUT" 2>"$FERR" || FRC=$?
    cat "$FOUT"
    if [ -s "$FERR" ]; then
        echo "--- FREEDOM STDERR ---"
        cat "$FERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-VSCODIUM-SANDBOX|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-VSCODIUM-SANDBOX-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-VSCODIUM-SANDBOX-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$FRC" -ne 0 ] || ! grep -q "^FREEDOM-FAILS=0$" "$FOUT" || ! grep -q "^HB-APP-VSCODIUM-SANDBOX-FREEDOM-DONE$" "$FOUT"; then
        echo "HB-APP-VSCODIUM-SANDBOX-FAIL reason=freedom_test_failed rc=$FRC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-VSCODIUM-SANDBOX-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-VSCODIUM-SANDBOX-PASS fails=0 freedom_fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-VSCODIUM-SANDBOX"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-VSCODIUM-SANDBOX" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/libsandbox/vscodium_sandbox_test.c"
FREEDOM_SRC="$GATE_ROOT/tools/tests/unittests/libsandbox/vscodium_sandbox_freedom_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"
[ -f "$FREEDOM_SRC" ] || gate_die "Missing freedom test source: $FREEDOM_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -std=c11 -Wall -Wextra \
    -isysroot "$HOST_SDK" -lsandbox
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-VSCODIUM-SANDBOX-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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

check_required_symbols() {
    _lib="$1"
    _link="$2"
    [ -L "$_link" ] || gate_die "Missing libsandbox.dylib symlink: $_link"
    gate_info "Checking all 7 required vscodium + iterm2 libsandbox symbols in $_lib"
    /usr/bin/python3 - "$_lib" <<'PY'
import subprocess, sys

lib = sys.argv[1]
required = {
    "_sandbox_create_params",
    "_sandbox_set_param",
    "_sandbox_compile_string",
    "_sandbox_apply",
    "_sandbox_apply_container",
    "_sandbox_free_profile",
    "_sandbox_free_params",
}

out = subprocess.check_output(["nm", "-gU", lib], text=True)
exported = set()
for line in out.splitlines():
    parts = line.split()
    if len(parts) >= 3:
        exported.add(parts[-1])

missing = sorted(required - exported)
if missing:
    print(f"SYMBOL-FAIL: {len(missing)} required libsandbox symbols missing: {missing}", file=sys.stderr)
    sys.exit(1)
print(f"SYMBOL-PASS: all {len(required)} required vscodium + iterm2 symbols exported by {lib}")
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
    "sh /usr/local/bin/HB-APP-VSCODIUM-sandbox-gate.sh --guest",
    "echo APP_VSCODIUM_SANDBOX_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_VSCODIUM_SANDBOX_END_RC=(\d+)")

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
freedom_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-VSCODIUM-SANDBOX-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-VSCODIUM-SANDBOX-PROBE-DONE":
            break
for line in clean.splitlines():
    if line.startswith(("FREEDOM-CHECK ", "FREEDOM-CHECKS=", "FREEDOM-FAILS=", "HB-APP-VSCODIUM-SANDBOX-FREEDOM-DONE")):
        freedom_lines.append(line)
        if line == "HB-APP-VSCODIUM-SANDBOX-FREEDOM-DONE":
            break

with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")
for line in freedom_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-VSCODIUM-SANDBOX-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-VSCODIUM-SANDBOX-PASS" not in clean or "APP_VSCODIUM_SANDBOX_END_RC=0" not in clean:
    print(f"HB-APP-VSCODIUM-SANDBOX-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-VSCODIUM-SANDBOX-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

check_app_audit() {
    _arch="$1"
    _sysroot="$2"
    _audit_dir="$GATE_ROOT/../build/app-corpus/audit-$_arch"
    _scoreboard="$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py"
    _vsc_bundle="$GATE_ROOT/../build/app-corpus/apps/vscodium/VSCodium.app"
    _iterm_bundle="$GATE_ROOT/../build/app-corpus/apps/iterm2/iTerm.app"
    if [ ! -f "$_scoreboard" ] || [ ! -d "$_audit_dir" ]; then
        gate_info "[$_arch] Skipping static app audit (scoreboard or audit dir unavailable)"
        return 0
    fi
    gate_info "[$_arch] Running vscodium + iterm2 static audit"
    /usr/bin/python3 "$_scoreboard" audit --arch "$_arch" --sysroot "$_sysroot" --app vscodium || true
    /usr/bin/python3 "$_scoreboard" audit --arch "$_arch" --sysroot "$_sysroot" --app iterm2 || true
    /usr/bin/python3 - "$_audit_dir" "$_sysroot/usr/lib/libsandbox.1.dylib" "$_vsc_bundle" "$_iterm_bundle" <<'PY'
import json, os, re, subprocess, sys
from pathlib import Path

audit_dir, lib_path, vsc_bundle, iterm_bundle = sys.argv[1:5]

exported = set()
for line in subprocess.check_output(["nm", "-gU", lib_path], text=True).splitlines():
    parts = line.split()
    if len(parts) >= 3:
        exported.add(parts[-1])

imp_re = re.compile(r"^\s*0x[0-9a-fA-F]+\s+(\S+)\s+\(from libsandbox\)")

for app_id, bundle_path, check_json_syms in [
    ("vscodium", vsc_bundle, False),
    ("iterm2", iterm_bundle, True),
]:
    json_path = os.path.join(audit_dir, f"{app_id}.json")
    if os.path.isfile(json_path):
        with open(json_path) as f:
            d = json.load(f)
        bad_libs = [k for k in d.get("missing_libs", {}) if "libsandbox" in k]
        if bad_libs:
            print(f"AUDIT-FAIL {app_id}: missing libsandbox libs={bad_libs}", file=sys.stderr)
            sys.exit(1)
        if check_json_syms:
            bad_syms = d.get("missing_by_library", {}).get("libsandbox", [])
            if bad_syms:
                print(f"AUDIT-FAIL {app_id}: scoreboard missing libsandbox syms={bad_syms}", file=sys.stderr)
                sys.exit(1)

    # Verify every (from libsandbox) import across ALL Mach-O binaries
    # using dyld_info (handles helper names containing parentheses cleanly).
    imported = set()
    bundle = Path(bundle_path)
    if bundle.is_dir():
        for p in sorted(bundle.rglob("*")):
            if not p.is_file() or p.is_symlink():
                continue
            with open(p, "rb") as f:
                magic = f.read(4)
            if magic not in {b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf"}:
                continue
            out = subprocess.run(["dyld_info", "-imports", str(p)],
                                 capture_output=True, text=True).stdout
            for line in out.splitlines():
                m = imp_re.match(line)
                if m:
                    imported.add(m.group(1))

    missing = sorted(imported - exported)
    if missing:
        print(f"AUDIT-FAIL {app_id}: unresolved libsandbox imports={missing}", file=sys.stderr)
        sys.exit(1)

    print(f"AUDIT-PASS {app_id}=(0 libsandbox library gaps, 0/{len(imported)} libsandbox symbol gaps)")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-VSCODIUM-SANDBOX-probe"
    _freedom_bin="$_outdir/HB-APP-VSCODIUM-SANDBOX-freedom"

    gate_info "[$_arch] Verifying libsandbox.1.dylib binary hygiene and required symbols"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/lib/libsandbox.1.dylib"
    check_required_symbols "$EDEN_SYSROOT/usr/lib/libsandbox.1.dylib" "$EDEN_SYSROOT/usr/lib/libsandbox.dylib"

    gate_info "[$_arch] Cross-compiling stock-SDK parity probe and EdenOS FREEDOM test"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -std=c11 -O2 -Wall -Wextra $_cc_extra \
        -lsandbox \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -std=c11 -O2 -Wall -Wextra $_cc_extra \
        -I"$GATE_ROOT/Libraries/libsandbox" \
        -lsandbox \
        "$FREEDOM_SRC" -o "$_freedom_bin"
    gate_verify_bin "$_arch" "$_freedom_bin"

    gate_info "[$_arch] Staging probes & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-SANDBOX-probe"
    cp -f "$_freedom_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-SANDBOX-freedom"
    cp -f "$SCRIPT_DIR/HB-APP-VSCODIUM-sandbox-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-sandbox-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-SANDBOX-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-SANDBOX-freedom" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-sandbox-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running libsandbox parity + FREEDOM tests"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-VSCODIUM-SANDBOX-$_arch"
    check_app_audit "$_arch" "$EDEN_SYSROOT"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
