#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-vlc-8-video-frames-gate.sh
# Multi-frame advancing H.264 video parity & live unmodified VLC 3.0.24 gate for APP-VLC-8:
#   - Multi-frame moving H.264 decode via VTDecompressionSession -> IOSurface CVPixelBuffer
#     (NV12 '420v' & 'BGRA') -> CGLTexImageIOSurface2D -> CAOpenGLLayer FBO readback
#   - Live unmodified VLC 3.0.24 playback of a moving testsrc2 H.264+AAC clip:
#     verifies VideoToolbox H.264 decode, auhal audio open, >= 2 non-blank advancing
#     output video frames (diff_ratio >= 0.002), VLC_RC=0, and 0 crashes/.ips.
#
# Usage:
#   sh tools/tests/HB-APP-vlc-8-video-frames-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-vlc-8-video-frames-probe}"
    RUNAS="${RUNAS:-/usr/local/bin/app-vlc8-runas}"
    MOVING_H264="${MOVING_H264:-/usr/local/share/app-vlc-8/moving.h264}"
    MOVING_MP4="${MOVING_MP4:-/usr/local/share/app-vlc-8/moving_h264_aac.mp4}"
    VLC_BIN="${VLC_BIN:-/Applications/VLC.app/Contents/MacOS/VLC}"
    OUT="/tmp/hb-app-vlc-8-video-frames.out"
    ERR="/tmp/hb-app-vlc-8-video-frames.err"
    VLC_LOG="/tmp/hb-app-vlc-8-playback.log"
    VLC_FRAMES_DIR="/tmp/hb-app-vlc-8-frames"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-VLC-8-VIDEO-FRAMES-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi
    if [ ! -f "$MOVING_H264" ] || [ ! -f "$MOVING_MP4" ]; then
        echo "HB-APP-VLC-8-VIDEO-FRAMES-FAIL reason=missing_media"
        exit 1
    fi

    RC=0
    "$PROBE" --require-iosurface --h264 "$MOVING_H264" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-VLC-8-VIDEO-FRAMES-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-VLC-8-VIDEO-FRAMES-FAIL reason=probe_failed rc=$RC"
        exit 1
    fi

    for _vtkey in \
        vt_h264_live_nv12_decode \
        vt_h264_live_bgra_decode \
        vt_iosurface_backed_all_frames; do
        if ! grep -q "^VT_CHECK ${_vtkey}: 1$" "$OUT"; then
            echo "HB-APP-VLC-8-VIDEO-FRAMES-FAIL reason=vt_check_failed key=$_vtkey"
            exit 1
        fi
    done

    VLC_RC=0
    DIFF_RC=0
    if [ -x "$VLC_BIN" ] && [ -x "$RUNAS" ]; then
        rm -rf "$VLC_FRAMES_DIR"
        mkdir -p "$VLC_FRAMES_DIR"
        chmod 0777 "$VLC_FRAMES_DIR"
        HOME=/Users/user "$RUNAS" "$VLC_BIN" \
            --no-interact --intf dummy \
            --vout dummy --aout auhal \
            --video-filter=scene --scene-format=png --scene-ratio=5 \
            --scene-path="$VLC_FRAMES_DIR" --scene-prefix=vlc_frame_ \
            --play-and-exit -vv "$MOVING_MP4" >"$VLC_LOG" 2>&1 || VLC_RC=$?
        echo "VLC_CHECK vlc_exit_rc: $VLC_RC"

        if grep -q "Using Video Toolbox to decode 'h264'" "$VLC_LOG"; then
            echo "VLC_CHECK vlc_videotoolbox_h264: 1"
        else
            echo "VLC_CHECK vlc_videotoolbox_h264: 0"
            VLC_RC=91
        fi

        if grep -q "analog output successfully opened" "$VLC_LOG"; then
            echo "VLC_CHECK vlc_auhal_opened: 1"
        else
            echo "VLC_CHECK vlc_auhal_opened: 0"
            VLC_RC=92
        fi

        "$PROBE" --diff-pngs "$VLC_FRAMES_DIR" || DIFF_RC=$?
        if [ "$DIFF_RC" -ne 0 ]; then
            VLC_RC=93
        fi

        if [ "$VLC_RC" -ne 0 ]; then
            echo "--- VLC LOG TAIL ---"
            tail -n 60 "$VLC_LOG" || true
            echo "--- VLC FRAMES DIR ---"
            ls -la "$VLC_FRAMES_DIR" || true
        fi
    else
        echo "HB-APP-VLC-8-VIDEO-FRAMES-FAIL reason=missing_vlc_or_runas"
        exit 1
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-vlc|VLC|\.crash$|\.ips$' || true)
    fi

    if [ "$VLC_RC" -ne 0 ]; then
        echo "HB-APP-VLC-8-VIDEO-FRAMES-FAIL reason=vlc_video_frames_failed vlc_rc=$VLC_RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-VLC-8-VIDEO-FRAMES-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-VLC-8-VIDEO-FRAMES-PASS fails=0 vlc_rc=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-VLC-8-video-frames"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-VLC-8-video-frames" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/media/app_vlc8_video_frame_test.m"
HOST_OUT="$GATE_OUT/host.out"
HOST_BIN="$GATE_OUT/host_probe"
MEDIA_DIR="$GATE_OUT/media"
MOVING_MP4="$MEDIA_DIR/moving_h264_aac.mp4"
MOVING_H264="$MEDIA_DIR/moving.h264"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

find_tool() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "Required tool not found: $_bin"
}

find_edk2() {
    _fd="$1"
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

# 1. Generate deterministic moving 320x240 15fps H.264+AAC MP4 and multi-frame Annex-B .h264
FFMPEG=$(find_tool ffmpeg)
mkdir -p "$MEDIA_DIR"
gate_info "Generating deterministic 2.0s moving testsrc2 H.264/AAC fixtures via $FFMPEG"
"$FFMPEG" -y -loglevel error \
    -f lavfi -i testsrc2=duration=2.0:size=320x240:rate=15 \
    -f lavfi -i sine=frequency=440:sample_rate=44100:duration=2.0 \
    -c:v libx264 -profile:v baseline -level 3.0 -pix_fmt yuv420p -g 15 \
    -c:a aac -b:a 128k -ac 2 -ar 44100 \
    -movflags +faststart "$MOVING_MP4"
"$FFMPEG" -y -loglevel error \
    -f lavfi -i testsrc2=duration=2.0:size=320x240:rate=15 \
    -c:v libx264 -profile:v baseline -level 3.0 -pix_fmt yuv420p -g 15 \
    -f h264 "$MOVING_H264"

# 2. Host macOS ground-truth differential oracle
gate_info "Building and running host macOS differential oracle"
xcrun clang -fobjc-arc -O2 -Wno-deprecated-declarations -DGL_SILENCE_DEPRECATION \
    -isysroot "$HOST_SDK" \
    -framework Foundation -framework CoreFoundation -framework CoreGraphics -framework ImageIO \
    -framework CoreVideo -framework CoreMedia -framework VideoToolbox \
    -framework IOSurface -framework OpenGL -framework QuartzCore \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" --h264 "$MOVING_H264" >"$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-VLC-8-VIDEO-FRAMES-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

# 3. Host macOS unmodified VLC 3.0.24 reference moving-frame check (if app-corpus bundle present)
BUILD_DIR="${GATE_BUILD:-$GATE_ROOT/../build}"
VLC_CORPUS_APP="$BUILD_DIR/app-corpus/apps/vlc/VLC.app"
if [ -x "$VLC_CORPUS_APP/Contents/MacOS/VLC" ]; then
    gate_info "Running host macOS reference VLC 3.0.24 moving-frame dump"
    _host_vlc_log="$GATE_OUT/host-vlc.log"
    _host_frames="$GATE_OUT/host-vlc-frames"
    rm -rf "$_host_frames"
    mkdir -p "$_host_frames"
    _host_vlc_rc=0
    "$VLC_CORPUS_APP/Contents/MacOS/VLC" \
        --no-interact --intf dummy \
        --vout dummy --aout auhal \
        --video-filter=scene --scene-format=png --scene-ratio=5 \
        --scene-path="$_host_frames" --scene-prefix=vlc_frame_ \
        --play-and-exit "$MOVING_MP4" >"$_host_vlc_log" 2>&1 || _host_vlc_rc=$?
    [ "$_host_vlc_rc" -eq 0 ] || gate_die "Host VLC 3.0.24 playback failed (rc=$_host_vlc_rc, log=$_host_vlc_log)"
    "$HOST_BIN" --diff-pngs "$_host_frames" || gate_die "Host VLC 3.0.24 moving frame diff check failed"
    gate_info "Host macOS VLC 3.0.24 moving-frame reference passed (RC=0)"
fi

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

run_qemu_probe() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="$5"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _eden_out="$_outdir/eden.out"

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_tool qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_tool qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

if arch == "arm64":
    cmd = [
        qemu,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", bios,
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-audiodev", "none,id=aud0",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=aud0",
        "-device", "virtio-rng-device",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        qemu,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-audiodev", "none,id=aud0",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=aud0",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/HB-APP-vlc-8-video-frames-gate.sh --guest",
    "echo APP_VLC8_VIDEO_FRAMES_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_VLC8_VIDEO_FRAMES_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text[-500:]):
                logged_in = True
                login_pos = len(text)
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]):
                sent_cmds = True
                time.sleep(0.8)
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8"))
                    proc.stdin.flush()
                    time.sleep(0.3)
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
        if proc.poll() is not None:
            break
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    errf.close()

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

probe_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "VT_CHECK ", "VLC_CHECK ", "FREEDOM ", "CHECKS=", "FAILS=", "HB-APP-VLC-8-VIDEO-FRAMES-")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-VLC-8-VIDEO-FRAMES-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-VLC-8-VIDEO-FRAMES-PASS" not in clean or "APP_VLC8_VIDEO_FRAMES_END_RC=0" not in clean:
    print(f"HB-APP-VLC-8-VIDEO-FRAMES-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-VLC-8-VIDEO-FRAMES-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-vlc-8-video-frames-probe"
    _runas_src="$_outdir/app_vlc8_runas.c"
    _runas_bin="$_outdir/app-vlc8-runas"

    gate_info "[$_arch] Verifying VideoToolbox, CoreVideo, OpenGL, QuartzCore binary hygiene"
    for _fw in VideoToolbox CoreVideo OpenGL QuartzCore; do
        gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/${_fw}.framework/Versions/A/${_fw}"
    done

    gate_info "[$_arch] Cross-compiling stock-SDK video frames probe and runas helper"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -fobjc-arc -O2 $_cc_extra -Wno-deprecated-declarations -DGL_SILENCE_DEPRECATION \
        -framework Foundation -framework CoreFoundation -framework CoreGraphics -framework ImageIO \
        -framework CoreVideo -framework CoreMedia -framework VideoToolbox \
        -framework IOSurface -framework OpenGL -framework QuartzCore \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    cat >"$_runas_src" <<'EOF'
#include <stdio.h>
#include <unistd.h>
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    if (setgid(20) != 0 || setuid(501) != 0) {
        perror("setuid/setgid");
        return 3;
    }
    execv(argv[1], &argv[1]);
    perror("execv");
    return 127;
}
EOF
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 $_cc_extra "$_runas_src" -o "$_runas_bin"
    gate_verify_bin "$_arch" "$_runas_bin"

    gate_info "[$_arch] Staging probe, moving media fixtures, and VLC.app into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin" "$EDEN_SYSROOT/usr/local/share/app-vlc-8" "$EDEN_SYSROOT/Applications"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-8-video-frames-probe"
    cp -f "$_runas_bin" "$EDEN_SYSROOT/usr/local/bin/app-vlc8-runas"
    cp -f "$SCRIPT_DIR/HB-APP-vlc-8-video-frames-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-8-video-frames-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-8-video-frames-probe" \
        "$EDEN_SYSROOT/usr/local/bin/app-vlc8-runas" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-8-video-frames-gate.sh"
    cp -f "$MOVING_MP4" "$EDEN_SYSROOT/usr/local/share/app-vlc-8/moving_h264_aac.mp4"
    cp -f "$MOVING_H264" "$EDEN_SYSROOT/usr/local/share/app-vlc-8/moving.h264"

    if [ ! -x "$EDEN_SYSROOT/Applications/VLC.app/Contents/MacOS/VLC" ]; then
        [ -d "$VLC_CORPUS_APP" ] || {
            gate_release_lock
            gate_die "VLC.app not found in sysroot or $VLC_CORPUS_APP"
        }
        cp -Rp "$VLC_CORPUS_APP" "$EDEN_SYSROOT/Applications/VLC.app"
    fi

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=240
    [ "$_arch" = "amd64" ] && _timeout=360

    gate_info "[$_arch] Building cold boot image"
    if [ "$_arch" = "arm64" ]; then
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" --boot-args "serial=3" \
            -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    else
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" \
            -o "$_outdir/gate.img" > "$_outdir/mkimage.log" 2>&1
    fi
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running APP-VLC-8 video frames probe + live VLC 3.0.24"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-VLC-8-video-frames-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
