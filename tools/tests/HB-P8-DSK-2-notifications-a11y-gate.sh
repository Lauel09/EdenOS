#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P8-DSK-2-notifications-a11y-gate.sh -- Dual-arch (arm64 + amd64) cold-boot gate
# verifying Work Package P8-DSK-2:
#   - usernoted over in-tree SQLite3 WAL serving com.apple.usernoted.client +
#     com.apple.UNCUserNotification + notifyd DND key (com.edenos.focus.dnd)
#   - UserNotifications.framework (UNUserNotificationCenter FREEDOM auth, immediate &
#     timed triggers, pending->delivered promotion, action response callback, removal, DND)
#   - Legacy Foundation NSUserNotification / NSUserNotificationCenter bridged to usernoted
#   - CFUserNotificationDisplayNotice -> com.apple.UNCUserNotification
#   - AppKit NSAccessibility* canonical @"AX*" wire constants
#   - HIServices FREEDOM trust (AXAPIEnabled, AXIsProcessTrusted, AXIsProcessTrustedWithOptions)
#   - Cross-process AXUIElement + AXValue + AXObserver + AppKit NSAccessibilityServer
#   - Zero crash corpses, zero kernel panics
#
# Usage: tools/tests/HB-P8-DSK-2-notifications-a11y-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p8-dsk-2-notifications-a11y-gate"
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
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-DSK-2-notifications-a11y-probe.m"
SMP="${P8DSK2_SMP:-4}"
ARM64_TIMEOUT="${P8DSK2_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${P8DSK2_AMD64_TIMEOUT:-420}"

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
    printf 'HB-P8-DSK-2 %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P8-DSK-2 %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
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
            send_paced("echo P8DSK2-SHELL-$((6*7))\n")
            if wait_for(rb"P8DSK2-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond", flush=True); rc = 1
    if rc == 0:
        time.sleep(0.5); cmd_start = len(buf); send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True); rc = 1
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
    local arch_tag="$1" ser_log="$2" r1_pat="$3" r4_pat="$4"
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
    check  "R1-R3 loader handoff" "$ser_log" "$r1_pat"
    check  "R4-R7 XNU boot + HFS+ root" "$ser_log" "$r4_pat"
    check  "R8-R9 launchd + login:" "$ser_log" "login:"
    check  "UN FREEDOM authorization" "$ser_log" "P8DSK2-PASS UN-AUTH "
    check  "UN settings authorized" "$ser_log" "P8DSK2-PASS UN-SETTINGS "
    check  "UN immediate delivery + list" "$ser_log" "P8DSK2-PASS UN-IMMEDIATE "
    check  "usernoted SQLite WAL persisted" "$ser_log" "P8DSK2-PASS USERNOTED-SQLITE-WAL "
    check  "UN interactive action callback" "$ser_log" "P8DSK2-PASS UN-ACTION-CALLBACK "
    check  "UN timed trigger pending->delivered" "$ser_log" "P8DSK2-PASS UN-TIMER-PROMOTE "
    check  "UN delivered removal" "$ser_log" "P8DSK2-PASS UN-REMOVE "
    check  "UN DND + notifyd com.edenos.focus.dnd" "$ser_log" "P8DSK2-PASS UN-DND-NOTIFYD "
    check  "Legacy NSUserNotification bridge" "$ser_log" "P8DSK2-PASS NSUSERNOTIFICATION-BRIDGE "
    check  "CFUserNotificationDisplayNotice" "$ser_log" "P8DSK2-PASS CFUSERNOTIFICATION-NOTICE "
    check  "NSAccessibility canonical AX* constants" "$ser_log" "P8DSK2-PASS AX-WIRE-CONSTANTS "
    check  "HIServices FREEDOM trust" "$ser_log" "P8DSK2-PASS AX-FREEDOM-TRUST "
    check  "Cross-process AX SystemWide->FocusedApp" "$ser_log" "P8DSK2-PASS AX-SYSWIDE-FOCUSED-APP "
    check  "Cross-process AX tree walk + AXValue" "$ser_log" "P8DSK2-PASS AX-TREE-WALK-AND-VALUE "
    check  "Cross-process AXPress -> host action" "$ser_log" "P8DSK2-PASS AX-PERFORM-PRESS "
    check  "Cross-process AXSetValue + AXObserver" "$ser_log" "P8DSK2-PASS AX-SET-VALUE-AND-OBSERVER "
    check  "Overall probe summary fails=0" "$ser_log" "P8DSK2-PROBE-SUMMARY fails=0"
    check  "Zero crash corpses" "$ser_log" "P8DSK2-CRASHES=0"
    return "$fails"
}

run_arch() {
    local arch_tag="$1" dir="$OUT/$1"
    mkdir -p "$dir"
    local img="$dir/p8-dsk-2.img"
    local ser="$dir/serial.log" qlog="$dir/qemu.log"

    local guest_cmd="uname -a; /usr/local/bin/HB-P8-DSK-2-notifications-a11y-probe; ps aux | grep usernoted | grep -v grep || true; ls -la /var/db/usernoted || true; c=\$(ls -1 /Library/Logs/DiagnosticReports/*.crash /cores/* 2>/dev/null | wc -l | tr -d ' '); printf 'P8DSK2-CRASHES=%s\n' \"\$c\"; sync; printf 'P8DSK2-GATE-%s\n' 'DONE'"

    if [ "$arch_tag" = "arm64" ]; then
        acquire_buildlock
        mkdir -p "$SYSROOT_ARM64/usr/local/bin"
        "$TC/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
            --sysroot="$SDK_ARM64" -isysroot "$SDK_ARM64" \
            -F"$SYSROOT_ARM64/System/Library/Frameworks" \
            -F"$SYSROOT_ARM64/System/Library/PrivateFrameworks" \
            -F"$SDK_ARM64/System/Library/PrivateFrameworks" \
            -F"$SYSROOT_ARM64/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks" \
            -I"$ROOT/Frameworks" \
            -I"$ROOT/Frameworks/ApplicationServices" \
            -L"$SYSROOT_ARM64/usr/lib" \
            -fobjc-exceptions -O2 -Wall -Wextra \
            -o "$SYSROOT_ARM64/usr/local/bin/HB-P8-DSK-2-notifications-a11y-probe" \
            "$PROBE_SRC" \
            -framework CoreFoundation -framework Foundation -framework UserNotifications \
            -framework AppKit -framework ApplicationServices -framework HIServices -lobjc
        [ "$(lipo -archs "$SYSROOT_ARM64/usr/local/bin/HB-P8-DSK-2-notifications-a11y-probe")" = "arm64" ]
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
            --root "$SYSROOT_ARM64" -o "$img" > "$dir/mkimage.log" 2>&1
        normalize_mbr "$img"
        release_buildlock

        local qargs=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host
            -m 2G -smp "$SMP" -bios "$FW_ARM64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device virtio-rng-device -display none -serial stdio -monitor none -no-reboot)
        acquire_bootslot
        run_qemu_boot "$ser" "$qlog" "$guest_cmd" "P8DSK2-GATE-DONE" "$ARM64_TIMEOUT" "${qargs[@]}" || true
        release_bootslot
        verify_arch arm64 "$ser" "RAVYNOS-KERNEL-LOAD64|Darwin Kernel Version" "RELEASE_ARM64_QEMU_VIRT"
    else
        acquire_buildlock
        mkdir -p "$SYSROOT_AMD64/usr/local/bin"
        "$TC/clang" --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
            --sysroot="$SYSROOT_AMD64" -isysroot "$SYSROOT_AMD64" \
            -isystem "$SDK_ARM64/usr/include" \
            -F"$SYSROOT_AMD64/System/Library/Frameworks" \
            -F"$SYSROOT_AMD64/System/Library/PrivateFrameworks" \
            -F"$SDK_ARM64/System/Library/PrivateFrameworks" \
            -F"$SYSROOT_AMD64/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks" \
            -I"$ROOT/Frameworks" \
            -I"$ROOT/Frameworks/ApplicationServices" \
            -L"$SYSROOT_AMD64/usr/lib" -L"$SYSROOT_AMD64/usr/lib/system" \
            -fobjc-exceptions -O2 -Wall -Wextra \
            -o "$SYSROOT_AMD64/usr/local/bin/HB-P8-DSK-2-notifications-a11y-probe" \
            "$PROBE_SRC" \
            -framework CoreFoundation -framework Foundation -framework UserNotifications \
            -framework AppKit -framework ApplicationServices -framework HIServices -lobjc
        [ "$(lipo -archs "$SYSROOT_AMD64/usr/local/bin/HB-P8-DSK-2-notifications-a11y-probe")" = "x86_64" ]
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 256 \
            --root "$SYSROOT_AMD64" -o "$img" > "$dir/mkimage.log" 2>&1
        normalize_mbr "$img"
        release_buildlock

        local qargs=(qemu-system-x86_64 -M q35 -cpu Penryn -smp "$SMP" -m 2G -accel tcg
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device virtio-rng-pci -display none -serial stdio -monitor none -no-reboot -no-shutdown)
        acquire_bootslot
        run_qemu_boot "$ser" "$qlog" "$guest_cmd" "P8DSK2-GATE-DONE" "$AMD64_TIMEOUT" "${qargs[@]}" || true
        release_bootslot
        verify_arch amd64 "$ser" "RAVYNOS-KERNEL-LOAD|Darwin Kernel Version" "RELEASE_X86_64"
    fi
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P8-DSK-2-notifications-a11y-gate: ARM64 (-smp $SMP) ==="
    run_arch arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P8-DSK-2-notifications-a11y-gate: AMD64 (-smp $SMP) ==="
    run_arch amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P8-DSK-2-NOTIFICATIONS-A11Y-GATE: PASS (arch=$ARCH FAILS=0)"
    exit 0
fi
echo "HB-P8-DSK-2-NOTIFICATIONS-A11Y-GATE: FAIL (arch=$ARCH FAILS=$TOTAL_FAILS, logs in $OUT)"
exit 1
