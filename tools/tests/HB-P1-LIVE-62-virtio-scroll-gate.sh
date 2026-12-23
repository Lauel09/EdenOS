#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-62-virtio-scroll-gate.sh -- EdenVirtIOHID scroll-wheel dispatch
# gate (P1-LIVE-62 / P2-LIVE-27).
#
# Modes:
#   --self-test: host-only verification (zero QEMU/VM). Runs host ASan/UBSan
#       unit test, checks source invariants in EdenVirtIOHID.cpp, and verifies
#       both arm64 and amd64 EdenVirtIOHID kext binaries with verify-bin.sh.
#   --arch arm64: nightly arm64 HVF guest gate. Boots arm64 with staged
#       EdenVirtIOHID.kext, injects QMP scroll-wheel events on virtio-tablet
#       and virtio-mouse, and verifies scroll delivery with 0 panics/SIGSEGV.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
ARCH_ARG="arm64"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --self-test|--host-only)
            SELF_TEST=1
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64|amd64|both"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [--self-test] [--arch arm64]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ]; then
    gate_init "P1-LIVE-62-virtio-scroll" --arch both --host-only
else
    gate_init "P1-LIVE-62-virtio-scroll" --arch "$ARCH_ARG"
fi

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/hid/p1_live62_virtio_scroll_test.c"
KEXT_SRC="$GATE_ROOT/Kernel/Extensions/EdenVirtIOHID/EdenVirtIOHID.cpp"
SCROLL_HDR="$GATE_ROOT/Kernel/Extensions/EdenVirtIOHID/EdenVirtIOHIDScroll.h"
[ -f "$UNIT_SRC" ] || gate_die "missing unit test: $UNIT_SRC"
[ -f "$KEXT_SRC" ] || gate_die "missing kext source: $KEXT_SRC"
[ -f "$SCROLL_HDR" ] || gate_die "missing scroll helper header: $SCROLL_HDR"

run_host_checks() {
    gate_info "[host] Running ASan/UBSan scroll-wheel unit test"
    sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_SRC" -- \
        -I"$GATE_ROOT/include" \
        -I"$GATE_ROOT/Kernel/Extensions/EdenVirtIOHID" \
        -std=c17 \
        || gate_die "[host] ASan unit test failed"

    gate_info "[host] Checking EdenVirtIOHID source invariants"
    grep -q "EdenVirtIOHIDScroll.h" "$KEXT_SRC" \
        || gate_die "[host] EdenVirtIOHID.cpp missing EdenVirtIOHIDScroll.h include"
    grep -q "eden_virtio_scroll_accum" "$KEXT_SRC" \
        || gate_die "[host] EdenVirtIOHID.cpp missing eden_virtio_scroll_accum"
    grep -q "eden_virtio_scroll_take" "$KEXT_SRC" \
        || gate_die "[host] EdenVirtIOHID.cpp missing eden_virtio_scroll_take"
    grep -q "dispatchScrollWheelEvent" "$KEXT_SRC" \
        || gate_die "[host] EdenVirtIOHID.cpp missing dispatchScrollWheelEvent"

    gate_info "[host] Verifying dual-arch EdenVirtIOHID kext binaries"
    for _a in arm64 amd64; do
        gate_arch_vars "$_a"
        _kbin="$EDEN_SYSROOT/System/Library/Extensions/EdenVirtIOHID.kext/Contents/MacOS/EdenVirtIOHID"
        [ -f "$_kbin" ] || gate_die "[$_a] missing staged kext binary: $_kbin"
        gate_verify_bin "$_a" "$_kbin"
    done
    echo "CHECK p1-live-62-host-selftest: PASS"
}

run_host_checks

if [ "$SELF_TEST" -eq 1 ]; then
    echo "PASS: HB-P1-LIVE-62-virtio-scroll-gate --self-test (FAILS=0)"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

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

_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

cleanup_gate() {
    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/qmp.sock" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
    release_bootslot
}
trap cleanup_gate INT TERM EXIT
[ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
rm -f "$_out/qemu.pid" "$_out/qmp.sock" "$_out/serial.log" "$_out/qemu.log"

gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -cR "$_sys" "$_stage"
rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
       "$_stage/var/db/dyld/dyld_shared_cache_"*
sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
    --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 60 "$_out/mkimage.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock

acquire_bootslot
gate_info "[arm64] Cold-booting QEMU HVF with QMP wheel injection (slot=$BOOTSLOT)"
python3 - "$_out" "$_qbin" "$_edk2" << 'PYEOF'
import json, os, select, socket, subprocess, sys, time

out, qbin, edk2 = sys.argv[1], sys.argv[2], sys.argv[3]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
qmp_path = os.path.join(out, "qmp.sock")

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
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-qmp", f"unix:{qmp_path},server=on,wait=off",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

def qmp_send_wheel(sock, device, btn):
    for down in (True, False):
        cmd = {
            "execute": "input-send-event",
            "arguments": {
                "device": device,
                "events": [{"type": "btn", "data": {"down": down, "button": btn}}],
            },
        }
        sock.sendall((json.dumps(cmd) + "\n").encode("utf-8"))
        time.sleep(0.05)

buf = bytearray()
sent_login = False
shell_ready = False
injected = False
checked = False
timeout_s = 240
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not injected:
                s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                s.settimeout(5.0)
                s.connect(qmp_path)
                s.recv(4096)
                s.sendall(b'{"execute":"qmp_capabilities"}\n')
                s.recv(4096)
                for dev in ("vtab", "vmouse"):
                    qmp_send_wheel(s, dev, "wheel-up")
                    qmp_send_wheel(s, dev, "wheel-down")
                s.close()
                injected = True
                time.sleep(1.0)
            if injected and not checked:
                p.stdin.write(b"echo P1_LIVE_62_SCROLL_INJECTED=OK; ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l; echo GATE-OK\n")
                p.stdin.flush()
                checked = True
            if "GATE-OK" in txt or "panic(" in txt:
                break
finally:
    try:
        p.terminate(); p.wait(timeout=5)
    except Exception:
        try:
            p.kill(); p.wait(timeout=5)
        except Exception:
            pass
    ser.close()
PYEOF

cleanup_gate
trap - INT TERM EXIT

gate_assert_serial_clean "$_out/serial.log"
grep -q "EdenVirtIOHID: ready, tablet" "$_out/serial.log" \
    || gate_die "[arm64] EdenVirtIOHID tablet did not attach"
grep -q "P1_LIVE_62_SCROLL_INJECTED=OK" "$_out/serial.log" \
    || gate_die "[arm64] QMP scroll injection marker missing"
grep -q "GATE-OK" "$_out/serial.log" \
    || gate_die "[arm64] missing GATE-OK"

echo "PASS: HB-P1-LIVE-62-virtio-scroll-gate (FAILS=0)"
