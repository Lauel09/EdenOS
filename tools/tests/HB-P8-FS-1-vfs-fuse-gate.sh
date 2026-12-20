#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P8-FS-1-vfs-fuse-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) cold-boot gate
# verifying P8-FS-1:
#   1. IOVirtIOFS: xattr + com.apple.quarantine FREEDOM execve(), symlink/hardlink/
#      O_EXCL/O_TRUNC/rename, UBC mmap<->read/write coherency, getattrlistbulk(2)
#      over 500 files (< 50 ms on HVF), F_FULLFSYNC + kqueue EVFILT_VNODE.
#   2. EdenFUSE (/dev/fuse) + /usr/lib/libfuse.dylib: in-memory FUSE mount, full
#      POSIX/xattr/mmap/statfs round-trip, and clean umount with zero hung threads.
#
# Usage: tools/tests/HB-P8-FS-1-vfs-fuse-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p8-fs-1-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        -h|--help) echo "Usage: $0 [--arch arm64|amd64|both] [--out DIR]"; exit 0 ;;
        *) echo "Invalid argument: $1" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-FS-1-vfs-fuse-probe.c"
MEMFS_SRC="$ROOT/tools/tests/HB-P8-FS-1-memfs.c"
SMP="${P8_FS1_SMP:-2}"
ARM64_TIMEOUT="${P8_FS1_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${P8_FS1_AMD64_TIMEOUT:-420}"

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
    printf 'HB-P8-FS-1 %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-5 6 7 8 4 1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-FS-1 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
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

audit_binary() {
    local path="$1" want_arch="$2"
    [ -f "$path" ] || { echo "FAIL: missing $path" >&2; return 1; }
    local got_arch
    got_arch=$(lipo -archs "$path" 2>/dev/null || true)
    [ "$got_arch" = "$want_arch" ] || { echo "FAIL: $path arch=$got_arch want=$want_arch" >&2; return 1; }
    if otool -L "$path" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: host path leak in otool -L $path" >&2
        otool -L "$path" >&2
        return 1
    fi
    return 0
}

run_qemu_boot() {
    local ser_log="$1" qemu_log="$2" cmd="$3" marker="$4" timeout_s="$5"
    shift 5
    rm -f "$ser_log" "$qemu_log"
    python3 -u - "$ser_log" "$qemu_log" "$cmd" "$marker" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time
ser_p, qerr_p, cmd, marker, timeout_s = sys.argv[1:6]
argv = sys.argv[6:]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode("utf-8")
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
        proc.stdin.write(ch.encode("utf-8")); proc.stdin.flush(); pump(0.0); time.sleep(0.02)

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
            send_paced("echo P8FS1-SHELL-$((6*7))\n")
            if wait_for(rb"P8FS1-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond", flush=True); rc = 1
    if rc == 0:
        time.sleep(0.5); cmd_start = len(buf); send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True); rc = 1
        else:
            print(f"SERIAL-OK: saw {marker}", flush=True); time.sleep(0.6); pump(0.0)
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
    local arch_tag="$1" ser_log="$2"
    local fails=0
    check() {
        if grep -qE -- "$3" "$2"; then printf "  PASS  [%s] %s\n" "$arch_tag" "$1"
        else printf "  FAIL  [%s] %s (missing /%s/ in %s)\n" "$arch_tag" "$1" "$3" "$2"; fails=$((fails + 1)); fi
    }
    forbid() {
        if grep -qE -- "$2" "$ser_log"; then printf "  FAIL  [%s] %s\n" "$arch_tag" "$1"; fails=$((fails + 1))
        else printf "  PASS  [%s] %s\n" "$arch_tag" "$1"; fi
    }

    forbid "Zero kernel panics" "panic\(|Kernel Panic|Kernel panic|Debugger called:"
    check  "IOVirtIOFS attached (tag='edenhost')" "$ser_log" "IOVirtIOFS:.*tag='edenhost'"
    check  "EdenFUSE /dev/fuse + fuse VFS registered" "$ser_log" "EdenFUSE: registered /dev/fuse"
    check  "IOVirtIOFS CHECK1 xattr + quarantine FREEDOM execve" "$ser_log" "PASS \[virtiofs\] CHECK1_XATTR_FREEDOM"
    check  "IOVirtIOFS CHECK2 symlink/hardlink/O_EXCL/O_TRUNC/rename" "$ser_log" "PASS \[virtiofs\] CHECK2_POSIX_NAMESPACE"
    check  "IOVirtIOFS CHECK3 UBC mmap<->read/write coherency" "$ser_log" "PASS \[virtiofs\] CHECK3_UBC_MMAP_COHERENCY"
    check  "IOVirtIOFS CHECK4 getattrlistbulk 500 files" "$ser_log" "PASS \[virtiofs\] CHECK4_GETATTRLISTBULK_500"
    check  "IOVirtIOFS CHECK5 F_FULLFSYNC + kqueue EVFILT_VNODE" "$ser_log" "PASS \[virtiofs\] CHECK5_FULLFSYNC_KQUEUE"
    check  "IOVirtIOFS overall PASS FAILS=0" "$ser_log" "VIRTIOFS-P8-FS-1: PASS FAILS=0"
    check  "EdenFUSE UBC mmap<->read/write coherency" "$ser_log" "PASS \[edenfuse\] CHECK3_UBC_MMAP_COHERENCY"
    check  "EdenFUSE full POSIX/xattr/statfs round-trip" "$ser_log" "PASS \[edenfuse\] EDENFUSE_ROUNDTRIP"
    check  "EdenFUSE overall PASS FAILS=0" "$ser_log" "EDENFUSE-P8-FS-1: PASS FAILS=0"
    check  "EdenFUSE clean umount + daemon exit rc=0" "$ser_log" "EDENFUSE_UMOUNT_RC=0 MEMFS_WAIT_RC=0"
    check  "Zero ReportCrash corpses" "$ser_log" "RC_CORPSES=0"

    return "$fails"
}

run_arch() {
    local arch_tag="$1" dir="$OUT/$1"
    mkdir -p "$dir"
    local img="$dir/p8-fs-1.img"
    local shared="$dir/hostshare"
    local ser="$dir/serial.log" qlog="$dir/qemu.log"
    rm -rf "$shared" && mkdir -p "$shared"

    local want_arch="arm64" sysroot="$SYSROOT_ARM64" bulk_arg="--max-bulk-ms 50" hfs_free_mb=256
    if [ "$arch_tag" = "amd64" ]; then
        want_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
        bulk_arg=""
        hfs_free_mb=640
    fi

    acquire_buildlock
    mkdir -p "$sysroot/usr/local/bin"

    if [ "$arch_tag" = "arm64" ]; then
        "$TC/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
            --sysroot="$SDK_ARM64" -isysroot "$SDK_ARM64" \
            -L"$sysroot/usr/lib" -L"$SDK_ARM64/usr/lib/system" -fuse-ld="$TC/ld64.lld" \
            -O2 -Wall -Wextra "$PROBE_SRC" -o "$sysroot/usr/local/bin/HB-P8-FS-1-vfs-fuse-probe"
        "$TC/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
            --sysroot="$SDK_ARM64" -isysroot "$SDK_ARM64" \
            -I"$sysroot/usr/include" \
            -L"$sysroot/usr/lib" -L"$SDK_ARM64/usr/lib/system" -fuse-ld="$TC/ld64.lld" \
            -O2 -Wall -Wextra "$MEMFS_SRC" -lfuse -o "$sysroot/usr/local/bin/HB-P8-FS-1-memfs"
    else
        "$TC/clang" --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
            --sysroot="$sysroot" -isysroot "$sysroot" -isystem "$SDK_ARM64/usr/include" \
            -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" -fuse-ld="$TC/ld64.lld" \
            -O2 -Wall -Wextra "$PROBE_SRC" -o "$sysroot/usr/local/bin/HB-P8-FS-1-vfs-fuse-probe"
        "$TC/clang" --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
            --sysroot="$sysroot" -isysroot "$sysroot" -isystem "$SDK_ARM64/usr/include" \
            -I"$sysroot/usr/include" \
            -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" -fuse-ld="$TC/ld64.lld" \
            -O2 -Wall -Wextra "$MEMFS_SRC" -lfuse -o "$sysroot/usr/local/bin/HB-P8-FS-1-memfs"
    fi

    audit_binary "$sysroot/usr/lib/libfuse.dylib" "$want_arch"
    audit_binary "$sysroot/usr/local/bin/HB-P8-FS-1-vfs-fuse-probe" "$want_arch"
    audit_binary "$sysroot/usr/local/bin/HB-P8-FS-1-memfs" "$want_arch"

    if [ "$arch_tag" = "arm64" ]; then
        sh "$ROOT/tools/tests/B1-kc.sh" "$sysroot" > "$dir/kcgen.log" 2>&1 || { release_buildlock; echo "FAIL: B1-kc failed ($dir/kcgen.log)" >&2; return 1; }
    fi

    rm -f "$img" "${img%.img}.hfs.img" "${img%.img}.esp.img"
    sh "$ROOT/tools/mkimage.sh" --arch "$want_arch" --format real --hfs-free-mb "$hfs_free_mb" \
        --root "$sysroot" -o "$img" > "$dir/mkimage.log" 2>&1 || { release_buildlock; echo "FAIL: mkimage failed ($dir/mkimage.log)" >&2; return 1; }
    normalize_mbr "$img"
    release_buildlock

    local guest_cmd="mkdir -p /mnt/virtiofs /mnt/edenfuse && /sbin/mount_virtiofs edenhost /mnt/virtiofs && /usr/local/bin/HB-P8-FS-1-vfs-fuse-probe --virtiofs /mnt/virtiofs $bulk_arg && /usr/local/bin/HB-P8-FS-1-vfs-fuse-probe --unmount /mnt/virtiofs; ls -l /dev/fuse; /usr/local/bin/HB-P8-FS-1-memfs -f /mnt/edenfuse & MPID=\$!; sleep 1; /usr/local/bin/HB-P8-FS-1-vfs-fuse-probe --edenfuse /mnt/edenfuse; /usr/local/bin/HB-P8-FS-1-vfs-fuse-probe --unmount /mnt/edenfuse; URC=\$?; wait \$MPID; WRC=\$?; echo EDENFUSE_UMOUNT_RC=\$URC MEMFS_WAIT_RC=\$WRC; RC_CNT=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' '); echo RC_CORPSES=\$RC_CNT; printf 'P8FS1-GATE-%s\n' 'DONE'"

    if [ "$arch_tag" = "arm64" ]; then
        local qargs=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host
            -m 2G -smp "$SMP" -bios "$FW_ARM64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -fsdev "local,id=hostshare,path=$shared,security_model=none"
            -device virtio-9p-pci,fsdev=hostshare,mount_tag=edenhost,disable-legacy=on
            -device virtio-rng-device -display none -serial stdio -monitor none -no-reboot)
        acquire_bootslot
        run_qemu_boot "$ser" "$qlog" "$guest_cmd" "P8FS1-GATE-DONE" "$ARM64_TIMEOUT" "${qargs[@]}" || true
        release_bootslot
    else
        local qargs=(qemu-system-x86_64 -M q35 -cpu Penryn -smp "$SMP" -m 2G -accel tcg
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -fsdev "local,id=hostshare,path=$shared,security_model=none"
            -device virtio-9p-pci,fsdev=hostshare,mount_tag=edenhost,disable-legacy=on
            -device virtio-rng-pci -display none -serial stdio -monitor none -no-reboot -no-shutdown)
        acquire_bootslot
        run_qemu_boot "$ser" "$qlog" "$guest_cmd" "P8FS1-GATE-DONE" "$AMD64_TIMEOUT" "${qargs[@]}" || true
        release_bootslot
    fi

    verify_arch "$arch_tag" "$ser"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P8-FS-1-vfs-fuse-gate: ARM64 (HVF) ==="
    run_arch arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P8-FS-1-vfs-fuse-gate: AMD64 (TCG) ==="
    run_arch amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P8-FS-1-VFS-FUSE-GATE: PASS (arch=$ARCH FAILS=0)"
    exit 0
fi
echo "HB-P8-FS-1-VFS-FUSE-GATE: FAIL (arch=$ARCH FAILS=$TOTAL_FAILS, logs in $OUT)"
exit 1
