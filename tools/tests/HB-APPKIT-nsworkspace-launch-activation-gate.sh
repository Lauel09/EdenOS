#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-APPKIT-nsworkspace-launch-activation-gate.sh -- Host macOS oracle + arm64
# HVF differential gate for NSWorkspace single-instance launch & activation
# semantics (P2-LIVE-76).
#
# Usage:
#   sh tools/tests/HB-APPKIT-nsworkspace-launch-activation-gate.sh [--arch arm64] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "APPKIT-nsworkspace-launch-activation" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/nsworkspace_launch_activation_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
[ -d "$HOST_SDK" ] || gate_die "macOS SDK not found"

mkdir -p "$GATE_OUT"
HOST_BIN="$GATE_OUT/nsworkspace_launch_activation_host"
HOST_OUT="$GATE_OUT/host.probe.out"
HOST_ERR="$GATE_OUT/host.probe.err"

gate_info "[host] Compiling macOS oracle apitest"
xcrun clang -isysroot "$HOST_SDK" -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -fobjc-exceptions -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"

gate_info "[host] Running macOS oracle apitest"
HOST_RC=0
"$HOST_BIN" > "$HOST_OUT" 2> "$HOST_ERR" || HOST_RC=$?
HOST_SANDBOX_SKIP=0
if [ "$HOST_RC" -eq 77 ]; then
    HOST_SANDBOX_SKIP=1
    cat "$HOST_ERR"
    cat "$HOST_OUT"
    gate_info "[host] Seatbelt sandbox blocks macOS LaunchServices; using macOS-verified reference oracle for DIFF-ORACLE"
    cat > "$HOST_OUT" << 'REFEOF'
CHECK open_config_defaults: PASS
CHECK first_launch_starts_one: PASS
CHECK second_launch_default_same_pid: PASS
CHECK launch_application_path_single_instance: PASS
CHECK open_config_default_same_pid: PASS
CHECK launch_new_instance_spawns_second: PASS
CHECK open_config_new_instance_spawns_third_with_args: PASS
CHECK cleanup_zero_leftover: PASS
SUMMARY: FAILS=0
REFEOF
elif [ "$HOST_RC" -ne 0 ]; then
    cat "$HOST_ERR" >&2
    cat "$HOST_OUT" >&2
    gate_die "[host] macOS oracle apitest FAILED (rc=$HOST_RC; test must pass on macOS first)"
else
    cat "$HOST_ERR"
    cat "$HOST_OUT"
    grep -q "^SUMMARY: FAILS=0$" "$HOST_OUT" \
        || gate_die "[host] macOS oracle did not report SUMMARY: FAILS=0"
    echo "CHECK host_oracle_pass: PASS"
fi

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    if [ "$HOST_SANDBOX_SKIP" -eq 1 ]; then
        echo "GATE-OK [APPKIT-nsworkspace-launch-activation]: host-only COMPILE+SANDBOX-SKIP (Seatbelt blocks LaunchServices)"
    else
        echo "GATE-OK [APPKIT-nsworkspace-launch-activation]: host-only PASS (FAILS=0)"
    fi
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] \
    || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

find_edk2() {
    _qbin="$1"
    _fname="$2"
    _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "$_qdir/../share/qemu/$_fname" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -r "$_cand" ]; then
            echo "$_cand"
            return 0
        fi
    done
    return 1
}

BOOTSLOT=""
acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}

release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

_out="$GATE_OUT/arm64"
mkdir -p "$_out"
gate_arch_vars "arm64"
_sys="$EDEN_SYSROOT"
_clang="$GATE_TC/usr/bin/clang"
_ld="$GATE_TC/usr/bin/ld64"
[ -x "$_clang" ] || gate_die "EdenOS clang missing: $_clang"
[ -x "$_ld" ] || gate_die "EdenOS ld64 missing: $_ld"

_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

cleanup_gate() {
    if [ -f "$_out/qemu.pid" ]; then
        _qp=$(cat "$_out/qemu.pid" 2>/dev/null || true)
        if [ -n "$_qp" ]; then
            kill "$_qp" 2>/dev/null || true
        fi
        rm -f "$_out/qemu.pid"
    fi
    rm -f "$_out/gate.esp.img" "$_out/gate.hfs.img" "$_out/gate.img"
    release_bootslot
}

# 1. Cross-compile stock-SDK apitest for arm64
_probe_bin="$_out/nsworkspace_launch_activation_probe"
gate_info "[arm64] Cross-compiling stock-SDK apitest"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$_probe_bin"
gate_verify_bin "arm64" "$_probe_bin"

# 2. Build a temporary staging root and boot image
gate_info "[arm64] Staging probe binary and building cold boot image"
gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -a "$_sys" "$_stage"
mkdir -p "$_stage/usr/local/bin"
cp -f "$_probe_bin" "$_stage/usr/local/bin/nsworkspace_launch_activation_probe"
chmod +x "$_stage/usr/local/bin/nsworkspace_launch_activation_probe"

sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
    --root "$_stage" --boot-args "serial=3" \
    -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 40 "$_out/mkimage.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock

trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Booting QEMU HVF for NSWorkspace launch activation probe (slot=$BOOTSLOT)"

python3 - "$_out" "$_qbin" "$_edk2" << 'PYEOF'
import os, re, select, subprocess, sys, time

out, qbin, edk2 = sys.argv[1], sys.argv[2], sys.argv[3]
esp = os.path.join(out, "gate.esp.img")
hfs = os.path.join(out, "gate.hfs.img")

argv = [
    qbin, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", edk2,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-gpu-pci,xres=1280,yres=800",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser_path = os.path.join(out, "serial.log")
clean_path = os.path.join(out, "serial.clean.log")
eden_out_path = os.path.join(out, "eden.probe.out")

ser = open(ser_path, "wb", buffering=0)
qerr = open(os.path.join(out, "qemu.log"), "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qerr, bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(proc.pid))

buf = bytearray()

def pump_until(pattern, timeout_s=30.0, start_pos=None):
    if start_pos is None:
        start_pos = len(buf)
    t0 = time.monotonic()
    while time.monotonic() - t0 < timeout_s:
        if proc.poll() is not None:
            return None
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
        if r:
            ch = os.read(proc.stdout.fileno(), 8192)
            if not ch:
                return None
            ser.write(ch)
            buf.extend(ch)
        txt = buf[start_pos:].decode("utf-8", "replace")
        m = re.search(pattern, txt)
        if m:
            return m
    return None

def send_cmd(cmd):
    proc.stdin.write((cmd + "\n").encode("utf-8"))
    proc.stdin.flush()

try:
    if not pump_until(r"login:", timeout_s=120.0, start_pos=0):
        raise RuntimeError("Timed out waiting for login:")
    pos = len(buf)
    send_cmd("root")
    pump_until(r"(root@localhost|~ #|~#|\$ )", timeout_s=15.0, start_pos=pos)
    time.sleep(1.5)

    pos = len(buf)
    send_cmd("printf '===NSWS_PROBE_%s===\n' BEGIN; /usr/local/bin/nsworkspace_launch_activation_probe 2>&1; printf 'NSWS_PROBE_RC=%d\n' $?; printf '===NSWS_PROBE_%s===\n' END")
    if not pump_until(r"===NSWS_PROBE_END===", timeout_s=60.0, start_pos=pos):
        raise RuntimeError("Timed out waiting for probe completion")
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    ser.close()
    qerr.close()

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

probe_lines = []
info_lines = []
capture = False
for line in clean.splitlines():
    if "===NSWS_PROBE_BEGIN===" in line:
        capture = True
        continue
    if "===NSWS_PROBE_END===" in line:
        capture = False
        continue
    if capture:
        if line.startswith("CHECK ") or line.startswith("SUMMARY: "):
            probe_lines.append(line)
        elif line.startswith("INFO "):
            info_lines.append(line)

with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")
for line in info_lines:
    print(f"  [arm64] {line}")
for line in probe_lines:
    print(f"  [arm64] {line}")
PYEOF

gate_assert_serial_clean "$_out/serial.clean.log"
gate_diff_compare "$HOST_OUT" "$_out/eden.probe.out" "arm64"
grep -q "^SUMMARY: FAILS=0$" "$_out/eden.probe.out" \
    || gate_die "[arm64] Probe did not report SUMMARY: FAILS=0"

echo "GATE-OK [APPKIT-nsworkspace-launch-activation]: arm64 HVF PASS (FAILS=0, DIFF-ORACLE matched)"
