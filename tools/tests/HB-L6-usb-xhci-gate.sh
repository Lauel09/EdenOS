#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L6-usb-xhci-gate.sh -- Cold-boot ARM64 USB 3.0 xHCI + USB HID + USB Mass Storage gate.
#
# Boots ARM64 QEMU with:
#   -device qemu-xhci,id=xhci
#   -device usb-kbd,bus=xhci.0
#   -device usb-tablet,bus=xhci.0
#   -drive if=none,id=usbstick,file=...,format=raw
#   -device usb-storage,bus=xhci.0,drive=usbstick
#
# Proves:
#   (a) xHCI controller initializes and enumerates all 3 USB devices cleanly.
#   (b) USB mass-storage stick mounts, passes 256 KB write/fsync/F_FULLFSYNC
#       SHA-256 roundtrip across unmount/remount, and unmounts cleanly.
#   (c) USB keyboard & tablet register as live IOHIDEventService HID services.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L6-usb-xhci-gate}"
FW="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
SMP="${XHCI_SMP:-2}"
TIMEOUT_BOOT="${XHCI_TIMEOUT:-240}"

mkdir -p "$OUT" "$COORD"
rm -f "$OUT"/serial.log "$OUT"/qemu.log

# 1. Build guest probe + combined root image under ../coord/buildlock
deadline=$(( $(date +%s) + 600 ))
until mkdir "$LOCK" 2>/dev/null; do
    _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
    if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
    [ "$(date +%s)" -lt "$deadline" ] || { echo "HB-L6-usb-xhci: FAIL buildlock busy" >&2; exit 1; }
    sleep 2
done
printf 'HB-L6-usb-xhci-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
cleanup_lock() { rm -rf "$LOCK"; }
trap cleanup_lock EXIT

mkdir -p "$SYSROOT/usr/local/bin"
"$TC/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
    --sysroot="$SDK" -isysroot "$SDK" \
    -F"$SDK/System/Library/Frameworks" \
    -Wl,-F,"$SYSROOT/System/Library/Frameworks" \
    -L"$SYSROOT/usr/lib" -framework CoreFoundation -framework IOKit \
    -O2 -Wall -Wextra \
    -o "$SYSROOT/usr/local/bin/HB-L6-usb-xhci-probe" \
    "$ROOT/tools/tests/HB-L6-usb-xhci-probe.c"

IMG="$OUT/root.img"
if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$IMG" ]; then
    echo "=== Building arm64 boot image ==="
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 128 \
        --root "$SYSROOT" -o "$IMG" > "$OUT/mkimage.log" 2>&1
    python3 - "$IMG" << 'PYMBR'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PYMBR
fi

cleanup_lock
trap - EXIT

# 2. Create a 16 MB raw HFS+ USB flash stick image on host (MBR + Apple_HFS)
USB_IMG="$OUT/usbstick.img"
USB_STAGE="$OUT/usbstage"
rm -rf "$USB_IMG" "$USB_STAGE"
mkdir -p "$USB_STAGE"
printf 'EdenOS USB xHCI seed\n' > "$USB_STAGE/seed.txt"
/usr/bin/python3 "$ROOT/tools/image/hfs.py" build -o "$USB_IMG" \
    --root "$USB_STAGE" --label USBSTICK --partition mbr --free-mb 16 >/dev/null

# 3. Boot ARM64 QEMU with xHCI + usb-kbd + usb-tablet + usb-storage
echo "=== Booting cold ARM64 QEMU with qemu-xhci + usb-kbd + usb-tablet + usb-storage ==="
/usr/bin/python3 -u - "$OUT/serial.log" "$OUT/qemu.log" "$TIMEOUT_BOOT" \
    "$FW" "$IMG" "$USB_IMG" "$SMP" << 'PYEOF'
import os, re, select, subprocess, sys, time

ser_path, qemu_path, timeout_s, fw, img, usb_img, smp = sys.argv[1:8]
deadline = time.time() + float(timeout_s)

qemu_argv = [
    "qemu-system-aarch64",
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", smp,
    "-bios", fw,
    "-drive", f"if=none,id=root,format=raw,cache=writeback,file={img}",
    "-device", "virtio-blk-pci,drive=root,disable-legacy=on",
    "-device", "qemu-xhci,id=xhci",
    "-device", "usb-kbd,bus=xhci.0",
    "-device", "usb-tablet,bus=xhci.0",
    "-drive", f"if=none,id=usbstick,file={usb_img},format=raw",
    "-device", "usb-storage,bus=xhci.0,drive=usbstick",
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
        time.sleep(0.03)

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
        pos2 = wait_for(rb"# ", pos)
        if pos2 < 0:
            print(f"SERIAL-FAIL: no root shell prompt (rc={pos2})", flush=True)
            rc = 1
        else:
            time.sleep(0.3)
            send_paced("/usr/local/bin/HB-L6-usb-xhci-probe; echo PROBE_DONE=$?\n")
            pos3 = wait_for(rb"PROBE_DONE=", pos2)
            if pos3 < 0:
                print(f"SERIAL-FAIL: probe timed out (rc={pos3})", flush=True)
                rc = 1
            else:
                time.sleep(0.5)
                pump(0.2)
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    ser_f.close()
    err_f.close()

sys.exit(rc)
PYEOF

echo "=== Auditing serial.log ==="
FAIL=0
check_pat() {
    if grep -qE "$1" "$OUT/serial.log"; then
        echo "  [PASS] $2"
    else
        echo "  [FAIL] $2 (pattern: $1)"
        FAIL=$((FAIL + 1))
    fi
}

check_pat "\\[RavynXHCIPort\\] start complete"             "xHCI controller initialized"
check_pat "QEMU USB HARDDRIVE"                           "USB Mass Storage device enumerated"
check_pat "QEMU USB Keyboard"                            "USB Keyboard device enumerated"
check_pat "QEMU USB Tablet"                              "USB Tablet device enumerated"
check_pat "\\[RavynXHCIPort\\] usbdisk0 init"              "USB Mass Storage disk published (usbdisk0)"
check_pat "RavynXHCIKeyboardService=1"                   "USB Keyboard live IOHIDEventService"
check_pat "RavynXHCIPointingService=1"                   "USB Tablet live IOHIDEventService"
check_pat "XHCI-PROBE: USB-MSC-ROUNDTRIP-PASS"           "USB Mass Storage SHA-256 roundtrip"
check_pat "XHCI-PROBE: USB-MSC-UNMOUNT-PASS"             "USB Mass Storage clean unmount"
check_pat "HB-L6-USB-XHCI-PROBE: PASS"                   "Guest probe overall PASS"

echo "=== Key serial lines ==="
grep -E "\\[RavynXHCIPort\\] (start complete|slot [0-9]+ |usbdisk0 init)|RavynXHCIHID:|IOUSBCompositeDriver:|XHCI-PROBE:|HB-L6-USB-XHCI-PROBE:" "$OUT/serial.log" | head -n 60 || true

if [ "$FAIL" -ne 0 ]; then
    echo "HB-L6-usb-xhci-gate: FAIL ($FAIL checks failed; log=$OUT/serial.log)"
    exit 1
fi
echo "HB-L6-usb-xhci-gate: PASS"
