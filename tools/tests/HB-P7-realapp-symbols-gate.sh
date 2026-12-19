#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-realapp-symbols-gate.sh -- Dual-arch (arm64 + amd64) cold-boot parity gate
# for P7-T17b (26 non-AppKit symbols across Foundation, Carbon, CoreServices,
# CoreGraphics, SystemConfiguration, and WebKit for unmodified MacVim & Hex Fiend).
#
# Usage: tools/tests/HB-P7-realapp-symbols-gate.sh [--arch arm64|amd64|both]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
PROBE_SRC="$ROOT/tools/tests/HB-P7-realapp-symbols-probe.m"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

WORK=$(mktemp -d /tmp/hb-p7-realapp-gate.XXXXXX)
CREATED_X86_ALLOW=0
cleanup() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
    fi
    rm -rf "$WORK"
}
trap cleanup EXIT INT TERM

FAILS=0
pass() { printf "  PASS  %s\n" "$1"; }
fail() { printf "  FAIL  %s\n" "$1"; FAILS=$((FAILS + 1)); }

echo "=== [1/4] Host macOS baseline probe ==="
HOST_BIN="$WORK/probe-host"
clang -fobjc-arc -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" \
    -framework Foundation -framework AppKit -framework CoreGraphics \
    -framework CoreText -framework CoreServices -framework Carbon \
    -framework SystemConfiguration -framework WebKit \
    "$PROBE_SRC" -o "$HOST_BIN"
pass "Host macOS stock-SDK compile & link"

HOST_OUT=$(P7_HOST_SANDBOX=1 "$HOST_BIN" 2>"$WORK/host.stderr" || true)
echo "$HOST_OUT" | sed 's/^/  [host] /'
if echo "$HOST_OUT" | grep -q "^HB_P7_REALAPP_SYMBOLS_PROBE_DONE fails=0$"; then
    pass "Host macOS baseline probe (10/10 checks, fails=0)"
else
    fail "Host macOS baseline probe failed"
    exit 1
fi

verify_static_arch() {
    local arch="$1"
    local expect_lipo="$arch"
    [ "$arch" = "amd64" ] && expect_lipo="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    echo "=== [2/4] Static ABI, install_name, otool -L & lipo ($arch) ==="

    for fw in CoreServices Foundation CoreGraphics Carbon SystemConfiguration WebKit; do
        local ver="A"
        [ "$fw" = "Foundation" ] && ver="C"
        local bin="$sysroot/System/Library/Frameworks/${fw}.framework/Versions/${ver}/${fw}"
        if [ ! -f "$bin" ]; then
            fail "[$arch] missing $bin"
            continue
        fi
        local la
        la=$(lipo -archs "$bin")
        if [ "$la" = "$expect_lipo" ]; then
            pass "[$arch] ${fw}.framework lipo -archs == $la"
        else
            fail "[$arch] ${fw}.framework lipo -archs == $la (expected $expect_lipo)"
        fi
        local want_id="/System/Library/Frameworks/${fw}.framework/Versions/${ver}/${fw}"
        local got_id
        got_id=$(otool -D "$bin" | tail -n 1)
        if [ "$got_id" = "$want_id" ]; then
            pass "[$arch] ${fw}.framework install_name == $got_id"
        else
            fail "[$arch] ${fw}.framework install_name == $got_id (expected $want_id)"
        fi
        local bad_deps
        bad_deps=$(otool -L "$bin" | tail -n +2 | grep -E "/opt/homebrew|/usr/local|/Users/" || true)
        if [ -z "$bad_deps" ]; then
            pass "[$arch] ${fw}.framework clean otool -L (no host paths)"
        else
            fail "[$arch] ${fw}.framework bad otool -L deps: $bad_deps"
        fi
    done
}

build_guest_probe() {
    local arch="$1"
    local clang_arch="$arch"
    local extra_arch=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        extra_arch="-mno-avx -mno-avx2"
    fi
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local out_bin="$WORK/probe-$arch"

    local obj_file="$WORK/probe-$arch.o"
    clang -arch "$clang_arch" $extra_arch -fobjc-arc -O2 -fno-autolink \
        -fno-objc-msgsend-selector-stubs \
        -mmacosx-version-min=11.0 -Wno-deprecated-declarations \
        -isysroot "$HOST_SDK" \
        -c "$PROBE_SRC" -o "$obj_file"
    clang -arch "$clang_arch" -fobjc-arc -fno-autolink \
        -mmacosx-version-min=11.0 \
        -Wl,-syslibroot,"$sysroot" \
        -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -framework WebKit -framework AppKit -framework CoreGraphics \
        -framework CoreText -framework CoreServices -framework Carbon \
        -framework SystemConfiguration -framework Foundation -framework CoreFoundation \
        -lobjc -lSystem \
        "$obj_file" -o "$out_bin"
    echo "$out_bin"
}

run_qemu_serial_gate() {
    local serial="$1" qerr="$2" cmds="$3" timeout_s="$4" done_marker="$5"
    shift 5
    python3 - "$serial" "$qerr" "$cmds" "$timeout_s" "$done_marker" "$@" <<'PY'
import os, re, select, subprocess, sys, time

serial_path, qerr_path, cmd_path, timeout_s, done_marker = sys.argv[1:6]
argv = sys.argv[6:]
timeout = float(timeout_s)

cmds = [ln.rstrip("\r\n") for ln in open(cmd_path, encoding="utf-8") if ln.strip()]
logf = open(serial_path, "wb", buffering=0)
errf = open(qerr_path, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)

def clean(b):
    s = b.decode("utf-8", "replace").replace("\r", "")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

buf = bytearray()
sent_login = False
cmd_idx = 0
last_send = 0.0
t0 = time.time()
rc = 1
reason = "timeout"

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
        txt = clean(buf)
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            reason = "kernel panic detected"
            break
        if re.search(rf"^{re.escape(done_marker)}$", txt, re.M):
            rc = 0
            reason = "gate commands completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode())
            proc.stdin.flush()
            cmd_idx = 1
            last_send = time.time()
        elif sent_login and cmd_idx < len(cmds):
            prev = cmds[cmd_idx - 1]
            if "HB-P7-realapp-symbols-probe" in prev and "HB_P7_REALAPP_SYMBOLS_PROBE_DONE" not in txt:
                if (time.time() - last_send) < 90.0:
                    continue
            tail = txt[-120:]
            if (time.time() - last_send) >= 3.0 and (re.search(r"[#$]\s*$", tail) or (time.time() - last_send) >= 15.0):
                proc.stdin.write((cmds[cmd_idx] + "\n").encode())
                proc.stdin.flush()
                cmd_idx += 1
                last_send = time.time()
finally:
    try:
        proc.terminate()
        proc.wait(timeout=3)
    except Exception:
        try:
            proc.kill()
            proc.wait(timeout=2)
        except Exception:
            pass
    logf.close()
    errf.close()

print(f"  QEMU_RUN rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY
}

check_probe_log() {
    local arch="$1" clean_log="$2"
    if grep -Eq "panic\(|Kernel panic|Debugger called:" "$clean_log"; then
        fail "[$arch] Kernel panic detected"
    else
        pass "[$arch] Zero kernel panics"
    fi

    if grep -q "^CORPSES=0$" "$clean_log"; then
        pass "[$arch] Zero ReportCrash corpses"
    else
        fail "[$arch] ReportCrash corpses present or unchecked"
    fi

    for tok in \
        FOUNDATION_HOME_AND_NOTIF \
        FOUNDATION_DATA_DETECTOR \
        FOUNDATION_XPC \
        FOUNDATION_MACH_APPLESCRIPT \
        CARBON_TIS \
        CORESERVICES_UTTYPE_UC \
        CORESERVICES_FSREF \
        COREGRAPHICS_GLYPHS_SMOOTHING \
        SYSTEMCONFIGURATION_CONSOLE_USER \
        WEBKIT_COMPAT; do
        if grep -q "^PROBE_PASS $tok " "$clean_log"; then
            pass "[$arch] $tok"
        else
            fail "[$arch] $tok"
        fi
    done

    if grep -q "^HB_P7_REALAPP_SYMBOLS_PROBE_DONE fails=0$" "$clean_log"; then
        pass "[$arch] guest probe overall fails=0"
    else
        fail "[$arch] guest probe overall fails != 0"
    fi
}

run_guest_arm64() {
    echo "=== [3/4] Live arm64 cold-boot guest verification (qemu-system-aarch64 HVF) ==="
    local sysroot="$BUILD_ROOT/sysroot-arm64"
    local base="$BUILD_ROOT/sysroot-arm64-good"
    [ -d "$base" ] || base="$sysroot"
    local probe_bin
    probe_bin=$(build_guest_probe arm64)
    local probe_arch
    probe_arch=$(lipo -archs "$probe_bin")
    [ "$probe_arch" = "arm64" ] || { fail "[arm64] probe arch=$probe_arch"; return 1; }

    local clone="$WORK/sysroot-arm64-clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"
    for fw in CoreServices Foundation CoreGraphics Carbon SystemConfiguration WebKit AppKit CoreText Onyx2D ImageIO JavaScriptCore; do
        if [ -d "$sysroot/System/Library/Frameworks/${fw}.framework" ]; then
            rm -rf "$clone/System/Library/Frameworks/${fw}.framework"
            cp -R "$sysroot/System/Library/Frameworks/${fw}.framework" "$clone/System/Library/Frameworks/${fw}.framework"
        fi
    done
    mkdir -p "$clone/usr/local/bin"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-P7-realapp-symbols-probe"
    chmod 755 "$clone/usr/local/bin/HB-P7-realapp-symbols-probe"

    local img_base="$WORK/eden-arm64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [arm64] Building temp arm64 image..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch arm64 --format real --root "$clone" --boot-args "serial=3" -o "${img_base}.img" ) > "$WORK/mkimage-arm64.log" 2>&1 || {
        fail "[arm64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-arm64.log"
        return 1
    }

    local qemu="${QEMU_AARCH64:-/opt/homebrew/bin/qemu-system-aarch64}"
    local fw="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/arm64-serial.log"
    local qerr="$WORK/arm64-qemu.stderr"
    local cmds="$WORK/arm64-cmds.txt"

    cat > "$cmds" <<EOF
root
uname -a
/usr/local/bin/HB-P7-realapp-symbols-probe
echo "CORPSES=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')"
echo "HB_P7_REALAPP_ARM64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "HB_P7_REALAPP_ARM64_GATE_DONE" \
        "$qemu" -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 1 \
        -bios "$fw" \
        -drive "if=none,id=esp,format=raw,file=$esp" \
        -device virtio-blk-device,drive=esp \
        -device virtio-rng-device \
        -display none -monitor none -no-reboot -no-shutdown \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$hfs" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -snapshot -serial stdio || true

    local clean_log="$WORK/arm64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(PROBE_|HB_P7_|CORPSES=|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Abort|Bus error|Segmentation|Trace/BPT|Illegal|Terminating|Uncaught|NSException|\*\*\*)" "$clean_log" | head -n 60 | sed 's/^/  [arm64-guest] /' || true
    if ! grep -q "^HB_P7_REALAPP_SYMBOLS_PROBE_DONE" "$clean_log"; then
        echo "  [arm64-guest] --- tail of serial log ---"
        tail -n 40 "$clean_log" | sed 's/^/  [arm64-guest] /'
    fi
    check_probe_log arm64 "$clean_log"
}

run_guest_amd64() {
    echo "=== [4/4] Live amd64 cold-boot guest verification (qemu-system-x86_64 TCG) ==="
    if [ ! -f "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    local sysroot="$BUILD_ROOT/sysroot-amd64"
    local probe_bin
    probe_bin=$(build_guest_probe amd64)
    local probe_arch
    probe_arch=$(lipo -archs "$probe_bin")
    [ "$probe_arch" = "x86_64" ] || { fail "[amd64] probe arch=$probe_arch"; return 1; }

    local clone="$WORK/sysroot-amd64-clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"
    mkdir -p "$clone/usr/local/bin"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-P7-realapp-symbols-probe"
    chmod 755 "$clone/usr/local/bin/HB-P7-realapp-symbols-probe"

    local img_base="$WORK/eden-amd64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [amd64] Building temp x86_64 image from sysroot-amd64..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch x86_64 --format real --root "$clone" -o "${img_base}.img" ) > "$WORK/mkimage-amd64.log" 2>&1 || {
        fail "[amd64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-amd64.log"
        return 1
    }

    local qemu="${QEMU:-/opt/homebrew/bin/qemu-system-x86_64}"
    local fw="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/amd64-serial.log"
    local qerr="$WORK/amd64-qemu.stderr"
    local cmds="$WORK/amd64-cmds.txt"

    cat > "$cmds" <<EOF
root
uname -a
/usr/local/bin/HB-P7-realapp-symbols-probe
echo "CORPSES=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')"
echo "HB_P7_REALAPP_AMD64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-360}" "HB_P7_REALAPP_AMD64_GATE_DONE" \
        "$qemu" -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$esp,format=raw,file.locking=off" \
        -drive "file=$hfs,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$fw" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true

    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi

    local clean_log="$WORK/amd64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(PROBE_|HB_P7_|CORPSES=|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Abort|Bus error|Segmentation|Trace/BPT|Illegal|Terminating|Uncaught|NSException|\*\*\*)" "$clean_log" | head -n 60 | sed 's/^/  [amd64-guest] /' || true
    if ! grep -q "^HB_P7_REALAPP_SYMBOLS_PROBE_DONE" "$clean_log"; then
        echo "  [amd64-guest] --- tail of serial log ---"
        tail -n 40 "$clean_log" | sed 's/^/  [amd64-guest] /'
    fi
    check_probe_log amd64 "$clean_log"
}

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_static_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_static_arch amd64
fi
if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_amd64
fi

echo "=== HB-P7-realapp-symbols-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
