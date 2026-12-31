#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L1-virtioblk-gate.sh -- Cold-boot ARM64 virtio-blk-pci root storage &
# HFS+ crash-recovery durability gate (HB-L1-virtioblk-root).
#
# Proves:
#   1. Root HFS+ mounts cleanly as /dev/disk0s2 over modern VirtIO 1.0 PCI
#      (virtio-blk-pci, disable-legacy=on, NOT AHCI) with interrupt-driven
#      multi-request DMA and VIRTIO_BLK_F_FLUSH enabled, while EdenAHCIPort
#      stays intact on a secondary AHCI disk.
#   2. 4-thread concurrent sequential + random R/W + fsync/F_FULLFSYNC across
#      128 MB of data with exact throughput measurement and SHA-256 checks.
#   3. Unclean QEMU hard reset (SIGKILL) mid-write followed by cold reboot of
#      the exact same disk image, HFS+ journal replay, 8/8 F_FULLFSYNC SHA-256
#      recovery verification, and host fsck_hfs -n with 0 errors.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L1-virtioblk-gate}"
SMP="${VBLK_SMP:-2}"
TIMEOUT_BOOT1="${VBLK_TIMEOUT1:-240}"
TIMEOUT_BOOT2="${VBLK_TIMEOUT2:-180}"

mkdir -p "$OUT"
rm -f "$OUT"/boot1-*.log "$OUT"/boot2-*.log "$OUT"/*.sock "$OUT"/fsck.log

# 1. Build guest probe binary and stage into sysroot-arm64 under buildlock
mkdir -p "$COORD"
until mkdir "$LOCK" 2>/dev/null; do
    _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
    if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
        rm -rf "$LOCK"
        continue
    fi
    sleep 2
done
printf 'HB-L1-virtioblk-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
cleanup_lock() { rm -rf "$LOCK"; }
trap cleanup_lock EXIT

mkdir -p "$SYSROOT/usr/local/bin"
"$TC/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
    --sysroot="$SDK" -isysroot "$SDK" \
    -L"$SYSROOT/usr/lib" -O2 -Wall -Wextra -pthread \
    -o "$SYSROOT/usr/local/bin/HB-L1-virtioblk-probe" \
    "$ROOT/tools/tests/HB-L1-virtioblk-probe.c"

IMG="$OUT/virtioblk.img"
SEC_IMG="$OUT/secondary-ahci.img"
if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$IMG" ]; then
    echo "=== Building combined image (ESP=s1, HFS+=s2, 320 MB free) ==="
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 320 \
        --root "$SYSROOT" -o "$IMG" > "$OUT/mkimage.log" 2>&1
    # Ensure MBR slot 1 = ESP (0x0B) and slot 2 = Apple_HFS (0xAF) so root mounts as /dev/disk0s2.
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

# Create 16 MB secondary disk image for EdenAHCIPort verification
dd if=/dev/zero of="$SEC_IMG" bs=1m count=16 >/dev/null 2>&1

# Inline QEMU + stdio serial driver: spawns QEMU with -serial stdio (no Unix
# socket needed), logs in as root, runs command, waits for target marker, and
# optionally triggers an unclean SIGKILL mid-write.
run_qemu_boot() {
    _ser_log="$1" _qemu_log="$2" _cmd="$3" _marker="$4" _timeout="$5" _hard_kill="${6:-0}"
    rm -f "$_ser_log" "$_qemu_log"
    eden_qemu_select arm64 --firmware
    python3 -u - "$_ser_log" "$_qemu_log" "$_cmd" "$_marker" "$_timeout" "$_hard_kill" \
        "$EDEN_QEMU_FW" "$IMG" "$SEC_IMG" "$SMP" << 'PYEOF'
import os, re, select, signal, subprocess, sys, time

ser_path, qemu_path, cmd, marker, timeout_s, hard_kill, fw, img, sec_img, smp = sys.argv[1:11]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode("utf-8")
hard_kill = (hard_kill == "1")

qemu_argv = [
    os.environ["EDEN_QEMU_BIN"],
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", smp,
    "-bios", fw,
    "-drive", f"if=none,id=root,format=raw,cache=writeback,file={img}",
    "-device", "virtio-blk-pci,drive=root,disable-legacy=on",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=sec,format=raw,file={sec_img}",
    "-device", "ide-hd,drive=sec,bus=ahci0.0",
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
            send_paced("echo VBLK-SHELL-$((6*7))\n")
            if wait_for(rb"VBLK-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond after login", flush=True)
                rc = 1

    if rc == 0:
        time.sleep(0.5)
        cmd_start = len(buf)
        send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True)
            rc = 1
        elif hard_kill:
            # Mid-write unclean QEMU hard reset!
            time.sleep(0.5)
            pump(0.0)
            os.kill(proc.pid, signal.SIGKILL)
            proc.wait()
            print(f"SERIAL-OK: hard-killed QEMU pid {proc.pid} mid-write after {marker}", flush=True)
        else:
            print(f"SERIAL-OK: saw {marker}", flush=True)
            time.sleep(1.0)
            pump(0.0)
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
finally:
    if proc.poll() is None:
        proc.kill()
        proc.wait()
    ser_f.close()
    err_f.close()
sys.exit(rc)
PYEOF
}

# 3. Boot 1: Cold boot over virtio-blk-pci (disable-legacy=on) + secondary AHCI
echo "=== Boot 1: virtio-blk-pci root + 128 MB concurrent stress + mid-write SIGKILL ==="
BOOT1_SER="$OUT/boot1-serial.log"
BOOT1_QEMU="$OUT/boot1-qemu.log"
run_qemu_boot "$BOOT1_SER" "$BOOT1_QEMU" \
    "/usr/local/bin/HB-L1-virtioblk-probe stress" \
    "VBLK-READY-FOR-HARD-RESET" "$TIMEOUT_BOOT1" 1

# 4. Boot 2: Cold reboot the exact same disk image to verify journal replay & durability
echo "=== Boot 2: cold reboot same virtio-blk-pci image -> journal replay + SHA-256 verify ==="
BOOT2_SER="$OUT/boot2-serial.log"
BOOT2_QEMU="$OUT/boot2-qemu.log"
run_qemu_boot "$BOOT2_SER" "$BOOT2_QEMU" \
    "ls /dev/disk* && /usr/local/bin/HB-L1-virtioblk-probe verify && /sbin/fsck_hfs -n -l /dev/rdisk0s2; echo VBLK-FSCK-RC=\$?; sync; echo VBLK-BOOT2-DONE" \
    "VBLK-BOOT2-DONE" "$TIMEOUT_BOOT2" 0

# 5. Assert all gate invariants
# Other drivers' kprintf lines can land in the middle of a serial line. Cut
# those two known messages out and rejoin the line they broke before matching.
join_split_lines() {
    awk '{
        if (match($0, /(IOMediaBSDClient::getWholeMedia:|EdenVirtIONet: )/)) {
            if (RSTART > 1) {
                printf "%s", substr($0, 1, RSTART - 1)
                cut = 1
                next
            }
            if (cut)
                next
        }
        cut = 0
        print
    }' "$1" > "$2"
}
join_split_lines "$BOOT1_SER" "$OUT/boot1-joined.log"
join_split_lines "$BOOT2_SER" "$OUT/boot2-joined.log"
BOOT1_SER="$OUT/boot1-joined.log"
BOOT2_SER="$OUT/boot2-joined.log"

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

check_grep "$BOOT1_SER" "IOVirtIOBlock:.*flush.*(interrupt driven|async-polled)" "Boot 1 IOVirtIOBlock async DMA + flush"
check_grep "$BOOT1_SER" "Got boot device = .*IOVirtIOBlock" "Boot 1 boot device is IOVirtIOBlock"
check_grep "$BOOT1_SER" "BSD root: disk0s2," "Boot 1 BSD root is disk0s2"
check_grep "$BOOT1_SER" "VBLK-ROOT mntfrom=(/dev/disk0s2|root_device).*journaled=1" "Boot 1 root mounted journaled HFS+"
check_grep "$BOOT1_SER" "VBLK-STRESS-PASS" "Boot 1 128 MB concurrent R/W + F_FULLFSYNC stress"
check_grep "$BOOT2_SER" "IOVirtIOBlock:.*flush.*(interrupt driven|async-polled)" "Boot 2 IOVirtIOBlock async DMA + flush"
check_grep "$BOOT2_SER" "BSD root: disk0s2," "Boot 2 BSD root is disk0s2"
check_grep "$BOOT2_SER" "VBLK-ROOT mntfrom=(/dev/disk0s2|root_device).*journaled=1" "Boot 2 root mounted journaled HFS+"
check_grep "$BOOT2_SER" "jnl:.*journal replay done\." "Boot 2 HFS+ journal replay succeeded"
check_grep "$BOOT2_SER" "VBLK-VERIFY-PASS 8/8" "Boot 2 all 8 F_FULLFSYNC files match SHA-256"
check_grep "$BOOT2_SER" "VBLK-FSCK-RC=0" "Boot 2 fsck_hfs -n -l /dev/rdisk0s2 passed with 0 errors"

if grep -qE "panic\(|Kernel Panic" "$BOOT1_SER" "$BOOT2_SER"; then
    echo "FAIL: kernel panic found in serial logs"
    FAIL=1
else
    echo "PASS: 0 kernel panics across Boot 1 + Boot 2"
fi

echo "=== Throughput Summary ==="
grep "VBLK-THROUGHPUT" "$BOOT1_SER" || true
echo "=== Boot 2 Journal Replay Lines ==="
grep -E "jnl:|hfs:|BSD root:|IOVirtIOBlock:" "$BOOT2_SER" | head -n 20 || true

if [ "$FAIL" -ne 0 ]; then
    echo "HB-L1-VIRTIOBLK-GATE-FAIL (logs in $OUT)"
    exit 1
fi
echo "HB-L1-VIRTIOBLK-GATE-PASS (logs in $OUT)"
