#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L6-gpu-gate.sh -- Cold-boot dual-arch (arm64 + amd64) VirtIO-GPU + Metal/Vulkan gate
#
# Usage:
#   sh tools/tests/HB-L6-gpu-gate.sh [--arch arm64|amd64|both]
#
# Proves on a cold QEMU boot with -device virtio-gpu-pci (NO ramfb!):
#   1. IOVirtIOGPU attaches (1AF4:1050), queries GET_DISPLAY_INFO, sets up 2D
#      scanout + hardware cursor + IOVirtIOGPUAccelerator + 3D capset/context hooks.
#   2. Unmodified Objective-C binary linked with -framework Metal -framework MetalKit
#      compiles real MSL vertex, fragment, and compute shaders via Khronos glslang
#      and executes them on Vulkan (SwiftShader ICD):
#        - Renders a colored + textured triangle into an IOSurface-backed MTLTexture
#        - Presents a CAMetalLayer drawable + initializes MTKView
#        - Runs a 256-float vec_fma compute kernel with 256/256 exact parity
#   3. Live dynamic modesetting to 1920x1080 updates /dev/fb and presents the
#      rendered Metal triangle; QMP screendump confirms 1920x1080 non-blank output.
#   4. Zero kernel panics / crashes; exact compute CRC parity and render parity
#      across arm64 and amd64 when --arch both is used.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="arm64"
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
    arm64)  ARCHES="arm64" ;;
    amd64|x86_64) ARCHES="amd64" ;;
    both)   ARCHES="arm64 amd64" ;;
    *)      echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L6-gpu-gate}"

mkdir -p "$OUT" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
        sleep 2
    done
    printf 'HB-L6-gpu-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}

release_lock() {
    rm -rf "$LOCK"
}

trap release_lock EXIT

run_arch_gate() {
    local ARCH="$1"
    local AOUT="$OUT/$ARCH"
    mkdir -p "$AOUT"
    rm -f "$AOUT/serial.log" "$AOUT/qemu.log" "$AOUT/dump_final.ppm" "$AOUT/metrics.env"

    local SYSROOT SDK CLANG_TARGET MKIMG_ARCH FW TIMEOUT_S
    if [ "$ARCH" = "arm64" ]; then
        SYSROOT="$BUILD/sysroot-arm64"
        SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        CLANG_TARGET="aarch64-apple-darwin19"
        MKIMG_ARCH="arm64"
        eden_qemu_select arm64 --firmware
        FW="$EDEN_QEMU_FW"
        TIMEOUT_S="${GPU_GATE_TIMEOUT_ARM64:-210}"
    else
        SYSROOT="$BUILD/sysroot-amd64"
        SDK="$ROOT/out/amd64-sdk"
        CLANG_TARGET="x86_64-apple-darwin19"
        MKIMG_ARCH="x86_64"
        eden_qemu_select amd64 --firmware
        FW="$EDEN_QEMU_FW"
        TIMEOUT_S="${GPU_GATE_TIMEOUT_AMD64:-360}"
    fi

    echo "================================================================"
    echo "=== HB-L6-gpu-gate [$ARCH] : compile probe + stage disk image ==="
    echo "================================================================"

    acquire_lock
    mkdir -p "$SYSROOT/usr/local/bin"
    "$TC/clang" --target="$CLANG_TARGET" -mmacos-version-min=10.15 \
        --sysroot="$SDK" -isysroot "$SDK" \
        -I"$ROOT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" \
        -L"$SYSROOT/usr/lib" \
        -O2 -Wall -Wno-nullability-completeness -fblocks \
        -framework Metal -framework MetalKit -framework QuartzCore \
        -framework IOSurface -framework IOKit -framework Foundation -lobjc \
        -o "$SYSROOT/usr/local/bin/HB-L6-gpu-probe" \
        "$ROOT/tools/tests/HB-L6-gpu-probe.m"

    local IMG="$AOUT/virtiogpu-$ARCH.img"
    if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "${IMG%.img}.hfs.img" ]; then
        echo "=== Building $ARCH disk image ==="
        local STAGE_ROOT="$AOUT/stage-root"
        rm -rf "$STAGE_ROOT"
        if [ "$ARCH" = "arm64" ]; then
            local BASE_SYSROOT="$BUILD/sysroot-arm64-good"
            [ -d "$BASE_SYSROOT" ] || BASE_SYSROOT="$SYSROOT"
            cp -cR "$BASE_SYSROOT" "$STAGE_ROOT"
            rm -rf "$STAGE_ROOT/System/Library/Extensions/IOVirtIOGPU.kext" \
                   "$STAGE_ROOT/System/Library/Extensions/IOGOPFramebuffer.kext" \
                   "$STAGE_ROOT/System/Library/Extensions/IO80211Family.kext" \
                   "$STAGE_ROOT/System/Library/Frameworks/Metal.framework" \
                   "$STAGE_ROOT/System/Library/Frameworks/MetalKit.framework"
            cp -Rf "$SYSROOT/System/Library/Extensions/IOVirtIOGPU.kext" \
                   "$SYSROOT/System/Library/Extensions/IOGOPFramebuffer.kext" \
                   "$STAGE_ROOT/System/Library/Extensions/"
            cp -Rf "$SYSROOT/System/Library/Frameworks/Metal.framework" \
                   "$SYSROOT/System/Library/Frameworks/MetalKit.framework" \
                   "$STAGE_ROOT/System/Library/Frameworks/"
            cp -f "$SYSROOT/usr/lib/libvk_swiftshader.dylib" \
                  "$SYSROOT/usr/lib/libeden_vkmetal.dylib" \
                  "$STAGE_ROOT/usr/lib/"
            /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
                --kernel "$STAGE_ROOT/System/Library/Kernels/kernel" \
                --kext-dir "$STAGE_ROOT/System/Library/Extensions" \
                --out "$STAGE_ROOT/System/Library/Kernels/kernelcache" > "$AOUT/kcgen.log" 2>&1
            mkdir -p "$STAGE_ROOT/usr/local/bin"
            cp -f "$SYSROOT/usr/local/bin/HB-L6-gpu-probe" "$STAGE_ROOT/usr/local/bin/"
        else
            cp -cR "$SYSROOT" "$STAGE_ROOT"
            rm -rf "$STAGE_ROOT/System/Library/Kernels/kernel.dSYM"
        fi
        sh "$ROOT/tools/mkimage.sh" --arch "$MKIMG_ARCH" --format real --hfs-free-mb 128 \
            --root "$STAGE_ROOT" -o "$IMG" > "$AOUT/mkimage.log" 2>&1
        rm -rf "$STAGE_ROOT"
    fi
    release_lock

    echo "=== Cold booting $ARCH QEMU with -device virtio-gpu-pci + QMP ==="
    eden_qemu_select "$ARCH" --firmware
    /usr/bin/python3 - "$ARCH" "$IMG" "$FW" "$AOUT" "$TIMEOUT_S" << 'PYEOF'
import json, os, re, select, subprocess, sys, time

arch, img, fw, out_dir, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], float(sys.argv[5])
ser_path = os.path.join(out_dir, "serial.log")
err_path = os.path.join(out_dir, "qemu.log")
dump_final = os.path.join(out_dir, "dump_final.ppm")
metrics_path = os.path.join(out_dir, "metrics.env")

qmp_base = f"/tmp/hb-l6-gpu-qmp-{arch}-{os.getpid()}"
for ext in (".in", ".out"):
    p = qmp_base + ext
    if os.path.exists(p):
        os.unlink(p)
    os.mkfifo(p)

esp_img = img[:-4] + ".esp.img"
hfs_img = img[:-4] + ".hfs.img"

if arch == "arm64":
    qemu_cmd = [
        os.environ["EDEN_QEMU_BIN"],
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-smp", "2", "-m", "2G",
        "-bios", fw, "-display", "none", "-serial", "stdio", "-monitor", "none",
        "-device", "virtio-gpu-pci",
        "-chardev", f"pipe,id=qmp0,path={qmp_base}",
        "-mon", "chardev=qmp0,mode=control",
        "-drive", f"if=none,id=esp,format=raw,file={esp_img}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs_img}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-no-reboot",
    ]
else:
    qemu_cmd = [
        os.environ["EDEN_QEMU_BIN"],
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-vga", "none", "-device", "virtio-gpu-pci",
        "-chardev", f"pipe,id=qmp0,path={qmp_base}",
        "-mon", "chardev=qmp0,mode=control",
        "-drive", f"file={esp_img},format=raw,file.locking=off",
        "-drive", f"file={hfs_img},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
        "-snapshot", "-display", "none", "-monitor", "none",
        "-serial", "stdio", "-no-reboot", "-no-shutdown",
    ]

ser_f = open(ser_path, "wb")
err_f = open(err_path, "wb")
proc = subprocess.Popen(qemu_cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f, bufsize=0)
qmp_w = os.open(qmp_base + ".in", os.O_WRONLY)
qmp_r = os.open(qmp_base + ".out", os.O_RDONLY)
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

class QMP:
    def __init__(self, rfd, wfd):
        self.rfd, self.wfd, self.b = rfd, wfd, b""
        self._rl()
        self.cmd({"execute": "qmp_capabilities"})
    def _rl(self):
        while b"\n" not in self.b:
            r, _, _ = select.select([self.rfd], [], [], 10.0)
            if not r:
                raise SystemExit(f"FAIL [{arch}]: QMP read timeout")
            self.b += os.read(self.rfd, 65536)
        line, self.b = self.b.split(b"\n", 1)
        return json.loads(line.decode())
    def cmd(self, obj):
        os.write(self.wfd, (json.dumps(obj) + "\n").encode())
        while True:
            m = self._rl()
            if "return" in m or "error" in m:
                return m
    def screendump(self, path):
        r = self.cmd({"execute": "screendump", "arguments": {"filename": path}})
        if "error" in r:
            raise SystemExit(f"FAIL [{arch}]: QMP screendump error: {r}")

def read_ppm(path):
    data = open(path, "rb").read()
    i, toks = 0, []
    while len(toks) < 4:
        while i < len(data) and data[i] in b" \t\r\n": i += 1
        if data[i:i+1] == b"#": i = data.index(b"\n", i) + 1; continue
        s = i
        while i < len(data) and data[i] not in b" \t\r\n": i += 1
        toks.append(data[s:i])
    w, h = int(toks[1]), int(toks[2])
    return w, h, data[i+1:i+1+w*h*3]

def px(raw, w, x, y):
    o = (y * w + x) * 3
    return raw[o], raw[o+1], raw[o+2]

try:
    qmp = QMP(qmp_r, qmp_w)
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
    send_paced("/usr/local/bin/HB-L6-gpu-probe\n")

    wait_for(rb"HB-L6-GPU-PROBE: PASS", cmd_pos)
    time.sleep(0.8)
    qmp.screendump(dump_final)
    w, h, raw = read_ppm(dump_final)
    bg = px(raw, w, 16, 16)
    center = px(raw, w, w // 2, h // 2)
    # Count non-background pixels inside the central 768x768 triangle region
    non_bg = 0
    x0, y0 = (w - 768) // 2, (h - 768) // 2
    for yy in range(max(0, y0), min(h, y0 + 768), 2):
        for xx in range(max(0, x0), min(w, x0 + 768), 2):
            if px(raw, w, xx, yy) != bg:
                non_bg += 1
    print(f"QMP-DUMP [{arch}] {w}x{h} BG={bg} CENTER={center} NON_BG_SAMPLED={non_bg}", flush=True)
    assert (w, h) == (1920, 1080), f"FAIL [{arch}]: expected 1920x1080 scanout, got {w}x{h}"
    assert center != bg and non_bg > 5000, f"FAIL [{arch}]: 1920x1080 scanout appears blank (bg={bg} center={center} non_bg={non_bg})"

    # Extract probe metrics for cross-arch parity comparison
    text = bytes(buf[cmd_pos:]).decode("utf-8", "replace").replace("\r", "")
    m_ren = re.search(r"RENDER_CRC=(0x[0-9a-fA-F]+)\s+NON_BG=(\d+).*?AVG_RGB=(\d+),(\d+),(\d+)", text)
    m_cmp = re.search(r"COMPUTE_CRC=(0x[0-9a-fA-F]+)\s+COMPUTE_MATCH=(\d+)/(\d+)", text)
    assert m_ren, f"FAIL [{arch}]: missing RENDER_CRC line in serial output"
    assert m_cmp, f"FAIL [{arch}]: missing COMPUTE_CRC line in serial output"
    with open(metrics_path, "w") as mf:
        mf.write(f"RENDER_CRC={m_ren.group(1)}\n")
        mf.write(f"NON_BG={m_ren.group(2)}\n")
        mf.write(f"AVG_R={m_ren.group(3)}\n")
        mf.write(f"AVG_G={m_ren.group(4)}\n")
        mf.write(f"AVG_B={m_ren.group(5)}\n")
        mf.write(f"COMPUTE_CRC={m_cmp.group(1)}\n")
        mf.write(f"COMPUTE_MATCH={m_cmp.group(2)}/{m_cmp.group(3)}\n")
    print(f"QMP-AND-PROBE-OK [{arch}] RENDER_CRC={m_ren.group(1)} COMPUTE_CRC={m_cmp.group(1)} MATCH={m_cmp.group(2)}/{m_cmp.group(3)}", flush=True)
finally:
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=5)
        except subprocess.TimeoutExpired: proc.kill(); proc.wait()
    for fd_c in (qmp_r, qmp_w):
        try: os.close(fd_c)
        except OSError: pass
    for ext in (".in", ".out"):
        try: os.unlink(qmp_base + ext)
        except OSError: pass
    ser_f.close(); err_f.close()
PYEOF

    local SER="$AOUT/serial.log"
    if grep -qE "panic\(|Kernel Panic|Debugger called:" "$SER"; then
        echo "FAIL [$ARCH]: kernel panic found in $SER"
        exit 1
    fi
    for pat in \
        "IOVirtIOGPU: started" \
        "METAL_DEVICE=" \
        "RENDER_CRC=0x" \
        "CAMETALLAYER_PRESENT=OK" \
        "MTKVIEW_OK device=yes" \
        "COMPUTE_MATCH=256/256" \
        "VIRTIO_DISPLAY=" \
        "VIRTIO_MODESET=1920x1080" \
        "HB-L6-GPU-PROBE: PASS"; do
        grep -qE "$pat" "$SER" || { echo "FAIL [$ARCH]: missing marker '$pat' in $SER"; exit 1; }
        echo "  PASS [$ARCH]: $pat"
    done
    echo "=== HB-L6-gpu-gate [$ARCH] PASSED ==="
}

for A in $ARCHES; do
    run_arch_gate "$A"
done

if [ "$ARCH_MODE" = "both" ]; then
    echo "================================================================"
    echo "=== Cross-Arch Parity Check (arm64 vs amd64) ==="
    echo "================================================================"
    /usr/bin/python3 - "$OUT/arm64/metrics.env" "$OUT/amd64/metrics.env" << 'PYEOF'
import sys

def load_env(path):
    d = {}
    for line in open(path):
        if "=" in line:
            k, v = line.strip().split("=", 1)
            d[k] = v
    return d

a = load_env(sys.argv[1])
x = load_env(sys.argv[2])
print(f"  arm64: RENDER_CRC={a['RENDER_CRC']} AVG_RGB=({a['AVG_R']},{a['AVG_G']},{a['AVG_B']}) COMPUTE_CRC={a['COMPUTE_CRC']} MATCH={a['COMPUTE_MATCH']}")
print(f"  amd64: RENDER_CRC={x['RENDER_CRC']} AVG_RGB=({x['AVG_R']},{x['AVG_G']},{x['AVG_B']}) COMPUTE_CRC={x['COMPUTE_CRC']} MATCH={x['COMPUTE_MATCH']}")

assert a["COMPUTE_MATCH"] == "256/256" and x["COMPUTE_MATCH"] == "256/256", "Compute match != 256/256"
assert a["COMPUTE_CRC"] == x["COMPUTE_CRC"], f"Compute CRC mismatch: arm64={a['COMPUTE_CRC']} vs amd64={x['COMPUTE_CRC']}"

dr = abs(int(a["AVG_R"]) - int(x["AVG_R"]))
dg = abs(int(a["AVG_G"]) - int(x["AVG_G"]))
db = abs(int(a["AVG_B"]) - int(x["AVG_B"]))
assert dr <= 2 and dg <= 2 and db <= 2, f"Render AVG_RGB drift exceeds tolerance: dRGB=({dr},{dg},{db})"
if a["RENDER_CRC"] == x["RENDER_CRC"]:
    print("  PARITY: EXACT bit-for-bit RENDER_CRC and COMPUTE_CRC match across arm64 + amd64!")
else:
    print(f"  PARITY: EXACT COMPUTE_CRC match; RENDER AVG_RGB within tolerance dRGB=({dr},{dg},{db})")
PYEOF
fi

echo "HB-L6-GPU-GATE-PASS (arch=$ARCH_MODE, logs + dumps in $OUT)"
