#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-iosurface-gate.sh
# Differential parity gate for APP-SHARED-IOSURFACE-1:
#   Full macOS-clean IOSurface parity across:
#     - IOSurfaceCreate & validation (single-plane BGRA/RGBA, multi-plane NV12 420v/420f,
#       invalid/zero-dimension/NULL-dict rejection)
#     - Plane & geometry getters (GetPlaneCount, GetWidth/Height/BytesPerRow/BytesPerElement/
#       AllocSize/PixelFormat/ID, *OfPlane, GetBaseAddressOfPlane, non-overlapping planes, OOB)
#     - IOSurfaceLock / IOSurfaceUnlock & seed (ReadOnly vs RW, seed out-param, nested balance)
#     - Use-count & purgeable (IsInUse, Increment/DecrementUseCount, underflow clamping,
#       SetPurgeable NonVolatile/Volatile/Empty/KeepCurrent + oldState)
#     - Lookup & Mach port sharing (IOSurfaceLookup, IOSurfaceCreateMachPort ->
#       IOSurfaceLookupFromMachPort, shared backing bytes, 0/invalid ID & MACH_PORT_NULL)
#     - Attachments & property limits (SetValue/CopyValue/RemoveValue/SetValues/CopyAllValues/
#       RemoveAllValues, AlignProperty, GetPropertyAlignment, GetPropertyMaximum, GetTypeID)
#
# Usage:
#   sh tools/tests/HB-APP-shared-iosurface-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-shared-iosurface-probe}"
    OUT="/tmp/hb-app-shared-iosurface.out"
    ERR="/tmp/hb-app-shared-iosurface.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-SHARED-IOSURFACE-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-shared-iosurface|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-SHARED-IOSURFACE-DONE$" "$OUT"; then
        echo "HB-APP-SHARED-IOSURFACE-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi

    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-SHARED-IOSURFACE-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-SHARED-IOSURFACE-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SHARED-IOSURFACE-1"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SHARED-IOSURFACE-1" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/iosurface/app_shared_iosurface_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Compiling host macOS differential oracle"
HOST_BIN="$GATE_OUT/host-probe"
mkdir -p "$GATE_OUT"
xcrun clang -std=c11 -O2 -Wall -Wextra -Wno-deprecated-declarations -isysroot "$HOST_SDK" \
    -framework CoreFoundation -framework IOSurface "$PROBE_SRC" -o "$HOST_BIN"

HOST_ORACLE_OK=0
HOST_RC=0
"$HOST_BIN" >"$HOST_OUT" 2>"$GATE_OUT/host.err" || HOST_RC=$?
if [ "$HOST_RC" -eq 0 ] && grep -q "^FAILS=0$" "$HOST_OUT" && grep -q "^HB-APP-SHARED-IOSURFACE-DONE$" "$HOST_OUT"; then
    HOST_ORACLE_OK=1
    gate_info "Host macOS differential oracle PASS (FAILS=0)"
elif grep -q "^CHECK property_align_and_max:.*max=(0,0,0)" "$HOST_OUT"; then
    gate_info "[HOST-SANDBOX] Host Seatbelt denies IOServiceOpen(IOSurfaceRoot) (max=(0,0,0)); host SDK compile verified, skipping host-vs-Eden diff"
else
    cat "$HOST_OUT" >&2 || true
    cat "$GATE_OUT/host.err" >&2 || true
    gate_die "Host oracle failed unexpectedly (rc=$HOST_RC)"
fi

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
    "sh /usr/local/bin/HB-APP-shared-iosurface-gate.sh --guest",
    "echo APP_SHARED_IOSURFACE_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SHARED_IOSURFACE_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-SHARED-IOSURFACE-DONE")):
        if not any(l == "HB-APP-SHARED-IOSURFACE-DONE" for l in probe_lines):
            probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-SHARED-IOSURFACE-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-SHARED-IOSURFACE-PASS" not in clean or "APP_SHARED_IOSURFACE_END_RC=0" not in clean:
    print(f"HB-APP-SHARED-IOSURFACE-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-SHARED-IOSURFACE-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-shared-iosurface-probe"

    gate_info "[$_arch] Verifying IOSurface binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface"

    gate_info "[$_arch] Cross-compiling stock-SDK probe binary"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -std=c11 -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 $_cc_extra -Wno-deprecated-declarations \
        -framework CoreFoundation -framework IOSurface \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-iosurface-probe"
    cp -f "$SCRIPT_DIR/HB-APP-shared-iosurface-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-iosurface-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-iosurface-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-iosurface-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running IOSurface parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    if [ "$HOST_ORACLE_OK" = "1" ]; then
        gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-SHARED-IOSURFACE-1-$_arch"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
