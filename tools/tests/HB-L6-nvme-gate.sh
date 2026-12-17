#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L6-nvme-gate.sh -- Cold-boot ARM64 PCIe NVMe 1.4 block storage gate (HB-L6-nvme).
#
# Proves:
#   1. ARM64 QEMU boots directly from -device nvme,drive=nvme0,serial=eden-nvme0.
#   2. IONVMEFamily attaches, brings up NVMe 1.4 controller + NSID 1, and mounts
#      HFS+ root (/dev/disk0s2) with 0 panics.
#   3. Passes 64 MB concurrent sequential + random R/W + F_FULLFSYNC SHA-256
#      checksum verification + fsck_hfs -n clean.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L6-nvme-gate}"
FW="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
SMP="${NVME_SMP:-2}"
TIMEOUT="${NVME_TIMEOUT:-240}"

mkdir -p "$OUT"
rm -f "$OUT"/nvme-*.log

# 1. Build guest probe binary & disk image under buildlock
mkdir -p "$COORD"
until mkdir "$LOCK" 2>/dev/null; do
    _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
    if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
        rm -rf "$LOCK"
        continue
    fi
    sleep 2
done
printf 'HB-L6-nvme-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
cleanup_lock() { rm -rf "$LOCK"; }
trap cleanup_lock EXIT

mkdir -p "$SYSROOT/usr/local/bin"
"$TC/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
    --sysroot="$SDK" -isysroot "$SDK" \
    -L"$SYSROOT/usr/lib" -O2 -Wall -Wextra -pthread \
    -o "$SYSROOT/usr/local/bin/HB-L6-nvme-probe" \
    "$ROOT/tools/tests/HB-L6-nvme-probe.c"

IMG="$OUT/nvme-root.img"
if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$IMG" ]; then
    echo "=== Building NVMe root image (ESP=s1, HFS+=s2, 256 MB free) ==="
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
        --root "$SYSROOT" -o "$IMG" > "$OUT/mkimage.log" 2>&1
    # Append 128 MB partition 3 (disk0s3, Apple_HFS) on the same NVMe disk for offline fsck_hfs -n
    python3 - "$IMG" << 'PYMBR'
import os, struct, sys
path = sys.argv[1]
sz = os.path.getsize(path)
lba3 = (sz + 511) // 512
cnt3 = 128 * 1024 * 2
with open(path, "r+b") as f:
    f.truncate((lba3 + cnt3) * 512)
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        e1, e2 = e2, e1
    e3 = struct.pack("<BBBBBBBBII", 0x00, 0xFE, 0xFF, 0xFF, 0xAF, 0xFE, 0xFF, 0xFF, lba3, cnt3)
    f.seek(446)
    f.write(e1 + e2 + e3)
PYMBR
fi

cleanup_lock
trap - EXIT

# 2. Boot ARM64 QEMU with PCIe NVMe device and run probe + fsck_hfs -n
SER_LOG="$OUT/nvme-serial.log"
QEMU_LOG="$OUT/nvme-qemu.log"
GUEST_CMD="/sbin/newfs_hfs -v NVMeTest /dev/rdisk0s3 && mkdir -p /tmp/nvme_mnt && /sbin/mount_hfs /dev/disk0s3 /tmp/nvme_mnt && /usr/local/bin/HB-L6-nvme-probe /tmp/nvme_mnt --unmount && /sbin/fsck_hfs -n /dev/rdisk0s3; printf 'NVME-FSCK-RC=%d\n' \$?; sync; printf 'NVME-GATE-%s\n' 'DONE'"

echo "=== Cold booting ARM64 QEMU with -device nvme,drive=nvme0,serial=eden-nvme0 ==="
python3 -u - "$SER_LOG" "$QEMU_LOG" "$GUEST_CMD" "NVME-GATE-DONE" "$TIMEOUT" "$FW" "$IMG" "$SMP" << 'PYEOF'
import os, re, select, subprocess, sys, time

ser_path, qemu_path, cmd, marker, timeout_s, fw, img, smp = sys.argv[1:9]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode("utf-8")

qemu_argv = [
    "qemu-system-aarch64",
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", smp,
    "-bios", fw,
    "-drive", f"file={img},if=none,id=nvme0,format=raw",
    "-device", "nvme,drive=nvme0,serial=eden-nvme0",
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

state = "wait_login"
sent_at = 0.0
try:
    while time.time() < deadline:
        pump(0.1)
        if proc.poll() is not None:
            break
        if b"panic(" in buf or b"Kernel Panic" in buf:
            break
        if state == "wait_login":
            if re.search(rb"(?:^|[\r\n])login:\s*$", buf[-256:]):
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                state = "wait_shell"
                sent_at = time.time()
        elif state == "wait_shell":
            tail = buf[-256:]
            if re.search(rb"root@[^#\r\n]+#\s*$", tail) or (time.time() - sent_at > 15.0):
                proc.stdin.write((cmd + "\n").encode("utf-8"))
                proc.stdin.flush()
                state = "wait_marker"
        elif state == "wait_marker":
            if marker_b in buf:
                time.sleep(0.5)
                pump(0.2)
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
    ser_f.close()
    err_f.close()
PYEOF

# 3. Verify all gate invariants
FAIL=0
check_grep() {
    _file="$1" _pat="$2" _desc="$3"
    if grep -qE "$_pat" "$_file"; then
        echo "PASS: $_desc"
    else
        echo "FAIL: $_desc (pattern '$_pat' not found in $_file)"
        FAIL=1
    fi
}

check_grep "$SER_LOG" "IONVMEFamily: CAP=.*VS=" "IONVMEFamily mapped BAR0 CAP/VS"
check_grep "$SER_LOG" "IONVMEFamily: identify ctrl serial='eden-nvme0'" "IONVMEFamily identified controller serial=eden-nvme0"
check_grep "$SER_LOG" "IONVMEFamily: identify ns=1 nsze=.*blockSize=" "IONVMEFamily identified namespace 1 + capacity"
check_grep "$SER_LOG" "IONVMEFamily: Set Features queues allocated:" "IONVMEFamily Set Features queue count"
check_grep "$SER_LOG" "IONVMEFamily: published nvme0 nsid=1.*(interrupt|async-polled)" "IONVMEFamily published nvme0 (interrupt/async-polled)"
check_grep "$SER_LOG" "NVMEController/nvme0@0" "Boot device is IONVMEController/nvme0"
check_grep "$SER_LOG" "BSD root: disk0s2" "BSD root mounted from disk0s2 on NVMe"
check_grep "$SER_LOG" "NVME-ROOT fstype=hfs" "HFS+ mounted on NVMe disk0s3"
check_grep "$SER_LOG" "NVME-STRESS-PASS 64MB 4/4 SHA256\+F_FULLFSYNC" "64 MB concurrent R/W + F_FULLFSYNC + SHA-256 passed"
check_grep "$SER_LOG" "NVME-UNMOUNT-OK" "Clean HFS+ unmount before offline fsck_hfs"
check_grep "$SER_LOG" "The volume NVMeTest appears to be OK\." "fsck_hfs -n verified volume OK"
check_grep "$SER_LOG" "NVME-FSCK-RC=0" "fsck_hfs -n /dev/rdisk0s3 passed with 0 errors"

if grep -qE "panic\(|Kernel Panic" "$SER_LOG"; then
    echo "FAIL: kernel panic detected in $SER_LOG"
    FAIL=1
else
    echo "PASS: 0 kernel panics"
fi

echo "=== NVMe Driver Log ==="
grep "IONVMEFamily:" "$SER_LOG" || true
echo "=== SHA-256 & Throughput ==="
grep -E "NVME-ROOT|NVME-SHA256|NVME-THROUGHPUT|NVME-STRESS-PASS|NVME-FSCK-RC" "$SER_LOG" || true

if [ "$FAIL" -ne 0 ]; then
    echo "HB-L6-NVME-GATE-FAIL (logs in $OUT)"
    exit 1
fi
echo "HB-L6-NVME-GATE-PASS (logs in $OUT)"
