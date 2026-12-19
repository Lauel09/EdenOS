#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-appkit-appearance-panels-gate.sh -- Host-reference + Dual-arch
# (arm64 HVF + amd64 TCG) gate for P7-T3 + P7-T15:
#   - Live Light/Dark NSAppearance + semantic NSColor + viewDidChangeEffectiveAppearance (<100ms)
#   - HiDPI (1x & 2x) backingScaleFactor + backing coordinate conversions
#   - Standard macOS keyboard shortcuts (Cmd+Q/W/M/H/C/V/X/A)
#   - NSOpenPanel / NSSavePanel + beginSheetModalForWindow:completionHandler:
#   - Cross-process UTF-8 + RTF + binary NSPasteboard + pbcopy/pbpaste interop
#   - NSStatusBar / NSStatusItem client compatibility
#
# Usage: tools/tests/HB-P7-appkit-appearance-panels-gate.sh [--host-only] [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

HOST_ONLY=0
ARCH="both"
OUT="$ROOT/out/hb-p7-appkit-appearance-panels-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --host-only) HOST_ONLY=1; shift ;;
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--host-only] [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD="$ROOT/../coord"
FLEET_DIR="/Users/ariya/eden-os/fleet"
APPLE_SDK=$(xcrun --sdk macosx --show-sdk-path)
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-P7-appkit-appearance-panels-probe.m"
ARM64_TIMEOUT="${APPKIT_GATE_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${APPKIT_GATE_AMD64_TIMEOUT:-360}"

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
    printf 'HB-P7-appkit-appearance-panels %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P7-appkit-appearance-panels %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

verify_binary() {
    local bin="$1" want_arch="$2" got_arch
    got_arch=$(lipo -archs "$bin" 2>/dev/null || true)
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL: lipo -archs $bin = '$got_arch' (expected '$want_arch')" >&2
        return 1
    fi
    if otool -L "$bin" | tail -n +2 | grep -Eq '/opt/homebrew|/usr/local'; then
        echo "FAIL: forbidden host library link in $bin:" >&2
        otool -L "$bin" >&2
        return 1
    fi
    printf "  OK  [%s] %s\n" "$got_arch" "$bin"
}

compile_stock_probe() {
    local clang_arch="$1" out_bin="$2" log_file="$3"
    /usr/bin/clang -arch "$clang_arch" -O2 -Wall -Wextra \
        -isysroot "$APPLE_SDK" \
        -mmacosx-version-min=11.0 \
        -fobjc-arc \
        -framework Cocoa \
        -o "$out_bin" \
        "$PROBE_SRC" \
        > "$log_file" 2>&1 || {
            echo "FAIL: compile probe ($clang_arch)" >&2
            cat "$log_file" >&2
            return 1
        }
    chmod 755 "$out_bin"
}

run_host_reference() {
    local dir="$OUT/host"; mkdir -p "$dir"
    local host_arch
    host_arch=$(uname -m)
    local bin="$dir/HB-P7-appkit-appearance-panels-probe"
    echo "=== HB-P7-appkit-appearance-panels-gate: HOST ($host_arch) ==="
    compile_stock_probe "$host_arch" "$bin" "$dir/build-probe.log"
    verify_binary "$bin" "$host_arch"
    "$bin" | tee "$dir/host.log"
    local fails=0
    for chk in APPEARANCE_SEMANTIC_COLORS APPEARANCE_LIVE_TOGGLE HIDPI_BACKING_SCALE \
               SHORTCUTS_DISPATCH PANELS_AND_SHEETS PASTEBOARD_CROSS_PROC STATUSBAR_IPC_COMPAT; do
        if grep -Eq "^PASS  ${chk}" "$dir/host.log"; then
            printf "  PASS  [host] %s\n" "$chk"
        else
            printf "  FAIL  [host] %s\n" "$chk"
            fails=$((fails + 1))
        fi
    done
    grep -Eq "^HB-P7-APPKIT-APPEARANCE-PANELS-PROBE: FAILS=0$" "$dir/host.log" || fails=$((fails + 1))
    return "$fails"
}

if [ "$HOST_ONLY" = "1" ]; then
    if run_host_reference; then
        echo "HB-P7-APPKIT-APPEARANCE-PANELS-GATE: PASS (HOST-ONLY, FAILS=0)"
        exit 0
    fi
    echo "HB-P7-APPKIT-APPEARANCE-PANELS-GATE: FAIL (HOST-ONLY)"
    exit 1
fi

stage_probe() {
    local arch_tag="$1" clang_arch="$2" sysroot="$3" dir="$4"
    mkdir -p "$sysroot/usr/local/bin"
    local probe_bin="$sysroot/usr/local/bin/HB-P7-appkit-appearance-panels-probe"
    compile_stock_probe "$clang_arch" "$probe_bin" "$dir/build-probe.log"
    verify_binary "$probe_bin" "$clang_arch"
    verify_binary "$sysroot/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" "$clang_arch"
    verify_binary "$sysroot/usr/libexec/pboard" "$clang_arch"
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
    "ps -axo pid,comm | grep -q '[S]ystemUIServer' || (/System/Library/CoreServices/SystemUIServer >/tmp/systemuiserver.log 2>&1 & sleep 1); "
    "ps -axo pid,comm | grep -q '[p]board' || (/usr/libexec/pboard >/tmp/pboard.log 2>&1 & sleep 1); "
    "EDEN_GUEST=1 /usr/local/bin/HB-P7-appkit-appearance-panels-probe --guest; echo PROBE_RC=$?; "
    "echo CRASH_COUNT=$(ls -1 /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); "
    "echo HB_P7_APPKIT_PANELS_EOF"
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
        if re.search(r"^HB_P7_APPKIT_PANELS_EOF$", txt, re.M):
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
    check  "APPEARANCE_SEMANTIC_COLORS" "^PASS  APPEARANCE_SEMANTIC_COLORS"
    check  "APPEARANCE_LIVE_TOGGLE" "^PASS  APPEARANCE_LIVE_TOGGLE"
    check  "HIDPI_BACKING_SCALE" "^PASS  HIDPI_BACKING_SCALE"
    check  "SHORTCUTS_DISPATCH" "^PASS  SHORTCUTS_DISPATCH"
    check  "PANELS_AND_SHEETS" "^PASS  PANELS_AND_SHEETS"
    check  "PASTEBOARD_CROSS_PROC" "^PASS  PASTEBOARD_CROSS_PROC"
    check  "STATUSBAR_IPC_COMPAT" "^PASS  STATUSBAR_IPC_COMPAT"
    check  "Probe FAILS=0" "^HB-P7-APPKIT-APPEARANCE-PANELS-PROBE: FAILS=0$"
    check  "Probe exit code 0" "^PROBE_RC=0$"
    return "$fails"
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    stage_probe arm64 arm64 "$SYSROOT_ARM64" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/appkit-panels.img" --verify > "$dir/mkimage.log" 2>&1 || {
            echo "FAIL: mkimage arm64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1;
        }
    release_buildlock

    acquire_bootslot
    run_qemu_probe arm64 "$dir/serial.log" "$dir/qemu.stderr" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/appkit-panels.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/appkit-panels.hfs.img" \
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
    stage_probe amd64 x86_64 "$SYSROOT_AMD64" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        -o "$dir/appkit-panels.img" --verify > "$dir/mkimage.log" 2>&1 || {
            echo "FAIL: mkimage amd64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1;
        }
    release_buildlock

    mkdir -p "$FLEET_DIR"
    touch "$FLEET_DIR/x86-boot-allowed"
    acquire_bootslot
    run_qemu_probe amd64 "$dir/serial.log" "$dir/qemu.stderr" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$dir/appkit-panels.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/appkit-panels.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true
    release_bootslot
    rm -f "$FLEET_DIR/x86-boot-allowed"

    verify_log amd64 "$dir/serial.log" "$dir/serial.clean.log"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-appkit-appearance-panels-gate: ARM64 ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-appkit-appearance-panels-gate: AMD64 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-APPKIT-APPEARANCE-PANELS-GATE: PASS (FAILS=0)"
    exit 0
fi
echo "HB-P7-APPKIT-APPEARANCE-PANELS-GATE: FAIL (FAILS=$TOTAL_FAILS)"
exit 1
