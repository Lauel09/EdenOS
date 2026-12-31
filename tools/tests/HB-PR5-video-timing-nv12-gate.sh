#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-PR5-video-timing-nv12-gate.sh -- Host macOS + arm64 EdenOS gate for PR 5
# (#448, #362, #363): AVSampleBufferDisplayLayer PTS/timebase/backpressure,
# heap CVPixelBuffer + compressed H.264/NV12 playback (60 frames @ 30fps,
# 2.0s +/- 0.1s span), MT VideoToolbox flush, BT.709 color, and 10-bit AV1 PTS.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"

GATE_OUT="${GATE_OUT:-/tmp/eden-gate-PR5-VIDEO-TIMING-NV12}"
gate_init "PR5-VIDEO-TIMING-NV12" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/media/pr5_video_timing_nv12_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
HOST_SDK=$(xcrun --show-sdk-path)
FIX_DIR="$GATE_OUT/fixtures"
mkdir -p "$FIX_DIR"

FFMPEG=""
for _p in /opt/homebrew/bin/ffmpeg /usr/local/bin/ffmpeg "$(command -v ffmpeg 2>/dev/null || true)"; do
    if [ -n "$_p" ] && [ -x "$_p" ]; then
        FFMPEG="$_p"
        break
    fi
done
[ -n "$FFMPEG" ] || gate_die "host ffmpeg not found"

# 1. 60-frame 30fps H.264 (3 distinct color bands: red, green, blue + moving white square so every frame's CRC changes)
H264_60F="$FIX_DIR/clip60_30fps.h264"
"$FFMPEG" -y -hide_banner -loglevel error \
    -f lavfi -i "color=c=0xE02020:s=160x120:r=30:d=0.667" \
    -f lavfi -i "color=c=0x20E020:s=160x120:r=30:d=0.667" \
    -f lavfi -i "color=c=0x2020E0:s=160x120:r=30:d=0.667" \
    -f lavfi -i "color=c=white:s=16x16:r=30:d=2.1" \
    -filter_complex "[0:v][1:v][2:v]concat=n=3:v=1:a=0[bg];[bg][3:v]overlay=x='mod(n*5,140)':y=4:shortest=1[v]" \
    -map "[v]" \
    -frames:v 60 -c:v libx264 -profile:v baseline -level 3.0 -pix_fmt yuv420p -g 15 \
    -f h264 "$H264_60F"

# 2. 720p BT.709 green frame
BT709_H264="$FIX_DIR/bt709_green.h264"
"$FFMPEG" -y -hide_banner -loglevel error \
    -f lavfi -i "color=c=0x20D030:s=1280x720:r=30:d=0.1" \
    -frames:v 2 -c:v libx264 -profile:v baseline -pix_fmt yuv420p \
    -colorspace bt709 -color_primaries bt709 -color_trc bt709 \
    -f h264 "$BT709_H264"

# 3. 10-bit AV1 IVF (5 frames)
AV1_10BIT="$FIX_DIR/av1_10bit.ivf"
"$FFMPEG" -y -hide_banner -loglevel error \
    -f lavfi -i "color=c=0xE08020:s=160x120:r=24:d=0.25" \
    -frames:v 5 -c:v libsvtav1 -pix_fmt yuv420p10le -g 5 -preset 10 \
    -f ivf "$AV1_10BIT"

HOST_OUT="$GATE_OUT/host.out"
gate_info "Building host macOS reference probe"
xcrun clang -fobjc-arc -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" \
    -framework Foundation -framework CoreFoundation -framework CoreGraphics \
    -framework CoreVideo -framework CoreMedia -framework VideoToolbox \
    -framework AVFoundation -framework QuartzCore -framework IOSurface \
    "$PROBE_SRC" -o "$GATE_OUT/host-probe"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    "$GATE_OUT/host-probe" --h264 "$H264_60F" --bt709 "$BT709_H264" > "$HOST_OUT"
    cat "$HOST_OUT"
    grep -q '^FAILS=0$' "$HOST_OUT" || gate_die "Host probe reported failures"
    gate_info "Host-only pass complete"
    exit 0
fi

build_guest() {
    _arch="$1"
    gate_arch_vars "$_arch"
    if [ "$_arch" = "arm64" ]; then
        _clang_arch="arm64"
        _target="arm64-apple-macos14.0"
        _extra=""
    else
        _clang_arch="x86_64"
        _target="x86_64-apple-macos14.0"
        _extra="-mno-avx -mno-avx2 -mno-fma"
    fi
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    _probe="$_out/pr5-video-timing-nv12-probe"
    gate_info "[$_arch] Compiling PR 5 probe against stock macOS SDK"
    # shellcheck disable=SC2086
    xcrun clang -arch "$_clang_arch" -target "$_target" -mmacosx-version-min=14.0 \
        -isysroot "$HOST_SDK" -fobjc-arc -O2 -Wall -Wextra -Wno-deprecated-declarations -DEDENOS \
        $_extra \
        -framework Foundation -framework CoreFoundation -framework CoreGraphics \
        -framework CoreVideo -framework CoreMedia -framework VideoToolbox \
        -framework AVFoundation -framework QuartzCore -framework IOSurface \
        "$PROBE_SRC" -o "$_probe"
    gate_verify_bin "$_arch" "$_probe"
    chmod 755 "$_probe"
}

for _a in $GATE_ARCHES; do
    build_guest "$_a"
done

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) gate_info "amd64 compile-only per arm64 HVF rule"; exit 0 ;;
esac

OUTDIR="$GATE_OUT/arm64"
gate_info "[arm64] Building image and running PR 5 video timing & NV12 probe"
gate_vm_image "$OUTDIR/img" \
    "$OUTDIR/pr5-video-timing-nv12-probe:/usr/local/bin/pr5-video-timing-nv12-probe" \
    "$H264_60F:/usr/local/share/pr5-video/clip60_30fps.h264" \
    "$BT709_H264:/usr/local/share/pr5-video/bt709_green.h264" \
    "$AV1_10BIT:/usr/local/share/pr5-video/av1_10bit.ivf"

EDEN_OUT="$OUTDIR/eden.out"
/usr/bin/python3 - "$GATE_ROOT/tools/tests/lib" "$OUTDIR" "$EDEN_OUT" <<'PYEOF'
import sys
sys.path.insert(0, sys.argv[1])
from eden_vm import EdenVM

out_dir, eden_out = sys.argv[2], sys.argv[3]
lines = []
with EdenVM(f"{out_dir}/img", out_dir) as vm:
    cmd = (
        "/usr/local/bin/pr5-video-timing-nv12-probe "
        "--h264 /usr/local/share/pr5-video/clip60_30fps.h264 "
        "--bt709 /usr/local/share/pr5-video/bt709_green.h264 "
        "--av1-10bit /usr/local/share/pr5-video/av1_10bit.ivf"
    )
    rc, text = vm.run(cmd, 90)
    for line in text.splitlines():
        if line.startswith(("CHECK ", "INFO ", "FAILS=")) or line.endswith("-PROBE-DONE"):
            lines.append(line)
            print(line, flush=True)
    with open(eden_out, "w") as f:
        f.write("\n".join(lines) + ("\n" if lines else ""))
    vm.check("probe_exit", rc == 0 and any(l == "FAILS=0" for l in lines), f"rc={rc}")
sys.exit(vm.finish())
PYEOF

gate_info "HB-PR5-VIDEO-TIMING-NV12-PASS"
