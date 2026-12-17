#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L6-gpu-gate.sh -- Cold-boot ARM64 VirtIO-GPU 1.0 PCI + Metal/MetalKit gate
#
# Proves on a cold ARM64 QEMU boot with -device virtio-gpu-pci (NO ramfb!):
#   1. IOVirtIOGPU attaches (1AF4:1050), queries GET_DISPLAY_INFO, sets up 2D
#      scanout + hardware cursor (cursorq) + IOVirtIOGPUAccelerator.
#   2. /dev/fb draws 4-quadrant test pattern at 1280x800; QMP screendump #1
#      confirms exact Red/Green/Blue/Yellow RGB pixels.
#   3. Live dynamic modesetting to 1920x1080 without rebooting updates /dev/fb;
#      QMP screendump #2 confirms 1920x1080 geometry and exact Magenta/Cyan pixels.
#   4. Unmodified Objective-C binary linked with -framework Metal -framework MetalKit
#      passes MTLCreateSystemDefaultDevice, buffer/texture blit, and MTKView checks.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L6-gpu-gate}"
FW="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
TIMEOUT_S="${GPU_GATE_TIMEOUT:-210}"

mkdir -p "$OUT"
rm -f "$OUT"/serial.log "$OUT"/qemu.log "$OUT"/qmp.sock "$OUT"/dump1.ppm "$OUT"/dump2.ppm

# 1. Compile unmodified Objective-C probe linked with -framework Metal -framework MetalKit
mkdir -p "$COORD"
until mkdir "$LOCK" 2>/dev/null; do
    _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
    if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
    sleep 2
done
printf 'HB-L6-gpu-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
cleanup_lock() { rm -rf "$LOCK"; }
trap cleanup_lock EXIT

mkdir -p "$SYSROOT/usr/local/bin"
"$TC/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
    --sysroot="$SDK" -isysroot "$SDK" \
    -I"$ROOT/Frameworks" -F"$SDK/System/Library/Frameworks" -L"$SYSROOT/usr/lib" \
    -O2 -Wall -Wno-nullability-completeness -fblocks \
    -framework Metal -framework MetalKit -framework IOKit -framework Foundation -lobjc \
    -o "$SYSROOT/usr/local/bin/HB-L6-gpu-probe" \
    "$ROOT/tools/tests/HB-L6-gpu-probe.m"

IMG="$OUT/virtiogpu.img"
if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$IMG" ]; then
    echo "=== Building ARM64 disk image (baseline clone + GPU/Metal overlay) ==="
    STAGE_ROOT="$OUT/stage-root"
    rm -rf "$STAGE_ROOT"
    BASE_SYSROOT="$BUILD/sysroot-arm64-good"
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
    /usr/bin/python3 "$ROOT/tools/image/kcgen.py" --format coalesced \
        --kernel "$STAGE_ROOT/System/Library/Kernels/kernel" \
        --kext-dir "$STAGE_ROOT/System/Library/Extensions" \
        --out "$STAGE_ROOT/System/Library/Kernels/kernelcache" > "$OUT/kcgen.log" 2>&1
    mkdir -p "$STAGE_ROOT/usr/local/bin"
    cp -f "$SYSROOT/usr/local/bin/HB-L6-gpu-probe" "$STAGE_ROOT/usr/local/bin/"
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 128 \
        --root "$STAGE_ROOT" -o "$IMG" > "$OUT/mkimage.log" 2>&1
    rm -rf "$STAGE_ROOT"
fi
rm -rf "$LOCK"
trap - EXIT

# 2. Boot ARM64 QEMU with -device virtio-gpu-pci (NOT ramfb!) + QMP and verify screendumps
echo "=== Cold booting ARM64 QEMU with -device virtio-gpu-pci + QMP ==="
/usr/bin/python3 - "$IMG" "$FW" "$OUT" "$TIMEOUT_S" << 'PYEOF'
import json, os, re, select, socket, subprocess, sys, time

img, fw, out_dir, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
ser_path = os.path.join(out_dir, "serial.log")
err_path = os.path.join(out_dir, "qemu.log")
qmp_base = f"/tmp/hb-l6-gpu-qmp-{os.getpid()}"
for ext in (".in", ".out"):
    p = qmp_base + ext
    if os.path.exists(p):
        os.unlink(p)
    os.mkfifo(p)
dump1 = os.path.join(out_dir, "dump1.ppm")
dump2 = os.path.join(out_dir, "dump2.ppm")

esp_img = img[:-4] + ".esp.img"
hfs_img = img[:-4] + ".hfs.img"
qemu_cmd = [
    "qemu-system-aarch64",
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
        if b"panic(" in data or b"Kernel Panic" in data:
            time.sleep(1.5); pump(0.1)
            raise SystemExit("FAIL: kernel panic detected")
        if proc.poll() is not None:
            raise SystemExit(f"FAIL: QEMU exited early rc={proc.returncode}")
    raise SystemExit(f"FAIL: timed out waiting for {pat!r}")

def send_paced(s):
    for ch in s.encode():
        proc.stdin.write(bytes([ch]))
        proc.stdin.flush()
        time.sleep(0.015)

class QMP:
    def __init__(self, rfd, wfd):
        self.rfd, self.wfd, self.b = rfd, wfd, b""
        self._rl()
        self.cmd({"execute": "qmp_capabilities"})
    def _rl(self):
        while b"\n" not in self.b:
            r, _, _ = select.select([self.rfd], [], [], 10.0)
            if not r:
                raise SystemExit("FAIL: QMP read timeout")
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
            raise SystemExit(f"FAIL: QMP screendump error: {r}")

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
    time.sleep(0.4)
    send_paced("root\n")
    t_end = min(deadline, time.time() + 25.0)
    while time.time() < t_end:
        pump(0.1)
        tail = bytes(buf[pos:])
        if b"Password:" in tail:
            send_paced("\n"); pos = len(buf)
        if re.search(rb"(# |\$ |root@)", tail):
            break
    time.sleep(0.3)
    cmd_pos = len(buf)
    send_paced("/usr/local/bin/HB-L6-gpu-probe\n")

    p1 = wait_for(rb"GPU-PATTERN1-READY", cmd_pos)
    time.sleep(0.5)
    qmp.screendump(dump1)
    w1, h1, raw1 = read_ppm(dump1)
    tl, tr = px(raw1, w1, w1//4, h1//4), px(raw1, w1, 3*w1//4, h1//4)
    bl, br = px(raw1, w1, w1//4, 3*h1//4), px(raw1, w1, 3*w1//4, 3*h1//4)
    print(f"QMP-DUMP1 {w1}x{h1} TL={tl} TR={tr} BL={bl} BR={br}", flush=True)
    assert tl == (255, 0, 0) and tr == (0, 255, 0) and bl == (0, 0, 255) and br == (255, 255, 0), \
        f"DUMP1 pixel mismatch: TL={tl} TR={tr} BL={bl} BR={br}"

    p2 = wait_for(rb"GPU-PATTERN2-READY", p1)
    time.sleep(0.5)
    qmp.screendump(dump2)
    w2, h2, raw2 = read_ppm(dump2)
    left, right = px(raw2, w2, w2//4, h2//2), px(raw2, w2, 3*w2//4, h2//2)
    print(f"QMP-DUMP2 {w2}x{h2} LEFT={left} RIGHT={right}", flush=True)
    assert (w2, h2) == (1920, 1080) and left == (255, 0, 255) and right == (0, 255, 255), \
        f"DUMP2 mismatch: {w2}x{h2} LEFT={left} RIGHT={right}"

    wait_for(rb"HB-L6-GPU-PROBE-PASS", p2)
    print("QMP-AND-PROBE-OK", flush=True)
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

# 3. Verify kernel & probe markers
SER="$OUT/serial.log"
for pat in \
    "IOVirtIOGPU: GET_DISPLAY_INFO" \
    "IOVirtIOGPU: started" \
    "GPUAccelerator: registered" \
    "IOVirtIOGPU: switched resolution to 1920x1080@32" \
    "GPU-CURSOR-OK" \
    "GPU-METAL-PASS" \
    "HB-L6-GPU-PROBE-PASS"; do
    grep -qE "$pat" "$SER" || { echo "FAIL: missing marker '$pat'"; exit 1; }
    echo "PASS: $pat"
done
echo "HB-L6-GPU-GATE-PASS (logs + dumps in $OUT)"
