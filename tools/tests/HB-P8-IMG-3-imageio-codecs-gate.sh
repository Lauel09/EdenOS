#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-IMG-3-imageio-codecs-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-IMG-3 (libwebp 1.6.0, libavif 1.4.2 -> dav1d,
# TinyEXR 1.0.13 -> zlib, libtiff -Dwebp=ON, EXIF/IPTC/XMP CGImageMetadata,
# cICP/ICC CGColorSpace, libjpeg-turbo IDCT thumbnails, animated WebP/AVIF).
#
# Usage:
#   sh tools/tests/HB-P8-IMG-3-imageio-codecs-gate.sh [--arch arm64|amd64|both] [--host-only]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P8-IMG-3-imageio" "$@"

ROOT="$GATE_ROOT"
BUILD="$GATE_BUILD"
TC="$GATE_TC"
OUT_BASE="$GATE_OUT"
FIX_DIR="$OUT_BASE/fixtures"
mkdir -p "$OUT_BASE" "$FIX_DIR"

echo "=== [host] Staging AVIF + WebP test fixtures ==="
AVIF_SRC="$BUILD/third_party/src/libavif-1.4.2/tests/data"
for f in colors_sdr_srgb.avif paris_icc_exif_xmp.avif colors_hdr_rec2020.avif colors-animated-8bpc.avif; do
    if [ ! -f "$AVIF_SRC/$f" ]; then
        gate_die "missing upstream AVIF fixture $AVIF_SRC/$f (run tools/build-imageio-codecs.sh first)"
    fi
    cp -f "$AVIF_SRC/$f" "$FIX_DIR/$f"
done

if python3 -c "import PIL" 2>/dev/null; then
python3 - "$FIX_DIR" << 'PYEOF'
import os, sys
from PIL import Image
fix = sys.argv[1]
r = Image.new("RGBA", (64, 48), (220, 40, 30, 255))
g = Image.new("RGBA", (64, 48), (30, 210, 50, 255))
b = Image.new("RGBA", (64, 48), (30, 70, 230, 255))
g.save(os.path.join(fix, "static_test.webp"), format="WEBP", quality=90)
r.save(os.path.join(fix, "anim_test.webp"), format="WEBP", save_all=True, append_images=[g, b], duration=[40, 50, 60], loop=0)
PYEOF
else
    base64 -D > "$FIX_DIR/static_test.webp" << 'B64EOF'
UklGRlAAAABXRUJQVlA4IEQAAACwAwCdASpAADAAPjEYi0QiIaERVAAgAwSzgDsAfgAAFRpjHD4MwAD+3UR//9uz+uz+uz/r2///mu3zXb5rt/zQYAAAAA==
B64EOF
    base64 -D > "$FIX_DIR/anim_test.webp" << 'B64EOF'
UklGRmQBAABXRUJQVlA4WAoAAAACAAAAPwAALwAAQU5JTQYAAAAAAAAAAABBTk1GaAAAAAAAAAAAAD8AAC8AACgAAAJWUDggUAAAALAEAJ0BKkAAMAA+bTaYSSQjIqEiqACADYlnBigH7/idAfgACTEhtO25zI5kNAAA/u4KZ//4VbhiF4///uDj2Dj2Dj9k3u+e+O3MH2c0+EAAQU5NRl4AAAAAAAAAAAA/AAAvAAAyAAAAVlA4IEYAAACUAwCdASpAADAAPm0wkkkCKgAA2JZwB2APwABJiQ1maa1T6p1gAP7Iv///MEr8g3kL//9jN+ej+ej/V93YRhLtiukvlAgAQU5NRmIAAAAAAAAAAAA/AAAvAAA8AAAAVlA4IEoAAACUAwCdASpAADAAPm0wkkkCKgAA2JZwYoAJkACQPhrM01qn1TrAAP7wm0P//tLP/rQ//Wh/zZ//+xZy2BePY6VfHUbj4sVQAgAAAA==
B64EOF
fi

echo "=== [host] Running macOS Apple ImageIO reference probe ==="
/usr/bin/clang -O2 -Wall -Wno-deprecated-declarations -fobjc-arc \
    -framework Foundation -framework CoreGraphics -framework ImageIO \
    -o "$OUT_BASE/host-probe" \
    "$ROOT/tools/tests/HB-P8-IMG-3-imageio-codecs-probe.m"
"$OUT_BASE/host-probe" "$FIX_DIR" --host > "$OUT_BASE/host-ref.txt"
cat "$OUT_BASE/host-ref.txt"

find_qemu() {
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
    gate_die "QEMU binary not found: $_bin"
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

build_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _tr="$EDEN_TRIPLE"
    _sys="$EDEN_SYSROOT"
    _sdk="$EDEN_SDK"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _preset="arm64"
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"
        _preset="x86_64"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -Wno-incompatible-sysroot"
    fi

    gate_acquire_lock
    if [ "${SKIP_UPSTREAM:-0}" != "1" ]; then
        bash "$ROOT/tools/build-imageio-codecs.sh" --arch "$_arch" || {
            gate_release_lock
            gate_die "build-imageio-codecs.sh failed for $_arch"
        }
    fi

    if [ "${SKIP_FW_BUILD:-0}" != "1" ]; then
        echo "=== [$_arch] Building ImageIO.framework via cmake preset $_preset ==="
        (cd "$ROOT" && cmake --build --preset "$_preset" --target ImageIO) || {
            gate_release_lock
            gate_die "ImageIO build failed for $_arch (preset=$_preset)"
        }
    fi
    gate_release_lock

    echo "=== [$_arch] Building P8-IMG-3 probe ==="
    mkdir -p "$_sys/usr/local/bin" "$_sys/usr/local/share/p8-img-3/fixtures"
    cp -f "$FIX_DIR"/*.avif "$FIX_DIR"/*.webp "$_sys/usr/local/share/p8-img-3/fixtures/"

    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wno-nullability-completeness \
        -fobjc-arc $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sys/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" -F"$_sys/System/Library/PrivateFrameworks" \
        -o "$_sys/usr/local/bin/HB-P8-IMG-3-imageio-codecs-probe" \
        "$ROOT/tools/tests/HB-P8-IMG-3-imageio-codecs-probe.m" \
        -framework ImageIO -framework Foundation -framework CoreGraphics -framework CoreFoundation \
        -lobjc -lSystem -lpthread -lm
    chmod 755 "$_sys/usr/local/bin/HB-P8-IMG-3-imageio-codecs-probe"

    echo "=== [$_arch] Binary & AVX hygiene check (verify-bin, otool -D, 0 GPL) ==="
    _iio="$_sys/System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO"
    _webp="$_sys/usr/lib/libwebp.7.dylib"
    _wde="$_sys/usr/lib/libwebpdemux.2.dylib"
    _wmu="$_sys/usr/lib/libwebpmux.3.dylib"
    _syu="$_sys/usr/lib/libsharpyuv.0.dylib"
    _avif="$_sys/usr/lib/libavif.16.dylib"
    _tiff="$_sys/usr/lib/libtiff.6.dylib"
    _probe="$_sys/usr/local/bin/HB-P8-IMG-3-imageio-codecs-probe"

    for f in "$_iio" "$_webp" "$_wde" "$_wmu" "$_syu" "$_avif" "$_tiff" "$_probe"; do
        gate_verify_bin "$_arch" "$f"
        if nm -gU "$f" 2>/dev/null | grep -qiE "exif_data_new_from_data|exiv2|heif_context_alloc"; then
            gate_die "[$_arch] forbidden GPL/LGPL symbol in $f"
        fi
    done

    for pair in \
        "$_iio:/System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO" \
        "$_webp:/usr/lib/libwebp.7.dylib" \
        "$_wde:/usr/lib/libwebpdemux.2.dylib" \
        "$_wmu:/usr/lib/libwebpmux.3.dylib" \
        "$_syu:/usr/lib/libsharpyuv.0.dylib" \
        "$_avif:/usr/lib/libavif.16.dylib" \
        "$_tiff:/usr/lib/libtiff.6.dylib"; do
        _f="${pair%%:*}"
        _want="${pair#*:}"
        _got=$(otool -D "$_f" | tail -n 1 | tr -d ' \r')
        if [ "$_got" != "$_want" ]; then
            gate_die "[$_arch] otool -D $_f = $_got (want $_want)"
        fi
    done
    echo "OK [$_arch] binary & AVX hygiene clean (0 host/@rpath leaks, 0 GPL symbols)"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-IMG-3-GUEST: Running ImageIO codecs + metadata + IDCT + animation probe ==="
/usr/local/bin/HB-P8-IMG-3-imageio-codecs-probe /usr/local/share/p8-img-3/fixtures
PROBE_RC=$?
echo "P8-IMG-3-GUEST probe_rc=$PROBE_RC"
[ "$PROBE_RC" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-IMG-3-GUEST diag_reports=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-IMG-3-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-IMG-3-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _sys="$EDEN_SYSROOT"
    _mka="arm64"
    [ "$_arch" = "arm64" ] || _mka="x86_64"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"

    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    gate_acquire_lock
    stage_guest_cmds "$_sys"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    gate_release_lock

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    echo "=== [$_arch] Cold-booting QEMU ==="
    python3 - "$_arch" "$_out" "$_qemu" "$_bios" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out, qemu_bin, edk2_fw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        qemu_bin, "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", edk2_fw,
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        qemu_bin, "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={edk2_fw}",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
timeout_s = 240 if arch == "arm64" else 480
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-IMG-3-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    gate_assert_serial_clean "$_out/serial.log"
    grep -E "^(PASS |FAIL |SUMMARY |P8-IMG-3-GUEST)" "$_out/serial.log" || true
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-IMG-3-IMAGEIO-CODECS-GATE PASS ==="
}

for _a in $GATE_ARCHES; do
    if [ "${SKIP_BUILD:-0}" != "1" ]; then
        build_arch "$_a"
    fi
    if [ "$GATE_HOST_ONLY" != "1" ]; then
        run_gate "$_a"
    fi
done
echo "HB-P8-IMG-3-IMAGEIO-CODECS-GATE-ALL-PASS"
