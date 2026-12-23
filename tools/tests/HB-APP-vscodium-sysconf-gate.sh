#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-vscodium-sysconf-gate.sh
# Differential parity gate for APP-VSCODIUM-SYSCONF-1 (SystemConfiguration + audit_real_apps.py).
#
# Usage:
#   sh tools/tests/HB-APP-vscodium-sysconf-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-APP-VSCODIUM-SYSCONF-probe}"
    OUT="/tmp/hb-app-vscodium-sysconf.out"
    ERR="/tmp/hb-app-vscodium-sysconf.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-APP-VSCODIUM-SYSCONF-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
        exit 1
    fi

    # Wait briefly for configd to register its bootstrap service on cold boot
    w=0
    while [ "$w" -lt 20 ]; do
        if ps -axo args 2>/dev/null | grep -v grep | grep -q "/usr/libexec/configd"; then
            break
        fi
        sleep 0.5
        w=$((w + 1))
    done

    RC=0
    "$PARITY_PROBE" >"$OUT" 2>"$ERR" || RC=$?
    echo ""
    echo "--- PARITY BEGIN ---"
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PARITY STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-VSCODIUM-SYSCONF|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-VSCODIUM-SYSCONF-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-VSCODIUM-SYSCONF-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    for req in \
        "^CHECK key_value: UseSessionKeys$" \
        "^CHECK create_session_keys_true: 1$" \
        "^CHECK create_session_keys_false: 1$" \
        "^CHECK invalid_nondict_rejected: 1$" \
        "^CHECK invalid_nonbool_rejected: 1$" \
        "^CHECK session_add_copy_set_remove: 1$"; do
        if ! grep -q "$req" "$OUT"; then
            echo "HB-APP-VSCODIUM-SYSCONF-FAIL reason=missing_required_check check=$req"
            exit 1
        fi
    done
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-VSCODIUM-SYSCONF-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-VSCODIUM-SYSCONF-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-vscodium-sysconf"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-VSCODIUM-SYSCONF" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/systemconfiguration/app_vscodium_sysconf_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" -framework SystemConfiguration -framework CoreFoundation
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-VSCODIUM-SYSCONF-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

# 2. Verify audit_real_apps.py parse_load_commands() on a Mach-O path ending in (GPU)
gate_info "Verifying audit_real_apps.py parse_load_commands() on (GPU) Mach-O path"
/usr/bin/python3 - "$GATE_ROOT" "$HOST_SDK" "$PROBE_SRC" <<'PY'
import importlib.util
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

gate_root = Path(sys.argv[1])
host_sdk = sys.argv[2]
probe_src = sys.argv[3]

audit_mod_path = gate_root / "tools" / "tests" / "desktop-e2e" / "audit_real_apps.py"
spec = importlib.util.spec_from_file_location("audit_real_apps", audit_mod_path)
mod = importlib.util.module_from_spec(spec)
assert spec.loader is not None
spec.loader.exec_module(mod)

with tempfile.TemporaryDirectory(prefix="eden_otool_gpu_test_") as td:
    gpu_bin = Path(td) / "VSCodium Helper (GPU)"
    subprocess.run(
        [
            "xcrun", "clang", "-arch", "arm64", "-isysroot", host_sdk,
            "-framework", "SystemConfiguration", "-framework", "CoreFoundation",
            probe_src, "-o", str(gpu_bin),
        ],
        check=True,
    )
    lc = mod.parse_load_commands(gpu_bin, "arm64")
    loads = lc.get("load", [])
    if not loads:
        print(f"PARSE-LOAD-COMMANDS-FAIL: empty load commands for {gpu_bin}", file=sys.stderr)
        sys.exit(1)
    if not any("SystemConfiguration" in x for x in loads):
        print(f"PARSE-LOAD-COMMANDS-FAIL: SystemConfiguration missing from {loads}", file=sys.stderr)
        sys.exit(1)
    print(f"PARSE-LOAD-COMMANDS-PASS (GPU) loads={len(loads)}")
PY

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
        gate_die "HB-APP-vscodium-sysconf-gate.sh supports arm64 HVF only (got $_arch)"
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

guest_cmds = [
    "sh /usr/local/bin/HB-APP-vscodium-sysconf-gate.sh --guest",
    "echo APP_VSCODIUM_SYSCONF_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_VSCODIUM_SYSCONF_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-VSCODIUM-SYSCONF-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-VSCODIUM-SYSCONF-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-VSCODIUM-SYSCONF-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-VSCODIUM-SYSCONF-PASS" not in clean or "APP_VSCODIUM_SYSCONF_END_RC=0" not in clean:
    print(f"HB-APP-VSCODIUM-SYSCONF-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-VSCODIUM-SYSCONF-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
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
    gate_info "[$_arch] Running vscodium static audit"
    /usr/bin/python3 "$_scoreboard" audit --app vscodium || true
    /usr/bin/python3 - "$_audit_dir" <<'PY'
import json, os, sys

audit_dir = sys.argv[1]
with open(os.path.join(audit_dir, "vscodium.json")) as f:
    d = json.load(f)

mbl = d.get("missing_by_library", {})
for fw in ("SystemConfiguration", "libSystem", "Electron Framework", "libsandbox"):
    syms = mbl.get(fw, [])
    if syms:
        print(f"AUDIT-FAIL vscodium: missing {fw} syms ({len(syms)})={syms[:5]}", file=sys.stderr)
        sys.exit(1)

print("AUDIT-PASS vscodium=(0 SystemConfiguration, 0 libSystem, 0 Electron Framework, 0 libsandbox gaps)")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "HB-APP-vscodium-sysconf-gate.sh supports arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-VSCODIUM-SYSCONF-probe"
    _sc_bin="$EDEN_SYSROOT/System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration"

    _slice_arch="$_arch"
    [ "$_arch" = "amd64" ] && _slice_arch="x86_64"

    gate_info "[$_arch] Verifying SystemConfiguration.framework binary hygiene & export"
    gate_verify_bin "$_arch" "$_sc_bin"
    nm -gU "$_sc_bin" | grep -q "_kSCDynamicStoreUseSessionKeys" || gate_die "Missing _kSCDynamicStoreUseSessionKeys in nm -gU"
    dyld_info -arch "$_slice_arch" -exports "$_sc_bin" | grep -q "_kSCDynamicStoreUseSessionKeys" || gate_die "Missing _kSCDynamicStoreUseSessionKeys in dyld_info"

    gate_info "[$_arch] Cross-compiling stock-SDK parity probe"
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wextra -Wno-deprecated-declarations \
        -framework SystemConfiguration -framework CoreFoundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-SYSCONF-probe"
    cp -f "$SCRIPT_DIR/HB-APP-vscodium-sysconf-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vscodium-sysconf-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-SYSCONF-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vscodium-sysconf-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_slice_arch" --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running SystemConfiguration parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-VSCODIUM-SYSCONF-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
