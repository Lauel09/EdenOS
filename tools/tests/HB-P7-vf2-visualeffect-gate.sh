#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-vf2-visualeffect-gate.sh -- Host-reference + Dual-arch (arm64 HVF + amd64 TCG)
# ABI, SkyLight backdrop readback, and live Light/Dark QMP visual gate for P7-VF2
# (Real NSVisualEffectView & Public NSAppearance Material Integration).
#
# Usage: tools/tests/HB-P7-vf2-visualeffect-gate.sh [--host-only] [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

HOST_ONLY=0
ARCH="both"
OUT="$ROOT/out/hb-p7-vf2-visualeffect-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --host-only) HOST_ONLY=1; shift ;;
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--host-only] [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD="$ROOT/../coord"
FLEET_DIR="/Users/ariya/eden-os/fleet"
APPLE_SDK=$(xcrun --sdk macosx --show-sdk-path)
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-P7-vf2-visualeffect-probe.m"
ARM64_TIMEOUT="${VF2_GATE_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${VF2_GATE_AMD64_TIMEOUT:-1200}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    rm -f "$FLEET_DIR/x86-boot-allowed"
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o
        o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"
            continue
        fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-vf2-visualeffect %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-vf2-visualeffect %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

verify_binary() {
    local bin="$1" want_arch="$2" got_arch
    got_arch=$(lipo -archs "$bin" 2>/dev/null || true)
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL: lipo -archs $bin = '$got_arch' (expected '$want_arch')" >&2
        return 1
    fi
    if otool -L "$bin" | tail -n +2 | grep -Eq '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: forbidden host library link in $bin:" >&2
        otool -L "$bin" >&2
        return 1
    fi
    printf "  OK  [%s] %s\n" "$got_arch" "$bin"
}

verify_appkit_exports_and_headers() {
    local sysroot="$1" want_arch="$2"
    local fmwk="$sysroot/System/Library/Frameworks/AppKit.framework"
    local bin="$fmwk/Versions/C/AppKit"
    verify_binary "$bin" "$want_arch"
    local syms
    syms=$(nm -gU "$bin")
    grep -Fq '_OBJC_CLASS_$_NSVisualEffectView' <<< "$syms" || { echo "FAIL: missing NSVisualEffectView export in $bin" >&2; return 1; }
    grep -Fq '_OBJC_CLASS_$_NSAppearance' <<< "$syms" || { echo "FAIL: missing NSAppearance export in $bin" >&2; return 1; }
    [ -f "$fmwk/Headers/NSVisualEffectView.h" ] || { echo "FAIL: missing NSVisualEffectView.h in $fmwk/Headers" >&2; return 1; }
    [ -f "$fmwk/Headers/NSAppearance.h" ] || { echo "FAIL: missing NSAppearance.h in $fmwk/Headers" >&2; return 1; }
    printf "  OK  [%s] AppKit exports + headers verified\n" "$want_arch"
}

compile_stock_probe() {
    local clang_arch="$1" out_bin="$2" log_file="$3"
    /usr/bin/clang -arch "$clang_arch" -O2 -Wall -Wextra \
        -isysroot "$APPLE_SDK" \
        -mmacosx-version-min=11.0 \
        -fobjc-arc \
        -framework Cocoa \
        -o "$out_bin" \
        "$PROBE_SRC" \
        > "$log_file" 2>&1 || {
            echo "FAIL: compile probe ($clang_arch)" >&2
            cat "$log_file" >&2
            return 1
        }
    chmod 755 "$out_bin"
}

run_host_reference() {
    local dir="$OUT/host"; mkdir -p "$dir"
    local host_arch
    host_arch=$(uname -m)
    local bin="$dir/HB-P7-vf2-visualeffect-probe"
    echo "=== HB-P7-vf2-visualeffect-gate: HOST ($host_arch) ==="
    compile_stock_probe "$host_arch" "$bin" "$dir/build-probe.log"
    verify_binary "$bin" "$host_arch"
    "$bin" --headless | tee "$dir/host.log"
    local fails=0
    for chk in VISUAL_EFFECT_ABI APPEARANCE_INHERITANCE SEMANTIC_VIBRANCY_COLORS SKYLIGHT_BACKDROP_READBACK VISUAL_SCENE_LIGHT VISUAL_SCENE_DARK; do
        if grep -Eq "^PASS  ${chk}" "$dir/host.log"; then
            printf "  PASS  [host] %s\n" "$chk"
        else
            printf "  FAIL  [host] %s\n" "$chk"
            fails=$((fails + 1))
        fi
    done
    grep -Eq "^HB-P7-VF2-VISUALEFFECT-PROBE: FAILS=0$" "$dir/host.log" || fails=$((fails + 1))
    return "$fails"
}

stage_probe() {
    local arch_tag="$1" clang_arch="$2" sysroot="$3" dir="$4"
    mkdir -p "$sysroot/usr/local/bin"
    local probe_bin="$sysroot/usr/local/bin/HB-P7-vf2-visualeffect-probe"
    compile_stock_probe "$clang_arch" "$probe_bin" "$dir/build-probe.log"
    verify_binary "$probe_bin" "$clang_arch"
    verify_appkit_exports_and_headers "$sysroot" "$clang_arch"
}

run_qemu_probe() {
    local arch_tag="$1" dir="$2" timeout_s="$3"
    shift 3
    local serial="$dir/serial.log"
    local qerr="$dir/qemu.stderr"
    rm -f "$dir/qmp.in" "$dir/qmp.out" "$dir/light.ppm" "$dir/dark.ppm" "$dir/light.png" "$dir/dark.png"
    mkfifo "$dir/qmp.in" "$dir/qmp.out"

    python3 - "$arch_tag" "$serial" "$qerr" "$dir" "$timeout_s" "$@" <<'PY'
import json, os, re, select, struct, subprocess, sys, time, zlib
arch, serial_p, qerr_p, out_dir, timeout_s = sys.argv[1:6]
argv = sys.argv[6:]

def ppm_to_png(ppm_path, png_path):
    with open(ppm_path, "rb") as f:
        data = f.read()
    idx = 0
    tokens = []
    while len(tokens) < 4:
        while idx < len(data) and data[idx] in b" \t\r\n":
            idx += 1
        if idx < len(data) and data[idx:idx+1] == b"#":
            while idx < len(data) and data[idx:idx+1] != b"\n":
                idx += 1
            continue
        start = idx
        while idx < len(data) and data[idx] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx])
    assert tokens[0] == b"P6", f"unexpected PPM magic {tokens[0]!r}"
    w, h, maxv = int(tokens[1]), int(tokens[2]), int(tokens[3])
    assert maxv == 255
    idx += 1
    rgb = data[idx:idx + w * h * 3]
    stride = w * 3
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y * stride:(y + 1) * stride])
    def chunk(ctype, payload):
        c = ctype + payload
        return struct.pack(">I", len(payload)) + c + struct.pack(">I", zlib.crc32(c) & 0xffffffff)
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    with open(png_path, "wb") as f:
        f.write(png)

class QMPPipe:
    def __init__(self, prefix):
        self.prefix = prefix
        self.wfd = None
        self.rfd = None
        self.rbuf = b""
        self.ready = False

    def open(self):
        if self.ready:
            return True
        self.wfd = os.open(self.prefix + ".in", os.O_WRONLY)
        self.rfd = os.open(self.prefix + ".out", os.O_RDONLY)
        self._read_json(timeout=10.0)
        self.cmd("qmp_capabilities")
        self.ready = True
        return True

    def _read_json(self, timeout=10.0):
        dl = time.time() + timeout
        while time.time() < dl:
            nl = self.rbuf.find(b"\n")
            if nl != -1:
                line = self.rbuf[:nl]
                self.rbuf = self.rbuf[nl + 1:]
                if line.strip():
                    return json.loads(line.decode("utf-8", "replace"))
            r, _, _ = select.select([self.rfd], [], [], 0.2)
            if r:
                ch = os.read(self.rfd, 4096)
                if not ch:
                    raise EOFError("QMP pipe closed")
                self.rbuf += ch
        raise TimeoutError("QMP read timeout")

    def cmd(self, execute, arguments=None):
        msg = {"execute": execute}
        if arguments is not None:
            msg["arguments"] = arguments
        os.write(self.wfd, (json.dumps(msg) + "\n").encode("utf-8"))
        while True:
            resp = self._read_json(timeout=15.0)
            if "return" in resp or "error" in resp:
                return resp

    def screendump_png(self, ppm_path, png_path):
        self.cmd("screendump", {"filename": ppm_path})
        for _ in range(40):
            if os.path.exists(ppm_path) and os.path.getsize(ppm_path) > 64:
                break
            time.sleep(0.1)
        ppm_to_png(ppm_path, png_path)
        return png_path

    def close(self):
        for fd in (self.wfd, self.rfd):
            if fd is not None:
                try: os.close(fd)
                except Exception: pass
        self.wfd = self.rfd = None

timeout = float(timeout_s)
guest_cmd = (
    "ps -axo pid,comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 & sleep 2); "
    "launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true; "
    "for p in $(ps -axo pid,comm | awk '/loginwindow|Dock|Finder|SystemUIServer/{print $1}'); do kill -9 $p 2>/dev/null || true; done; sleep 1; "
    "EDEN_GUEST=1 /usr/local/bin/HB-P7-vf2-visualeffect-probe --guest; echo PROBE_RC=$?; "
    "echo CRASH_COUNT=$(ls -1 /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); "
    "echo HB_P7_VF2_VISUALEFFECT_EOF"
)
cmds = ["root", guest_cmd]
logf = open(serial_p, "wb", buffering=0)
errf = open(qerr_p, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)
qmp = QMPPipe(os.path.join(out_dir, "qmp"))
buf = bytearray()
sent_login = False
idx = 0
last_send = 0.0
captured_light = False
captured_dark = False
t0 = time.time()
rc, reason = 1, "timeout"

try:
    qmp.open()
    fd = proc.stdout.fileno()
    while time.time() - t0 < timeout:
        if proc.poll() is not None:
            reason = f"qemu exited ({proc.returncode})"
            break
        r, _, _ = select.select([fd], [], [], 0.25)
        if r:
            chunk = os.read(fd, 4096)
            if chunk:
                logf.write(chunk)
                buf.extend(chunk)
        txt = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf.decode("utf-8", "replace").replace("\r", ""))
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            while select.select([fd], [], [], 0.2)[0]:
                c = os.read(fd, 4096)
                if not c: break
                logf.write(c); buf.extend(c)
            reason = "kernel panic detected"
            break
        if not captured_light and re.search(r"^VF2_LIGHT_READY$", txt, re.M):
            captured_light = True
            time.sleep(0.8)
            p = qmp.screendump_png(os.path.join(out_dir, "light.ppm"), os.path.join(out_dir, "light.png"))
            print(f"[{arch}] Captured Light PNG: {p}")
        if not captured_dark and re.search(r"^VF2_DARK_READY$", txt, re.M):
            captured_dark = True
            time.sleep(0.8)
            p = qmp.screendump_png(os.path.join(out_dir, "dark.ppm"), os.path.join(out_dir, "dark.png"))
            print(f"[{arch}] Captured Dark PNG: {p}")
        if re.search(r"^HB_P7_VF2_VISUALEFFECT_EOF$", txt, re.M):
            rc, reason = 0, "completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode()); proc.stdin.flush()
            idx, last_send = 1, time.time()
        elif sent_login and idx < len(cmds):
            if (time.time() - last_send) >= 4.0:
                proc.stdin.write((cmds[idx] + "\n").encode()); proc.stdin.flush()
                idx, last_send = idx + 1, time.time()
finally:
    qmp.close()
    try:
        proc.terminate(); proc.wait(timeout=3)
    except Exception:
        try: proc.kill(); proc.wait(timeout=2)
        except Exception: pass
    logf.close(); errf.close()
print(f"[{arch}] QEMU rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY
    rm -f "$dir/qmp.in" "$dir/qmp.out" "$dir/light.ppm" "$dir/dark.ppm"
}

verify_png_nonblank() {
    local arch_tag="$1" label="$2" png="$3"
    if [ ! -s "$png" ]; then
        printf "  FAIL  [%s] %s PNG missing (%s)\n" "$arch_tag" "$label" "$png"
        return 1
    fi
    python3 - "$arch_tag" "$label" "$png" <<'PY'
import sys, zlib, struct
arch, label, path = sys.argv[1:4]
data = open(path, "rb").read()
assert data[:8] == b"\x89PNG\r\n\x1a\n", "not a PNG"
pos = 8
w = h = 0
idat = bytearray()
while pos < len(data):
    length = struct.unpack(">I", data[pos:pos+4])[0]
    ctype = data[pos+4:pos+8]
    cdata = data[pos+8:pos+8+length]
    pos += 12 + length
    if ctype == b"IHDR":
        w, h = struct.unpack(">II", cdata[:8])
    elif ctype == b"IDAT":
        idat.extend(cdata)
raw = zlib.decompress(bytes(idat))
stride = w * 3 + 1
samples = set()
step_y = max(1, h // 64)
step_x = max(1, w // 64)
for y in range(0, h, step_y):
    row_off = y * stride + 1
    for x in range(0, w, step_x):
        p = row_off + x * 3
        samples.add((raw[p] >> 3, raw[p+1] >> 3, raw[p+2] >> 3))
if len(samples) < 12:
    print(f"  FAIL  [{arch}] {label} PNG appears blank (unique_buckets={len(samples)}, {w}x{h})")
    sys.exit(1)
print(f"  PASS  [{arch}] {label} PNG non-blank ({w}x{h}, unique_buckets={len(samples)}, {len(data)} bytes)")
PY
}

verify_log() {
    local arch_tag="$1" dir="$2"
    local serial="$dir/serial.log"
    local clean="$dir/serial.clean.log"
    python3 - "$serial" "$clean" <<'PY'
import re, sys
s = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
open(sys.argv[2], "w", encoding="utf-8").write(s)
PY
    local fails=0
    check() {
        if grep -Eq -- "$2" "$clean"; then printf "  PASS  [%s] %s\n" "$arch_tag" "$1"
        else printf "  FAIL  [%s] %s (missing /%s/)\n" "$arch_tag" "$1" "$2"; fails=$((fails + 1)); fi
    }
    forbid() {
        if grep -Eq -- "$2" "$clean"; then printf "  FAIL  [%s] %s (found /%s/)\n" "$arch_tag" "$1" "$2"; fails=$((fails + 1))
        else printf "  PASS  [%s] %s\n" "$arch_tag" "$1"; fi
    }
    forbid "Zero kernel panics" "panic\(|Kernel panic|Debugger called:"
    check  "Zero ReportCrash corpses" "^CRASH_COUNT=0$"
    check  "VISUAL_EFFECT_ABI" "^PASS  VISUAL_EFFECT_ABI"
    check  "APPEARANCE_INHERITANCE" "^PASS  APPEARANCE_INHERITANCE"
    check  "SEMANTIC_VIBRANCY_COLORS" "^PASS  SEMANTIC_VIBRANCY_COLORS"
    check  "SKYLIGHT_BACKDROP_READBACK" "^PASS  SKYLIGHT_BACKDROP_READBACK"
    check  "VISUAL_SCENE_LIGHT" "^PASS  VISUAL_SCENE_LIGHT"
    check  "VISUAL_SCENE_DARK" "^PASS  VISUAL_SCENE_DARK"
    check  "Probe FAILS=0" "^HB-P7-VF2-VISUALEFFECT-PROBE: FAILS=0$"
    check  "Probe exit code 0" "^PROBE_RC=0$"
    verify_png_nonblank "$arch_tag" "Light" "$dir/light.png" || fails=$((fails + 1))
    verify_png_nonblank "$arch_tag" "Dark" "$dir/dark.png" || fails=$((fails + 1))
    if [ -s "$dir/light.png" ] && [ -s "$dir/dark.png" ]; then
        python3 - "$arch_tag" "$dir/light.png" "$dir/dark.png" <<'LUMA_PY' || fails=$((fails + 1))
import sys, zlib, struct
arch, lp, dp = sys.argv[1:4]
def load_rgb(path):
    data = open(path, "rb").read()
    pos = 8; w = h = 0; idat = bytearray()
    while pos < len(data):
        l = struct.unpack(">I", data[pos:pos+4])[0]
        ct = data[pos+4:pos+8]; cd = data[pos+8:pos+8+l]; pos += 12 + l
        if ct == b"IHDR": w, h = struct.unpack(">II", cd[:8])
        elif ct == b"IDAT": idat.extend(cd)
    return w, h, zlib.decompress(bytes(idat))

def rect_mean_luma(w, h, raw, x0f, y0f, x1f, y1f):
    stride = w * 3 + 1
    x0, x1 = int(w * x0f), int(w * x1f)
    y0, y1 = int(h * y0f), int(h * y1f)
    tot = 0.0; n = 0
    for y in range(y0, y1, 2):
        ro = y * stride + 1
        for x in range(x0, x1, 2):
            p = ro + x * 3
            tot += 0.2126 * raw[p] + 0.7152 * raw[p+1] + 0.0722 * raw[p+2]
            n += 1
    return tot / max(1, n)

wl, hl, rl = load_rgb(lp)
wd, hd, rd = load_rgb(dp)
# Compare window region (split-view + floating glass cards) between Light and Dark
ll = rect_mean_luma(wl, hl, rl, 0.08, 0.22, 0.88, 0.78)
dl = rect_mean_luma(wd, hd, rd, 0.08, 0.22, 0.88, 0.78)
if ll <= dl + 30.0:
    print(f"  FAIL  [{arch}] Light vs Dark window contrast insufficient (light_luma={ll:.1f}, dark_luma={dl:.1f})")
    sys.exit(1)
print(f"  PASS  [{arch}] Light vs Dark visual delta verified (light_luma={ll:.1f}, dark_luma={dl:.1f})")
LUMA_PY
    fi
    return "$fails"
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    if [ "${REUSE_IMG:-0}" != "1" ] || [ ! -f "$dir/vf2-visualeffect.hfs.img" ]; then
        acquire_buildlock
        stage_probe arm64 arm64 "$SYSROOT_ARM64" "$dir" || { release_buildlock; return 1; }
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
            --boot-args "serial=3" -o "$dir/vf2-visualeffect.img" --verify > "$dir/mkimage.log" 2>&1 || {
                echo "FAIL: mkimage arm64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1;
            }
        release_buildlock
    fi

    acquire_bootslot
    run_qemu_probe arm64 "$dir" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/vf2-visualeffect.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/vf2-visualeffect.hfs.img" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -device virtio-gpu-pci \
        -device virtio-rng-device -snapshot -display none \
        -qmp "pipe:$dir/qmp" \
        -serial stdio -monitor none -no-reboot || true
    release_bootslot

    verify_log arm64 "$dir"
}

run_amd64() {
    local dir="$OUT/amd64"; mkdir -p "$dir"
    if [ "${REUSE_IMG:-0}" != "1" ] || [ ! -f "$dir/vf2-visualeffect.hfs.img" ]; then
        acquire_buildlock
        stage_probe amd64 x86_64 "$SYSROOT_AMD64" "$dir" || { release_buildlock; return 1; }
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
            -o "$dir/vf2-visualeffect.img" --verify > "$dir/mkimage.log" 2>&1 || {
                echo "FAIL: mkimage amd64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1;
            }
        release_buildlock
    fi

    mkdir -p "$FLEET_DIR"
    touch "$FLEET_DIR/x86-boot-allowed"
    acquire_bootslot
    run_qemu_probe amd64 "$dir" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -vga none -device VGA,xres=1280,yres=800 \
        -device virtio-rng-pci \
        -drive "file=$dir/vf2-visualeffect.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/vf2-visualeffect.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -snapshot -display none -monitor none \
        -qmp "pipe:$dir/qmp" \
        -no-reboot -no-shutdown -serial stdio || true
    release_bootslot
    rm -f "$FLEET_DIR/x86-boot-allowed"

    verify_log amd64 "$dir"
}

TOTAL_FAILS=0
run_host_reference || TOTAL_FAILS=$((TOTAL_FAILS + 1))

if [ "$HOST_ONLY" = "1" ]; then
    if [ "$TOTAL_FAILS" -eq 0 ]; then
        echo "HB-P7-VF2-VISUALEFFECT-GATE: PASS (HOST-ONLY, FAILS=0)"
        exit 0
    fi
    echo "HB-P7-VF2-VISUALEFFECT-GATE: FAIL (HOST-ONLY, FAILS=$TOTAL_FAILS)"
    exit 1
fi

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-vf2-visualeffect-gate: ARM64 ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-vf2-visualeffect-gate: AMD64 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-VF2-VISUALEFFECT-GATE: PASS (FAILS=0)"
    exit 0
fi
echo "HB-P7-VF2-VISUALEFFECT-GATE: FAIL (FAILS=$TOTAL_FAILS)"
exit 1
