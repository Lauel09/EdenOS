#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-vf6b-dock-visual-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) visual
# craft gate for P7-VF6b (Frosted Dock Glass, High-Craft Squircle Icons & CoreUI
# Symbols, Parabolic Magnification, Floating Tooltips, Context Menu, and
# /Applications Stack Popover in Light and Dark Mode).
# Usage: tools/tests/HB-P7-vf6b-dock-visual-gate.sh [--arch arm64|amd64|both] [--keep-pngs DIR] [--out DIR]
set -euo pipefail

BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ]; then
    if command -v brew >/dev/null 2>&1; then
        BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        BREW_PREFIX=$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)
    elif [ -x /usr/local/bin/brew ]; then # probe
        BREW_PREFIX=$(/usr/local/bin/brew --prefix 2>/dev/null || true)
    fi
fi
[ -n "$BREW_PREFIX" ] && export PATH="$BREW_PREFIX/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
KEEP_PNGS=""
OUT=""
CLEAN_OUT=0
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --keep-pngs) KEEP_PNGS="${2:?missing --keep-pngs value}"; shift 2 ;;
        --keep-pngs=*) KEEP_PNGS="${1#--keep-pngs=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--keep-pngs DIR] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

if [ -z "$OUT" ]; then
    OUT=$(mktemp -d /tmp/hb-p7-vf6b-dock-visual-gate.XXXXXX)
    CLEAN_OUT=1
else
    mkdir -p "$OUT"
    OUT=$(CDPATH= cd -- "$OUT" && pwd -P)
fi

if [ -n "$KEEP_PNGS" ]; then
    mkdir -p "$KEEP_PNGS"
    KEEP_PNGS=$(CDPATH= cd -- "$KEEP_PNGS" && pwd -P)
fi

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD="$ROOT/../coord"
FLEET_DIR="${FLEET_DIR:-$ROOT/../fleet}"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -d "$TC/usr/bin" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"

# Select a working clang-17 Mach-O binary (guards against wrapper scripts).
CLANG_BIN="$TC/usr/bin/clang"
if ! file -L "$CLANG_BIN" 2>/dev/null | grep -q "Mach-O"; then
    for host_arch in "$(uname -m)" x86_64; do
        [ -x "$BUILD/llvm-$host_arch/bin/clang-17" ] || continue
        CLANG_BIN="$BUILD/llvm-$host_arch/bin/clang-17"
        break
    done
fi

SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
[ -d "$SDK_ARM64/usr/include" ] || SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-${BREW_PREFIX:-/opt/homebrew}/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-${BREW_PREFIX:-/opt/homebrew}/share/qemu/edk2-x86_64-code.fd}"
ARM64_TIMEOUT="${VF6B_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${VF6B_AMD64_TIMEOUT:-360}"

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    rm -f "$FLEET_DIR/x86-boot-allowed"
    if [ "$CLEAN_OUT" = 1 ] && [ -n "$OUT" ] && [ -d "$OUT" ]; then
        rm -rf "$OUT"
    fi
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
    printf 'HB-P7-vf6b-dock-visual %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P7-vf6b-dock-visual %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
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

build_and_stage() {
    local arch_tag="$1" target="$2" sdk="$3" sysroot="$4" lipo_want="$5" dir="$6"
    mkdir -p "$sysroot/System/Library/CoreServices/Dock.app/Contents/MacOS" \
             "$sysroot/System/Library/LaunchAgents"
    local dock_bin="$sysroot/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
    "$CLANG_BIN" --target="$target" --sysroot="$sdk" -mmacos-version-min=10.15 \
        -O2 -Wall -Wextra -Wno-nullability-completeness -Wno-deprecated-declarations \
        -I"$ROOT/CoreServices/Dock" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -I"$ROOT/Frameworks" \
        -I"$ROOT/include" \
        -I"$sysroot/usr/include" \
        -iframework "$sdk/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/PrivateFrameworks" \
        -fuse-ld="$TC/usr/bin/ld64" \
        -L"$sdk/usr/lib/system" -L"$sysroot/usr/lib" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        -o "$dock_bin" \
        "$ROOT/CoreServices/Dock"/*.m \
        "$ROOT/CoreServices/Dock"/*.c \
        -lHarmonyShellUI -lSystem -lobjc -lpthread \
        -framework Foundation -framework CoreFoundation -framework CoreGraphics \
        -framework CoreText -framework CoreUI \
        -framework IOSurface -framework IOKit -framework SkyLight \
        -framework CoreServices -framework LaunchServices \
        > "$dir/build-dock.log" 2>&1 || { echo "FAIL: build Dock ($arch_tag)" >&2; cat "$dir/build-dock.log" >&2; return 1; }
    chmod 755 "$dock_bin"
    cp -f "$ROOT/CoreServices/Dock/Info.plist" "$sysroot/System/Library/CoreServices/Dock.app/Contents/Info.plist"
    cp -f "$ROOT/CoreServices/Dock/com.apple.Dock.agent.plist" "$sysroot/System/Library/LaunchAgents/com.apple.Dock.agent.plist"
    verify_binary "$dock_bin" "$lipo_want" || return 1
}

DRIVER="$OUT/vf6b_qmp_driver.py"
cat > "$DRIVER" << 'PY'
#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
import json
import os
import re
import select
import struct
import subprocess
import sys
import time
import zlib


def parse_ppm(path):
    data = open(path, "rb").read()
    if not data.startswith(b"P6"):
        raise RuntimeError(f"Not a P6 PPM: {path}")
    i = 2
    tokens = []
    n = len(data)
    while len(tokens) < 3 and i < n:
        while i < n and data[i] in b" \t\r\n":
            i += 1
        if i < n and data[i] == ord("#"):
            while i < n and data[i] != ord("\n"):
                i += 1
            continue
        j = i
        while j < n and data[j] not in b" \t\r\n":
            j += 1
        tokens.append(data[i:j].decode("ascii"))
        i = j
    i += 1
    w, h = int(tokens[0]), int(tokens[1])
    rgb = data[i : i + w * h * 3]
    if len(rgb) < w * h * 3:
        raise RuntimeError(f"Truncated PPM {path}")
    return w, h, rgb


def save_png(path, w, h, rgb, crop=None):
    if crop is not None:
        x0, y0, x1, y1 = crop
        x0 = max(0, min(w, int(x0)))
        x1 = max(x0 + 1, min(w, int(x1)))
        y0 = max(0, min(h, int(y0)))
        y1 = max(y0 + 1, min(h, int(y1)))
        cw, ch = x1 - x0, y1 - y0
        raw = bytearray()
        for y in range(y0, y1):
            raw.append(0)
            row_start = (y * w + x0) * 3
            raw.extend(rgb[row_start : row_start + cw * 3])
        w, h = cw, ch
    else:
        raw = bytearray()
        stride = w * 3
        for y in range(h):
            raw.append(0)
            raw.extend(rgb[y * stride : (y + 1) * stride])

    def chunk(tag, data):
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def rect_stats(w, h, rgb, x0, y0, x1, y1):
    x0 = max(0, min(w, int(x0)))
    x1 = max(0, min(w, int(x1)))
    y0 = max(0, min(h, int(y0)))
    y1 = max(0, min(h, int(y1)))
    colors = set()
    luma_sum = 0.0
    r_sum = g_sum = b_sum = 0.0
    cnt = 0
    for y in range(y0, y1):
        row = y * w * 3
        for x in range(x0, x1):
            p = row + x * 3
            r, g, b = rgb[p], rgb[p + 1], rgb[p + 2]
            colors.add((r >> 2, g >> 2, b >> 2))
            luma_sum += 0.299 * r + 0.587 * g + 0.114 * b
            r_sum += r
            g_sum += g
            b_sum += b
            cnt += 1
    if not cnt:
        return 0, 0.0, (0.0, 0.0, 0.0)
    return len(colors), luma_sum / cnt, (r_sum / cnt, g_sum / cnt, b_sum / cnt)


def rect_diff_count(w, h, rgb1, rgb2, x0, y0, x1, y1, thresh=12):
    x0 = max(0, min(w, int(x0)))
    x1 = max(0, min(w, int(x1)))
    y0 = max(0, min(h, int(y0)))
    y1 = max(0, min(h, int(y1)))
    changed = 0
    for y in range(y0, y1):
        row = y * w * 3
        for x in range(x0, x1):
            p = row + x * 3
            if (
                abs(rgb1[p] - rgb2[p]) > thresh
                or abs(rgb1[p + 1] - rgb2[p + 1]) > thresh
                or abs(rgb1[p + 2] - rgb2[p + 2]) > thresh
            ):
                changed += 1
    return changed


class QMPClient:
    def __init__(self, pipe_base):
        self.pipe_base = pipe_base
        self.wf = None
        self.rf = None

    def connect(self, proc=None, err_path=None, timeout=60.0):
        pin = self.pipe_base + ".in"
        pout = self.pipe_base + ".out"
        dl = time.time() + timeout
        while time.time() < dl:
            if proc is not None and proc.poll() is not None:
                err_txt = open(err_path, "r", errors="replace").read().strip() if (err_path and os.path.exists(err_path)) else ""
                raise RuntimeError(f"QEMU exited ({proc.returncode}) before QMP ready: {err_txt}")
            if os.path.exists(pin) and os.path.exists(pout):
                wfd = os.open(pin, os.O_RDWR)
                rfd = os.open(pout, os.O_RDWR)
                self.wf = os.fdopen(wfd, "wb", buffering=0)
                self.rf = os.fdopen(rfd, "rb", buffering=0)
                while time.time() < dl:
                    r, _, _ = select.select([self.rf], [], [], 0.5)
                    if r:
                        self.rf.readline()
                        self.wf.write(b'{"execute":"qmp_capabilities"}\n')
                        self.rf.readline()
                        return
            time.sleep(0.25)
        raise RuntimeError(f"QMP connect timeout: {self.pipe_base}")

    def cmd(self, execute, arguments=None):
        msg = {"execute": execute}
        if arguments is not None:
            msg["arguments"] = arguments
        self.wf.write((json.dumps(msg) + "\n").encode("utf-8"))
        while True:
            line = self.rf.readline()
            if not line:
                raise RuntimeError("QMP EOF")
            obj = json.loads(line.decode("utf-8", "replace"))
            if "return" in obj or "error" in obj:
                if "error" in obj:
                    raise RuntimeError(f"QMP error on {execute}: {obj['error']}")
                return obj["return"]

    def move_abs(self, x, y, disp_w, disp_h):
        ax = max(0, min(32767, int(round(x * 32767.0 / disp_w))))
        ay = max(0, min(32767, int(round(y * 32767.0 / disp_h))))
        self.cmd(
            "input-send-event",
            {
                "events": [
                    {"type": "abs", "data": {"axis": "x", "value": ax}},
                    {"type": "abs", "data": {"axis": "y", "value": ay}},
                ]
            },
        )
        time.sleep(0.20)

    def click_abs(self, x, y, disp_w, disp_h, button="left"):
        self.move_abs(x, y, disp_w, disp_h)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": True, "button": button}}]})
        time.sleep(0.12)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": False, "button": button}}]})
        time.sleep(0.30)

    def send_key(self, qcode):
        self.cmd("input-send-event", {"events": [{"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": qcode}}}]})
        time.sleep(0.12)
        self.cmd("input-send-event", {"events": [{"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": qcode}}}]})
        time.sleep(0.25)

    def screendump(self, path):
        if os.path.exists(path):
            os.remove(path)
        self.cmd("screendump", {"filename": path})
        return parse_ppm(path)

    def close(self):
        for x in (self.wf, self.rf):
            try:
                if x:
                    x.close()
            except Exception:
                pass


class SerialGuest:
    def __init__(self, proc, log_path):
        self.proc = proc
        self.fd = proc.stdout.fileno()
        self.logf = open(log_path, "wb", buffering=0)
        self.buf = bytearray()
        self.seq = 0

    def _clean(self, raw_bytes):
        s = raw_bytes.decode("utf-8", "replace").replace("\r", "")
        return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

    def pump_until(self, pattern, timeout=60.0):
        rx = re.compile(pattern, re.M)
        dl = time.time() + timeout
        while time.time() < dl:
            if self.proc.poll() is not None:
                raise RuntimeError(f"QEMU exited early with code {self.proc.returncode}")
            r, _, _ = select.select([self.fd], [], [], 0.25)
            if r:
                chunk = os.read(self.fd, 8192)
                if chunk:
                    self.logf.write(chunk)
                    self.buf.extend(chunk)
            txt = self._clean(self.buf)
            if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
                raise RuntimeError("Kernel panic detected on serial console")
            m = rx.search(txt)
            if m:
                return m, txt
        raise RuntimeError(f"Timeout waiting for serial pattern: {pattern}")

    def login_root(self, timeout=180.0):
        self.pump_until(r"login:", timeout=timeout)
        self.proc.stdin.write(b"root\n")
        self.proc.stdin.flush()
        time.sleep(2.0)
        self.run("echo SHELL_READY", timeout=30.0)

    def run(self, cmd, timeout=30.0):
        self.seq += 1
        bmark = f"__BEGIN_{self.seq}__"
        emark = f"__END_{self.seq}__"
        line = f"printf '\\n%s\\n' {bmark}; {cmd}; printf '\\n%s\\n' {emark}\n"
        self.proc.stdin.write(line.encode("utf-8"))
        self.proc.stdin.flush()
        _, txt = self.pump_until(rf"^{re.escape(emark)}$", timeout=timeout)
        lines = txt.splitlines()
        bi = ei = -1
        for i in range(len(lines) - 1, -1, -1):
            s = lines[i].strip()
            if ei < 0 and s == emark:
                ei = i
            elif ei >= 0 and s == bmark:
                bi = i
                break
        if bi < 0 or ei <= bi:
            return ""
        return "\n".join(ln for ln in lines[bi + 1 : ei] if ln.strip() != "")

    def close(self):
        try:
            self.logf.close()
        except Exception:
            pass


def parse_dock_ready(txt):
    info = {"tiles": [], "stack": None, "tooltip": None, "ctx_menu": None, "ctx_items": []}
    for ln in txt.splitlines():
        ln = ln.strip()
        if ln.startswith("ready="):
            for kv in ln.split():
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    if k == "tiles":
                        k = "tile_count"
                    try:
                        info[k] = int(v)
                    except ValueError:
                        info[k] = v
        elif ln.startswith("tile["):
            m = re.match(
                r"tile\[(\d+)\]=(\S+)\s+cx=(\d+)\s+cy=(\d+)\s+running=(\d+)\s+min=(\d+)\s+badge=(\S*)\s+pinned=(\d+)\s+scale=([0-9.]+)\s+icon_src=(\d+)\s+pid=(\d+)",
                ln,
            )
            if m:
                info["tiles"].append(
                    {
                        "idx": int(m.group(1)),
                        "name": m.group(2),
                        "cx": int(m.group(3)),
                        "cy": int(m.group(4)),
                        "running": int(m.group(5)),
                        "min": int(m.group(6)),
                        "badge": m.group(7),
                        "pinned": int(m.group(8)),
                        "scale": float(m.group(9)),
                        "icon_src": int(m.group(10)),
                        "pid": int(m.group(11)),
                    }
                )
        elif ln.startswith("stack=Applications"):
            m = re.match(
                r"stack=Applications\s+cx=(\d+)\s+cy=(\d+)\s+open=(\d+)\s+items=(\d+)\s+popup_x=(\d+)\s+popup_y=(\d+)\s+popup_w=(\d+)\s+popup_h=(\d+)",
                ln,
            )
            if m:
                info["stack"] = {
                    "cx": int(m.group(1)),
                    "cy": int(m.group(2)),
                    "open": int(m.group(3)),
                    "items": int(m.group(4)),
                    "popup_x": int(m.group(5)),
                    "popup_y": int(m.group(6)),
                    "popup_w": int(m.group(7)),
                    "popup_h": int(m.group(8)),
                }
        elif ln.startswith("tooltip "):
            m = re.match(r"tooltip\s+visible=(\d+)\s+text=(\S+)\s+scale=([0-9.]+)", ln)
            if m:
                info["tooltip"] = {
                    "visible": int(m.group(1)),
                    "text": m.group(2),
                    "scale": float(m.group(3)),
                }
        elif ln.startswith("ctx_menu "):
            m = re.match(r"ctx_menu\s+open=(\d+)\s+tile=(\S+)\s+x=(\d+)\s+y=(\d+)\s+w=(\d+)\s+h=(\d+)\s+items=(\d+)", ln)
            if m:
                info["ctx_menu"] = {
                    "open": int(m.group(1)),
                    "tile": m.group(2),
                    "x": int(m.group(3)),
                    "y": int(m.group(4)),
                    "w": int(m.group(5)),
                    "h": int(m.group(6)),
                    "items": int(m.group(7)),
                }
        elif ln.startswith("ctx_item["):
            m = re.match(r"ctx_item\[(\d+)\]=(.+)\s+action=(\d+)\s+cx=(\d+)\s+cy=(\d+)", ln)
            if m:
                info["ctx_items"].append(
                    {
                        "idx": int(m.group(1)),
                        "label": m.group(2).strip(),
                        "action": int(m.group(3)),
                        "cx": int(m.group(4)),
                        "cy": int(m.group(5)),
                    }
                )
    return info


def poll_dock(guest, pred, timeout=12.0, interval=0.35):
    dl = time.time() + timeout
    last = None
    while time.time() < dl:
        raw = guest.run("cat /tmp/dock.ready 2>/dev/null || true", timeout=15.0)
        last = parse_dock_ready(raw)
        if pred(last):
            return last
        time.sleep(interval)
    return last


def main():
    arch = sys.argv[1]
    out_dir = sys.argv[2]
    keep_dir = sys.argv[3]
    timeout_s = float(sys.argv[4])
    qemu_argv = sys.argv[5:]

    qmp_pipe = os.path.join(out_dir, "qmp")
    for ext in (".in", ".out"):
        p = qmp_pipe + ext
        if os.path.exists(p):
            os.remove(p)
        os.mkfifo(p)

    errf = open(os.path.join(out_dir, "qemu.stderr"), "wb", buffering=0)
    proc = subprocess.Popen(qemu_argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)
    guest = SerialGuest(proc, os.path.join(out_dir, "serial.log"))
    qmp = QMPClient(qmp_pipe)
    fails = 0

    def report(name, ok, detail=""):
        nonlocal fails
        tag = "PASS" if ok else "FAIL"
        if not ok:
            fails += 1
        print(f"  {tag}  [{arch}] {name}" + (f" ({detail})" if detail else ""), flush=True)

    def emit_png(name, w, h, rgb, crop=None):
        if not keep_dir:
            return
        save_png(os.path.join(keep_dir, f"{arch}-{name}.png"), w, h, rgb)
        if crop is not None:
            save_png(os.path.join(keep_dir, f"{arch}-{name}-crop.png"), w, h, rgb, crop=crop)

    try:
        qmp.connect(proc=proc, err_path=os.path.join(out_dir, "qemu.stderr"), timeout=60.0)
        guest.login_root(timeout=min(220.0, timeout_s * 0.6))

        guest.run(
            "touch /etc/eden-autologin; "
            "rm -f /tmp/dock.ready /var/root/Library/Preferences/com.apple.dock.plist /var/root/Library/Preferences/.GlobalPreferences.plist; "
            "mkdir -p /Applications/FallbackProbe.app/Contents; "
            "printf '<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict><key>CFBundleName</key><string>FallbackProbe</string><key>CFBundleIdentifier</key><string>org.edenos.fallbackprobe</string></dict></plist>\n' > /Applications/FallbackProbe.app/Contents/Info.plist; "
            "killall loginwindow Dock 2>/dev/null || true; "
            "sleep 5; "
            "ps -axo comm | grep -q '[h]idd' || (/usr/libexec/hidd >/tmp/hidd.log 2>&1 & sleep 1); "
            "ps -axo comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 & sleep 2); "
            "for _i in 1 2 3 4 5; do [ -f /tmp/dock.ready ] && break; sleep 1; done; "
            "ps -axo comm | grep -q '[D]ock' || (/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock >/tmp/dock.log 2>&1 &)",
            timeout=35.0,
        )

        st = poll_dock(guest, lambda d: d.get("ready") == 1 and len(d["tiles"]) >= 1, timeout=25.0)
        if not st or st.get("ready") != 1:
            dock_log = guest.run("cat /tmp/dock.log 2>/dev/null || true")
            raise RuntimeError(f"Dock did not become ready. dock.log:\n{dock_log}")

        disp_w, disp_h, _ = qmp.screendump(os.path.join(out_dir, "dim.ppm"))
        dock_x, dock_y, dock_w, dock_h = st["x"], st["y"], st["w"], st["h"]
        t0 = st["tiles"][0]

        def capture_mode(mode_tag):
            qmp.move_abs(disp_w // 2, 120, disp_w, disp_h)
            time.sleep(0.45)
            w, h, rgb_idle = qmp.screendump(os.path.join(out_dir, f"{mode_tag}_idle.ppm"))

            # 1) Magnified hover + floating tooltip
            st_now = poll_dock(guest, lambda d: d.get("ready") == 1 and len(d["tiles"]) >= 1, timeout=6.0)
            tile0 = st_now["tiles"][0]
            qmp.move_abs(tile0["cx"], tile0["cy"], disp_w, disp_h)
            st_hov = poll_dock(
                guest,
                lambda d: d.get("tooltip") is not None and d["tiles"] and d["tiles"][0]["scale"] >= 1.20,
                timeout=8.0,
            )
            time.sleep(0.45)
            _, _, rgb_hov = qmp.screendump(os.path.join(out_dir, f"{mode_tag}_hover.ppm"))
            dock_crop = (max(0, dock_x - 30), max(0, dock_y - 40), min(w, dock_x + dock_w + 30), h)
            emit_png(f"{mode_tag}-hover-tooltip", w, h, rgb_hov, crop=dock_crop)

            # 2) Right-click context menu
            qmp.click_abs(tile0["cx"], tile0["cy"], disp_w, disp_h, button="right")
            st_ctx = poll_dock(guest, lambda d: d.get("ctx_menu") is not None and d["ctx_menu"]["open"] == 1, timeout=8.0)
            ctx_info = st_ctx.get("ctx_menu") or {}
            if st_ctx.get("ctx_items"):
                it0 = st_ctx["ctx_items"][0]
                qmp.move_abs(it0["cx"], it0["cy"], disp_w, disp_h)
                time.sleep(0.25)
            _, _, rgb_ctx = qmp.screendump(os.path.join(out_dir, f"{mode_tag}_ctx.ppm"))
            ctx_crop = (
                max(0, ctx_info.get("x", dock_x) - 40),
                max(0, ctx_info.get("y", dock_y - 140) - 30),
                min(w, ctx_info.get("x", dock_x) + ctx_info.get("w", 200) + 60),
                h,
            )
            emit_png(f"{mode_tag}-context-menu", w, h, rgb_ctx, crop=ctx_crop)
            qmp.send_key("esc")
            poll_dock(guest, lambda d: d.get("ctx_menu") is None or d["ctx_menu"]["open"] == 0, timeout=6.0)
            qmp.move_abs(disp_w // 2, 120, disp_w, disp_h)
            time.sleep(0.30)

            # 3) /Applications stack popover
            st_s0 = poll_dock(guest, lambda d: d.get("stack") is not None, timeout=6.0)
            stk = st_s0.get("stack")
            stk1 = {}
            rgb_stk = rgb_idle
            if stk:
                qmp.click_abs(stk["cx"], stk["cy"], disp_w, disp_h, button="left")
                st_s1 = poll_dock(guest, lambda d: d.get("stack") is not None and d["stack"]["open"] == 1, timeout=8.0)
                stk1 = st_s1.get("stack") or {}
                if stk1.get("open") == 1:
                    # Hover first grid item inside stack popover
                    qmp.move_abs(stk1["popup_x"] + 50, stk1["popup_y"] + 62, disp_w, disp_h)
                    time.sleep(0.35)
                _, _, rgb_stk = qmp.screendump(os.path.join(out_dir, f"{mode_tag}_stack.ppm"))
                stk_crop = (
                    max(0, stk1.get("popup_x", dock_x) - 30),
                    max(0, stk1.get("popup_y", dock_y - 260) - 24),
                    min(w, stk1.get("popup_x", dock_x) + stk1.get("popup_w", 340) + 30),
                    h,
                )
                emit_png(f"{mode_tag}-stack-popover", w, h, rgb_stk, crop=stk_crop)
                qmp.send_key("esc")
                poll_dock(guest, lambda d: d.get("stack") is not None and d["stack"]["open"] == 0, timeout=6.0)

            return {
                "w": w, "h": h, "idle": rgb_idle, "hov": rgb_hov, "ctx": rgb_ctx, "stk": rgb_stk,
                "st_hov": st_hov, "ctx_info": ctx_info, "stk_info": stk1, "tiles": st_now["tiles"],
            }

        # --- LIGHT MODE ---
        L = capture_mode("light")

        # --- DARK MODE ---
        guest.run(
            "mkdir -p /var/root/Library/Preferences; "
            "printf '<?xml version=\"1.0\" encoding=\"UTF-8\"?><!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\"><plist version=\"1.0\"><dict><key>AppleInterfaceStyle</key><string>Dark</string></dict></plist>\n' > /var/root/Library/Preferences/.GlobalPreferences.plist; "
            "defaults write -g AppleInterfaceStyle Dark 2>/dev/null || true",
            timeout=15.0,
        )
        st_dark = poll_dock(guest, lambda d: d.get("dark") == 1, timeout=10.0)
        time.sleep(0.45)
        D = capture_mode("dark")

        w, h = L["w"], L["h"]

        # Check 1: Translucent Dock Glass Light vs Dark Luma Delta
        shelf_x0 = max(dock_x + 8, t0["cx"] - 36)
        shelf_x1 = min(w - 1, shelf_x0 + 10)
        shelf_y0 = dock_y + 64
        shelf_y1 = dock_y + dock_h - 10
        _, luma_light, _ = rect_stats(w, h, L["idle"], shelf_x0, shelf_y0, shelf_x1, shelf_y1)
        _, luma_dark, _ = rect_stats(w, h, D["idle"], shelf_x0, shelf_y0, shelf_x1, shelf_y1)
        shelf_diff = rect_diff_count(w, h, L["idle"], D["idle"], dock_x, dock_y + 60, dock_x + dock_w, dock_y + dock_h)
        ok_luma = (
            st_dark.get("dark") == 1
            and (luma_light - luma_dark) >= 20.0
            and luma_dark < 140.0
            and shelf_diff >= 400
        )
        report(
            "DOCK_GLASS_LIGHT_DARK_DELTA",
            ok_luma,
            f"luma_light={luma_light:.1f} luma_dark={luma_dark:.1f} delta={luma_light - luma_dark:.1f} shelf_diff={shelf_diff}",
        )

        # Check 2: Smooth AA Pill Corners (zero rectangular artifact halo at top-left/right corner exterior)
        # Pill window top is roughly dock_y + 52; check 3x3 pixel block at (dock_x+1, dock_y+53)
        # vs wallpaper 12px to the left at (dock_x-12, dock_y+53).
        pill_top = dock_y + 52
        _, _, bg_left = rect_stats(w, h, L["idle"], dock_x - 14, pill_top, dock_x - 10, pill_top + 4)
        _, _, cnr_left = rect_stats(w, h, L["idle"], dock_x, pill_top, dock_x + 3, pill_top + 3)
        _, _, bg_right = rect_stats(w, h, L["idle"], dock_x + dock_w + 10, pill_top, dock_x + dock_w + 14, pill_top + 4)
        _, _, cnr_right = rect_stats(w, h, L["idle"], dock_x + dock_w - 3, pill_top, dock_x + dock_w, pill_top + 3)
        halo_l = max(abs(bg_left[i] - cnr_left[i]) for i in range(3))
        halo_r = max(abs(bg_right[i] - cnr_right[i]) for i in range(3))
        ok_aa = halo_l < 24.0 and halo_r < 24.0
        report("PILL_AA_CORNERS_NO_HALO", ok_aa, f"halo_left={halo_l:.1f} halo_right={halo_r:.1f}")

        # Check 3: High-Craft Icon Color Richness + Hover Magnification + Tooltip Contrast (Light & Dark)
        tile_colors = []
        for t in L["tiles"]:
            cc, _, _ = rect_stats(w, h, L["idle"], t["cx"] - 20, t["cy"] - 20, t["cx"] + 20, t["cy"] + 20)
            tile_colors.append(cc)
        max_cc = max(tile_colors) if tile_colors else 0
        min_cc = min(tile_colors) if tile_colors else 0
        l_scale = L["st_hov"]["tiles"][0]["scale"] if L["st_hov"]["tiles"] else 1.0
        d_scale = D["st_hov"]["tiles"][0]["scale"] if D["st_hov"]["tiles"] else 1.0
        l_hov_diff = rect_diff_count(w, h, L["idle"], L["hov"], dock_x, dock_y, dock_x + dock_w, dock_y + 72)
        d_hov_diff = rect_diff_count(w, h, D["idle"], D["hov"], dock_x, dock_y, dock_x + dock_w, dock_y + 72)
        l_tip = L["st_hov"]["tooltip"]["text"] if L["st_hov"].get("tooltip") else ""
        d_tip = D["st_hov"]["tooltip"]["text"] if D["st_hov"].get("tooltip") else ""
        ok_icons_tip = (
            max_cc >= 20 and min_cc >= 8
            and l_scale >= 1.20 and d_scale >= 1.20
            and l_hov_diff >= 150 and d_hov_diff >= 150
            and l_tip == t0["name"] and d_tip == t0["name"]
        )
        report(
            "ICONS_MAGNIFY_TOOLTIP_CONTRAST",
            ok_icons_tip,
            f"colors={min_cc}..{max_cc} scale={l_scale:.2f}/{d_scale:.2f} hov_diff={l_hov_diff}/{d_hov_diff} tip={l_tip}/{d_tip}",
        )

        # Check 3b: Refined macOS generic fallback app icon (no legacy red-star fallback pixels)
        def fallback_tile_metrics(rgb, t):
            x0, y0 = max(0, t["cx"] - 18), max(0, t["cy"] - 18)
            x1, y1 = min(w, t["cx"] + 18), min(h, t["cy"] + 18)
            red_px = 0
            ch_sum = 0.0
            luma_sum = 0.0
            cnt = 0
            cols = set()
            for yy in range(y0, y1):
                off = yy * w * 3
                for xx in range(x0, x1):
                    r = rgb[off + xx * 3]
                    g = rgb[off + xx * 3 + 1]
                    b = rgb[off + xx * 3 + 2]
                    if r > 185 and (r - g) > 55 and (r - b) > 55:
                        red_px += 1
                    ch_sum += max(r, g, b) - min(r, g, b)
                    luma_sum += 0.299 * r + 0.587 * g + 0.114 * b
                    cols.add((r >> 3, g >> 3, b >> 3))
                    cnt += 1
            n = max(1, cnt)
            return red_px, luma_sum / n, ch_sum / n, len(cols)

        fb_l_tile = next((t for t in L["tiles"] if "FallbackProbe" in t.get("name", "")), None)
        fb_d_tile = next((t for t in D["tiles"] if "FallbackProbe" in t.get("name", "")), None)
        if fb_l_tile and fb_d_tile:
            l_red, l_fb_luma, l_fb_ch, l_fb_cc = fallback_tile_metrics(L["idle"], fb_l_tile)
            d_red, d_fb_luma, d_fb_ch, d_fb_cc = fallback_tile_metrics(D["idle"], fb_d_tile)
            ok_fb = (
                l_red <= 5 and d_red <= 5
                and l_fb_ch <= 32.0 and d_fb_ch <= 32.0
                and (l_fb_luma - d_fb_luma) >= 25.0
                and l_fb_cc >= 10 and d_fb_cc >= 10
            )
            report(
                "GENERIC_FALLBACK_ICON_MACOS_STYLE",
                ok_fb,
                f"red={l_red}/{d_red} luma={l_fb_luma:.1f}/{d_fb_luma:.1f} chroma={l_fb_ch:.1f}/{d_fb_ch:.1f} colors={l_fb_cc}/{d_fb_cc}",
            )
        else:
            report("GENERIC_FALLBACK_ICON_MACOS_STYLE", False, "FallbackProbe tile not found in Dock")

        # Check 4: Context Menu & /Applications Stack Popover (Light & Dark glass delta)
        l_ctx = L["ctx_info"]
        d_ctx = D["ctx_info"]
        l_stk = L["stk_info"]
        d_stk = D["stk_info"]
        l_ctx_diff = rect_diff_count(w, h, L["idle"], L["ctx"], l_ctx.get("x", 0), l_ctx.get("y", 0), l_ctx.get("x", 0) + l_ctx.get("w", 0), l_ctx.get("y", 0) + l_ctx.get("h", 0)) if l_ctx.get("open") == 1 else 0
        d_ctx_diff = rect_diff_count(w, h, D["idle"], D["ctx"], d_ctx.get("x", 0), d_ctx.get("y", 0), d_ctx.get("x", 0) + d_ctx.get("w", 0), d_ctx.get("y", 0) + d_ctx.get("h", 0)) if d_ctx.get("open") == 1 else 0
        l_stk_diff = rect_diff_count(w, h, L["idle"], L["stk"], l_stk.get("popup_x", 0), l_stk.get("popup_y", 0), l_stk.get("popup_x", 0) + l_stk.get("popup_w", 0), l_stk.get("popup_y", 0) + l_stk.get("popup_h", 0)) if l_stk.get("open") == 1 else 0
        d_stk_diff = rect_diff_count(w, h, D["idle"], D["stk"], d_stk.get("popup_x", 0), d_stk.get("popup_y", 0), d_stk.get("popup_x", 0) + d_stk.get("popup_w", 0), d_stk.get("popup_y", 0) + d_stk.get("popup_h", 0)) if d_stk.get("open") == 1 else 0
        _, stk_luma_l, _ = rect_stats(w, h, L["stk"], l_stk.get("popup_x", 0) + 12, l_stk.get("popup_y", 0) + 8, l_stk.get("popup_x", 0) + 120, l_stk.get("popup_y", 0) + 28) if l_stk.get("open") == 1 else (0, 0.0, (0, 0, 0))
        _, stk_luma_d, _ = rect_stats(w, h, D["stk"], d_stk.get("popup_x", 0) + 12, d_stk.get("popup_y", 0) + 8, d_stk.get("popup_x", 0) + 120, d_stk.get("popup_y", 0) + 28) if d_stk.get("open") == 1 else (0, 0.0, (0, 0, 0))
        ok_popovers = (
            l_ctx_diff >= 400 and d_ctx_diff >= 400
            and l_stk_diff >= 1000 and d_stk_diff >= 1000
            and (stk_luma_l - stk_luma_d) >= 20.0
        )
        report(
            "CONTEXT_MENU_AND_STACK_GLASS",
            ok_popovers,
            f"ctx_diff={l_ctx_diff}/{d_ctx_diff} stk_diff={l_stk_diff}/{d_stk_diff} stk_luma={stk_luma_l:.1f}/{stk_luma_d:.1f}",
        )

        # Check 5: Zero Panics & Zero Crashes
        crash_out = guest.run(
            "echo CRASH_COUNT=$(find /Library/Logs/DiagnosticReports -maxdepth 1 \\( -name '*.crash' -o -name '*.ips' \\) 2>/dev/null | wc -l | tr -d ' ')",
            timeout=15.0,
        )
        cm = re.search(r"CRASH_COUNT=(\d+)", crash_out)
        crash_cnt = cm.group(1) if cm else "?"
        ser_txt = guest._clean(guest.buf)
        has_panic = bool(re.search(r"panic\(|Kernel panic|Debugger called:", ser_txt))
        ok_clean = (crash_cnt == "0") and (not has_panic)
        report("ZERO_PANICS_ZERO_CRASHES", ok_clean, f"panics={int(has_panic)} crashes={crash_cnt}")

    except Exception as e:
        fails += 1
        print(f"  FAIL  [{arch}] EXCEPTION: {e}", flush=True)
    finally:
        qmp.close()
        try:
            proc.terminate()
            proc.wait(timeout=4)
        except Exception:
            try:
                proc.kill()
                proc.wait(timeout=3)
            except Exception:
                pass
        guest.close()
        errf.close()
        for ext in (".in", ".out"):
            p = qmp_pipe + ext
            if os.path.exists(p):
                try:
                    os.remove(p)
                except Exception:
                    pass

    print(f"[{arch}] HB-P7-VF6B-DOCK-VISUAL-GATE: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'}", flush=True)
    sys.exit(0 if fails == 0 else 1)


if __name__ == "__main__":
    main()
PY
chmod 755 "$DRIVER"

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage arm64 aarch64-apple-darwin "$SDK_ARM64" "$SYSROOT_ARM64" arm64 "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/vf6b-dock.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage arm64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1; }
    release_buildlock

    acquire_bootslot
    local rc=0
    python3 "$DRIVER" arm64 "$dir" "$KEEP_PNGS" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/vf6b-dock.esp.img,file.locking=off" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/vf6b-dock.hfs.img,file.locking=off" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -device ramfb \
        -device virtio-rng-device \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-tablet-pci,id=vtab \
        -device virtio-mouse-pci,id=vmouse \
        -qmp "pipe:$dir/qmp" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || rc=$?
    release_bootslot
    return "$rc"
}

run_amd64() {
    local dir="$OUT/amd64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage amd64 x86_64-apple-darwin "$SDK_AMD64" "$SYSROOT_AMD64" x86_64 "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        -o "$dir/vf6b-dock.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage amd64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1; }
    release_buildlock

    mkdir -p "$FLEET_DIR"
    touch "$FLEET_DIR/x86-boot-allowed"
    acquire_bootslot
    local rc=0
    python3 "$DRIVER" amd64 "$dir" "$KEEP_PNGS" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$dir/vf6b-dock.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/vf6b-dock.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-tablet-pci,id=vtab \
        -device virtio-mouse-pci,id=vmouse \
        -qmp "pipe:$dir/qmp" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || rc=$?
    release_bootslot
    rm -f "$FLEET_DIR/x86-boot-allowed"
    return "$rc"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-vf6b-dock-visual-gate: ARM64 (HVF) ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-vf6b-dock-visual-gate: AMD64 (TCG) ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-VF6B-DOCK-VISUAL-GATE: PASS (FAILS=0)"
    exit 0
fi
echo "HB-P7-VF6B-DOCK-VISUAL-GATE: FAIL (FAILS=$TOTAL_FAILS)"
exit 1
