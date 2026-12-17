#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L1-smp4-gate.sh: Cold-boot 4-CPU SMP gate for ARM64 and AMD64 (<300 LoC).
# Usage: tools/tests/HB-L1-smp4-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="$ROOT/out/hb-l1-smp4-gate"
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

BUILD="$ROOT/../build"
COORD="$ROOT/../coord"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
[ -d "$SDK_ARM64/usr/include" ] || SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-L1-smp4-probe.c"
ARM64_DUR="${SMP4_ARM64_DURATION:-15}"
AMD64_DUR="${SMP4_AMD64_DURATION:-15}"
ARM64_TIMEOUT="${SMP4_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${SMP4_AMD64_TIMEOUT:-360}"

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
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-L1-smp4 %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L1-smp4 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

run_qemu_probe() {
    local arch_tag="$1" serial="$2" qerr="$3" dur="$4" timeout_s="$5"
    shift 5
    python3 - "$arch_tag" "$serial" "$qerr" "$dur" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time
arch, serial_p, qerr_p, dur_s, timeout_s = sys.argv[1:6]
argv = sys.argv[6:]
dur, timeout = int(dur_s), float(timeout_s)
cmds = [
    "root",
    "sysctl hw.ncpu hw.activecpu",
    f"/usr/local/bin/HB-L1-smp4-probe {dur} /tmp/hb-smp4-probe",
    "echo HB_L1_SMP4_GATE_EOF",
]
logf = open(serial_p, "wb", buffering=0)
errf = open(qerr_p, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)
buf = bytearray()
sent_login = False
idx = 0
last_send = 0.0
t0 = time.time()
rc, reason = 1, "timeout"
try:
    fd = proc.stdout.fileno()
    while time.time() - t0 < timeout:
        if proc.poll() is not None:
            reason = f"qemu exited ({proc.returncode})"
            break
        r, _, _ = select.select([fd], [], [], 0.5)
        if r:
            chunk = os.read(fd, 4096)
            if chunk:
                logf.write(chunk)
                buf.extend(chunk)
        txt = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf.decode("utf-8", "replace").replace("\r", ""))
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            while select.select([fd], [], [], 0.2)[0]:
                c = os.read(fd, 4096)
                if not c: break
                logf.write(c); buf.extend(c)
            reason = "kernel panic detected"
            break
        if re.search(r"^HB_L1_SMP4_GATE_EOF$", txt, re.M):
            rc, reason = 0, "completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode()); proc.stdin.flush()
            idx, last_send = 1, time.time()
        elif sent_login and idx < len(cmds):
            prev = cmds[idx - 1]
            if "HB-L1-smp4-probe" in prev:
                ready = ("HB_L1_SMP4_PROBE_PASS" in txt or "HB_L1_SMP4_PROBE_FAIL" in txt)
                if ready and (time.time() - last_send) >= 2.0:
                    proc.stdin.write((cmds[idx] + "\n").encode()); proc.stdin.flush()
                    idx, last_send = idx + 1, time.time()
            else:
                gap = 4.0 if idx == 1 else 3.0
                if (time.time() - last_send) >= gap:
                    proc.stdin.write((cmds[idx] + "\n").encode()); proc.stdin.flush()
                    idx, last_send = idx + 1, time.time()
finally:
    try:
        proc.terminate(); proc.wait(timeout=3)
    except Exception:
        try: proc.kill(); proc.wait(timeout=2)
        except Exception: pass
    logf.close(); errf.close()
print(f"[{arch}] QEMU rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY
}

verify_log() {
    local arch_tag="$1" serial="$2" clean="$3" r1_pat="$4" r4_pat="$5"
    python3 - "$serial" "$clean" <<'PY'
import re, sys
s = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
open(sys.argv[2], "w", encoding="utf-8").write(s)
PY
    local fails=0
    check() {
        if grep -Eq -- "$2" "$clean"; then printf "  PASS  [%s] %s\n" "$arch_tag" "$1"
        else printf "  FAIL  [%s] %s (missing /%s/)\n" "$arch_tag" "$1" "$2"; fails=$((fails + 1)); fi
    }
    forbid() {
        if grep -Eq -- "$2" "$clean"; then printf "  FAIL  [%s] %s (found /%s/)\n" "$arch_tag" "$1" "$2"; fails=$((fails + 1))
        else printf "  PASS  [%s] %s\n" "$arch_tag" "$1"; fi
    }
    forbid "Zero kernel panics" "panic\(|Kernel panic|Debugger called:"
    check  "R1-R3 loader handoff" "$r1_pat"
    check  "R4-R7 XNU boot + root" "$r4_pat"
    check  "R8-R9 launchd + login" "login:"
    check  "sysctl hw.ncpu=4 activecpu=4" "PROBE_SYSCTL=OK.*hw\.ncpu=4 hw\.activecpu=4"
    check  "8-thread fork/exec" "^PROBE_FORK_EXEC=OK ops=[1-9]"
    check  "8-thread Mach port IPC" "^PROBE_MACH_IPC=OK ops=[1-9]"
    check  "8-thread mmap/munmap TLB" "^PROBE_MMAP_TLB=OK ops=[1-9]"
    check  "8-thread HFS+ SHA-256 R/W" "^PROBE_HFS_SHA256=OK ops=[1-9]"
    check  "Probe overall PASS" "^HB_L1_SMP4_PROBE_PASS "
    return "$fails"
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    mkdir -p "$SYSROOT_ARM64/usr/local/bin"
    "$TC/clang" --target=aarch64-apple-darwin -O2 -Wall -Wextra -mmacos-version-min=10.15 \
        --sysroot="$SDK_ARM64" -o "$SYSROOT_ARM64/usr/local/bin/HB-L1-smp4-probe" \
        "$PROBE_SRC" -lSystem > "$dir/build.log" 2>&1
    file "$SYSROOT_ARM64/usr/local/bin/HB-L1-smp4-probe" | grep -q 'arm64' || {
        echo "FAIL: arm64 probe wrong arch"; exit 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/smp4.img" --verify > "$dir/mkimage.log" 2>&1
    release_buildlock

    acquire_bootslot
    run_qemu_probe arm64 "$dir/serial.log" "$dir/qemu.stderr" "$ARM64_DUR" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 4G -smp 4 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/smp4.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/smp4.hfs.img" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -device virtio-rng-device -snapshot -display none \
        -serial stdio -monitor none -no-reboot || true
    release_bootslot

    verify_log arm64 "$dir/serial.log" "$dir/serial.clean.log" \
        "RAVYNOS-KERNEL-LOAD64|Darwin Kernel Version" \
        "RELEASE_ARM64_QEMU_VIRT"
}

run_amd64() {
    local dir="$OUT/amd64"; mkdir -p "$dir"
    local img_base="${SMP4_AMD64_IMG_BASE:-$ROOT/out/amd64-bringup/eden-amd64}"
    mkdir -p "$SYSROOT_AMD64/usr/local/bin"
    "$TC/clang" --target=x86_64-apple-darwin -O2 -Wall -Wextra -mmacos-version-min=10.15 \
        --sysroot="$SDK_AMD64" -o "$SYSROOT_AMD64/usr/local/bin/HB-L1-smp4-probe" \
        "$PROBE_SRC" -lSystem > "$dir/build.log" 2>&1
    file "$SYSROOT_AMD64/usr/local/bin/HB-L1-smp4-probe" | grep -q 'x86_64' || {
        echo "FAIL: amd64 probe wrong arch"; exit 1; }
    if [ "${SMP4_AMD64_REBUILD:-1}" = "1" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
            -o "${img_base}.img" --verify > "$dir/mkimage.log" 2>&1
    fi

    acquire_bootslot
    run_qemu_probe amd64 "$dir/serial.log" "$dir/qemu.stderr" "$AMD64_DUR" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -smp 4 -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=${img_base}.esp.img,format=raw,file.locking=off" \
        -drive "file=${img_base}.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true
    release_bootslot

    verify_log amd64 "$dir/serial.log" "$dir/serial.clean.log" \
        "RAVYNOS-KERNEL-LOAD|Darwin Kernel Version" \
        "RELEASE_X86_64"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-L1-smp4-gate: ARM64 -smp 4 ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-L1-smp4-gate: AMD64 -smp 4 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-L1-SMP4-GATE: PASS (arch=$ARCH)"
    exit 0
fi
echo "HB-L1-SMP4-GATE: FAIL (arch=$ARCH fails=$TOTAL_FAILS)"
exit 1
