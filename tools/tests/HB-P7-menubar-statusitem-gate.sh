#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-menubar-statusitem-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) gate for
# P7-T9 Polished 24pt Top Menu Bar, SystemUIServer, Interactive Popovers, and
# Cross-Process NSStatusItem Hosting.
# Usage: tools/tests/HB-P7-menubar-statusitem-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
fi
if [ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/bin" ]; then
    export PATH="$BREW_PREFIX/bin:$PATH"
elif [ -d /opt/homebrew/bin ]; then
    export PATH="/opt/homebrew/bin:$PATH"
fi
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="$ROOT/out/hb-p7-menubar-statusitem-gate"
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

find_edk2() {
    local fname="$1" cand
    for cand in \
        ${BREW_PREFIX:+"$BREW_PREFIX/share/qemu/$fname"} \
        "/opt/homebrew/share/qemu/$fname" \
        "/usr/local/share/qemu/$fname" \
        "/usr/share/qemu/$fname" \
        "/usr/share/edk2/aarch64/$fname" \
        "/usr/share/edk2/ovmf/$fname"; do
        if [ -r "$cand" ]; then
            echo "$cand"
            return 0
        fi
    done
    echo "FAIL: EDK2 firmware not found: $fname" >&2
    return 1
}

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD="$ROOT/../coord"
FLEET_DIR="${FLEET_DIR:-$ROOT/../fleet}"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
[ -d "$SDK_ARM64/usr/include" ] || SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
[ -d "$SDK_AMD64/usr/include" ] || SDK_AMD64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-$(find_edk2 edk2-aarch64-code.fd || true)}"
FW_AMD64="${OVMF_CODE:-$(find_edk2 edk2-x86_64-code.fd || true)}"
PROBE_SRC="$ROOT/tools/tests/HB-P7-menubar-statusitem-probe.c"
ARM64_TIMEOUT="${SUI_GATE_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${SUI_GATE_AMD64_TIMEOUT:-360}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    rm -f "$FLEET_DIR/x86-boot-allowed"
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o
        o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"
            continue
        fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-menubar-statusitem %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P7-menubar-statusitem %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

verify_binary() {
    local arch_tag="$1" bin="$2"
    sh "$ROOT/tools/fleet/verify-bin.sh" "$arch_tag" "$bin"
}

build_and_stage() {
    local arch_tag="$1" target="$2" sdk="$3" sysroot="$4" lipo_want="$5" dir="$6"
    local cpu_flags=""
    if [ "$arch_tag" = "amd64" ]; then
        cpu_flags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    mkdir -p "$sysroot/System/Library/CoreServices" \
             "$sysroot/System/Library/LaunchAgents" \
             "$sysroot/usr/local/bin"

    # 1. Build & stage /System/Library/CoreServices/SystemUIServer
    local sui_bin="$sysroot/System/Library/CoreServices/SystemUIServer"
    "$TC/usr/bin/clang" --target="$target" $cpu_flags --sysroot="$sdk" -mmacos-version-min=10.15 \
        -O2 -Wall -Wextra -Wno-nullability-completeness -Wno-four-char-constants -Wno-deprecated-declarations \
        -I"$ROOT/CoreServices/SystemUIServer" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -I"$ROOT/Frameworks" \
        -iframework "$sdk/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/PrivateFrameworks" \
        -fuse-ld="$TC/usr/bin/ld64" \
        -L"$sdk/usr/lib/system" -L"$sysroot/usr/lib" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        -o "$sui_bin" \
        "$ROOT/CoreServices/SystemUIServer/SystemUIServer.m" \
        -lSystem -lobjc -lpthread \
        -framework Foundation -framework CoreFoundation \
        -framework IOSurface -framework IOKit -framework SkyLight \
        -framework SystemConfiguration -framework CoreWLAN -framework CoreAudio \
        > "$dir/build-sui.log" 2>&1 || { echo "FAIL: build SystemUIServer ($arch_tag)" >&2; cat "$dir/build-sui.log" >&2; return 1; }
    chmod 755 "$sui_bin"
    cp -f "$ROOT/CoreServices/SystemUIServer/com.apple.SystemUIServer.plist" \
        "$sysroot/System/Library/LaunchAgents/com.apple.SystemUIServer.plist"

    # 2. Build & stage /usr/local/bin/HB-P7-menubar-statusitem-probe
    local probe_bin="$sysroot/usr/local/bin/HB-P7-menubar-statusitem-probe"
    "$TC/usr/bin/clang" --target="$target" $cpu_flags --sysroot="$sdk" -mmacos-version-min=10.15 \
        -O2 -Wall -Wextra -Wno-four-char-constants -Wno-deprecated-declarations \
        -I"$ROOT/CoreServices/SystemUIServer" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -I"$ROOT/Frameworks" \
        -iframework "$sdk/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/Frameworks" \
        -fuse-ld="$TC/usr/bin/ld64" \
        -L"$sdk/usr/lib/system" -L"$sysroot/usr/lib" \
        -F"$sysroot/System/Library/Frameworks" \
        -o "$probe_bin" \
        "$PROBE_SRC" \
        -lSystem -framework CoreFoundation -framework CoreAudio -framework IOSurface \
        > "$dir/build-probe.log" 2>&1 || { echo "FAIL: build probe ($arch_tag)" >&2; cat "$dir/build-probe.log" >&2; return 1; }
    chmod 755 "$probe_bin"

    # 3. Verify lipo -archs, zero host leaks & zero AVX via verify-bin.sh
    verify_binary "$arch_tag" "$sui_bin" || return 1
    verify_binary "$arch_tag" "$probe_bin" || return 1
}

run_qemu_probe() {
    local arch_tag="$1" serial="$2" qerr="$3" timeout_s="$4"
    shift 4
    python3 - "$arch_tag" "$serial" "$qerr" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time
arch, serial_p, qerr_p, timeout_s = sys.argv[1:5]
argv = sys.argv[5:]
timeout = float(timeout_s)
guest_cmd = (
    "ps -axo pid,comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 & sleep 2); "
    "/usr/local/bin/HB-P7-menubar-statusitem-probe --auth-session || true; "
    "ps -axo pid,comm | grep -q '[S]ystemUIServer' || (/System/Library/CoreServices/SystemUIServer >/tmp/systemuiserver.log 2>&1 & sleep 2); "
    "i=0; while [ $i -lt 90 ] && ! grep -q 'locked=0' /tmp/systemuiserver.ready 2>/dev/null; do sleep 1; i=$((i+1)); done; "
    "cat /tmp/systemuiserver.ready 2>/dev/null || true; "
    "/usr/local/bin/HB-P7-menubar-statusitem-probe; echo PROBE_RC=$?; "
    "echo CRASH_COUNT=$(ls -1 /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); "
    "echo HB_P7_MENUBAR_STATUSITEM_EOF"
)
cmds = ["root", guest_cmd]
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
        if re.search(r"^HB_P7_MENUBAR_STATUSITEM_EOF$", txt, re.M):
            rc, reason = 0, "completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode()); proc.stdin.flush()
            idx, last_send = 1, time.time()
        elif sent_login and idx < len(cmds):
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
    local arch_tag="$1" serial="$2" clean="$3"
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
    check  "Zero ReportCrash corpses" "^CRASH_COUNT=0$"
    check  "SUI_SERVICE_LIVE" "^PASS  SUI_SERVICE_LIVE"
    check  "SUI_AUDIO_LIVE_SYNC" "^PASS  SUI_AUDIO_LIVE_SYNC"
    check  "SUI_STATUSITEM_LIFECYCLE" "^PASS  SUI_STATUSITEM_LIFECYCLE"
    check  "SUI_DEAD_CLIENT_REAP" "^PASS  SUI_DEAD_CLIENT_REAP"
    check  "SUI_APPEARANCE_TOGGLE" "^PASS  SUI_APPEARANCE_TOGGLE"
    check  "SUI_MENUBAR_CLICK_TO_SWITCH" "^PASS  SUI_MENUBAR_CLICK_TO_SWITCH"
    check  "SUI_HELP_MENU_HITTEST" "^PASS  SUI_HELP_MENU_HITTEST"
    check  "SUI_EDEN_SETTINGS_ACTION" "^PASS  SUI_EDEN_SETTINGS_ACTION"
    check  "SUI_DISPLAY_GEOMETRY_ALIGN" "^PASS  SUI_DISPLAY_GEOMETRY_ALIGN"
    check  "SUI_ESC_CLEARS_PILL" "^PASS  SUI_ESC_CLEARS_PILL"
    check  "SUI_NETWORK_NON_LOOPBACK" "^PASS  SUI_NETWORK_NON_LOOPBACK"
    check  "SUI_SINGLE_INSTANCE_SETTINGS" "^PASS  SUI_SINGLE_INSTANCE_SETTINGS"
    check  "Probe FAILS=0" "^HB-P7-MENUBAR-STATUSITEM-PROBE: FAILS=0$"
    check  "Probe exit code 0" "^PROBE_RC=0$"
    return "$fails"
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage arm64 aarch64-apple-darwin "$SDK_ARM64" "$SYSROOT_ARM64" arm64 "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/menubar-sui.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage arm64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1; }
    release_buildlock

    acquire_bootslot
    run_qemu_probe arm64 "$dir/serial.log" "$dir/qemu.stderr" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/menubar-sui.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/menubar-sui.hfs.img" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -device ramfb \
        -device virtio-rng-device -snapshot -display none \
        -serial stdio -monitor none -no-reboot || true
    release_bootslot

    verify_log arm64 "$dir/serial.log" "$dir/serial.clean.log"
}

run_amd64() {
    local dir="$OUT/amd64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage amd64 x86_64-apple-darwin "$SDK_AMD64" "$SYSROOT_AMD64" x86_64 "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        -o "$dir/menubar-sui.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage amd64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1; }
    release_buildlock

    mkdir -p "$FLEET_DIR"
    touch "$FLEET_DIR/x86-boot-allowed"
    acquire_bootslot
    run_qemu_probe amd64 "$dir/serial.log" "$dir/qemu.stderr" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$dir/menubar-sui.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/menubar-sui.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true
    release_bootslot
    rm -f "$FLEET_DIR/x86-boot-allowed"

    verify_log amd64 "$dir/serial.log" "$dir/serial.clean.log"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-menubar-statusitem-gate: ARM64 ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-menubar-statusitem-gate: AMD64 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-MENUBAR-STATUSITEM-GATE: PASS (FAILS=0)"
    exit 0
fi
echo "HB-P7-MENUBAR-STATUSITEM-GATE: FAIL (FAILS=$TOTAL_FAILS)"
exit 1
