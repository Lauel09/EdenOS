#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L1-virtioblk-root-gate.sh -- Dual-arch (arm64 + amd64) cold-boot virtio-blk-pci
# root HFS+ + F_FULLFSYNC + dirty-reboot journal replay + secondary AHCI gate (<300 LoC).
# Usage: tools/tests/HB-L1-virtioblk-root-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="$ROOT/out/hb-l1-virtioblk-root-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
[ -d "$SDK_ARM64/usr/include" ] || SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-L1-virtioblk-probe.c"
SMP="${VBLK_SMP:-4}"
ARM64_T1="${VBLK_ARM64_T1:-240}"
ARM64_T2="${VBLK_ARM64_T2:-180}"
AMD64_T1="${VBLK_AMD64_T1:-420}"
AMD64_T2="${VBLK_AMD64_T2:-300}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-L1-virtioblk-root %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-4 5 6 7 8 1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L1-virtioblk-root %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

normalize_mbr() {
    python3 - "$1" <<'PY'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PY
}

run_qemu_boot() {
    local ser_log="$1" qemu_log="$2" cmd="$3" marker="$4" timeout_s="$5" hard_kill="$6"
    shift 6
    rm -f "$ser_log" "$qemu_log"
    python3 -u - "$ser_log" "$qemu_log" "$cmd" "$marker" "$timeout_s" "$hard_kill" "$@" <<'PY'
import os, re, select, signal, subprocess, sys, time
ser_p, qerr_p, cmd, marker, timeout_s, hard_kill = sys.argv[1:7]
argv = sys.argv[7:]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode("utf-8")
hard_kill = (hard_kill == "1")
ser_f = open(ser_p, "wb")
err_f = open(qerr_p, "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            c = os.read(proc.stdout.fileno(), 65536)
            if c:
                ser_f.write(c); ser_f.flush(); buf.extend(c); return len(c)
        except BlockingIOError:
            pass
    return 0

def send_paced(s):
    for ch in s:
        proc.stdin.write(ch.encode("utf-8")); proc.stdin.flush(); pump(0.0); time.sleep(0.025)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data): return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Kernel panic" in data or b"Debugger called:" in data:
            t = time.time() + 2.0
            while time.time() < t: pump(0.1)
            print("SERIAL-FAIL: kernel panic detected", flush=True); return -2
        if proc.poll() is not None:
            pump(0.0)
            if re.search(pat, bytes(buf[start:])): return len(buf)
            print(f"SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True); return -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"SERIAL-FAIL: no login prompt (rc={pos})", flush=True); rc = 1
    else:
        time.sleep(0.5); send_paced("root\n")
        t_end = min(deadline, time.time() + 40.0); ok = False
        while time.time() < t_end:
            pump(0.1); tail = bytes(buf[pos:])
            if b"Password:" in tail: send_paced("\n"); pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail): ok = True; break
        if not ok:
            send_paced("echo VBLK-SHELL-$((6*7))\n")
            if wait_for(rb"VBLK-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond", flush=True); rc = 1
    if rc == 0:
        time.sleep(0.5); cmd_start = len(buf); send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True); rc = 1
        elif hard_kill:
            time.sleep(0.5); pump(0.0); os.kill(proc.pid, signal.SIGKILL); proc.wait()
            print(f"SERIAL-OK: hard-killed QEMU pid {proc.pid} after {marker}", flush=True)
        else:
            print(f"SERIAL-OK: saw {marker}", flush=True); time.sleep(0.8); pump(0.0)
            proc.terminate()
            try: proc.wait(timeout=5)
            except subprocess.TimeoutExpired: proc.kill(); proc.wait()
finally:
    if proc.poll() is None: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
sys.exit(rc)
PY
}

verify_arch() {
    local arch_tag="$1" b1="$2" b2="$3" r1_pat="$4" r4_pat="$5"
    local fails=0
    check() {
        if grep -qE -- "$3" "$2"; then printf "  PASS  [%s] %s\n" "$arch_tag" "$1"
        else printf "  FAIL  [%s] %s (missing /%s/ in %s)\n" "$arch_tag" "$1" "$3" "$2"; fails=$((fails + 1)); fi
    }
    forbid() {
        if grep -qE -- "$2" "$b1" "$b2"; then printf "  FAIL  [%s] %s\n" "$arch_tag" "$1"; fails=$((fails + 1))
        else printf "  PASS  [%s] %s\n" "$arch_tag" "$1"; fi
    }
    forbid "Zero kernel panics (Boot 1 + Boot 2)" "panic\(|Kernel Panic|Kernel panic|Debugger called:"
    check  "R1-R3 loader handoff" "$b1" "$r1_pat"
    check  "R4-R7 XNU boot + HFS+ root" "$b1" "$r4_pat"
    check  "R8-R9 launchd + login:" "$b1" "login:"
    check  "Boot 1 IOVirtIOBlock flush + async DMA" "$b1" "IOVirtIOBlock:.*flush.*(interrupt driven|async-polled)"
    check  "Boot 1 root device is IOVirtIOBlock" "$b1" "Got boot device = .*IOVirtIOBlock"
    check  "Boot 1 journaled HFS+ root mounted" "$b1" "VBLK-ROOT mntfrom=(/dev/disk[0-9]+s2|root_device) fstype=hfs .*journaled=1"
    check  "Boot 1 32+ MiB F_FULLFSYNC stress PASS" "$b1" "VBLK-STRESS-PASS .*durable_MB=(3[2-9]|[4-9][0-9])"
    check  "Boot 2 root device is IOVirtIOBlock" "$b2" "Got boot device = .*IOVirtIOBlock"
    check  "Boot 2 HFS+ journal replay done" "$b2" "jnl:.*journal replay done\."
    check  "Boot 2 8/8 SHA-256 verify PASS" "$b2" "VBLK-VERIFY-PASS 8/8"
    check  "Boot 2 fsck_hfs -n clean (rc=0)" "$b2" "VBLK-FSCK-RC=0"
    check  "Boot 2 secondary AHCI disk present (/dev/disk1)" "$b2" "/dev/disk1"
    grep "VBLK-THROUGHPUT" "$b1" || true
    return "$fails"
}

run_arch() {
    local arch_tag="$1" dir="$OUT/$1"
    mkdir -p "$dir"
    local img="$dir/virtioblk.img" sec="$dir/secondary-ahci.img"
    local b1="$dir/boot1-serial.log" b1q="$dir/boot1-qemu.log"
    local b2="$dir/boot2-serial.log" b2q="$dir/boot2-qemu.log"
    dd if=/dev/zero of="$sec" bs=1m count=16 >/dev/null 2>&1

    if [ "$arch_tag" = "arm64" ]; then
        acquire_buildlock
        mkdir -p "$SYSROOT_ARM64/usr/local/bin"
        "$TC/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
            --sysroot="$SDK_ARM64" -isysroot "$SDK_ARM64" -L"$SYSROOT_ARM64/usr/lib" \
            -O2 -Wall -Wextra -pthread -o "$SYSROOT_ARM64/usr/local/bin/HB-L1-virtioblk-probe" "$PROBE_SRC"
        [ "$(lipo -archs "$SYSROOT_ARM64/usr/local/bin/HB-L1-virtioblk-probe")" = "arm64" ]
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
            --root "$SYSROOT_ARM64" -o "$img" > "$dir/mkimage.log" 2>&1
        normalize_mbr "$img"
        release_buildlock

        local qargs=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host
            -m 2G -smp "$SMP" -bios "$FW_ARM64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device ahci,id=ahci0
            -drive "if=none,id=sec,format=raw,file=$sec"
            -device ide-hd,drive=sec,bus=ahci0.0
            -device virtio-rng-device -display none -serial stdio -monitor none -no-reboot)
        local b2cmd="ls /dev/disk0 /dev/disk0s2 /dev/disk1 && /usr/local/bin/HB-L1-virtioblk-probe verify && /sbin/fsck_hfs -n -l /dev/rdisk0s2; printf 'VBLK-FSCK-RC=%d\n' \$?; sync; printf 'VBLK-BOOT2-%s\n' 'DONE'"
        acquire_bootslot
        run_qemu_boot "$b1" "$b1q" "/usr/local/bin/HB-L1-virtioblk-probe stress 16 12 4" "VBLK-READY-FOR-HARD-RESET" "$ARM64_T1" 1 "${qargs[@]}" || true
        run_qemu_boot "$b2" "$b2q" "$b2cmd" "VBLK-BOOT2-DONE" "$ARM64_T2" 0 "${qargs[@]}" || true
        release_bootslot
        verify_arch arm64 "$b1" "$b2" "RAVYNOS-KERNEL-LOAD64|Darwin Kernel Version" "RELEASE_ARM64_QEMU_VIRT"
    else
        mkdir -p "$SYSROOT_AMD64/usr/local/bin"
        "$TC/clang" --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
            --sysroot="$SDK_AMD64" -isysroot "$SDK_AMD64" -L"$SYSROOT_AMD64/usr/lib" \
            -O2 -Wall -Wextra -pthread -o "$SYSROOT_AMD64/usr/local/bin/HB-L1-virtioblk-probe" "$PROBE_SRC"
        [ "$(lipo -archs "$SYSROOT_AMD64/usr/local/bin/HB-L1-virtioblk-probe")" = "x86_64" ]
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 256 \
            --root "$SYSROOT_AMD64" -o "$img" > "$dir/mkimage.log" 2>&1
        normalize_mbr "$img"

        local qargs=(qemu-system-x86_64 -M q35 -cpu Penryn -smp "$SMP" -m 2G -accel tcg
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -drive "if=none,id=sec,format=raw,file=$sec"
            -device ide-hd,drive=sec,bus=ide.0
            -device virtio-rng-pci -display none -serial stdio -monitor none -no-reboot -no-shutdown)
        local b2cmd="ls /dev/disk0 /dev/disk0s2 /dev/disk1 && /usr/local/bin/HB-L1-virtioblk-probe verify && /sbin/fsck_hfs -n -l /dev/rdisk0s2; printf 'VBLK-FSCK-RC=%d\n' \$?; sync; printf 'VBLK-BOOT2-%s\n' 'DONE'"
        acquire_bootslot
        run_qemu_boot "$b1" "$b1q" "/usr/local/bin/HB-L1-virtioblk-probe stress 4 2 4" "VBLK-READY-FOR-HARD-RESET" "$AMD64_T1" 1 "${qargs[@]}" || true
        run_qemu_boot "$b2" "$b2q" "$b2cmd" "VBLK-BOOT2-DONE" "$AMD64_T2" 0 "${qargs[@]}" || true
        release_bootslot
        verify_arch amd64 "$b1" "$b2" "RAVYNOS-KERNEL-LOAD|Darwin Kernel Version" "RELEASE_X86_64"
    fi
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-L1-virtioblk-root-gate: ARM64 (-smp $SMP) ==="
    run_arch arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-L1-virtioblk-root-gate: AMD64 (-smp $SMP) ==="
    run_arch amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-L1-VIRTIOBLK-ROOT-GATE: PASS (arch=$ARCH)"
    exit 0
fi
echo "HB-L1-VIRTIOBLK-ROOT-GATE: FAIL (arch=$ARCH fails=$TOTAL_FAILS, logs in $OUT)"
exit 1
