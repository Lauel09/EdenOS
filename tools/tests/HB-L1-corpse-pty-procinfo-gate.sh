#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L1-corpse-pty-procinfo-gate.sh: Dual-arch (arm64 + amd64) cold-boot gate (<300 LoC).
# Usage: tools/tests/HB-L1-corpse-pty-procinfo-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="$ROOT/out/hb-l1-corpse-pty-procinfo-gate"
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
PROBE_SRC="$ROOT/tools/tests/HB-L1-corpse-pty-procinfo-probe.c"
RC_SRC="$ROOT/CoreServices/ReportCrash/ReportCrash.c"
RC_PLIST="$ROOT/CoreServices/ReportCrash/com.apple.ReportCrash.plist"
ARM64_TIMEOUT="${CORPSE_PTY_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${CORPSE_PTY_AMD64_TIMEOUT:-360}"

CCACHE=""
command -v ccache >/dev/null 2>&1 && CCACHE="ccache"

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
    printf 'HB-L1-corpse-pty-procinfo %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-L1-corpse-pty-procinfo %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

check_lipo_arch() {
    local bin="$1" want="$2" got
    got=$(lipo -archs "$bin" 2>/dev/null || true)
    if [ "$got" != "$want" ]; then
        echo "FAIL: lipo -archs $bin = '$got' (expected '$want')" >&2
        return 1
    fi
}

run_qemu_probe() {
    local arch_tag="$1" serial="$2" qerr="$3" timeout_s="$4"
    shift 4
    python3 - "$arch_tag" "$serial" "$qerr" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time
arch, serial_p, qerr_p, timeout_s = sys.argv[1:5]
argv = sys.argv[5:]
timeout = float(timeout_s)
cmds = [
    "root",
    "ps -axo pid,comm | grep ReportCrash; /usr/local/bin/HB-L1-corpse-pty-procinfo-probe; echo PROBE_RC=$?",
    "echo HB_L1_CORPSE_PTY_PROCINFO_EOF",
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
        if re.search(r"^HB_L1_CORPSE_PTY_PROCINFO_EOF$", txt, re.M):
            rc, reason = 0, "completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode()); proc.stdin.flush()
            idx, last_send = 1, time.time()
        elif sent_login and idx < len(cmds):
            prev = cmds[idx - 1]
            if "HB-L1-corpse-pty-procinfo-probe" in prev:
                ready = bool(re.search(r"^PROBE_RC=[0-9]+$", txt, re.M))
                if ready and (time.time() - last_send) >= 2.0:
                    proc.stdin.write((cmds[idx] + "\n").encode()); proc.stdin.flush()
                    idx, last_send = idx + 1, time.time()
            else:
                if (time.time() - last_send) >= 4.0:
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
    forbid "Zero EXC_CORPSE_NOTIFY error code: 5" "Failed to send exception EXC_CORPSE_NOTIFY\. error code: 5"
    check  "R1-R3 loader handoff" "$r1_pat"
    check  "R4-R7 XNU boot + root" "$r4_pat"
    check  "R8-R9 launchd + login" "login:"
    check  "Test A: SIGSEGV crash report" "CORPSE_PASS:"
    check  "Test B: proc_pidinfo/proc_pidfdinfo" "PROCINFO_PASS:"
    check  "Test C: nested PTY + SIGWINCH + job control" "PTY_PASS:"
    check  "Probe overall ALL PASS" "HB-L1-CORPSE-PTY-PROCINFO-PROBE: ALL PASS"
    return "$fails"
}

build_and_stage() {
    local arch_tag="$1" target="$2" sdk="$3" sysroot="$4" lipo_want="$5" dir="$6"
    mkdir -p "$sysroot/System/Library/CoreServices" \
             "$sysroot/System/Library/LaunchDaemons" \
             "$sysroot/Library/Logs/DiagnosticReports" \
             "$sysroot/usr/local/bin"
    $CCACHE "$TC/clang" --target="$target" -O2 -Wall -Wextra -mmacos-version-min=10.15 \
        --sysroot="$sdk" -o "$sysroot/System/Library/CoreServices/ReportCrash" \
        "$RC_SRC" -lSystem > "$dir/build-rc.log" 2>&1
    cp -f "$RC_PLIST" "$sysroot/System/Library/LaunchDaemons/com.apple.ReportCrash.plist"
    $CCACHE "$TC/clang" --target="$target" -O2 -Wall -Wextra -mmacos-version-min=10.15 \
        --sysroot="$sdk" -o "$sysroot/usr/local/bin/HB-L1-corpse-pty-procinfo-probe" \
        "$PROBE_SRC" -lSystem > "$dir/build-probe.log" 2>&1
    check_lipo_arch "$sysroot/System/Library/CoreServices/ReportCrash" "$lipo_want"
    check_lipo_arch "$sysroot/usr/local/bin/HB-L1-corpse-pty-procinfo-probe" "$lipo_want"
    check_lipo_arch "$sysroot/usr/lib/system/libsystem_kernel.dylib" "$lipo_want"
    check_lipo_arch "$sysroot/System/Library/Kernels/kernel" "$lipo_want"
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage arm64 aarch64-apple-darwin "$SDK_ARM64" "$SYSROOT_ARM64" arm64 "$dir"
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/corpse-pty-procinfo.img" --verify > "$dir/mkimage.log" 2>&1
    release_buildlock

    acquire_bootslot
    run_qemu_probe arm64 "$dir/serial.log" "$dir/qemu.stderr" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/corpse-pty-procinfo.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/corpse-pty-procinfo.hfs.img" \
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
    build_and_stage amd64 x86_64-apple-darwin "$SDK_AMD64" "$SYSROOT_AMD64" x86_64 "$dir"
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        -o "$dir/corpse-pty-procinfo.img" --verify > "$dir/mkimage.log" 2>&1

    acquire_bootslot
    run_qemu_probe amd64 "$dir/serial.log" "$dir/qemu.stderr" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -smp 2 -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$dir/corpse-pty-procinfo.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/corpse-pty-procinfo.hfs.img,format=raw,file.locking=off" \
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
    echo "=== HB-L1-corpse-pty-procinfo-gate: ARM64 ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-L1-corpse-pty-procinfo-gate: AMD64 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-L1-CORPSE-PTY-PROCINFO-GATE: PASS ($ARCH)"
    exit 0
fi
echo "HB-L1-CORPSE-PTY-PROCINFO-GATE: FAIL (failed_arches=$TOTAL_FAILS)"
exit 1
