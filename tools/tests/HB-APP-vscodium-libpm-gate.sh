#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-vscodium-libpm-gate.sh
# Differential parity gate for APP-VSCODIUM-LIBPM-1
# (/usr/lib/libpmenergy.dylib + /usr/lib/libpmsample.dylib).
#
# Usage:
#   sh tools/tests/HB-APP-vscodium-libpm-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-APP-VSCODIUM-LIBPM-probe}"
    OUT="/tmp/hb-app-vscodium-libpm.out"
    ERR="/tmp/hb-app-vscodium-libpm.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-APP-VSCODIUM-LIBPM-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-VSCODIUM-LIBPM|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-VSCODIUM-LIBPM-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-VSCODIUM-LIBPM-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-VSCODIUM-LIBPM-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-VSCODIUM-LIBPM-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-vscodium-libpm"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-VSCODIUM-LIBPM" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/libpm/app_vscodium_libpm_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -std=c11 -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" -lpmenergy -lpmsample
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-VSCODIUM-LIBPM-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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
    _energy_lib="$1"
    _sample_lib="$2"
    gate_info "Checking all 7 libpmenergy + 22 libpmsample exported symbols"
    /usr/bin/python3 - "$_energy_lib" "$_sample_lib" <<'PY'
import subprocess, sys

energy_lib, sample_lib = sys.argv[1], sys.argv[2]
req_energy = {
    "_pm_energy_impact",
    "_pm_energy_impact_internal",
    "_pm_mach_time_to_ns",
    "_pm_task_add",
    "_pm_task_add_version",
    "_pm_task_subtract",
    "_pm_task_subtract_version",
}
req_sample = {
    "_pm_sample_pid",
    "_pm_sample_pid_version",
    "_pm_sample_task",
    "_pm_sample_task_and_pid",
    "_pm_sample_task_and_pid_version",
    "_pm_sample_task_version",
    "_pm_samples_copy",
    "_pm_samples_copy_version",
    "_pm_samples_delta",
    "_pm_samples_delta_version",
    "_pm_samples_destroy",
    "_pm_samples_destroy_version",
    "_pm_samples_get",
    "_pm_samples_get_version",
    "_pm_samples_init",
    "_pm_samples_init_version",
    "_pm_samples_num_tasks",
    "_pm_samples_num_tasks_version",
    "_pm_samples_sample",
    "_pm_samples_sample_version",
    "_pm_samples_to_array",
    "_pm_samples_to_array_version",
}

def get_exports(path):
    out = subprocess.check_output(["nm", "-gU", path], text=True)
    syms = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3:
            syms.add(parts[-1])
    return syms

e_exp = get_exports(energy_lib)
s_exp = get_exports(sample_lib)

e_miss = sorted(req_energy - e_exp)
s_miss = sorted(req_sample - s_exp)
if e_miss or s_miss:
    print(f"SYMBOL-FAIL: energy_missing={e_miss} sample_missing={s_miss}", file=sys.stderr)
    sys.exit(1)
print(f"SYMBOL-PASS: libpmenergy={len(e_exp)} (7 required), libpmsample={len(s_exp)} (22 required)")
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
    "sh /usr/local/bin/HB-APP-vscodium-libpm-gate.sh --guest",
    "echo APP_VSCODIUM_LIBPM_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_VSCODIUM_LIBPM_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-VSCODIUM-LIBPM-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-VSCODIUM-LIBPM-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-VSCODIUM-LIBPM-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-VSCODIUM-LIBPM-PASS" not in clean or "APP_VSCODIUM_LIBPM_END_RC=0" not in clean:
    print(f"HB-APP-VSCODIUM-LIBPM-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-VSCODIUM-LIBPM-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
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
missing_libs = d.get("missing_libs", {})
bad = [k for k in missing_libs if "libpmenergy" in k or "libpmsample" in k]
if bad:
    print(f"AUDIT-FAIL vscodium: still missing {bad}", file=sys.stderr)
    sys.exit(1)
print(f"AUDIT-PASS vscodium: missing_libs={len(missing_libs)} (0 libpmenergy/libpmsample gaps)")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-VSCODIUM-LIBPM-probe"

    gate_info "[$_arch] Verifying libpmenergy.dylib and libpmsample.dylib hygiene and exports"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/lib/libpmenergy.dylib"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/lib/libpmsample.dylib"
    check_required_symbols "$EDEN_SYSROOT/usr/lib/libpmenergy.dylib" "$EDEN_SYSROOT/usr/lib/libpmsample.dylib"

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
        -lpmenergy -lpmsample \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-LIBPM-probe"
    cp -f "$SCRIPT_DIR/HB-APP-vscodium-libpm-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vscodium-libpm-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-VSCODIUM-LIBPM-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vscodium-libpm-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running libpm parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-VSCODIUM-LIBPM-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
