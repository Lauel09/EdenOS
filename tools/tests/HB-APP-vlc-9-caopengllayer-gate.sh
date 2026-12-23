#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-vlc-9-caopengllayer-gate.sh
# Unmodified VLC 3.0.24 real libcaopengllayer_plugin.dylib OpenGL video output
# parity gate for APP-VLC-9 (QuartzCore CAOpenGLLayer + OpenGL CGL/GL2.1):
#   - Host macOS differential oracle against unmodified VLC.app
#   - EdenOS arm64 HVF guest execution of unmodified VLC 3.0.24 libvlc.5.dylib
#     + libcaopengllayer_plugin.dylib + VideoToolbox + auhal
#   - Verifies VLCCAOpenGLLayer attachment, >= 3 rendered non-blank advancing
#     frames (diff_ratio >= 0.002), clean teardown, 0 panics/SIGSEGV/.ips.
#
# Usage:
#   sh tools/tests/HB-APP-vlc-9-caopengllayer-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-vlc-9-caopengllayer-probe}"
    RUNAS="${RUNAS:-/usr/local/bin/app-vlc9-runas}"
    MOVING_MP4="${MOVING_MP4:-/usr/local/share/app-vlc-9/moving_h264_aac.mp4}"
    VLC_LIB_DIR="${VLC_LIB_DIR:-/Applications/VLC.app/Contents/MacOS/lib}"
    VLC_LIB="${VLC_LIB:-$VLC_LIB_DIR/libvlc.5.dylib}"
    OUT="/tmp/hb-app-vlc-9-caopengllayer.out"
    ERR="/tmp/hb-app-vlc-9-caopengllayer.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-VLC-9-CAOPENGLLAYER-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi
    if [ ! -x "$RUNAS" ]; then
        echo "HB-APP-VLC-9-CAOPENGLLAYER-FAIL reason=missing_runas path=$RUNAS"
        exit 1
    fi
    if [ ! -f "$MOVING_MP4" ]; then
        echo "HB-APP-VLC-9-CAOPENGLLAYER-FAIL reason=missing_media path=$MOVING_MP4"
        exit 1
    fi
    if [ ! -f "$VLC_LIB" ]; then
        echo "HB-APP-VLC-9-CAOPENGLLAYER-FAIL reason=missing_libvlc path=$VLC_LIB"
        exit 1
    fi

    RC=0
    HOME=/Users/user DYLD_LIBRARY_PATH="$VLC_LIB_DIR" \
        "$RUNAS" "$PROBE" -v --libvlc "$VLC_LIB" --media "$MOVING_MP4" \
        >"$OUT" 2>"$ERR" || RC=$?

    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR (tail) ---"
        tail -n 80 "$ERR" || true
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-vlc|VLC|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-VLC-9-CAOPENGLLAYER-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-VLC-9-CAOPENGLLAYER-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-VLC-9-CAOPENGLLAYER-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-VLC-9-CAOPENGLLAYER-PASS fails=0 rc=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-VLC-9-caopengllayer"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-VLC-9-caopengllayer" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/media/app_vlc_9_caopengllayer_test.m"
HOST_OUT="$GATE_OUT/host.out"
HOST_ERR="$GATE_OUT/host.err"
HOST_BIN="$GATE_OUT/host_probe"
HOST_SW_SHIM_SRC="$GATE_OUT/host_sw_cgl_fallback.c"
HOST_SW_SHIM="$GATE_OUT/host_sw_cgl_fallback.dylib"
MEDIA_DIR="$GATE_OUT/media"
MOVING_MP4="$MEDIA_DIR/moving_h264_aac.mp4"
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

# 1. Generate deterministic moving 320x240 15fps H.264+AAC MP4 fixture
FFMPEG=$(find_tool ffmpeg)
mkdir -p "$MEDIA_DIR"
gate_info "Generating deterministic 2.5s moving testsrc2 H.264/AAC fixture via $FFMPEG"
"$FFMPEG" -y -loglevel error \
    -f lavfi -i testsrc2=duration=2.5:size=320x240:rate=15 \
    -f lavfi -i sine=frequency=440:sample_rate=44100:duration=2.5 \
    -c:v libx264 -profile:v baseline -level 3.0 -pix_fmt yuv420p -g 15 \
    -c:a aac -b:a 128k -ac 2 -ar 44100 \
    -movflags +faststart "$MOVING_MP4"

# 2. Host macOS ground-truth differential oracle against unmodified VLC.app
BUILD_DIR="${GATE_BUILD:-$GATE_ROOT/../build}"
VLC_CORPUS_APP="$BUILD_DIR/app-corpus/apps/vlc/VLC.app"
HOST_VLC_LIB_DIR="$VLC_CORPUS_APP/Contents/MacOS/lib"
HOST_VLC_LIB="$HOST_VLC_LIB_DIR/libvlc.5.dylib"
[ -f "$HOST_VLC_LIB" ] || gate_die "Missing unmodified VLC corpus libvlc: $HOST_VLC_LIB"

gate_info "Building host macOS differential oracle"
xcrun clang -fobjc-arc -O2 -Wno-deprecated-declarations -DGL_SILENCE_DEPRECATION \
    -isysroot "$HOST_SDK" \
    -framework AppKit -framework Foundation -framework CoreFoundation -framework CoreGraphics \
    -framework OpenGL -framework QuartzCore \
    "$PROBE_SRC" -o "$HOST_BIN"

# On headless/sandboxed macOS hosts (CGMainDisplayID() == 0), WindowServer is
# unavailable so accelerated CGLChoosePixelFormat fails; provide a host-only
# Apple software GL renderer fallback (never used on EdenOS or GUI macOS).
cat >"$HOST_SW_SHIM_SRC" <<'EOF'
#include <CoreGraphics/CoreGraphics.h>
#include <OpenGL/OpenGL.h>

static CGLError host_cgl_choose_pf(const CGLPixelFormatAttribute *attribs,
                                   CGLPixelFormatObj *pix, GLint *npix) {
    CGLError err = CGLChoosePixelFormat(attribs, pix, npix);
    if (err == kCGLNoError && pix && *pix != NULL)
        return err;
    if (CGMainDisplayID() == 0) {
        const CGLPixelFormatAttribute sw[] = {
            kCGLPFARendererID, (CGLPixelFormatAttribute)0x00020400,
            kCGLPFAColorSize,  (CGLPixelFormatAttribute)24,
            kCGLPFAAlphaSize,  (CGLPixelFormatAttribute)8,
            (CGLPixelFormatAttribute)0
        };
        return CGLChoosePixelFormat(sw, pix, npix);
    }
    return err;
}

__attribute__((used, section("__DATA,__interpose")))
static struct { const void *replacement; const void *original; } host_cgl_interpose[] = {
    { (const void *)host_cgl_choose_pf, (const void *)CGLChoosePixelFormat },
};
EOF
xcrun clang -shared -O2 -Wno-deprecated-declarations -isysroot "$HOST_SDK" \
    -framework OpenGL -framework CoreGraphics \
    "$HOST_SW_SHIM_SRC" -o "$HOST_SW_SHIM"

gate_info "Running host macOS differential oracle against unmodified VLC 3.0.24"
DYLD_INSERT_LIBRARIES="$HOST_SW_SHIM" \
DYLD_LIBRARY_PATH="$HOST_VLC_LIB_DIR" \
    "$HOST_BIN" --libvlc "$HOST_VLC_LIB" --media "$MOVING_MP4" >"$HOST_OUT" 2>"$HOST_ERR"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS (stderr=$HOST_ERR)"
grep -q "^HB-APP-VLC-9-CAOPENGLLAYER-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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
    "sh /usr/local/bin/HB-APP-vlc-9-caopengllayer-gate.sh --guest",
    "echo APP_VLC9_CAOPENGLLAYER_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_VLC9_CAOPENGLLAYER_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-VLC-9-CAOPENGLLAYER-")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-VLC-9-CAOPENGLLAYER-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-VLC-9-CAOPENGLLAYER-PASS" not in clean or "APP_VLC9_CAOPENGLLAYER_END_RC=0" not in clean:
    print(f"HB-APP-VLC-9-CAOPENGLLAYER-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-VLC-9-CAOPENGLLAYER-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-vlc-9-caopengllayer-probe"
    _runas_src="$_outdir/app_vlc9_runas.c"
    _runas_bin="$_outdir/app-vlc9-runas"

    gate_info "[$_arch] Verifying OpenGL and QuartzCore binary hygiene"
    for _fw in OpenGL QuartzCore; do
        gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/${_fw}.framework/Versions/A/${_fw}"
    done

    gate_info "[$_arch] Cross-compiling stock-SDK CAOpenGLLayer probe and runas helper"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -fobjc-arc -O2 $_cc_extra -Wno-deprecated-declarations -DGL_SILENCE_DEPRECATION \
        -framework AppKit -framework Foundation -framework CoreFoundation -framework CoreGraphics \
        -framework OpenGL -framework QuartzCore \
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

    gate_info "[$_arch] Staging probe, moving media fixture, and VLC.app into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin" "$EDEN_SYSROOT/usr/local/share/app-vlc-9" "$EDEN_SYSROOT/Applications"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-9-caopengllayer-probe"
    cp -f "$_runas_bin" "$EDEN_SYSROOT/usr/local/bin/app-vlc9-runas"
    cp -f "$SCRIPT_DIR/HB-APP-vlc-9-caopengllayer-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-9-caopengllayer-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-9-caopengllayer-probe" \
        "$EDEN_SYSROOT/usr/local/bin/app-vlc9-runas" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-9-caopengllayer-gate.sh"
    cp -f "$MOVING_MP4" "$EDEN_SYSROOT/usr/local/share/app-vlc-9/moving_h264_aac.mp4"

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

    gate_info "[$_arch] Booting QEMU and running APP-VLC-9 CAOpenGLLayer probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-VLC-9-caopengllayer-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
