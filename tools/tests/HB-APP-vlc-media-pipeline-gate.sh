#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-vlc-media-pipeline-gate.sh
# Differential parity & live playback gate for APP-VLC-6:
#   VideoToolbox (CFArray pixel-format negotiation + VUI/color attachments + H.264 decode)
#   -> CoreVideo IOSurface-backed CVPixelBuffer (NV12/BGRA)
#   -> OpenGL CGL default Legacy 0x1000 profile + explicit 3.2 Core + implicit ctx CGLTexImageIOSurface2D
#   -> QuartzCore CAOpenGLLayer NV12 render + FBO readback
#   -> AudioToolbox auhal component + live unmodified VLC 3.0.24 H.264/AAC playback
#
# Usage:
#   sh tools/tests/HB-APP-vlc-media-pipeline-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-vlc-media-pipeline-probe}"
    RUNAS="${RUNAS:-/usr/local/bin/app-vlc6-runas}"
    SAMPLE_H264="${SAMPLE_H264:-/usr/local/share/app-vlc-6/sample.h264}"
    SAMPLE_MP4="${SAMPLE_MP4:-/usr/local/share/app-vlc-6/sample_h264_aac.mp4}"
    VLC_BIN="${VLC_BIN:-/Applications/VLC.app/Contents/MacOS/VLC}"
    OUT="/tmp/hb-app-vlc-media-pipeline.out"
    ERR="/tmp/hb-app-vlc-media-pipeline.err"
    VLC_LOG="/tmp/hb-app-vlc-playback.log"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-VLC-MEDIA-PIPELINE-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi
    if [ ! -f "$SAMPLE_H264" ] || [ ! -f "$SAMPLE_MP4" ]; then
        echo "HB-APP-VLC-MEDIA-PIPELINE-FAIL reason=missing_media"
        exit 1
    fi

    RC=0
    "$PROBE" --require-iosurface --h264 "$SAMPLE_H264" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-VLC-MEDIA-PIPELINE-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-VLC-MEDIA-PIPELINE-FAIL reason=probe_failed rc=$RC"
        exit 1
    fi

    for _vtkey in \
        iosurface_direct_available \
        vt_h264_420v_decode \
        vt_h264_color_attachments \
        vt_h264_to_gl_caopengllayer \
        vt_h264_cfarray_bgra; do
        if ! grep -q "^VT_CHECK ${_vtkey}: 1$" "$OUT"; then
            echo "HB-APP-VLC-MEDIA-PIPELINE-FAIL reason=vt_check_failed key=$_vtkey"
            exit 1
        fi
    done

    VLC_RC=0
    if [ -x "$VLC_BIN" ] && [ -x "$RUNAS" ]; then
        HOME=/Users/user "$RUNAS" "$VLC_BIN" \
            --no-interact --intf dummy \
            --vout caopengllayer --aout auhal \
            --play-and-exit -vv "$SAMPLE_MP4" >"$VLC_LOG" 2>&1 || VLC_RC=$?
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
        if [ "$VLC_RC" -ne 0 ]; then
            echo "--- VLC LOG TAIL ---"
            tail -n 40 "$VLC_LOG" || true
        fi
    else
        echo "HB-APP-VLC-MEDIA-PIPELINE-FAIL reason=missing_vlc_or_runas"
        exit 1
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-vlc|VLC|\.crash$|\.ips$' || true)
    fi

    if [ "$VLC_RC" -ne 0 ]; then
        echo "HB-APP-VLC-MEDIA-PIPELINE-FAIL reason=vlc_playback_failed vlc_rc=$VLC_RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-VLC-MEDIA-PIPELINE-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-VLC-MEDIA-PIPELINE-PASS fails=0 vlc_rc=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-VLC-6-media-pipeline"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-VLC-6-media-pipeline" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/media/app_vlc6_media_pipeline_test.m"
HOST_OUT="$GATE_OUT/host.out"
MEDIA_DIR="$GATE_OUT/media"
SAMPLE_MP4="$MEDIA_DIR/sample_h264_aac.mp4"
SAMPLE_H264="$MEDIA_DIR/sample.h264"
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

# 1. Host macOS ground-truth differential oracle
gate_info "Running host macOS differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- \
    -fobjc-arc -Wno-deprecated-declarations -DGL_SILENCE_DEPRECATION -isysroot "$HOST_SDK" \
    -framework Foundation -framework CoreFoundation \
    -framework CoreVideo -framework CoreMedia -framework VideoToolbox \
    -framework IOSurface -framework OpenGL -framework QuartzCore \
    -framework AudioToolbox
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-VLC-MEDIA-PIPELINE-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

# 2. Generate deterministic local H.264/AAC .mp4 and 1-frame Annex-B .h264 fixtures
FFMPEG=$(find_tool ffmpeg)
mkdir -p "$MEDIA_DIR"
gate_info "Generating deterministic 320x240 H.264/AAC test clips via $FFMPEG"
"$FFMPEG" -y -loglevel error \
    -f lavfi -i testsrc2=duration=1.0:size=320x240:rate=15 \
    -f lavfi -i sine=frequency=440:sample_rate=44100:duration=1.0 \
    -c:v libx264 -profile:v baseline -level 3.0 -pix_fmt yuv420p -g 15 \
    -c:a aac -b:a 128k -ac 2 -ar 44100 \
    -movflags +faststart "$SAMPLE_MP4"
"$FFMPEG" -y -loglevel error \
    -f lavfi -i testsrc2=duration=0.1:size=320x240:rate=15 \
    -frames:v 1 -c:v libx264 -profile:v baseline -level 3.0 -pix_fmt yuv420p \
    -f h264 "$SAMPLE_H264"

# 3. Host macOS unmodified VLC 3.0.24 reference check (if app-corpus bundle is present)
BUILD_DIR="${GATE_BUILD:-$GATE_ROOT/../build}"
VLC_CORPUS_APP="$BUILD_DIR/app-corpus/apps/vlc/VLC.app"
if [ -x "$VLC_CORPUS_APP/Contents/MacOS/VLC" ]; then
    gate_info "Running host macOS reference VLC 3.0.24 H.264/AAC playback"
    _host_vlc_log="$GATE_OUT/host-vlc.log"
    _host_vlc_rc=0
    "$VLC_CORPUS_APP/Contents/MacOS/VLC" \
        --no-interact --intf dummy \
        --vout caopengllayer --aout auhal \
        --play-and-exit "$SAMPLE_MP4" >"$_host_vlc_log" 2>&1 || _host_vlc_rc=$?
    [ "$_host_vlc_rc" -eq 0 ] || gate_die "Host VLC 3.0.24 playback failed (rc=$_host_vlc_rc, log=$_host_vlc_log)"
    gate_info "Host macOS VLC 3.0.24 reference passed (RC=0)"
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
    "sh /usr/local/bin/HB-APP-vlc-media-pipeline-gate.sh --guest",
    "echo APP_VLC6_MEDIA_PIPELINE_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_VLC6_MEDIA_PIPELINE_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "VT_CHECK ", "VLC_CHECK ", "FREEDOM ", "CHECKS=", "FAILS=", "HB-APP-VLC-MEDIA-PIPELINE-")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-VLC-MEDIA-PIPELINE-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-VLC-MEDIA-PIPELINE-PASS" not in clean or "APP_VLC6_MEDIA_PIPELINE_END_RC=0" not in clean:
    print(f"HB-APP-VLC-MEDIA-PIPELINE-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-VLC-MEDIA-PIPELINE-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-vlc-media-pipeline-probe"
    _runas_src="$_outdir/app_vlc6_runas.c"
    _runas_bin="$_outdir/app-vlc6-runas"

    gate_info "[$_arch] Verifying OpenGL.framework and VideoToolbox.framework binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/VideoToolbox.framework/Versions/A/VideoToolbox"

    gate_info "[$_arch] Cross-compiling stock-SDK media pipeline probe and runas helper"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -fobjc-arc -O2 $_cc_extra -Wno-deprecated-declarations -DGL_SILENCE_DEPRECATION \
        -framework Foundation -framework CoreFoundation \
        -framework CoreVideo -framework CoreMedia -framework VideoToolbox \
        -framework IOSurface -framework OpenGL -framework QuartzCore \
        -framework AudioToolbox \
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

    gate_info "[$_arch] Staging probe, media fixtures, and VLC.app into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin" "$EDEN_SYSROOT/usr/local/share/app-vlc-6" "$EDEN_SYSROOT/Applications"
    rm -f "$EDEN_SYSROOT/usr/local/bin/app-vlc6-diag"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-media-pipeline-probe"
    cp -f "$_runas_bin" "$EDEN_SYSROOT/usr/local/bin/app-vlc6-runas"
    cp -f "$SCRIPT_DIR/HB-APP-vlc-media-pipeline-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-media-pipeline-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-media-pipeline-probe" \
        "$EDEN_SYSROOT/usr/local/bin/app-vlc6-runas" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-media-pipeline-gate.sh"
    cp -f "$SAMPLE_MP4" "$EDEN_SYSROOT/usr/local/share/app-vlc-6/sample_h264_aac.mp4"
    cp -f "$SAMPLE_H264" "$EDEN_SYSROOT/usr/local/share/app-vlc-6/sample.h264"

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

    gate_info "[$_arch] Booting QEMU and running media pipeline probe + live VLC 3.0.24 playback"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-VLC-6-media-pipeline-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
