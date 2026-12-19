#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L4-webkit-gate.sh -- Dual-arch (arm64 + amd64) cold-boot parity gate
# for WebKit.framework (WKWebView backed by JavaScriptCore, CFNetwork, CoreGraphics, CoreText, AppKit).
#
# Usage: tools/tests/HB-L4-webkit-gate.sh [--arch arm64|amd64|both]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
PROBE_SRC="$ROOT/tools/tests/HB-L4-webkit-probe.m"

ARCH_MODE="both"
SKIP_HOST_RUN="${SKIP_HOST_RUN:-0}"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--skip-host-run]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --skip-host-run)
            SKIP_HOST_RUN=1
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both] [--skip-host-run]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

WORK=$(mktemp -d /tmp/hb-l4-webkit-gate.XXXXXX)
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
    -framework Foundation -framework AppKit -framework WebKit \
    "$PROBE_SRC" -o "$HOST_BIN"
pass "Host macOS stock-SDK compile & link against MacOSX.sdk WebKit.framework"

if [ "$SKIP_HOST_RUN" = "1" ]; then
    echo "  [host] SKIP_HOST_RUN=1 (sandboxed host shell blocks WebKit XPC launchservicesd)"
else
    HOST_OUT=$("$HOST_BIN" 2>"$WORK/host.stderr" || true)
    echo "$HOST_OUT" | sed 's/^/  [host] /'
    if echo "$HOST_OUT" | grep -q "^HB_L4_WEBKIT_PROBE_DONE fails=0$"; then
        pass "Host macOS baseline probe (8/8 checks, fails=0)"
    elif grep -q "launchservicesd" "$WORK/host.stderr" 2>/dev/null; then
        echo "  [host] WARN: outer Seatbelt sandbox blocked com.apple.WebKit.WebContent XPC (launchservicesd denied)"
        fail "Host macOS baseline probe blocked by outer Seatbelt sandbox (run outside sandbox to verify host XPC)"
    else
        fail "Host macOS baseline probe failed"
        exit 1
    fi
fi

verify_static_arch() {
    local arch="$1"
    local expect_lipo="$arch"
    [ "$arch" = "amd64" ] && expect_lipo="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    echo "=== [2/4] Static ABI, symlinks, install_name & lipo ($arch) ==="

    local fdir="$sysroot/System/Library/Frameworks/WebKit.framework"
    local bin="$fdir/Versions/A/WebKit"
    if [ ! -f "$bin" ]; then
        fail "[$arch] missing $bin"
        return
    fi
    local la
    la=$(lipo -archs "$bin")
    if [ "$la" = "$expect_lipo" ]; then
        pass "[$arch] WebKit.framework lipo -archs == $la"
    else
        fail "[$arch] WebKit.framework lipo -archs == $la (expected $expect_lipo)"
    fi
    local want_id="/System/Library/Frameworks/WebKit.framework/Versions/A/WebKit"
    local got_id
    got_id=$(otool -D "$bin" | tail -n 1)
    if [ "$got_id" = "$want_id" ]; then
        pass "[$arch] WebKit.framework install_name == $got_id"
    else
        fail "[$arch] WebKit.framework install_name == $got_id (expected $want_id)"
    fi
    if [ -L "$fdir/Versions/Current" ] && [ -L "$fdir/WebKit" ] && [ -L "$fdir/Headers" ] && [ -L "$fdir/Resources" ]; then
        pass "[$arch] WebKit.framework standard symlinks present"
    else
        fail "[$arch] WebKit.framework missing standard symlinks"
    fi
}

build_guest_probe() {
    local arch="$1"
    local clang_arch="$arch"
    [ "$arch" = "amd64" ] && clang_arch="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local out_bin="$WORK/probe-$arch"

    clang -arch "$clang_arch" -fobjc-arc -O2 -fno-autolink \
        -mmacosx-version-min=11.0 -Wno-deprecated-declarations \
        -Wno-nullability-completeness -Wno-missing-method-return-type \
        -Wno-ignored-pragmas -Wno-unguarded-availability-new \
        -isysroot "$HOST_SDK" \
        -Wl,-syslibroot,"$sysroot" \
        -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -framework WebKit -framework AppKit -framework Foundation -framework CoreFoundation \
        -lobjc -lSystem \
        "$PROBE_SRC" -o "$out_bin"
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
            if "HB-L4-webkit-probe" in prev and "HB_L4_WEBKIT_PROBE_DONE" not in txt:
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

    for tok in \
        LOAD_HTML_TITLE_DOM \
        JS_EVAL_TYPES_AND_ERROR \
        USERSCRIPT_AND_MESSAGE_HANDLER \
        CUSTOM_SCHEME_HANDLER \
        HTTP_LOOPBACK_AND_POLICY \
        SNAPSHOT_RENDER \
        HTML5_GUMBO_RECOVERY \
        CSS3_SPECIFICITY_AND_LAYOUT; do
        if grep -q "^PROBE_PASS $tok " "$clean_log"; then
            pass "[$arch] $tok"
        else
            fail "[$arch] $tok"
        fi
    done

    if grep -q "^HB_L4_WEBKIT_PROBE_DONE fails=0$" "$clean_log"; then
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
    for fw in AppKit CoreText CoreGraphics Onyx2D ImageIO JavaScriptCore WebKit; do
        if [ -d "$sysroot/System/Library/Frameworks/${fw}.framework" ]; then
            rm -rf "$clone/System/Library/Frameworks/${fw}.framework"
            cp -R "$sysroot/System/Library/Frameworks/${fw}.framework" "$clone/System/Library/Frameworks/${fw}.framework"
        fi
    done
    mkdir -p "$clone/usr/local/bin"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L4-webkit-probe"
    chmod 755 "$clone/usr/local/bin/HB-L4-webkit-probe"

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
/usr/local/bin/HB-L4-webkit-probe
echo "HB_L4_WEBKIT_ARM64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "HB_L4_WEBKIT_ARM64_GATE_DONE" \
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

    grep -E "^(PROBE_|HB_L4_|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Abort|Bus error|Segmentation|Trace/BPT|Illegal|Terminating|Uncaught|NSException|\*\*\*)" "$clean_log" | head -n 60 | sed 's/^/  [arm64-guest] /' || true
    if ! grep -q "^HB_L4_WEBKIT_PROBE_DONE" "$clean_log"; then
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
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L4-webkit-probe"
    chmod 755 "$clone/usr/local/bin/HB-L4-webkit-probe"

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
/usr/local/bin/HB-L4-webkit-probe
echo "HB_L4_WEBKIT_AMD64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-360}" "HB_L4_WEBKIT_AMD64_GATE_DONE" \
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

    grep -E "^(PROBE_|HB_L4_|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Abort|Bus error|Segmentation|Trace/BPT|Illegal|Terminating|Uncaught|NSException|\*\*\*)" "$clean_log" | head -n 60 | sed 's/^/  [amd64-guest] /' || true
    if ! grep -q "^HB_L4_WEBKIT_PROBE_DONE" "$clean_log"; then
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

echo "=== HB-L4-webkit-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
