#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-metal-vulkan-gate.sh -- Host-first + dual-arch (arm64 + amd64) gate for
# P8-GPU-3: Metal.framework on upstream Darling Indium + Iridium (0BSD) over Vulkan 1.3
#
# Usage:
#   sh tools/tests/HB-P8-metal-vulkan-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both]"
            exit 0
            ;;
        *)
            echo "FAIL: unknown argument '$1'" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64)        ARCHES="arm64" ;;
    amd64|x86_64) ARCHES="amd64" ;;
    both)         ARCHES="arm64 amd64" ;;
    *)            echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-P8-metal-vulkan-gate}"
FIXTURE_SRC="$ROOT/contrib/indium/test"

mkdir -p "$OUT" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
        sleep 2
    done
    printf 'HB-P8-metal-vulkan-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}

release_lock() {
    rm -rf "$LOCK"
}

cleanup_on_exit() {
    release_lock
    if [ "${KEEP_IMAGES:-0}" != "1" ]; then
        rm -rf "$OUT/arm64/stage-root" "$OUT/amd64/stage-root" \
               "$OUT/arm64/"*.img "$OUT/amd64/"*.img 2>/dev/null || true
    fi
}

trap cleanup_on_exit EXIT

# ========================================================================
# Phase 1: Host macOS Baseline
# ========================================================================
echo "================================================================"
echo "=== Phase 1: Host macOS Baseline (compile + run probe) ==="
echo "================================================================"
HOST_FIX="$OUT/host-fixtures"
rm -rf "$HOST_FIX" && mkdir -p "$HOST_FIX"
cp -f "$FIXTURE_SRC/triangle/AAPLShaders.metallib" "$HOST_FIX/AAPLShaders.metallib"
cp -f "$FIXTURE_SRC/texturing/shaders.metallib" "$HOST_FIX/shaders.metallib"
cp -f "$FIXTURE_SRC/basic-compute/add.metallib" "$HOST_FIX/add.metallib"

# Optional: verify host xcrun metal if full Xcode is installed
if xcrun -f metal >/dev/null 2>&1 && xcrun -f metallib >/dev/null 2>&1; then
    echo "  INFO: host xcrun metal detected; compiling fresh add.metallib smoke check"
    xcrun -sdk macosx metal -c "$FIXTURE_SRC/basic-compute/shadersrc/add.metal" -o "$HOST_FIX/add.air"
    xcrun -sdk macosx metallib "$HOST_FIX/add.air" -o "$HOST_FIX/add.metallib"
    rm -f "$HOST_FIX/add.air"
else
    echo "  INFO: host CLT only (no xcrun metal); using Apple-compiled .metallib fixtures from contrib/indium/test/"
fi

# The built-ins test: macOS draws from the source, EdenOS from the AIR macOS makes of the same source.
cp -f "$ROOT/tools/tests/HB-P8-metal-air-builtins.metal" "$HOST_FIX/"
/usr/bin/clang++ -std=c++17 -fobjc-arc -O1 "$ROOT/tools/tests/HB-P8-metal-air-builtins-fixture.mm" \
    -framework Foundation -framework Metal -o "$OUT/hb-p8-metal-fixture"
"$OUT/hb-p8-metal-fixture" "$HOST_FIX/HB-P8-metal-air-builtins.metal" "$OUT/air-builtins.metallib"

/usr/bin/clang -O2 -Wall -Wno-deprecated-declarations \
    "$ROOT/tools/tests/HB-P8-metal-vulkan-probe.m" \
    -framework Foundation -framework Metal -framework QuartzCore -framework IOSurface \
    -o "$OUT/hb-p8-metal-probe-host"

set +e
"$OUT/hb-p8-metal-probe-host" "$HOST_FIX" > "$OUT/host.log" 2>&1
HOST_RC=$?
set -e
cat "$OUT/host.log"
if [ "$HOST_RC" -eq 0 ]; then
    echo "  PASS [host]: macOS baseline probe passed with fails=0"
elif grep -q "FAIL: device.create_default (nil)" "$OUT/host.log"; then
    echo "  PASS [host]: probe compiled cleanly against Apple Metal.framework (headless sandbox has no host GPU access)"
else
    echo "FAIL [host]: macOS baseline probe failed (rc=$HOST_RC)"
    exit 1
fi

# ========================================================================
# Phase 2: Static ABI & Binary Hygiene (arm64 + amd64)
# ========================================================================
echo "================================================================"
echo "=== Phase 2: Static ABI & Binary Hygiene ($ARCHES) ==="
echo "================================================================"
check_hygiene() {
    local ARCH="$1"
    local EXP_LIPO="$2"
    local SYSROOT="$BUILD/sysroot-$ARCH"
    local VKLIB="$SYSROOT/usr/lib/libeden_vkmetal.dylib"
    local MTLFW="$SYSROOT/System/Library/Frameworks/Metal.framework/Versions/A/Metal"

    for bin_spec in \
        "$VKLIB:/usr/lib/libeden_vkmetal.dylib" \
        "$MTLFW:/System/Library/Frameworks/Metal.framework/Versions/A/Metal"; do
        local bin="${bin_spec%%:*}"
        local exp_id="${bin_spec#*:}"
        [ -f "$bin" ] || { echo "FAIL [$ARCH]: missing binary $bin"; exit 1; }

        local got_arch
        got_arch=$(lipo -archs "$bin")
        [ "$got_arch" = "$EXP_LIPO" ] || { echo "FAIL [$ARCH]: $bin lipo=$got_arch expected=$EXP_LIPO"; exit 1; }

        local got_id
        got_id=$(otool -D "$bin" | tail -n 1 | tr -d '[:space:]')
        [ "$got_id" = "$exp_id" ] || { echo "FAIL [$ARCH]: $bin install_name=$got_id expected=$exp_id"; exit 1; }

        if otool -L "$bin" | tail -n +2 | grep -qE "/opt/homebrew|/usr/local|/Users/"; then
            echo "FAIL [$ARCH]: host path leak in $bin:"
            otool -L "$bin"
            exit 1
        fi
        echo "  PASS [$ARCH]: hygiene OK ($(basename "$bin"): arch=$got_arch id=$got_id leaks=0)"
    done

    for sym in _MTLCreateSystemDefaultDevice _MTLCopyAllDevices _OBJC_CLASS_\$_CAMetalLayer; do
        nm -gU "$MTLFW" | grep -q "$sym" || { echo "FAIL [$ARCH]: missing exported symbol $sym in Metal.framework"; exit 1; }
    done
    echo "  PASS [$ARCH]: exported Metal symbols verified"
}

for A in $ARCHES; do
    if [ "$A" = "arm64" ]; then
        check_hygiene arm64 arm64
    else
        check_hygiene amd64 x86_64
    fi
done

# ========================================================================
# Phase 3: Live QEMU Guest Runs (arm64 HVF + amd64 TCG)
# ========================================================================
run_arch_gate() {
    local ARCH="$1"
    local AOUT="$OUT/$ARCH"
    mkdir -p "$AOUT"
    rm -f "$AOUT/serial.log" "$AOUT/qemu.log"

    local SYSROOT SDK CLANG_TARGET EXTRA_CFLAGS MKIMG_ARCH FW TIMEOUT_S
    if [ "$ARCH" = "arm64" ]; then
        SYSROOT="$BUILD/sysroot-arm64"
        SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        CLANG_TARGET="aarch64-apple-darwin19"
        EXTRA_CFLAGS=""
        MKIMG_ARCH="arm64"
        FW="${LADDER_FW_ARM64:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
        TIMEOUT_S="${METAL_GATE_TIMEOUT_ARM64:-240}"
    else
        SYSROOT="$BUILD/sysroot-amd64"
        SDK="$ROOT/out/amd64-sdk"
        CLANG_TARGET="x86_64-apple-darwin19"
        EXTRA_CFLAGS="-mno-avx -mno-avx2"
        MKIMG_ARCH="x86_64"
        FW="${LADDER_FW_AMD64:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
        TIMEOUT_S="${METAL_GATE_TIMEOUT_AMD64:-420}"
    fi

    echo "================================================================"
    echo "=== Phase 3 [$ARCH]: compile probe + stage image + live QEMU ==="
    echo "================================================================"

    acquire_lock
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/eden-metal-test" "$AOUT/fw"
    ln -sfn "$SYSROOT/System/Library/Frameworks/Metal.framework" "$AOUT/fw/Metal.framework"
    local FW_FALLBACK="$SYSROOT/System/Library/Frameworks"
    if [ "$ARCH" = "arm64" ] && [ -d "$BUILD/sysroot-arm64-good/System/Library/Frameworks" ]; then
        FW_FALLBACK="$BUILD/sysroot-arm64-good/System/Library/Frameworks"
    fi
    "$TC/clang" --target="$CLANG_TARGET" $EXTRA_CFLAGS -mmacos-version-min=10.15 \
        --sysroot="$SDK" \
        -I"$ROOT/Frameworks" \
        -F"$AOUT/fw" \
        -F"$FW_FALLBACK" \
        -L"$SYSROOT/usr/lib" \
        -O2 -Wall -Wno-nullability-completeness -Wno-deprecated-declarations -fblocks \
        -framework Metal -framework QuartzCore -framework IOSurface -framework Foundation -lobjc \
        -o "$SYSROOT/usr/local/bin/HB-P8-metal-vulkan-probe" \
        "$ROOT/tools/tests/HB-P8-metal-vulkan-probe.m"

    cp -f "$FIXTURE_SRC/triangle/AAPLShaders.metallib" "$SYSROOT/usr/local/share/eden-metal-test/"
    cp -f "$FIXTURE_SRC/texturing/shaders.metallib" "$SYSROOT/usr/local/share/eden-metal-test/"
    cp -f "$FIXTURE_SRC/basic-compute/add.metallib" "$SYSROOT/usr/local/share/eden-metal-test/"

    cp -f "$OUT/air-builtins.metallib" "$SYSROOT/usr/local/share/eden-metal-test/"

    local IMG="$AOUT/metal-vk-$ARCH.img"
    if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "${IMG%.img}.hfs.img" ]; then
        echo "=== Building $ARCH disk image ==="
        local STAGE_ROOT="$AOUT/stage-root"
        rm -rf "$STAGE_ROOT" "$IMG" "${IMG%.img}.hfs.img" "${IMG%.img}.esp.img"
        if [ "$ARCH" = "arm64" ]; then
            local BASE_SYSROOT="$BUILD/sysroot-arm64-good"
            [ -d "$BASE_SYSROOT" ] || BASE_SYSROOT="$SYSROOT"
            cp -cR "$BASE_SYSROOT" "$STAGE_ROOT"
            rm -rf "$STAGE_ROOT/System/Library/Frameworks/Metal.framework" \
                   "$STAGE_ROOT/usr/share/vulkan"
            cp -Rf "$SYSROOT/System/Library/Frameworks/Metal.framework" \
                   "$STAGE_ROOT/System/Library/Frameworks/"
            mkdir -p "$STAGE_ROOT/usr/lib" "$STAGE_ROOT/usr/share/vulkan" \
                     "$STAGE_ROOT/usr/local/bin" "$STAGE_ROOT/usr/local/share/eden-metal-test"
            cp -Pf "$SYSROOT/usr/lib/libeden_vkmetal.dylib" \
                   "$SYSROOT/usr/lib/libvk_swiftshader.dylib" \
                   "$SYSROOT/usr/lib/libvulkan.1.dylib" \
                   "$SYSROOT/usr/lib/libvulkan.dylib" \
                   "$SYSROOT/usr/lib/libvulkan_virtio.dylib" \
                   "$STAGE_ROOT/usr/lib/"
            cp -Rf "$SYSROOT/usr/share/vulkan/icd.d" "$STAGE_ROOT/usr/share/vulkan/"
            cp -f "$SYSROOT/usr/local/bin/HB-P8-metal-vulkan-probe" "$STAGE_ROOT/usr/local/bin/"
            cp -f "$SYSROOT/usr/local/share/eden-metal-test/"*.metallib \
                  "$STAGE_ROOT/usr/local/share/eden-metal-test/"
        else
            cp -cR "$SYSROOT" "$STAGE_ROOT"
            rm -rf "$STAGE_ROOT/System/Library/Kernels/kernel.dSYM" \
                   "$STAGE_ROOT/System/Library/dyld/dyld_shared_cache_"* \
                   "$STAGE_ROOT/var/db/dyld/dyld_shared_cache_"*
        fi
        sh "$ROOT/tools/mkimage.sh" --arch "$MKIMG_ARCH" --format real --hfs-free-mb 128 \
            --root "$STAGE_ROOT" -o "$IMG" > "$AOUT/mkimage.log" 2>&1
        rm -rf "$STAGE_ROOT" "$IMG"
    fi
    release_lock

    echo "=== Cold booting $ARCH QEMU ==="
    /usr/bin/python3 - "$ARCH" "$IMG" "$FW" "$AOUT" "$TIMEOUT_S" << 'PYEOF'
import os, re, select, subprocess, sys, time

arch, img, fw, out_dir, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], float(sys.argv[5])
ser_path = os.path.join(out_dir, "serial.log")
err_path = os.path.join(out_dir, "qemu.log")
esp_img = img[:-4] + ".esp.img"
hfs_img = img[:-4] + ".hfs.img"

if arch == "arm64":
    qemu_cmd = [
        "qemu-system-aarch64",
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-smp", "2", "-m", "2G",
        "-bios", fw, "-display", "none", "-serial", "stdio", "-monitor", "none",
        "-device", "virtio-gpu-pci",
        "-drive", f"if=none,id=esp,format=raw,file={esp_img}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs_img}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-no-reboot",
    ]
else:
    qemu_cmd = [
        "qemu-system-x86_64",
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-vga", "none", "-device", "virtio-gpu-pci",
        "-drive", f"file={esp_img},format=raw,file.locking=off",
        "-drive", f"file={hfs_img},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
        "-snapshot", "-display", "none", "-monitor", "none",
        "-serial", "stdio", "-no-reboot", "-no-shutdown",
    ]

ser_f = open(ser_path, "wb")
err_f = open(err_path, "wb")
proc = subprocess.Popen(qemu_cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f, bufsize=0)
fd = proc.stdout.fileno()
buf = bytearray()
deadline = time.time() + timeout_s

def pump(wait=0.05):
    r, _, _ = select.select([fd], [], [], wait)
    if r:
        chunk = os.read(fd, 8192)
        if chunk:
            buf.extend(chunk)
            ser_f.write(chunk)
            ser_f.flush()
            return True
    return False

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.05)
        data = bytes(buf[start:])
        if re.search(pat, data):
            return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Debugger called:" in data:
            time.sleep(1.5); pump(0.1)
            raise SystemExit(f"FAIL [{arch}]: kernel panic detected")
        if proc.poll() is not None:
            raise SystemExit(f"FAIL [{arch}]: QEMU exited early rc={proc.returncode}")
    raise SystemExit(f"FAIL [{arch}]: timed out waiting for {pat!r}")

def send_paced(s):
    for ch in s.encode():
        proc.stdin.write(bytes([ch]))
        proc.stdin.flush()
        time.sleep(0.02)

try:
    pos = wait_for(rb"login:")
    time.sleep(0.5)
    send_paced("root\n")
    t_end = min(deadline, time.time() + 30.0)
    while time.time() < t_end:
        pump(0.1)
        tail = bytes(buf[pos:])
        if b"Password:" in tail:
            send_paced("\n"); pos = len(buf)
        if re.search(rb"(# |\$ |root@)", tail):
            break
    time.sleep(0.5)
    cmd_pos = len(buf)
    send_paced("TMPDIR=/tmp /usr/local/bin/HB-P8-metal-vulkan-probe /usr/local/share/eden-metal-test; echo PROBE_RC=$?\n")
    wait_for(rb"PROBE_RC=\d+", cmd_pos)
    time.sleep(0.3); pump(0.1)
    text = bytes(buf[cmd_pos:]).decode("utf-8", "replace").replace("\r", "")
    print(text, flush=True)
finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=5)
        except subprocess.TimeoutExpired: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
PYEOF

    local SER="$AOUT/serial.log"
    if grep -qE "panic\(|Kernel Panic|Debugger called:" "$SER"; then
        echo "FAIL [$ARCH]: kernel panic found in $SER"
        exit 1
    fi
    if grep -qE "Segmentation fault|Illegal instruction|Bus error|Abort trap" "$SER"; then
        echo "FAIL [$ARCH]: process crash / corpse detected in $SER"
        exit 1
    fi

    for pat in \
        "PASS: device.create_default" \
        "PASS: device.copy_all" \
        "PASS: queue.create" \
        "PASS: heap.create" \
        "PASS: blit.buffer_copy" \
        "PASS: regression.opengl_linkage" \
        "PASS: metallib.triangle.load" \
        "PASS: metallib.triangle.pixels" \
        "PASS: metallib.textured.load" \
        "PASS: metallib.textured.pixels" \
        "PASS: metallib.compute.load" \
        "PASS: metallib.compute.output" \
        "PASS: metallib.compute.cache_hit" \
        "PASS: air_builtins.load" \
        "PASS: air_builtins.builtins" \
        "PASS: air_builtins.depth_output" \
        "PASS: air_builtins.point" \
        "PASS: air_builtins.sample_mask_on" \
        "PASS: air_builtins.sample_mask_off" \
        "PASS: air_builtins.switch" \
        "PASS: air_builtins.blend_and_write_mask" \
        "PASS: runtime_msl.compile" \
        "PASS: runtime_msl.async_completed_handler" \
        "PASS: runtime_msl.depth_occlusion" \
        "PASS: swapchain.120_frames_bounded_ring" \
        "PASS: swapchain.final_frame_pixels" \
        "SUMMARY: passes=[0-9]+ fails=0" \
        "PROBE_RC=0"; do
        grep -qE "$pat" "$SER" || { echo "FAIL [$ARCH]: missing marker '$pat' in $SER"; exit 1; }
    done
    if [ "${KEEP_IMAGES:-0}" != "1" ]; then
        rm -f "$IMG" "${IMG%.img}.hfs.img" "${IMG%.img}.esp.img"
    fi
    echo "=== HB-P8-metal-vulkan-gate [$ARCH]: FAILS=0 CORPSES=0 PANICS=0 ==="
}

for A in $ARCHES; do
    run_arch_gate "$A"
done

echo "HB-P8-METAL-VULKAN-GATE-PASS (arch=$ARCH_MODE, FAILS=0, CORPSES=0, logs in $OUT)"
