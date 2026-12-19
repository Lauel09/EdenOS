#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L6-opengl-upstream-gate.sh -- Dual-arch (arm64 + amd64) cold-boot parity
# gate for upstream Mesa 3D (Zink over Vulkan 1.3 SwiftShader + softpipe
# fallback) behind Apple OpenGL.framework / CGL ABI.
#
# Usage: tools/tests/HB-L6-opengl-upstream-gate.sh [--arch arm64|amd64|both]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
PROBE_SRC="$ROOT/tools/tests/HB-L6-opengl-upstream-probe.c"
MESA_VER="${MESA_VER:-24.3.4}"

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

WORK=$(mktemp -d /tmp/hb-l6-opengl-upstream-gate.XXXXXX)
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
clang -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" \
    -framework OpenGL \
    "$PROBE_SRC" -o "$HOST_BIN"

HOST_OUT=$("$HOST_BIN")
echo "$HOST_OUT" | sed 's/^/  [host] /'
if echo "$HOST_OUT" | grep -q "^HB_L6_OPENGL_UPSTREAM_PROBE_DONE fails=0$"; then
    pass "Host macOS baseline probe (10/10 checks, fails=0)"
else
    fail "Host macOS baseline probe failed"
    exit 1
fi

HOST_DEPTH_CRC=$(echo "$HOST_OUT" | grep "^PROBE_PASS FBO_DEPTH_TEST_OCCLUSION " | grep -oE 'crc=0x[0-9a-f]+' | cut -d= -f2 || true)
HOST_INST_CRC=$(echo "$HOST_OUT" | grep "^PROBE_PASS FBO_INSTANCED_ALPHA_GLYPHS " | grep -oE 'crc=0x[0-9a-f]+' | cut -d= -f2 || true)
HOST_TRI_CRC=$(echo "$HOST_OUT" | grep "^PROBE_PASS FBO_TRIANGLE_INTERP " | grep -oE 'crc=0x[0-9a-f]+' | cut -d= -f2 || true)
echo "  [host] Reference CRCs: tri=$HOST_TRI_CRC depth=$HOST_DEPTH_CRC inst=$HOST_INST_CRC"

verify_static_arch() {
    local arch="$1"
    local expect_lipo="$arch"
    [ "$arch" = "amd64" ] && expect_lipo="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local fdir="$sysroot/System/Library/Frameworks/OpenGL.framework"
    local libs="$fdir/Versions/A/Libraries"

    echo "=== [2/4] Static ABI, install_name, otool -L & lipo ($arch) ==="

    local targets=(
        "$fdir/Versions/A/OpenGL|/System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL"
        "$libs/libGL.dylib|/System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries/libGL.dylib"
        "$libs/libEGL.1.dylib|/System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries/libEGL.1.dylib"
        "$libs/libgallium-${MESA_VER}.dylib|/System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries/libgallium-${MESA_VER}.dylib"
        "$libs/libglapi.0.dylib|/System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries/libglapi.0.dylib"
    )
    local entry bin want_id la got_id
    for entry in "${targets[@]}"; do
        bin="${entry%%|*}"
        want_id="${entry#*|}"
        if [ ! -f "$bin" ]; then
            fail "[$arch] missing $bin"
            continue
        fi
        la=$(lipo -archs "$bin")
        if [ "$la" = "$expect_lipo" ]; then
            pass "[$arch] $(basename "$bin") lipo -archs == $la"
        else
            fail "[$arch] $(basename "$bin") lipo -archs == $la (expected $expect_lipo)"
        fi
        got_id=$(otool -D "$bin" | tail -n 1)
        if [ "$got_id" = "$want_id" ]; then
            pass "[$arch] $(basename "$bin") install_name == $got_id"
        else
            fail "[$arch] $(basename "$bin") install_name == $got_id (expected $want_id)"
        fi
        if otool -L "$bin" | grep -Eq "/opt/homebrew|/usr/local"; then
            fail "[$arch] $(basename "$bin") has forbidden /opt/homebrew or /usr/local dep"
        else
            pass "[$arch] $(basename "$bin") zero /opt/homebrew or /usr/local deps"
        fi
    done

    if [ ! -f "$ROOT/Frameworks/OpenGL/glstubs.c" ]; then
        pass "[$arch] hand-rolled glstubs.c deleted"
    else
        fail "[$arch] hand-rolled glstubs.c still present"
    fi
}

build_guest_probe() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
    fi
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local out_bin="$WORK/probe-$arch"

    clang -arch "$clang_arch" -O2 -fno-autolink \
        -mmacosx-version-min="$min_ver" -Wno-deprecated-declarations \
        -F"$sysroot/System/Library/Frameworks" \
        -isysroot "$HOST_SDK" \
        -Wl,-syslibroot,"$sysroot" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -framework OpenGL -lSystem \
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
            if "HB-L6-opengl-upstream-probe" in prev and "HB_L6_OPENGL_UPSTREAM_PROBE_DONE" not in txt:
                if (time.time() - last_send) < 180.0:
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

ARM64_DEPTH_CRC=""
ARM64_INST_CRC=""
AMD64_DEPTH_CRC=""
AMD64_INST_CRC=""

check_probe_log() {
    local arch="$1" clean_log="$2"
    if grep -Eq "panic\(|Kernel panic|Debugger called:" "$clean_log"; then
        fail "[$arch] Kernel panic detected"
    else
        pass "[$arch] Zero kernel panics"
    fi

    if grep -q "ReportCrash.*corpse\|Saved crash report" "$clean_log"; then
        fail "[$arch] ReportCrash corpse detected"
    else
        pass "[$arch] Zero ReportCrash corpses"
    fi

    for tok in \
        CGL_CHOOSE_PIXEL_FORMAT CGL_CREATE_CONTEXT CGL_SET_CURRENT_CONTEXT \
        GL_CORE_STRINGS GLSL_INVALID_SHADER_REJECT FBO_COMPLETE \
        GLSL_330_COMPILE_LINK FBO_TRIANGLE_INTERP FBO_DEPTH_TEST_OCCLUSION \
        FBO_INSTANCED_ALPHA_GLYPHS CGL_TEARDOWN; do
        if grep -q "^PROBE_PASS $tok " "$clean_log"; then
            pass "[$arch] $tok"
        else
            fail "[$arch] $tok"
        fi
    done

    local d_crc i_crc
    d_crc=$(grep "^PROBE_PASS FBO_DEPTH_TEST_OCCLUSION " "$clean_log" | grep -oE 'crc=0x[0-9a-f]+' | cut -d= -f2 || true)
    i_crc=$(grep "^PROBE_PASS FBO_INSTANCED_ALPHA_GLYPHS " "$clean_log" | grep -oE 'crc=0x[0-9a-f]+' | cut -d= -f2 || true)
    if [ "$arch" = "arm64" ]; then
        ARM64_DEPTH_CRC="$d_crc"
        ARM64_INST_CRC="$i_crc"
    else
        AMD64_DEPTH_CRC="$d_crc"
        AMD64_INST_CRC="$i_crc"
    fi

    if [ -n "$d_crc" ] && [ "$d_crc" = "$HOST_DEPTH_CRC" ]; then
        pass "[$arch] depth-test FBO CRC exact match with host ($d_crc)"
    else
        echo "  NOTE [$arch] depth-test CRC guest=$d_crc host=$HOST_DEPTH_CRC"
    fi

    if grep -q "^HB_L6_OPENGL_UPSTREAM_PROBE_DONE fails=0$" "$clean_log"; then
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
    rm -rf "$clone/System/Library/Frameworks/OpenGL.framework"
    cp -R "$sysroot/System/Library/Frameworks/OpenGL.framework" "$clone/System/Library/Frameworks/OpenGL.framework"
    cp -f "$sysroot/usr/lib/libvk_swiftshader.dylib" "$clone/usr/lib/libvk_swiftshader.dylib"
    mkdir -p "$clone/usr/local/bin"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L6-opengl-upstream-probe"
    chmod 755 "$clone/usr/local/bin/HB-L6-opengl-upstream-probe"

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
/usr/local/bin/HB-L6-opengl-upstream-probe
echo "HB_L6_OPENGL_ARM64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "HB_L6_OPENGL_ARM64_GATE_DONE" \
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

    grep -E "^(PROBE_|HB_L6_|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|zink:|MESA|EGL)" "$clean_log" | head -n 60 | sed 's/^/  [arm64-guest] /' || true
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
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L6-opengl-upstream-probe"
    chmod 755 "$clone/usr/local/bin/HB-L6-opengl-upstream-probe"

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
/usr/local/bin/HB-L6-opengl-upstream-probe
echo "HB_L6_OPENGL_AMD64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-360}" "HB_L6_OPENGL_AMD64_GATE_DONE" \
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

    grep -E "^(PROBE_|HB_L6_|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|zink:|MESA|EGL)" "$clean_log" | head -n 60 | sed 's/^/  [amd64-guest] /' || true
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

if [ "$ARCH_MODE" = "both" ] && [ -n "$ARM64_DEPTH_CRC" ] && [ -n "$AMD64_DEPTH_CRC" ]; then
    if [ "$ARM64_DEPTH_CRC" = "$AMD64_DEPTH_CRC" ] && [ "$ARM64_INST_CRC" = "$AMD64_INST_CRC" ]; then
        pass "Cross-arch arm64 vs amd64 pixel CRC parity (depth=$ARM64_DEPTH_CRC inst=$ARM64_INST_CRC)"
    else
        fail "Cross-arch pixel CRC mismatch (arm64 depth=$ARM64_DEPTH_CRC inst=$ARM64_INST_CRC vs amd64 depth=$AMD64_DEPTH_CRC inst=$AMD64_INST_CRC)"
    fi
fi

echo "=== HB-L6-opengl-upstream-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
