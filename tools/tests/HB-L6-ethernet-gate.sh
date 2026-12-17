#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L6-ethernet-gate.sh -- Cold-boot ARM64 Intel e1000e PCIe Ethernet gate.
#
# Proves on a cold ARM64 QEMU boot with -netdev user,id=net0 -device e1000e,netdev=net0
# (NO virtio-net-pci):
#   1. R1-R9 boot rungs green on the updated kernelcache.
#   2. en0 attaches via EdenIntelE1000e (8086:10D3), NOT RavynVirtIONet.
#   3. ravyn-ipconfigd obtains DHCP 10.0.2.15 on en0.
#   4. DNS resolves example.com and `curl -fsS https://example.com` succeeds over e1000e DMA.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
BASE_SYSROOT="$BUILD/sysroot-arm64-good"
[ -d "$BASE_SYSROOT/System/Library/Extensions" ] || BASE_SYSROOT="$SYSROOT"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L6-ethernet-gate}"
FW="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
TIMEOUT_S="${ETH_TIMEOUT:-240}"

mkdir -p "$OUT"
SER_LOG="$OUT/serial.log"
QEMU_LOG="$OUT/qemu.err"
IMG="$OUT/e1000e.img"
STAGE_ROOT="$OUT/root"
rm -f "$SER_LOG" "$QEMU_LOG"

if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$IMG" ]; then
    mkdir -p "$COORD"
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$LOCK"
            continue
        fi
        sleep 2
    done
    printf 'HB-L6-ethernet-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT INT TERM

    echo "=== Staging isolated root from $BASE_SYSROOT + Ethernet kexts ==="
    rm -rf "$STAGE_ROOT"
    cp -cR "$BASE_SYSROOT" "$STAGE_ROOT" 2>/dev/null || cp -a "$BASE_SYSROOT" "$STAGE_ROOT"
    for k in IONetworkingFamily EdenIntelE1000e EdenRealtek8169; do
        rm -rf "$STAGE_ROOT/System/Library/Extensions/$k.kext"
        cp -Rf "$SYSROOT/System/Library/Extensions/$k.kext" "$STAGE_ROOT/System/Library/Extensions/"
    done
    # Exclude unrelated IO80211Family.kext from isolated Ethernet gate staging
    # (its IOResources/IOKit match currently stalls IOBSD root mount).
    rm -rf "$STAGE_ROOT/System/Library/Extensions/IO80211Family.kext"
    /usr/bin/python3 "$ROOT/tools/image/kcgen.py" \
        --format coalesced \
        --kernel "$STAGE_ROOT/System/Library/Kernels/kernel" \
        --kext-dir "$STAGE_ROOT/System/Library/Extensions" \
        --manifest "$STAGE_ROOT/System/Library/Kernels/kernelcache.manifest.json" \
        --out "$STAGE_ROOT/System/Library/Kernels/kernelcache" > "$OUT/kcgen.log" 2>&1

    echo "=== Building ARM64 real image for HB-L6-ethernet-gate ==="
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 64 \
        --root "$STAGE_ROOT" -o "$IMG" > "$OUT/mkimage.log" 2>&1
    /usr/bin/python3 - "$IMG" << 'PYMBR'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PYMBR
    rm -rf "$LOCK"
    trap - EXIT INT TERM
fi

ESP_IMG="$OUT/e1000e.esp.img"
HFS_IMG="$OUT/e1000e.hfs.img"
RUN_HFS="$OUT/run.hfs.img"
rm -f "$RUN_HFS"
cp -c "$HFS_IMG" "$RUN_HFS" 2>/dev/null || cp "$HFS_IMG" "$RUN_HFS"

GUEST_CMD='i=0; while [ $i -lt 45 ]; do ifconfig en0 2>/dev/null | grep -q "inet 10\.0\.2\.15" && break; sleep 1; i=$((i+1)); done; echo "=== IFCONFIG ==="; ifconfig en0; echo "=== DNS+HTTPS ==="; IP=$(curl -fsS --max-time 30 -o /tmp/example.html -w "%{remote_ip}" https://example.com) && grep -q "Example Domain" /tmp/example.html && printf "DNS_IP=%s\n" "$IP" && printf "%s%s\n" "HB-L6-ETH-" "PASS" || printf "%s%s\n" "HB-L6-ETH-" "FAIL"'

echo "=== Booting cold ARM64 QEMU with -device e1000e (NO virtio-net-pci) ==="
/usr/bin/python3 -u - "$SER_LOG" "$QEMU_LOG" "$GUEST_CMD" "$TIMEOUT_S" "$FW" "$ESP_IMG" "$RUN_HFS" << 'PYEOF'
import os, re, select, subprocess, sys, time

ser_path, qemu_path, cmd, timeout_s, fw, esp_img, hfs_img = sys.argv[1:8]
deadline = time.time() + float(timeout_s)

qemu_argv = [
    "qemu-system-aarch64",
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", fw,
    "-drive", f"if=none,id=esp,format=raw,file={esp_img}",
    "-device", "virtio-blk-device,drive=esp",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs_img}",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-netdev", "user,id=net0",
    "-device", "e1000e,netdev=net0",
    "-device", "virtio-rng-device",
    "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot",
]

ser_f = open(ser_path, "wb")
err_f = open(qemu_path, "wb")
proc = subprocess.Popen(qemu_argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            chunk = os.read(proc.stdout.fileno(), 65536)
            if chunk:
                ser_f.write(chunk)
                ser_f.flush()
                buf.extend(chunk)
                return len(chunk)
        except BlockingIOError:
            pass
    return 0

def send_paced(text):
    for ch in text:
        proc.stdin.write(ch.encode("utf-8"))
        proc.stdin.flush()
        pump(0.0)
        time.sleep(0.025)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data):
            return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data:
            t_p = time.time() + 2.0
            while time.time() < t_p:
                pump(0.1)
            print("SERIAL-FAIL: kernel panic detected", flush=True)
            return -2
        if proc.poll() is not None:
            pump(0.0)
            data = bytes(buf[start:])
            if re.search(pat, data):
                return len(buf)
            print(f"SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True)
            return -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"SERIAL-FAIL: no login prompt (rc={pos})", flush=True)
        rc = 1
    else:
        time.sleep(0.5)
        send_paced("root\n")
        t_end = min(deadline, time.time() + 30.0)
        logged_in = False
        while time.time() < t_end:
            pump(0.1)
            tail = bytes(buf[pos:])
            if b"Password:" in tail:
                send_paced("\n")
                pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail):
                logged_in = True
                break
        if not logged_in:
            send_paced("echo ETH-SHELL-$((6*7))\n")
            if wait_for(rb"ETH-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond", flush=True)
                rc = 1

    if rc == 0:
        time.sleep(0.5)
        cmd_start = len(buf)
        send_paced(cmd + "\n")
        pos = wait_for(rb"HB-L6-ETH-(PASS|FAIL)", cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: guest check timed out (rc={pos})", flush=True)
            rc = 1
        elif b"HB-L6-ETH-PASS" not in bytes(buf[cmd_start:]):
            print("SERIAL-FAIL: guest reported HB-L6-ETH-FAIL", flush=True)
            rc = 1
        else:
            print("SERIAL-OK: guest reported HB-L6-ETH-PASS", flush=True)
            time.sleep(0.5)
finally:
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
    ser_f.close()
    err_f.close()
sys.exit(rc)
PYEOF

echo "=== Verifying serial log assertions & R1-R9 rungs ==="
check_re() {
    if grep -qE "$2" "$SER_LOG"; then
        echo "  PASS  $1"
    else
        echo "  FAIL  $1 (pattern: $2)"
        exit 1
    fi
}

check_re "R1 loader OK64"        "RAVYNOS-LOADER-OK64"
check_re "R3 kernel handoff"     "RAVYNOS-KERNEL-LOAD64"
check_re "R4 XNU banner"         "Darwin Kernel Version|kernel_bootstrap"
check_re "R5 GIC/timer"          "pe_arm_map_interrupt_controller"
check_re "R6 kexts loaded"       "corecrypto|Starting pthread"
check_re "R7 root HFS+ mounted"  "hfs: mounted"
check_re "R8 launchd started"    "launchd\[1\]"
check_re "R9 login prompt"       "login:"
check_re "EdenIntelE1000e ready" "EdenIntelE1000e: ready pci=8086:10d3"
check_re "DHCP 10.0.2.15 on en0" "inet 10\.0\.2\.15"
check_re "DNS resolved IP"       "DNS_IP=[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+"
check_re "HTTPS example.com OK"  "HB-L6-ETH-PASS"

if grep -q "RavynVirtIONet: ready" "$SER_LOG"; then
    echo "  FAIL  RavynVirtIONet must NOT be attached"
    exit 1
fi
echo "  PASS  No RavynVirtIONet attached"
echo "HB-L6-ethernet-gate: ALL PASS (serial: $SER_LOG)"
