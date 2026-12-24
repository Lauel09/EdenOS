#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-nsprocessinfo-gate.sh
# Differential parity gate for APP-SHARED-NSPROCESSINFO-1:
#   - NSProcessInfo activity assertions (beginActivityWithOptions:reason:,
#     endActivity:, performActivityWithOptions:reason:usingBlock:)
#   - Thermal & power state (thermalState, isLowPowerModeEnabled, notifications)
#   - Sudden & automatic termination counters and automaticTerminationSupportEnabled
#
# Usage:
#   sh tools/tests/HB-APP-shared-nsprocessinfo-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-shared-nsprocessinfo-probe}"
    OUT="/tmp/hb-app-shared-nsprocessinfo.out"
    ERR="/tmp/hb-app-shared-nsprocessinfo.err"

    if [ ! -x "$PROBE" ]; then
        echo "APP-SHARED-NSPROCESSINFO-1-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    : >"$OUT"
    : >"$ERR"

    RC=0
    "$PROBE" >>"$OUT" 2>>"$ERR" || RC=$?

    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    UNCAUGHT=$(grep -c "EDEN-UNCAUGHT\|unrecognized selector\|NSInvalidAbstractInvocation\|NSUnimplementedMethod" "$ERR" 2>/dev/null || true)

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-shared-nsprocessinfo|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || \
       ! grep -q "^APP-SHARED-NSPROCESSINFO-1-PROBE-DONE$" "$OUT" || \
       grep -q "^FAILS=[1-9]" "$OUT"; then
        echo "APP-SHARED-NSPROCESSINFO-1-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$UNCAUGHT" -ne 0 ]; then
        echo "APP-SHARED-NSPROCESSINFO-1-FAIL reason=stderr_regression uncaught=$UNCAUGHT"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "APP-SHARED-NSPROCESSINFO-1-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "APP-SHARED-NSPROCESSINFO-1-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-shared-nsprocessinfo"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SHARED-NSPROCESSINFO-1" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/foundation/app_shared_nsprocessinfo_test.m"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
HOST_BIN="$GATE_OUT/host_probe"
xcrun clang -isysroot "$HOST_SDK" -Wno-deprecated-declarations -Wno-nonnull \
    -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"

: >"$HOST_OUT"
"$HOST_BIN" >>"$HOST_OUT"
grep -q "^APP-SHARED-NSPROCESSINFO-1-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
if grep -q "^FAILS=[1-9]" "$HOST_OUT"; then
    cat "$HOST_OUT" >&2
    gate_die "Host oracle reported non-zero FAILS"
fi
HOST_CHECKS=$(grep -c "^CHECK " "$HOST_OUT" || true)
gate_info "Host oracle PASS ($HOST_CHECKS CHECK lines, FAILS=0)"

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
    "-nic", "none",
    "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
    "-serial", "stdio",
]

guest_cmds = [
    "sh /usr/local/bin/HB-APP-shared-nsprocessinfo-gate.sh --guest",
    "echo APP_SHARED_NSPROCESSINFO_1_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SHARED_NSPROCESSINFO_1_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "FAILS=", "FAIL:", "APP-SHARED-NSPROCESSINFO-1-PROBE-DONE")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"APP-SHARED-NSPROCESSINFO-1-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "APP-SHARED-NSPROCESSINFO-1-PASS" not in clean or "APP_SHARED_NSPROCESSINFO_1_END_RC=0" not in clean:
    print(f"APP-SHARED-NSPROCESSINFO-1-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"APP-SHARED-NSPROCESSINFO-1-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "APP-SHARED-NSPROCESSINFO-1 gate is arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"
    _sysroot="${EDEN_SYSROOT_OVERRIDE:-$EDEN_SYSROOT}"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-shared-nsprocessinfo-probe"

    _slice_arch="$_arch"
    [ "$_arch" = "amd64" ] && _slice_arch="x86_64"

    gate_info "[$_arch] Verifying Foundation.framework binary hygiene"
    gate_verify_bin "$_arch" "$_sysroot/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"

    gate_info "[$_arch] Cross-compiling stock-SDK probe binary"
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wno-deprecated-declarations -Wno-nonnull \
        -framework Foundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $_sysroot"
    gate_acquire_lock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$_probe_bin" "$_sysroot/usr/local/bin/HB-APP-shared-nsprocessinfo-probe"
    cp -f "$SCRIPT_DIR/HB-APP-shared-nsprocessinfo-gate.sh" "$_sysroot/usr/local/bin/HB-APP-shared-nsprocessinfo-gate.sh"
    chmod +x \
        "$_sysroot/usr/local/bin/HB-APP-shared-nsprocessinfo-probe" \
        "$_sysroot/usr/local/bin/HB-APP-shared-nsprocessinfo-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_slice_arch" --format real \
        --root "$_sysroot" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running APP-SHARED-NSPROCESSINFO-1 probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    sed -E 's/^CHECK ([^: ]+) (.*)$/CHECK \1: \2/' "$HOST_OUT" > "$_outdir/host.norm.out"
    sed -E 's/^CHECK ([^: ]+) (.*)$/CHECK \1: \2/' "$_outdir/eden.out" > "$_outdir/eden.norm.out"
    gate_diff_compare "$_outdir/host.norm.out" "$_outdir/eden.norm.out" "APP-SHARED-NSPROCESSINFO-1-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
