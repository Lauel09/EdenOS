#!/usr/bin/env bash
# HB-P7-typography-hidpi-gate.sh — Phase 7 P7-T1 Dual-Arch Typography & 2x HiDPI Gate
#
# Usage:
#   tools/tests/HB-P7-typography-hidpi-gate.sh [--arch arm64|amd64|both]
#
set -euo pipefail

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="${2:-both}"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
BUILD_ROOT="$(cd "$ROOT/../build" && pwd)"
PROBE_SRC="$SCRIPT_DIR/HB-P7-typography-probe.m"
HOST_SDK="$(xcrun --sdk macosx --show-sdk-path)"
FLEET_X86_ALLOW="$(cd "$ROOT/.." && pwd)/fleet/x86-boot-allowed"
CREATED_X86_ALLOW=0

WORK="$(mktemp -d /tmp/hb-p7-typography-gate.XXXXXX)"
cleanup() {
    if [ "$CREATED_X86_ALLOW" = "1" ]; then
        rm -f "$FLEET_X86_ALLOW"
    fi
    rm -rf "$WORK"
}
trap cleanup EXIT

PASSES=0
FAILS=0
pass() { echo "  PASS: $*"; PASSES=$((PASSES + 1)); }
fail() { echo "  FAIL: $*"; FAILS=$((FAILS + 1)); }

build_guest_probe() {
    local arch="$1"
    local clang_arch sysroot out_bin
    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        sysroot="$BUILD_ROOT/sysroot-arm64"
    else
        clang_arch="x86_64"
        sysroot="$BUILD_ROOT/sysroot-amd64"
    fi
    out_bin="$WORK/HB-P7-typography-probe-$arch"
    clang -arch "$clang_arch" -fno-objc-arc -O2 -fno-autolink -mmacosx-version-min=11.0 \
        -isysroot "$HOST_SDK" \
        -Wl,-syslibroot,"$sysroot" \
        -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -framework Foundation -framework CoreFoundation \
        -framework CoreGraphics -framework CoreText \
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
            if "HB-P7-typography-probe" in prev and "=== SUMMARY:" not in txt:
                if (time.time() - last_send) < 90.0:
                    continue
            tail = txt[-120:]
            if (time.time() - last_send) >= 2.5 and (re.search(r"[#$]\s*$", tail) or (time.time() - last_send) >= 15.0):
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

check_sysroot_hygiene() {
    local arch="$1"
    local expected_arch sysroot
    if [ "$arch" = "arm64" ]; then
        expected_arch="arm64"
        sysroot="$BUILD_ROOT/sysroot-arm64"
    else
        expected_arch="x86_64"
        sysroot="$BUILD_ROOT/sysroot-amd64"
    fi

    for fw in Onyx2D CoreGraphics CoreText; do
        local bin="$sysroot/System/Library/Frameworks/$fw.framework/Versions/A/$fw"
        if [ ! -f "$bin" ]; then
            fail "[$arch] missing $fw binary"
            continue
        fi
        local got_arch got_id expected_id
        got_arch="$(lipo -archs "$bin")"
        got_id="$(otool -D "$bin" | tail -n 1)"
        expected_id="/System/Library/Frameworks/$fw.framework/Versions/A/$fw"
        if [ "$got_arch" = "$expected_arch" ]; then
            pass "[$arch] $fw lipo -archs = $got_arch"
        else
            fail "[$arch] $fw lipo -archs = $got_arch (expected $expected_arch)"
        fi
        if [ "$got_id" = "$expected_id" ]; then
            pass "[$arch] $fw install_name = $got_id"
        else
            fail "[$arch] $fw install_name = $got_id (expected $expected_id)"
        fi
    done

    for fnt in Inter-Regular.ttf Inter-Medium.ttf Inter-SemiBold.ttf Inter-Bold.ttf \
               JetBrainsMono-Regular.ttf LiberationSerif-Regular.ttf \
               DejaVuSans.ttf EdenColorEmoji.ttf; do
        if [ -f "$sysroot/System/Library/Fonts/$fnt" ]; then
            pass "[$arch] font staged: $fnt"
        else
            fail "[$arch] missing staged font: $fnt"
        fi
    done
}

check_probe_log() {
    local arch="$1" clean_log="$2"
    if grep -Eq "panic\(|Kernel panic|Debugger called:" "$clean_log"; then
        fail "[$arch] Kernel panic detected"
    else
        pass "[$arch] Zero kernel panics"
    fi

    if grep -Eq "CRASH_CORPSES=0" "$clean_log"; then
        pass "[$arch] Zero crash corpses"
    else
        fail "[$arch] Crash corpses detected or not reported"
    fi

    for chk in UI_ROLES CASCADE_NO_TOFU HIDPI_2X_SHARPNESS BASELINE_NO_CLIP DARK_MODE_CONTRAST COLOR_EMOJI_RGBA; do
        if grep -q "^CHECK $chk: PASS" "$clean_log"; then
            pass "[$arch] $chk"
        else
            fail "[$arch] $chk"
        fi
    done

    if grep -q "^=== SUMMARY: FAILS=0 PASS ===$" "$clean_log"; then
        pass "[$arch] probe summary FAILS=0 PASS"
    else
        fail "[$arch] probe summary != FAILS=0 PASS"
    fi
}

run_host_baseline() {
    echo "=== [1/4] macOS host baseline verification ==="
    local host_bin="$WORK/HB-P7-typography-probe-host"
    clang -fno-objc-arc -O2 -framework Foundation -framework CoreFoundation \
        -framework CoreGraphics -framework CoreText \
        "$PROBE_SRC" -o "$host_bin"
    local host_log="$WORK/host.log"
    "$host_bin" | tee "$host_log" | sed 's/^/  [host] /'
    if grep -q "^=== SUMMARY: FAILS=0 PASS ===$" "$host_log"; then
        pass "[host] macOS host baseline FAILS=0 PASS"
    else
        fail "[host] macOS host baseline failed"
    fi
}

overlay_sysroot_to_clone() {
    local src_sysroot="$1" clone="$2" probe_bin="$3"
    for fw in Onyx2D CoreGraphics CoreText; do
        rm -rf "$clone/System/Library/Frameworks/$fw.framework"
        cp -R "$src_sysroot/System/Library/Frameworks/$fw.framework" \
              "$clone/System/Library/Frameworks/$fw.framework"
    done
    mkdir -p "$clone/System/Library/Fonts" "$clone/private/etc/fonts" "$clone/usr/local/bin"
    cp -f "$src_sysroot/System/Library/Fonts/"* "$clone/System/Library/Fonts/"
    cp -f "$ROOT/Frameworks/CoreText/fonts.conf.eden" "$clone/private/etc/fonts/fonts.conf"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-P7-typography-probe"
    chmod 755 "$clone/usr/local/bin/HB-P7-typography-probe"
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
    overlay_sysroot_to_clone "$sysroot" "$clone" "$probe_bin"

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
/usr/local/bin/HB-P7-typography-probe
C_CNT=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')
echo "CRASH_CORPSES=\$C_CNT"
if [ "\$C_CNT" != "0" ]; then head -n 40 /Library/Logs/DiagnosticReports/* 2>/dev/null || true; fi
echo "HB_P7_TYPO_ARM64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "HB_P7_TYPO_ARM64_GATE_DONE" \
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

    grep -E "^(=== |  UI_ROLES|  CASCADE|  HIDPI_2X|  BASELINE|  DARK_MODE|  COLOR_EMOJI|CHECK |CRASH_CORPSES=|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Process:|Exception |Termination |Crashed Thread|Thread |0   |1   |2   |3   |4   |5   |Segmentation|Bus error|Illegal|Abort|Trap)" "$clean_log" | head -n 100 | sed 's/^/  [arm64-guest] /' || true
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
    overlay_sysroot_to_clone "$sysroot" "$clone" "$probe_bin"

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
/usr/local/bin/HB-P7-typography-probe
C_CNT=\$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')
echo "CRASH_CORPSES=\$C_CNT"
if [ "\$C_CNT" != "0" ]; then head -n 40 /Library/Logs/DiagnosticReports/* 2>/dev/null || true; fi
echo "HB_P7_TYPO_AMD64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-360}" "HB_P7_TYPO_AMD64_GATE_DONE" \
        "$qemu" -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$esp,format=raw,file.locking=off" \
        -drive "file=$hfs,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$fw" \
        -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio || true

    local clean_log="$WORK/amd64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(=== |  UI_ROLES|  CASCADE|  HIDPI_2X|  BASELINE|  DARK_MODE|  COLOR_EMOJI|CHECK |CRASH_CORPSES=|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Process:|Exception |Termination |Crashed Thread|Thread |0   |1   |2   |3   |4   |5   |Segmentation|Bus error|Illegal|Abort|Trap)" "$clean_log" | head -n 100 | sed 's/^/  [amd64-guest] /' || true
    check_probe_log amd64 "$clean_log"
}

run_host_baseline

echo "=== [2/4] Static dual-arch sysroot & font stack hygiene ==="
case "$ARCH_MODE" in
    arm64) check_sysroot_hygiene arm64 ;;
    amd64) check_sysroot_hygiene amd64 ;;
    both)  check_sysroot_hygiene arm64; check_sysroot_hygiene amd64 ;;
    *)     echo "Unknown --arch: $ARCH_MODE" >&2; exit 2 ;;
esac

case "$ARCH_MODE" in
    arm64) run_guest_arm64 ;;
    amd64) run_guest_amd64 ;;
    both)  run_guest_arm64; run_guest_amd64 ;;
esac

echo "=== HB-P7-typography-hidpi-gate ($ARCH_MODE): PASSES=$PASSES FAILS=$FAILS $( [ "$FAILS" = "0" ] && echo PASS || echo FAIL ) ==="
[ "$FAILS" = "0" ]
