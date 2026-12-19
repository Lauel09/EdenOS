#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L4-math-media-upstream-gate.sh -- Dual-arch (arm64 + amd64) cold-boot parity gate
# for upstream-backed Accelerate (OpenBLAS + PocketFFT), AudioToolbox
# (Apple macosforge/alac + LGPL FFmpeg), CoreMedia, and AVFoundation.
#
# Usage: tools/tests/HB-L4-math-media-upstream-gate.sh [--arch arm64|amd64|both]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
PROBE_SRC="$ROOT/tools/tests/HB-L4-math-media-upstream-probe.m"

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

WORK=$(mktemp -d /tmp/hb-l4-math-media-gate.XXXXXX)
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

# ---- Generate deterministic audio test fixtures (1.0s 440Hz stereo 44100Hz, amp=0.5, rms~0.3536) ----
FIXTURES="$WORK/fixtures"
mkdir -p "$FIXTURES"
echo "=== [0/4] Generating deterministic WAV/AAC-M4A/MP3 audio fixtures ==="
ffmpeg -hide_banner -loglevel error -y \
    -f lavfi -i "sine=frequency=440:sample_rate=44100:duration=1.0" \
    -af "volume=4.0,pan=stereo|c0=c0|c1=c0" \
    -c:a pcm_s16le "$FIXTURES/fixture_wav.wav"
ffmpeg -hide_banner -loglevel error -y \
    -i "$FIXTURES/fixture_wav.wav" -c:a aac -b:a 128k "$FIXTURES/fixture_aac.m4a"
ffmpeg -hide_banner -loglevel error -y \
    -i "$FIXTURES/fixture_wav.wav" -c:a libmp3lame -b:a 128k "$FIXTURES/fixture_mp3.mp3"

compute_host_rms() {
    ffmpeg -hide_banner -loglevel error -i "$1" -f f32le -acodec pcm_f32le - | \
        python3 -c '
import array, math, sys
data = sys.stdin.buffer.read()
a = array.array("f")
a.frombytes(data[:len(data) - (len(data) % 4)])
rms = math.sqrt(sum(x*x for x in a) / len(a)) if a else 0.0
print(f"{rms:.4f}")
'
}

echo "=== [1/4] Host macOS baseline probe ==="
HOST_BIN="$WORK/probe-host"
clang -fobjc-arc -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" \
    -framework Foundation -framework Accelerate -framework AudioToolbox \
    -framework CoreMedia -framework AVFoundation \
    "$PROBE_SRC" -o "$HOST_BIN"

HOST_OUT=$("$HOST_BIN" --host-sandbox "$FIXTURES")
echo "$HOST_OUT" | sed 's/^/  [host] /'
if echo "$HOST_OUT" | grep -q "^HB_L4_MATH_MEDIA_UPSTREAM_PROBE_DONE fails=0$"; then
    pass "Host macOS baseline probe (13/13 checks, fails=0)"
else
    fail "Host macOS baseline probe failed"
    exit 1
fi

HOST_AAC_RMS=$(compute_host_rms "$FIXTURES/fixture_aac.m4a")
HOST_MP3_RMS=$(compute_host_rms "$FIXTURES/fixture_mp3.mp3")
HOST_AVF_RMS="$HOST_AAC_RMS"
echo "  [host] Pinned Reference RMS: AAC=$HOST_AAC_RMS MP3=$HOST_MP3_RMS AVF_AAC=$HOST_AVF_RMS"

verify_static_arch() {
    local arch="$1"
    local expect_lipo="$arch"
    [ "$arch" = "amd64" ] && expect_lipo="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    echo "=== [2/4] Static ABI, symlinks, install_name, otool -L & lipo ($arch) ==="

    for fw in Accelerate AudioToolbox CoreMedia AVFoundation; do
        local fdir="$sysroot/System/Library/Frameworks/$fw.framework"
        local bin="$fdir/Versions/A/$fw"
        if [ ! -f "$bin" ]; then
            fail "[$arch] missing $bin"
            continue
        fi
        local la
        la=$(lipo -archs "$bin")
        if [ "$la" = "$expect_lipo" ]; then
            pass "[$arch] $fw.framework lipo -archs == $la"
        else
            fail "[$arch] $fw.framework lipo -archs == $la (expected $expect_lipo)"
        fi
        local want_id="/System/Library/Frameworks/$fw.framework/Versions/A/$fw"
        local got_id
        got_id=$(otool -D "$bin" | tail -n 1)
        if [ "$got_id" = "$want_id" ]; then
            pass "[$arch] $fw.framework install_name == $got_id"
        else
            fail "[$arch] $fw.framework install_name == $got_id (expected $want_id)"
        fi
        if otool -L "$bin" | grep -Eq "/opt/homebrew|/usr/local"; then
            fail "[$arch] $fw.framework has forbidden /opt/homebrew or /usr/local dylib dependency"
        else
            pass "[$arch] $fw.framework zero /opt/homebrew or /usr/local deps"
        fi
        if [ -L "$fdir/Versions/Current" ] && [ -L "$fdir/$fw" ] && [ -L "$fdir/Headers" ]; then
            pass "[$arch] $fw.framework standard symlinks present"
        else
            fail "[$arch] $fw.framework missing standard symlinks"
        fi
    done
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
        -framework Foundation -framework CoreFoundation -framework Accelerate \
        -framework AudioToolbox -framework CoreMedia -framework AVFoundation \
        -lobjc -lm -lSystem \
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
            if "HB-L4-math-media-upstream-probe" in prev and "HB_L4_MATH_MEDIA_UPSTREAM_PROBE_DONE" not in txt:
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

check_rms_parity() {
    local arch="$1" label="$2" tok="$3" host_rms="$4" clean_log="$5"
    local guest_rms
    guest_rms=$(grep "^PROBE_PASS $tok " "$clean_log" | grep -oE 'rms=[0-9.]+' | head -n 1 | cut -d= -f2 || true)
    if [ -z "$guest_rms" ] || [ -z "$host_rms" ]; then
        fail "[$arch] $label RMS missing (guest=$guest_rms host=$host_rms)"
        return
    fi
    if python3 - "$guest_rms" "$host_rms" <<'PY'
import sys
g, h = float(sys.argv[1]), float(sys.argv[2])
sys.exit(0 if abs(g - h) < 0.02 else 1)
PY
    then
        pass "[$arch] $label RMS matches host (guest=$guest_rms host=$host_rms)"
    else
        fail "[$arch] $label RMS mismatch (guest=$guest_rms host=$host_rms)"
    fi
}

check_probe_log() {
    local arch="$1" clean_log="$2"
    if grep -Eq "panic\(|Kernel panic|Debugger called:" "$clean_log"; then
        fail "[$arch] Kernel panic detected"
    else
        pass "[$arch] Zero kernel panics"
    fi

    for tok in \
        ACCEL_CBLAS_SGEMM_64 ACCEL_CBLAS_DGEMM_64 ACCEL_CBLAS_DGEMV_DDOT \
        ACCEL_VDSP_FFT_ZRIP_1024 ACCEL_VDSP_FFT_ZIP_1024 ACCEL_VDSP_FFT_ZRIPD_1024 \
        AT_ALAC_ROUNDTRIP_PCM AT_EXTAUDIOFILE_WAV AT_EXTAUDIOFILE_AAC_M4A \
        AT_EXTAUDIOFILE_MP3 AVF_AUDIOFILE_AAC_M4A AVF_ASSET_MP3_TRACK \
        AVF_AUDIOPLAYER_AAC; do
        if grep -q "^PROBE_PASS $tok " "$clean_log"; then
            pass "[$arch] $tok"
        else
            fail "[$arch] $tok"
        fi
    done

    check_rms_parity "$arch" "ExtAudioFile AAC" "AT_EXTAUDIOFILE_AAC_M4A" "$HOST_AAC_RMS" "$clean_log"
    check_rms_parity "$arch" "ExtAudioFile MP3" "AT_EXTAUDIOFILE_MP3" "$HOST_MP3_RMS" "$clean_log"
    check_rms_parity "$arch" "AVAudioFile AAC" "AVF_AUDIOFILE_AAC_M4A" "$HOST_AVF_RMS" "$clean_log"

    if grep -q "^HB_L4_MATH_MEDIA_UPSTREAM_PROBE_DONE fails=0$" "$clean_log"; then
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
    for fw in Accelerate AudioToolbox CoreMedia AVFoundation CoreVideo CoreAudio; do
        if [ -d "$sysroot/System/Library/Frameworks/$fw.framework" ]; then
            rm -rf "$clone/System/Library/Frameworks/$fw.framework"
            cp -R "$sysroot/System/Library/Frameworks/$fw.framework" "$clone/System/Library/Frameworks/$fw.framework"
        fi
    done
    mkdir -p "$clone/usr/local/bin" "$clone/usr/local/share/hb-l4-math-media"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L4-math-media-upstream-probe"
    chmod 755 "$clone/usr/local/bin/HB-L4-math-media-upstream-probe"
    cp -f "$FIXTURES"/* "$clone/usr/local/share/hb-l4-math-media/"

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
/usr/local/bin/HB-L4-math-media-upstream-probe /usr/local/share/hb-l4-math-media
echo "HB_L4_MATH_MEDIA_ARM64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "HB_L4_MATH_MEDIA_ARM64_GATE_DONE" \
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

    grep -E "^(PROBE_|HB_L4_|Darwin |dyld:|Library not loaded:|  Reason:|  tried:)" "$clean_log" | head -n 60 | sed 's/^/  [arm64-guest] /' || true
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
    mkdir -p "$clone/usr/local/bin" "$clone/usr/local/share/hb-l4-math-media"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L4-math-media-upstream-probe"
    chmod 755 "$clone/usr/local/bin/HB-L4-math-media-upstream-probe"
    cp -f "$FIXTURES"/* "$clone/usr/local/share/hb-l4-math-media/"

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
/usr/local/bin/HB-L4-math-media-upstream-probe /usr/local/share/hb-l4-math-media
echo "HB_L4_MATH_MEDIA_AMD64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-360}" "HB_L4_MATH_MEDIA_AMD64_GATE_DONE" \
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

    grep -E "^(PROBE_|HB_L4_|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|.*Illegal|.*Segmentation|.*Bus error|.*Abort|.*Killed|.*Trace)" "$clean_log" | head -n 60 | sed 's/^/  [amd64-guest] /' || true
    check_probe_log amd64 "$clean_log"
    if ! grep -q "^HB_L4_MATH_MEDIA_UPSTREAM_PROBE_DONE fails=0$" "$clean_log"; then
        echo "  [amd64-guest-tail]"
        tail -n 25 "$clean_log" | sed 's/^/    /'
    fi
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

echo "=== HB-L4-math-media-upstream-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
