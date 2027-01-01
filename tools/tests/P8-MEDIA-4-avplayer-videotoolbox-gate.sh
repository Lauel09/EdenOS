#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# P8-MEDIA-4-avplayer-videotoolbox-gate.sh
#   Host macOS baseline + Static Mach-O/LGPL hygiene + Dual-arch (arm64 HVF + amd64 TCG)
#   cold QEMU gate for P8-MEDIA-4:
#     - CoreVideo.framework (CVPixelBufferPool, multi-planar '420v'/'420f'/'y420' IOSurface, CVDisplayLink)
#     - VideoToolbox.framework (VTDecompressionSession H.264/HEVC/VP8/VP9/AV1, VTCompressionSession OpenH264)
#     - AVFoundation.framework (AVURLAsset, AVAssetReader, AVPlayer, AVPlayerItemVideoOutput, AVPlayerLayer)
set -euo pipefail

ARCH="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:-both}"; shift 2 ;;
        --arch=*) ARCH="${1#*=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
. "$ROOT/tools/lib/qemu.sh"
BUILD_ROOT="$(cd "$ROOT/../build" && pwd)"
COORD="$(cd "$ROOT/../coord" && pwd)"
LOCK="$COORD/buildlock"
TC="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
EDEN_CC="$TC/usr/bin/clang"
OUT="$ROOT/out/p8-media-4"
FIX="$OUT/fixtures"
mkdir -p "$OUT" "$FIX"
export PATH="/opt/homebrew/bin:$PATH"

acquire_lock() {
    while ! mkdir "$LOCK" 2>/dev/null; do sleep 1; done
    trap 'rmdir "$LOCK" 2>/dev/null || true' EXIT
}
release_lock() { rmdir "$LOCK" 2>/dev/null || true; trap - EXIT; }

TOTAL_FAILS=0

# ============================================================================
# 0. Generate Deterministic Test Media Fixtures (< 2 MB total)
# ============================================================================
generate_fixtures() {
    echo "=== [FIXTURES] Generating deterministic MP4 (H.264+AAC), WebM (VP9+Opus), AV1 IVF ==="
    local ff="/opt/homebrew/bin/ffmpeg"
    if [ ! -x "$ff" ]; then
        echo "FAIL: host ffmpeg not found at $ff"
        return 1
    fi

    # Fixture A: 720p30 MP4 (H.264 + AAC), 4.5s (3 distinct 1.5s color/tone segments)
    "$ff" -y -hide_banner -loglevel error \
        -f lavfi -i "color=c=0xE03030:s=1280x720:r=30:d=1.5" \
        -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=1.5" \
        -f lavfi -i "color=c=0x30E040:s=1280x720:r=30:d=1.5" \
        -f lavfi -i "sine=frequency=660:sample_rate=48000:duration=1.5" \
        -f lavfi -i "color=c=0xF0E030:s=1280x720:r=30:d=1.5" \
        -f lavfi -i "sine=frequency=880:sample_rate=48000:duration=1.5" \
        -filter_complex "[0:v][1:a][2:v][3:a][4:v][5:a]concat=n=3:v=1:a=1[v][a]" \
        -map "[v]" -map "[a]" \
        -c:v libx264 -profile:v baseline -level 3.1 -pix_fmt yuv420p -g 15 -preset ultrafast -crf 24 \
        -c:a aac -b:a 64k -movflags +faststart \
        "$FIX/test_h264_aac.mp4"

    # Fixture B: 720p30 WebM (VP9 + Opus), 4.5s (same 3 distinct segments)
    "$ff" -y -hide_banner -loglevel error \
        -f lavfi -i "color=c=0xE03030:s=1280x720:r=30:d=1.5" \
        -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=1.5" \
        -f lavfi -i "color=c=0x30E040:s=1280x720:r=30:d=1.5" \
        -f lavfi -i "sine=frequency=660:sample_rate=48000:duration=1.5" \
        -f lavfi -i "color=c=0xF0E030:s=1280x720:r=30:d=1.5" \
        -f lavfi -i "sine=frequency=880:sample_rate=48000:duration=1.5" \
        -filter_complex "[0:v][1:a][2:v][3:a][4:v][5:a]concat=n=3:v=1:a=1[v][a]" \
        -map "[v]" -map "[a]" \
        -c:v libvpx-vp9 -pix_fmt yuv420p -g 15 -deadline realtime -cpu-used 8 -b:v 250k \
        -c:a libopus -b:a 48k \
        "$FIX/test_vp9_opus.webm"

    # Fixture C: AV1 IVF elementary stream (640x360, 30fps, 1.5s = 2 color segments)
    "$ff" -y -hide_banner -loglevel error \
        -f lavfi -i "color=c=0xE03030:s=640x360:r=30:d=0.75" \
        -f lavfi -i "color=c=0x30E040:s=640x360:r=30:d=0.75" \
        -filter_complex "[0:v][1:v]concat=n=2:v=1:a=0[v]" \
        -map "[v]" \
        -c:v libsvtav1 -pix_fmt yuv420p -g 15 -preset 10 \
        -f ivf "$FIX/test_av1.ivf"

    ls -lh "$FIX/test_h264_aac.mp4" "$FIX/test_vp9_opus.webm" "$FIX/test_av1.ivf" | sed 's/^/  /'
}

if ! generate_fixtures; then
    echo "FAIL: fixture generation failed"
    exit 1
fi

# ============================================================================
# 1. Host macOS Baseline Probe FIRST
# ============================================================================
echo "=== [HOST] Building & running P8-MEDIA-4 probe on real macOS host ==="
HOST_SDK="$(xcrun --show-sdk-path)"
clang -isysroot "$HOST_SDK" -fobjc-arc -fblocks -O2 -Wall -Wextra \
    -Wno-four-char-constants -Wno-deprecated-declarations \
    "$ROOT/tools/tests/P8-MEDIA-4-avplayer-videotoolbox-probe.m" \
    -framework Foundation -framework CoreFoundation -framework CoreVideo \
    -framework CoreMedia -framework VideoToolbox -framework AVFoundation \
    -framework IOSurface -framework QuartzCore -lm -lpthread \
    -o "$OUT/P8-MEDIA-4-host-probe"
if ! "$OUT/P8-MEDIA-4-host-probe" --host --fixtures "$FIX" | tee "$OUT/host-probe.log"; then
    echo "FAIL: [HOST] baseline probe failed"
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

# ============================================================================
# 2. Static ABI, Mach-O & LGPL Hygiene Check
# ============================================================================
check_hygiene() {
    local arch="$1" karch="$2" sr="$3"
    local fails=0
    local ff_cfg="$BUILD_ROOT/third_party/ffmpeg-build-$arch/config.h"
    echo "=== [$arch] Static ABI, Mach-O & LGPL Hygiene ==="

    if [ -f "$ff_cfg" ] && grep -q "#define CONFIG_GPL 0" "$ff_cfg"; then
        echo "  PASS: FFmpeg CONFIG_GPL=0 verified ($ff_cfg)"
    else
        echo "  FAIL: FFmpeg CONFIG_GPL=0 missing or wrong in $ff_cfg"
        fails=$((fails + 1))
    fi

    local bins=(
        "$sr/usr/lib/libavcodec.61.dylib"
        "$sr/usr/lib/libavformat.61.dylib"
        "$sr/usr/lib/libavutil.59.dylib"
        "$sr/usr/lib/libswscale.8.dylib"
        "$sr/usr/lib/libswresample.5.dylib"
        "$sr/usr/lib/libdav1d.7.dylib"
        "$sr/usr/lib/libopenh264.7.dylib"
        "$sr/usr/lib/libopus.0.dylib"
        "$sr/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo"
        "$sr/System/Library/Frameworks/VideoToolbox.framework/Versions/A/VideoToolbox"
        "$sr/System/Library/Frameworks/AVFoundation.framework/Versions/A/AVFoundation"
    )
    for b in "${bins[@]}"; do
        if [ ! -f "$b" ]; then
            echo "  FAIL: missing binary $b"
            fails=$((fails + 1))
            continue
        fi
        local la id ol
        la="$(lipo -archs "$b" 2>&1 || true)"
        id="$(otool -D "$b" | tail -n 1)"
        ol="$(otool -L "$b" 2>&1 | tail -n +2 || true)"
        if [ "$la" != "$karch" ]; then
            echo "  FAIL: arch mismatch in $b (want pure $karch, got '$la')"
            fails=$((fails + 1))
        fi
        if echo "$ol" | grep -Eq "/opt/homebrew|/usr/local|/Users/"; then
            echo "  FAIL: host path leak in $b:"
            echo "$ol" | sed 's/^/    /'
            fails=$((fails + 1))
        fi
    done

    local cv_bin="$sr/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo"
    local vt_bin="$sr/System/Library/Frameworks/VideoToolbox.framework/Versions/A/VideoToolbox"
    local avf_bin="$sr/System/Library/Frameworks/AVFoundation.framework/Versions/A/AVFoundation"

    if [ "$(otool -D "$vt_bin" | tail -n 1)" != "/System/Library/Frameworks/VideoToolbox.framework/Versions/A/VideoToolbox" ]; then
        echo "  FAIL: VideoToolbox bad install_name: $(otool -D "$vt_bin" | tail -n 1)"
        fails=$((fails + 1))
    else
        echo "  PASS: VideoToolbox canonical install_name verified"
    fi

    local vt_ol avf_ol
    vt_ol="$(otool -L "$vt_bin")"
    avf_ol="$(otool -L "$avf_bin")"
    echo "  VideoToolbox otool -L ($arch):"
    echo "$vt_ol" | sed 's/^/    /'
    echo "  AVFoundation otool -L ($arch):"
    echo "$avf_ol" | sed 's/^/    /'

    for req in libavcodec.61.dylib libavutil.59.dylib libswscale.8.dylib libdav1d.7.dylib libopenh264.7.dylib; do
        if ! echo "$vt_ol" | grep -q "/usr/lib/$req"; then
            echo "  FAIL: VideoToolbox missing dynamic dep /usr/lib/$req"
            fails=$((fails + 1))
        fi
    done

    for req in libavformat.61.dylib libavcodec.61.dylib libavutil.59.dylib; do
        if ! echo "$avf_ol" | grep -q "/usr/lib/$req"; then
            echo "  FAIL: AVFoundation missing dynamic dep /usr/lib/$req"
            fails=$((fails + 1))
        fi
    done
    if ! echo "$avf_ol" | grep -q "/System/Library/Frameworks/VideoToolbox.framework/Versions/A/VideoToolbox"; then
        echo "  FAIL: AVFoundation missing dynamic dep VideoToolbox.framework"
        fails=$((fails + 1))
    fi

    # Verify 0 statically linked libav* symbols in VideoToolbox and AVFoundation
    for fw_bin in "$vt_bin" "$avf_bin"; do
        if nm -gU "$fw_bin" 2>/dev/null | grep -Eq " _avformat_open_input$| _avcodec_open2$| _av_frame_alloc$| _sws_getContext$"; then
            echo "  FAIL: static FFmpeg symbols found in $fw_bin (LGPL violation)"
            fails=$((fails + 1))
        else
            echo "  PASS: 0 static libav*.a symbols in $(basename "$fw_bin")"
        fi
    done

    return "$fails"
}

# ============================================================================
# 3. Build & Stage CoreVideo, VideoToolbox, AVFoundation & Probe
# ============================================================================
build_and_stage() {
    local arch="$1" karch="$2" triple="$3" aflags="$4" sdk="$5" sr="$6"
    local mp="$BUILD_ROOT/third_party/math-media-$arch"
    local obj="$BUILD_ROOT/obj/p8-media-4-$arch"
    rm -rf "$obj"
    mkdir -p "$obj/cv" "$obj/vt" "$obj/avf"

    echo "=== [$arch] Building CoreVideo, VideoToolbox, AVFoundation & Probe ==="

    # 1. CoreVideo.framework
    local cv_fw="$obj/CoreVideo.framework"
    mkdir -p "$cv_fw/Versions/A/Headers" "$cv_fw/Versions/A/Resources"
    "$EDEN_CC" -target "$triple" $aflags -isysroot "$sdk" -mmacos-version-min=10.15 \
        -O2 -fPIC -Wno-four-char-constants -Wno-nullability-completeness \
        -Wno-strict-prototypes -Wno-missing-method-return-type -Wno-expansion-to-defined \
        -I"$ROOT/include" -I"$ROOT/Frameworks/CoreVideo" -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/OpenGL/include" \
        -F"$sr/System/Library/Frameworks" -F"$sdk/System/Library/Frameworks" \
        -dynamiclib \
        "$ROOT/Frameworks/CoreVideo/CVBase.m" \
        "$ROOT/Frameworks/CoreVideo/CVBuffer.m" \
        "$ROOT/Frameworks/CoreVideo/CVPixelBuffer.m" \
        "$ROOT/Frameworks/CoreVideo/CVPixelBufferPool.m" \
        "$ROOT/Frameworks/CoreVideo/CVDisplayLink.m" \
        -framework IOSurface -framework CoreFoundation -framework Foundation \
        -framework CoreGraphics -lobjc -lm -lpthread -lSystem \
        -Wl,-install_name,/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo \
        -Wl,-current_version,1.5.0 -Wl,-compatibility_version,1.0.0 \
        -o "$cv_fw/Versions/A/CoreVideo"
    cp -f "$ROOT/Frameworks/CoreVideo"/*.h "$cv_fw/Versions/A/Headers/"
    cp -f "$ROOT/Frameworks/CoreVideo/Info.plist" "$cv_fw/Versions/A/Resources/"
    ln -sfn A "$cv_fw/Versions/Current"
    ln -sfn Versions/Current/CoreVideo "$cv_fw/CoreVideo"
    ln -sfn Versions/Current/Headers "$cv_fw/Headers"
    ln -sfn Versions/Current/Resources "$cv_fw/Resources"

    # 2. VideoToolbox.framework (dynamically linked to FFmpeg LGPL + dav1d + OpenH264)
    local vt_fw="$obj/VideoToolbox.framework"
    mkdir -p "$vt_fw/Versions/A/Headers" "$vt_fw/Versions/A/Resources"
    "$EDEN_CC" -target "$triple" $aflags -isysroot "$sdk" -mmacos-version-min=10.15 \
        -std=c11 -fblocks -O2 -fPIC -Wall -Wextra -Wno-four-char-constants \
        -I"$ROOT/Frameworks/VideoToolbox" -I"$ROOT/Frameworks" \
        -I"$mp/include" -I"$sr/usr/include" \
        -F"$obj" -F"$sr/System/Library/Frameworks" -F"$sdk/System/Library/Frameworks" \
        -L"$sr/usr/lib" \
        -dynamiclib \
        "$ROOT/Frameworks/VideoToolbox/VideoToolbox.c" \
        -framework CoreFoundation -framework CoreVideo -framework CoreMedia -framework IOSurface \
        -lavcodec -lavutil -lswscale -ldav1d -lopenh264 -lm -lpthread -lSystem \
        -Wl,-install_name,/System/Library/Frameworks/VideoToolbox.framework/Versions/A/VideoToolbox \
        -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
        -o "$vt_fw/Versions/A/VideoToolbox"
    cp -f "$ROOT/Frameworks/VideoToolbox"/*.h "$vt_fw/Versions/A/Headers/"
    cp -f "$ROOT/Frameworks/VideoToolbox/Info.plist" "$vt_fw/Versions/A/Resources/"
    ln -sfn A "$vt_fw/Versions/Current"
    ln -sfn Versions/Current/VideoToolbox "$vt_fw/VideoToolbox"
    ln -sfn Versions/Current/Headers "$vt_fw/Headers"
    ln -sfn Versions/Current/Resources "$vt_fw/Resources"

    # 3. AVFoundation.framework (linked against fresh CoreVideo & VideoToolbox + FFmpeg)
    local avf_fw="$obj/AVFoundation.framework"
    mkdir -p "$avf_fw/Versions/A/Headers" "$avf_fw/Versions/A/Resources"
    "$EDEN_CC" -target "$triple" $aflags -isysroot "$sdk" -mmacos-version-min=10.15 \
        -fobjc-arc -fblocks -O2 -fPIC -Wno-four-char-constants -Wno-nullability-completeness \
        -I"$ROOT/Frameworks/AVFoundation" -I"$ROOT/Frameworks" \
        -I"$mp/include" -I"$sr/usr/include" \
        -F"$obj" -F"$sr/System/Library/Frameworks" -F"$sdk/System/Library/Frameworks" \
        -L"$sr/usr/lib" \
        -dynamiclib \
        "$ROOT/Frameworks/AVFoundation/AVAudio.m" \
        "$ROOT/Frameworks/AVFoundation/AVAssetPlayer.m" \
        "$ROOT/Frameworks/AVFoundation/AVAssetReader.m" \
        "$ROOT/Frameworks/AVFoundation/AVPlayerLayer.m" \
        -framework Foundation -framework CoreFoundation -framework CoreMedia \
        -framework CoreAudio -framework AudioToolbox -framework CoreVideo \
        -framework VideoToolbox -framework QuartzCore -framework IOSurface -framework CoreGraphics \
        -lavformat -lavcodec -lswresample -lavutil -lobjc -lm -lpthread -lSystem \
        -Wl,-install_name,/System/Library/Frameworks/AVFoundation.framework/Versions/A/AVFoundation \
        -Wl,-current_version,2.0.0 -Wl,-compatibility_version,1.0.0 \
        -o "$avf_fw/Versions/A/AVFoundation"
    cp -f "$ROOT/Frameworks/AVFoundation"/*.h "$avf_fw/Versions/A/Headers/"
    cp -f "$ROOT/Frameworks/AVFoundation/Info.plist" "$avf_fw/Versions/A/Resources/"
    ln -sfn A "$avf_fw/Versions/Current"
    ln -sfn Versions/Current/AVFoundation "$avf_fw/AVFoundation"
    ln -sfn Versions/Current/Headers "$avf_fw/Headers"
    ln -sfn Versions/Current/Resources "$avf_fw/Resources"

    # Stage frameworks + probe + test fixtures
    [ "$arch" = "arm64" ] && acquire_lock
    for fwname in CoreVideo VideoToolbox AVFoundation; do
        for dest in "$sr/System/Library/Frameworks" "$sdk/System/Library/Frameworks"; do
            mkdir -p "$dest"
            rm -rf "$dest/${fwname}.framework"
            cp -Rf "$obj/${fwname}.framework" "$dest/${fwname}.framework"
        done
    done

    mkdir -p "$sr/usr/local/bin" "$sr/usr/local/share/p8-media-4"
    cp -f "$FIX/test_h264_aac.mp4" "$FIX/test_vp9_opus.webm" "$FIX/test_av1.ivf" \
        "$sr/usr/local/share/p8-media-4/"

    "$EDEN_CC" -target "$triple" $aflags -isysroot "$sdk" -mmacos-version-min=10.15 \
        -fobjc-arc -fblocks -O2 -DEDEN_GUEST_PROBE=1 \
        -Wno-four-char-constants -Wno-nullability-completeness \
        -I"$ROOT/Frameworks" \
        -F"$sr/System/Library/Frameworks" -F"$sdk/System/Library/Frameworks" \
        -L"$sr/usr/lib" \
        "$ROOT/tools/tests/P8-MEDIA-4-avplayer-videotoolbox-probe.m" \
        -framework Foundation -framework CoreFoundation -framework CoreVideo \
        -framework CoreMedia -framework VideoToolbox -framework AVFoundation \
        -framework IOSurface -framework QuartzCore \
        -lobjc -lm -lpthread -lSystem \
        -o "$sr/usr/local/bin/P8-MEDIA-4-avplayer-videotoolbox-probe"
    chmod 0755 "$sr/usr/local/bin/P8-MEDIA-4-avplayer-videotoolbox-probe"
    [ "$arch" = "arm64" ] && release_lock

    check_hygiene "$arch" "$karch" "$sr"
}

# ============================================================================
# 4. Cold QEMU Boot & Probe Execution
# ============================================================================
run_qemu_gate() {
    local arch="$1" sr="$2" timeout_s="$3"
    eden_qemu_select "$arch" --firmware
    local fw="$EDEN_QEMU_FW"
    local img="$OUT/eden-p8-media4-$arch.img"
    local ser="$OUT/$arch-serial.log"
    local err="$OUT/$arch-qemu.stderr"
    local mkarch="$arch"; [ "$arch" = "amd64" ] && mkarch="x86_64"

    local img_root="$sr"
    if [ "$arch" = "arm64" ]; then
        img_root="$OUT/root-arm64"; rm -rf "$img_root"
        acquire_lock
        cp -cR "$sr" "$img_root" 2>/dev/null || cp -a "$sr" "$img_root"
        release_lock
        rm -rf "$img_root/System/Library/Extensions/IO80211Family.kext"
        /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
            --kernel "$img_root/System/Library/Kernels/kernel" --kext-dir "$img_root/System/Library/Extensions" \
            --manifest "$img_root/System/Library/Kernels/kernelcache.manifest.json" \
            --out "$img_root/System/Library/Kernels/kernelcache" > "$OUT/arm64-stage-kcgen.log" 2>&1
    fi

    echo "=== [$arch] Building disk image ==="
    rm -f "$OUT"/eden-p8-media4-*.img "$OUT"/eden-p8-media4-*.esp.img "$OUT"/eden-p8-media4-*.hfs.img "$ser" "$err"
    if ! sh "$ROOT/tools/mkimage.sh" --arch "$mkarch" --format real --hfs-free-mb 16 \
        --root "$img_root" -o "$img" > "$OUT/$arch-mkimage.log" 2>&1; then
        echo "  [$arch] FAIL: mkimage.sh failed (see $OUT/$arch-mkimage.log)"
        tail -n 10 "$OUT/$arch-mkimage.log" | sed 's/^/    /'
        rm -rf "$OUT/root-arm64" "$img" "$OUT/eden-p8-media4-$arch.esp.img" "$OUT/eden-p8-media4-$arch.hfs.img"
        return 1
    fi
    rm -f "$img"
    [ "$arch" = "arm64" ] && rm -rf "$OUT/root-arm64"

    echo "=== [$arch] Booting cold QEMU + running P8-MEDIA-4 probe ==="
    /usr/bin/python3 - "$arch" "$ser" "$err" "$timeout_s" "$fw" \
        "$OUT/eden-p8-media4-$arch.esp.img" "$OUT/eden-p8-media4-$arch.hfs.img" <<'PY'
import os, re, select, subprocess, sys, time
arch, ser_path, err_path, timeout_s, fw, esp, hfs = sys.argv[1:8]
deadline = time.time() + float(timeout_s)
if arch == "arm64":
    argv = [os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on", "-accel", "hvf",
            "-cpu", "host", "-m", "2G", "-smp", "2", "-bios", fw,
            "-drive", f"if=none,id=esp,format=raw,file={esp}", "-device", "virtio-blk-device,drive=esp",
            "-device", "ahci,id=ahci0", "-drive", f"if=none,id=root,format=raw,file={hfs}",
            "-device", "ide-hd,drive=root,bus=ahci0.0", "-device", "virtio-rng-device",
            "-audiodev", "none,id=aud0", "-device", "virtio-sound-pci,audiodev=aud0",
            "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot"]
else:
    argv = [os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
            "-device", "virtio-rng-pci",
            "-audiodev", "none,id=aud0", "-device", "virtio-sound-pci,audiodev=aud0",
            "-drive", f"file={esp},format=raw,file.locking=off",
            "-drive", f"file={hfs},format=raw,file.locking=off",
            "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
            "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown", "-serial", "stdio"]

ser_f, err_f = open(ser_path, "wb"), open(err_path, "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(w=0.0):
    r, _, _ = select.select([proc.stdout], [], [], w)
    if r:
        try:
            c = os.read(proc.stdout.fileno(), 65536)
            if c: ser_f.write(c); ser_f.flush(); buf.extend(c); return len(c)
        except BlockingIOError: pass
    return 0

def send(t):
    for ch in t:
        proc.stdin.write(ch.encode()); proc.stdin.flush(); pump(0.0); time.sleep(0.025)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data): return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data:
            t_end = time.time() + 2.0
            while time.time() < t_end: pump(0.1)
            print(f"[{arch}] SERIAL-FAIL: kernel panic", flush=True); return -2
        if proc.poll() is not None:
            pump(0.0)
            return len(buf) if re.search(pat, bytes(buf[start:])) else -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0: print(f"[{arch}] SERIAL-FAIL: no login prompt ({pos})", flush=True); rc = 1
    else:
        time.sleep(0.5); send("root\n")
        t_end = min(deadline, time.time() + 30.0); logged = False
        while time.time() < t_end:
            pump(0.1); tail = bytes(buf[pos:])
            if b"Password:" in tail: send("\n"); pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail): logged = True; break
        if not logged:
            send("echo M4-SH-$((6*7))\n")
            if wait_for(rb"M4-SH-42", pos) < 0: rc = 1
    if rc == 0:
        time.sleep(0.5); c0 = len(buf)
        send("/usr/local/bin/P8-MEDIA-4-avplayer-videotoolbox-probe; echo PROBE-RC=$?\n")
        pos = wait_for(rb"PROBE-RC=[0-9]+", c0)
        tail = bytes(buf[c0:])
        if pos < 0 or b"P8-MEDIA-4-PROBE-PASS" not in tail or b"PROBE-RC=0" not in tail:
            print(f"[{arch}] SERIAL-FAIL: P8-MEDIA-4 probe failed (pos={pos})", flush=True); rc = 1
        else:
            print(f"[{arch}] SERIAL-OK: P8-MEDIA-4-PROBE-PASS (PROBE-RC=0)", flush=True)
finally:
    try: proc.terminate(); proc.wait(timeout=5)
    except Exception:
        try: proc.kill()
        except Exception: pass
    ser_f.close(); err_f.close()
sys.exit(rc)
PY
    local py_rc=$?

    local fails=0
    check_log() {
        local pat="$1" desc="$2"
        if grep -Eq "$pat" "$ser"; then
            echo "  [$arch] PASS: $desc"
        else
            echo "  [$arch] FAIL: $desc"
            fails=$((fails + 1))
        fi
    }
    check_absent() {
        local pat="$1" desc="$2"
        if grep -Eq "$pat" "$ser"; then
            echo "  [$arch] FAIL: $desc"
            fails=$((fails + 1))
        else
            echo "  [$arch] PASS: $desc"
        fi
    }

    echo "=== [$arch] Gate Assertions ==="
    check_log "P8-MEDIA-4-PROBE-PASS" "G1: Stock-SDK probe passed (FAILS=0)"
    check_log "PROBE-RC=0" "G2: Probe exited with PROBE-RC=0"
    check_absent "panic\(|Kernel Panic|Corpse" "G3: 0 panics / 0 corpses"
    if [ "$py_rc" -ne 0 ]; then
        echo "  [$arch] FAIL: QEMU harness returned $py_rc"
        fails=$((fails + 1))
    fi
    echo "=== [$arch] Probe Transcript ==="
    grep -E "\[PASS\]|\[FAIL\]|\[SKIP\]|\[INFO\]|P8-MEDIA-4|PROBE-RC=" "$ser" | sed 's/^/  /' || true
    rm -f "$img" "$OUT/eden-p8-media4-$arch.esp.img" "$OUT/eden-p8-media4-$arch.hfs.img"
    echo "=== [$arch] FAILS=$fails ==="
    return "$fails"
}

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    if ! build_and_stage arm64 arm64 arm64-apple-darwin19 "-arch arm64" \
        "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
        "$BUILD_ROOT/sysroot-arm64"; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    elif ! run_qemu_gate arm64 "$BUILD_ROOT/sysroot-arm64" 240; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
fi

if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    if ! build_and_stage amd64 x86_64 x86_64-apple-darwin19 "-arch x86_64 -msse2 -mno-avx -mno-avx2" \
        "$ROOT/out/amd64-sdk" \
        "$BUILD_ROOT/sysroot-amd64"; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    elif ! run_qemu_gate amd64 "$BUILD_ROOT/sysroot-amd64" 420; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
fi

echo "========================================"
echo "P8-MEDIA-4-AVPLAYER-VIDEOTOOLBOX-GATE TOTAL_FAILS=$TOTAL_FAILS"
echo "========================================"
exit "$TOTAL_FAILS"
