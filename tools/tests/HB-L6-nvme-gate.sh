#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L6-nvme-gate.sh -- Dual-arch (arm64 + amd64) cold-boot PCIe NVMe 1.4 block storage gate.
#
# Proves on both arm64 and amd64:
#   1. QEMU boots directly from -device nvme,drive=nvme0,serial=eden-nvme0.
#   2. IONVMEFamily attaches, brings up NVMe 1.4 controller + NSID 1, and mounts
#      HFS+ root (/dev/disk0s2) with 0 panics.
#   3. Passes 64 MB concurrent sequential + random R/W + F_FULLFSYNC SHA-256
#      checksum verification + fsck_hfs -n clean.
# Usage: tools/tests/HB-L6-nvme-gate.sh [--arch arm64|amd64|both]
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
SYSROOT_ARM64="$BUILD/sysroot-arm64"
SYSROOT_AMD64="$BUILD/sysroot-amd64"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L6-nvme-gate}"
PROFILE="${NVME_GATE_PROFILE:-base}"
PROBE_SRC="${NVME_PROBE_SRC:-$ROOT/tools/tests/HB-L6-nvme-probe.c}"
GUEST_CMD_OVERRIDE="${NVME_GUEST_CMD:-}"
EXTRA_4K_NS="${NVME_EXTRA_4K_NS:-0}"
LBA_SIZE="${NVME_LBA_SIZE:-0}"
SMP="${NVME_SMP:-2}"
ARM64_TIMEOUT="${NVME_TIMEOUT:-240}"
AMD64_TIMEOUT="${NVME_AMD64_TIMEOUT:-480}"

mkdir -p "$OUT" "$COORD"

LOCKED=0
acquire_lock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir "$LOCK" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L6-nvme-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    LOCKED=1
}
release_lock() { [ "$LOCKED" = 1 ] && rm -rf "$LOCK"; LOCKED=0; }
trap release_lock EXIT INT TERM

run_arch() {
    local arch="$1"
    local adir="$OUT/$arch"
    mkdir -p "$adir"
    rm -f "$adir"/nvme-*.log

    local sysroot sdk target want_lipo mkarch fw timeout_s
    if [ "$arch" = "arm64" ]; then
        sysroot="$SYSROOT_ARM64"
        sdk="$SDK_ARM64"
        target="aarch64-apple-darwin19"
        want_lipo="arm64"
        mkarch="arm64"
        eden_qemu_select arm64 --firmware
        fw="$EDEN_QEMU_FW"
        timeout_s="$ARM64_TIMEOUT"
    else
        sysroot="$SYSROOT_AMD64"
        sdk="$SDK_AMD64"
        target="x86_64-apple-darwin19"
        want_lipo="x86_64"
        mkarch="x86_64"
        eden_qemu_select amd64 --firmware
        fw="$EDEN_QEMU_FW"
        timeout_s="$AMD64_TIMEOUT"
    fi

    # Verify staged kext arch
    local kext_bin="$sysroot/System/Library/Extensions/IONVMEFamily.kext/Contents/MacOS/IONVMEFamily"
    [ -f "$kext_bin" ] || { echo "FAIL [$arch]: missing $kext_bin" >&2; return 1; }
    local karch; karch=$(lipo -archs "$kext_bin")
    [ "$karch" = "$want_lipo" ] || { echo "FAIL [$arch]: IONVMEFamily arch=$karch (expected $want_lipo)" >&2; return 1; }

    # 1. Build guest probe binary & disk image
    [ "$arch" = "arm64" ] && acquire_lock
    mkdir -p "$sysroot/usr/local/bin"
    "$TC/clang" --target="$target" -mmacos-version-min=10.15 \
        --sysroot="$sdk" -isysroot "$sdk" \
        -L"$sysroot/usr/lib" -O2 -Wall -Wextra -pthread \
        -o "$sysroot/usr/local/bin/HB-L6-nvme-probe" \
        "$PROBE_SRC"
    [ "$(lipo -archs "$sysroot/usr/local/bin/HB-L6-nvme-probe")" = "$want_lipo" ]

    local img="$adir/nvme-root.img"
    if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$img" ]; then
        echo "=== [$arch] Building NVMe root image (ESP=s1, HFS+=s2, 256 MB free) ==="
        sh "$ROOT/tools/mkimage.sh" --arch "$mkarch" --format real --hfs-free-mb 256 \
            --root "$sysroot" -o "$img" > "$adir/mkimage.log" 2>&1
        # Append 128 MB partition 3 (disk0s3, Apple_HFS) on the same NVMe disk for offline fsck_hfs -n
        python3 - "$img" << 'PYMBR'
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
    e3 = struct.pack("<BBBBBBBBII", 0x00, 0xFE, 0xFF, 0xFF, 0x83, 0xFE, 0xFF, 0xFF, lba3, cnt3)
    f.seek(446)
    f.write(e1 + e2 + e3)
PYMBR
    fi
    if [ "$arch" = "arm64" ]; then release_lock; fi

    # 2. Clone disposable image and boot QEMU with PCIe NVMe device
    local run_img="$adir/run-nvme-root.img"
    rm -f "$run_img"
    cp -c "$img" "$run_img" 2>/dev/null || cp "$img" "$run_img"
    local extra_img=""
    if [ "$EXTRA_4K_NS" = "1" ]; then
        extra_img="$adir/nvme-4k.img"
        python3 - "$extra_img" <<'PY4K'
import sys
with open(sys.argv[1], "wb") as f:
    f.truncate(64 * 1024 * 1024)
PY4K
    fi
    local ser_log="$adir/nvme-serial.log"
    local qemu_log="$adir/nvme-qemu.log"
    local guest_cmd="$GUEST_CMD_OVERRIDE"
    if [ -z "$guest_cmd" ] && [ "$PROFILE" = "recovery" ]; then
        # With a second namespace the BSD disk numbers depend on matching order,
        # so the recovery probe finds its raw disks itself.
        guest_cmd="/usr/local/bin/HB-L6-nvme-probe; printf 'NVME-GATE-%s\\n' 'DONE'"
    elif [ -z "$guest_cmd" ]; then
        guest_cmd="/sbin/newfs_hfs -v NVMeTest /dev/rdisk0s3 && mkdir -p /tmp/nvme_mnt && /sbin/mount_hfs /dev/disk0s3 /tmp/nvme_mnt && /usr/local/bin/HB-L6-nvme-probe /tmp/nvme_mnt --unmount && /sbin/fsck_hfs -n /dev/rdisk0s3; printf 'NVME-FSCK-RC=%d\n' \$?; sync; printf 'NVME-GATE-%s\n' 'DONE'"
    fi

    echo "=== [$arch] Cold booting QEMU with -device nvme,drive=nvme0,serial=eden-nvme0 ==="
    eden_qemu_select "$arch" --firmware
    python3 -u - "$arch" "$ser_log" "$qemu_log" "$guest_cmd" "NVME-GATE-DONE" "$timeout_s" "$fw" "$run_img" "$SMP" "$LBA_SIZE" "$extra_img" << 'PYEOF'
import os, re, select, subprocess, sys, time

arch, ser_path, qemu_path, cmd, marker, timeout_s, fw, img, smp, lba_size, extra_img = sys.argv[1:12]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode("utf-8")

nvme_dev = "nvme,drive=nvme0,serial=eden-nvme0"
if lba_size != "0":
    nvme_dev += f",logical_block_size={lba_size},physical_block_size={lba_size}"
if extra_img:
    nvme_dev += ",id=nvme0"
extra_args = []
if extra_img:
    extra_args = [
        "-drive", f"file={extra_img},if=none,id=nvme1,format=raw",
        "-device", "nvme-ns,drive=nvme1,bus=nvme0,nsid=2,logical_block_size=4096,physical_block_size=4096",
    ]
if arch == "arm64":
    qemu_argv = [
        os.environ["EDEN_QEMU_BIN"],
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", smp,
        "-bios", fw,
        "-drive", f"file={img},if=none,id=nvme0,format=raw",
        "-device", nvme_dev,
        *extra_args,
        "-device", "virtio-rng-device",
        "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot",
    ]
else:
    qemu_argv = [
        os.environ["EDEN_QEMU_BIN"],
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-smp", smp, "-accel", "tcg",
        "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
        "-drive", f"file={img},if=none,id=nvme0,format=raw",
        "-device", nvme_dev,
        *extra_args,
        "-device", "virtio-rng-pci",
        "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot", "-no-shutdown",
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

state = "wait_login"
sent_at = 0.0
try:
    while time.time() < deadline:
        pump(0.1)
        if proc.poll() is not None:
            break
        if b"panic(" in buf or b"Kernel Panic" in buf or b"Kernel panic" in buf or b"Debugger called:" in buf:
            t_end = time.time() + 2.0
            while time.time() < t_end:
                pump(0.1)
            break
        if state == "wait_login":
            if re.search(rb"(?:^|[\r\n])login:", buf[-1024:]):
                time.sleep(0.3)
                send_paced("root\n")
                state = "wait_shell"
                sent_at = time.time()
        elif state == "wait_shell":
            tail = buf[-256:]
            if re.search(rb"(root@[^#\r\n]+#|# |\$ )\s*$", tail) or (time.time() - sent_at > 20.0):
                send_paced(cmd + "\n")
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
    local fail=0
    check_grep() {
        local _file="$1" _pat="$2" _desc="$3"
        if grep -aqE "$_pat" "$_file"; then
            echo "PASS [$arch]: $_desc"
        else
            echo "FAIL [$arch]: $_desc (pattern '$_pat' not found in $_file)"
            fail=1
        fi
    }

    check_grep "$ser_log" "IONVMEFamily: CAP=.*VS=" "IONVMEFamily mapped BAR0 CAP/VS"
    check_grep "$ser_log" "IONVMEFamily: identify ctrl serial='eden-nvme0'" "IONVMEFamily identified controller serial=eden-nvme0"
    check_grep "$ser_log" "IONVMEFamily: identify ns=1 nsze=.*blockSize=" "IONVMEFamily identified namespace 1 + capacity"
    check_grep "$ser_log" "IONVMEFamily: Set Features queues allocated:" "IONVMEFamily Set Features queue count"
    check_grep "$ser_log" "IONVMEFamily: published nvme0 nsid=1.*(interrupt|async-polled)" "IONVMEFamily published nvme0 (interrupt/async-polled)"
    check_grep "$ser_log" "IONVMEController/nv" "Boot device is IONVMEController/nvme0"
    if [ "$PROFILE" = "base" ]; then
        check_grep "$ser_log" "BSD root: disk0s2" "BSD root mounted from disk0s2 on NVMe"
        check_grep "$ser_log" "NVME-ROOT fstype=hfs" "HFS+ mounted on NVMe disk0s3"
        check_grep "$ser_log" "NVME-STRESS-PASS 64MB 4/4 SHA256\+F_FULLFSYNC" "64 MB concurrent R/W + F_FULLFSYNC + SHA-256 passed"
        check_grep "$ser_log" "NVME-UNMOUNT-OK" "Clean HFS+ unmount before offline fsck_hfs"
        check_grep "$ser_log" "The volume NVMeTest appears to be OK\." "fsck_hfs -n verified volume OK"
        check_grep "$ser_log" "NVME-FSCK-RC=0" "fsck_hfs -n /dev/rdisk0s3 passed with 0 errors"
    else
        check_grep "$ser_log" "NVME-REC-FEATURES-OK" "recovery/feature probe feature checks passed"
        check_grep "$ser_log" "NVME-REC-ABORT-OK" "successful abort for read/write/flush passed"
        check_grep "$ser_log" "NVME-REC-RESET-DISK-OK" "controller reset recovered disk with matching checksum"
        check_grep "$ser_log" "NVME-REC-NEVER-OK" "never-recovering drive returned errors for read/write/flush"
        check_grep "$ser_log" "nvme_test: dropped opcode=0x2" "test hook stalled a read completion"
        check_grep "$ser_log" "nvme_test: dropped opcode=0x1" "test hook stalled a write completion"
        check_grep "$ser_log" "nvme_test: dropped opcode=0x0" "test hook stalled a flush completion"
        check_grep "$ser_log" "nvme_test: abort completes stalled" "test hook completed stalled command after abort"
        check_grep "$ser_log" "Resetting controller due to a timeout" "timeout triggered a controller reset"
        check_grep "$ser_log" "controller reset timed out, failing controller" "stalled reset failed waiting commands"
        check_grep "$ser_log" "PCI bus mastering disabled" "controller DMA quiesced before buffer release"
        check_grep "$ser_log" "nvme_test: submitted DSM ranges=" "unmap sent DSM ranges to the drive"
        check_grep "$ser_log" "nvme_test: bounce request" "unaligned buffer used bounce path"
    fi

    if grep -aqE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$ser_log"; then
        echo "FAIL [$arch]: kernel panic detected in $ser_log"
        fail=1
    else
        echo "PASS [$arch]: 0 kernel panics"
    fi

    echo "=== [$arch] NVMe Driver Log ==="
    grep -a "IONVMEFamily:" "$ser_log" || true
    echo "=== [$arch] SHA-256 & Throughput ==="
    grep -aE "NVME-ROOT|NVME-SHA256|NVME-THROUGHPUT|NVME-STRESS-PASS|NVME-FSCK-RC" "$ser_log" || true

    return "$fail"
}

TOTAL_FAIL=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    run_arch arm64 || TOTAL_FAIL=$((TOTAL_FAIL + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    run_arch amd64 || TOTAL_FAIL=$((TOTAL_FAIL + 1))
fi

if [ "$TOTAL_FAIL" -ne 0 ]; then
    echo "HB-L6-NVME-GATE-FAIL (arch=$ARCH, logs in $OUT)"
    exit 1
fi
echo "HB-L6-NVME-GATE-PASS (arch=$ARCH, logs in $OUT)"
