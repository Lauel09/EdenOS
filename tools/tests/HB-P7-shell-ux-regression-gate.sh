#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-shell-ux-regression-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) E2E gate for
# P7-T19 Dock & SystemUIServer Shell UX Interaction Hardening.
# Usage: sh tools/tests/HB-P7-shell-ux-regression-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT=""
CLEAN_OUT=0
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

if [ -z "$OUT" ]; then
    OUT=$(mktemp -d /tmp/hb-p7-shell-ux-gate.XXXXXX)
    CLEAN_OUT=1
else
    mkdir -p "$OUT"
    OUT=$(CDPATH= cd -- "$OUT" && pwd -P)
fi

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD="$ROOT/../coord"
FLEET_DIR="/Users/ariya/eden-os/fleet"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/ld64" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
[ -d "$SDK_ARM64/usr/include" ] || SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
ARM64_TIMEOUT="${SHELL_UX_ARM64_TIMEOUT:-260}"
AMD64_TIMEOUT="${SHELL_UX_AMD64_TIMEOUT:-420}"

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
    printf 'HB-P7-shell-ux %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2 3 4}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
            local o
            o=$(awk '{print $2; exit}' "$COORD/bootslot.$n/owner" 2>/dev/null || true)
            if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then
                rm -f "$COORD/bootslot.$n/owner"
                rmdir "$COORD/bootslot.$n" 2>/dev/null || true
                if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
            fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-shell-ux %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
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
             "$sysroot/System/Library/LaunchAgents" \
             "$sysroot/usr/local/bin"

    local sui_obj="$dir/SystemUIServer.o"
    local sui_bin="$sysroot/System/Library/CoreServices/SystemUIServer"
    local dock_obj="$dir/Dock.o"
    local dock_bin="$sysroot/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
    local probe_obj="$dir/probe.o"
    local probe_bin="$sysroot/usr/local/bin/hb-p7-shell-ux-probe"

    # 1. Build & stage SystemUIServer (2-step compile + link via /usr/bin/clang + $TC/usr/bin/ld64)
    /usr/bin/clang -target "$target" -O2 -Wall -Wno-nullability-completeness -Wno-deprecated-declarations \
        -D__RAVYNOS__=1 -fno-objc-msgsend-selector-stubs \
        -isysroot "$sdk" -mmacos-version-min=11.0 \
        -I"$ROOT/CoreServices/SystemUIServer" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -I"$ROOT/Frameworks" \
        -iframework "$sdk/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/PrivateFrameworks" \
        -c "$ROOT/CoreServices/SystemUIServer/SystemUIServer.m" -o "$sui_obj" \
        > "$dir/build-sui.log" 2>&1 || { echo "FAIL: compile SystemUIServer ($arch_tag)" >&2; cat "$dir/build-sui.log" >&2; return 1; }

    /usr/bin/clang -target "$target" -isysroot "$sdk" -mmacos-version-min=11.0 \
        -fuse-ld="$TC/usr/bin/ld64" \
        -L"$sdk/usr/lib/system" -L"$sysroot/usr/lib" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        "$sui_obj" -o "$sui_bin" \
        -lSystem -lobjc -lpthread \
        -framework Foundation -framework CoreFoundation -framework IOSurface \
        -framework IOKit -framework SkyLight -framework SystemConfiguration \
        -framework CoreWLAN -framework CoreAudio \
        >> "$dir/build-sui.log" 2>&1 || { echo "FAIL: link SystemUIServer ($arch_tag)" >&2; cat "$dir/build-sui.log" >&2; return 1; }
    chmod 755 "$sui_bin"

    # 2. Build & stage Dock.app
    local dock_objs=""
    : > "$dir/build-dock.log"
    for dock_src in "$ROOT/CoreServices/Dock"/*.m "$ROOT/CoreServices/Dock"/*.c; do
        [ -f "$dock_src" ] || continue
        local base_name="$(basename "$dock_src")"
        local obj="$dir/dock_${base_name%.*}.o"
        /usr/bin/clang -target "$target" -O2 -Wall -Wno-nullability-completeness -Wno-deprecated-declarations \
            -D__RAVYNOS__=1 -fno-objc-msgsend-selector-stubs \
            -isysroot "$sdk" -mmacos-version-min=11.0 \
            -I"$ROOT/CoreServices/Dock" \
            -I"$ROOT/CoreServices/SkyLightServer" \
            -I"$ROOT/Frameworks" \
            -I"$ROOT/include" \
            -I"$sysroot/usr/include" \
            -iframework "$sdk/System/Library/Frameworks" \
            -iframework "$sysroot/System/Library/Frameworks" \
            -iframework "$sysroot/System/Library/PrivateFrameworks" \
            -c "$dock_src" -o "$obj" \
            >> "$dir/build-dock.log" 2>&1 || { echo "FAIL: compile Dock ($arch_tag: $dock_src)" >&2; cat "$dir/build-dock.log" >&2; return 1; }
        dock_objs="$dock_objs $obj"
    done

    /usr/bin/clang -target "$target" -isysroot "$sdk" -mmacos-version-min=11.0 \
        -fuse-ld="$TC/usr/bin/ld64" \
        -L"$sdk/usr/lib/system" -L"$sysroot/usr/lib" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        $dock_objs -o "$dock_bin" \
        -lHarmonyShellUI -lSystem -lobjc -lpthread \
        -framework Foundation -framework CoreFoundation -framework CoreGraphics \
        -framework CoreText -framework CoreUI \
        -framework IOSurface -framework IOKit -framework SkyLight \
        -framework CoreServices -framework LaunchServices \
        >> "$dir/build-dock.log" 2>&1 || { echo "FAIL: link Dock ($arch_tag)" >&2; cat "$dir/build-dock.log" >&2; return 1; }
    chmod 755 "$dock_bin"
    cp -f "$ROOT/CoreServices/Dock/Info.plist" "$sysroot/System/Library/CoreServices/Dock.app/Contents/Info.plist"
    cp -f "$ROOT/CoreServices/Dock/com.apple.Dock.agent.plist" "$sysroot/System/Library/LaunchAgents/com.apple.Dock.agent.plist"

    # 3. Build & stage HB-P7-shell-ux-regression-probe
    /usr/bin/clang -target "$target" -O2 -Wall -Wno-nullability-completeness -Wno-deprecated-declarations \
        -D__RAVYNOS__=1 -fno-objc-msgsend-selector-stubs \
        -isysroot "$sdk" -mmacos-version-min=11.0 \
        -I"$ROOT/CoreServices/SystemUIServer" \
        -I"$ROOT/CoreServices/Dock" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -I"$ROOT/Frameworks" \
        -iframework "$sdk/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/Frameworks" \
        -iframework "$sysroot/System/Library/PrivateFrameworks" \
        -c "$ROOT/tools/tests/HB-P7-shell-ux-regression-probe.m" -o "$probe_obj" \
        > "$dir/build-probe.log" 2>&1 || { echo "FAIL: compile probe ($arch_tag)" >&2; cat "$dir/build-probe.log" >&2; return 1; }

    /usr/bin/clang -target "$target" -isysroot "$sdk" -mmacos-version-min=11.0 \
        -fuse-ld="$TC/usr/bin/ld64" \
        -L"$sdk/usr/lib/system" -L"$sysroot/usr/lib" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        "$probe_obj" -o "$probe_bin" \
        -lSystem -lobjc -lpthread \
        -framework Foundation -framework CoreFoundation -framework IOSurface \
        -framework SkyLight \
        >> "$dir/build-probe.log" 2>&1 || { echo "FAIL: link probe ($arch_tag)" >&2; cat "$dir/build-probe.log" >&2; return 1; }
    chmod 755 "$probe_bin"

    # 4. Verify strict arch isolation & zero host links
    verify_binary "$sui_bin" "$lipo_want" || return 1
    verify_binary "$dock_bin" "$lipo_want" || return 1
    verify_binary "$probe_bin" "$lipo_want" || return 1
}

run_qmp_driver() {
    local arch="$1" dir="$2" timeout_s="$3"
    shift 3
    /usr/bin/python3 - "$arch" "$dir" "$timeout_s" "$@" <<'PYEOF'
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


def write_png_from_rgb(path, w, h, rgb):
    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y * stride : (y + 1) * stride])

    def chunk(tag, payload):
        return (
            struct.pack(">I", len(payload))
            + tag
            + payload
            + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)
        )

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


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
                    if proc is not None and proc.poll() is not None:
                        err_txt = open(err_path, "r", errors="replace").read().strip() if (err_path and os.path.exists(err_path)) else ""
                        raise RuntimeError(f"QEMU exited ({proc.returncode}) before QMP greeting: {err_txt}")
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

    def move_abs(self, x, y, disp_w, disp_h, delay=0.16):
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
        if delay > 0:
            time.sleep(delay)

    def click_abs(self, x, y, disp_w, disp_h, button="left"):
        self.move_abs(x, y, disp_w, disp_h, delay=0.14)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": True, "button": button}}]})
        time.sleep(0.10)
        self.cmd("input-send-event", {"events": [{"type": "btn", "data": {"down": False, "button": button}}]})
        time.sleep(0.24)

    def send_key(self, qcode):
        self.cmd("input-send-event", {"events": [{"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": qcode}}}]})
        time.sleep(0.10)
        self.cmd("input-send-event", {"events": [{"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": qcode}}}]})
        time.sleep(0.20)

    def screendump_png(self, ppm_path, png_path):
        if os.path.exists(ppm_path):
            os.remove(ppm_path)
        self.cmd("screendump", {"filename": ppm_path})
        w, h, rgb = parse_ppm(ppm_path)
        if png_path:
            write_png_from_rgb(png_path, w, h, rgb)
        return w, h, rgb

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

    def login_root(self, timeout=220.0):
        self.pump_until(r"login:", timeout=timeout)
        self.proc.stdin.write(b"root\n")
        self.proc.stdin.flush()
        # Under amd64 TCG, login -> zsh startup can take 5-20s while launchd starts daemons.
        dl = time.time() + 120.0
        time.sleep(3.0)
        while time.time() < dl:
            try:
                out = self.run("echo SHELL_READY", timeout=15.0)
                if "SHELL_READY" in out:
                    return
            except RuntimeError as e:
                if "Kernel panic" in str(e) or "QEMU exited" in str(e):
                    raise
                time.sleep(2.0)
        raise RuntimeError("Timeout waiting for root shell prompt after login")

    def run(self, cmd, timeout=35.0):
        self.seq += 1
        bmark = f"__BEGIN_{self.seq}__"
        emark = f"__END_{self.seq}__"
        raw = f"\x15printf '\\n__BEGIN_%d__\\n' {self.seq}; {cmd}; printf '\\n__END_%d__\\n' {self.seq}\n".encode("utf-8")
        for i in range(0, len(raw), 32):
            self.proc.stdin.write(raw[i : i + 32])
            self.proc.stdin.flush()
            if i + 32 < len(raw):
                time.sleep(0.015)
        _, txt = self.pump_until(re.escape(emark), timeout=timeout)
        ei = txt.rfind(emark)
        bi = txt.rfind(bmark, 0, ei) if ei >= 0 else -1
        if bi < 0 or ei <= bi:
            return ""
        body = txt[bi + len(bmark) : ei]
        return "\n".join(ln for ln in body.splitlines() if ln.strip() != "")

    def close(self):
        try:
            self.logf.close()
        except Exception:
            pass


def parse_sui_ready(txt):
    info = {"menubar": [], "builtin": {}}
    for ln in txt.splitlines():
        ln = ln.strip()
        if ln.startswith("ready="):
            for kv in ln.split():
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    try:
                        info[k] = int(v)
                    except ValueError:
                        info[k] = v
        elif ln.startswith("menubar["):
            m = re.match(r"menubar\[(\d+)\]=(\S+)\s+cx=(\d+)\s+cy=(\d+)\s+x=(\d+)\s+w=(\d+)", ln)
            if m:
                info["menubar"].append(
                    {"idx": int(m.group(1)), "title": m.group(2), "cx": int(m.group(3)), "cy": int(m.group(4))}
                )
        elif ln.startswith("builtin "):
            for kv in ln.split()[1:]:
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    info["builtin"][k] = int(v)
    return info


def parse_dock_ready(txt):
    info = {"tiles": [], "stack": None, "stack_downloads": None, "tooltip": None, "ctx_menu": None, "ctx_items": []}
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
                        "pinned": int(m.group(8)),
                        "scale": float(m.group(9)),
                        "pid": int(m.group(11)),
                    }
                )
        elif ln.startswith("stack=Applications"):
            m = re.match(r"stack=Applications\s+cx=(\d+)\s+cy=(\d+)\s+open=(\d+)\s+items=(\d+)", ln)
            if m:
                info["stack"] = {"cx": int(m.group(1)), "cy": int(m.group(2)), "open": int(m.group(3)), "items": int(m.group(4))}
        elif ln.startswith("stack_downloads=Downloads"):
            m = re.match(r"stack_downloads=Downloads\s+cx=(\d+)\s+cy=(\d+)\s+open=(\d+)\s+items=(\d+)", ln)
            if m:
                info["stack_downloads"] = {"cx": int(m.group(1)), "cy": int(m.group(2)), "open": int(m.group(3)), "items": int(m.group(4))}
        elif ln.startswith("tooltip "):
            m = re.match(r"tooltip\s+visible=(\d+)\s+text=(\S+)\s+scale=([0-9.]+)", ln)
            if m:
                info["tooltip"] = {"visible": int(m.group(1)), "text": m.group(2), "scale": float(m.group(3))}
        elif ln.startswith("ctx_menu "):
            m = re.match(r"ctx_menu\s+open=(\d+)\s+tile=(\S+)", ln)
            if m:
                info["ctx_menu"] = {"open": int(m.group(1)), "tile": m.group(2)}
        elif ln.startswith("ctx_item["):
            m = re.match(r"ctx_item\[(\d+)\]=(.+)\s+action=(\d+)\s+cx=(\d+)\s+cy=(\d+)", ln)
            if m:
                info["ctx_items"].append(
                    {"idx": int(m.group(1)), "label": m.group(2).strip(), "action": int(m.group(3)), "cx": int(m.group(4)), "cy": int(m.group(5))}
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


def parse_ux_line(txt):
    m = re.search(r"UX\s+menu=(-?\d+)\s+sub=(-?\d+)\s+pop=(\d+)\s+open=(\d+)\s+sw=(\d+)\s+flk=(\d+)\s+dis=(\d+)\s+titles=(\d+)", txt)
    if not m:
        return None
    return {
        "menu": int(m.group(1)),
        "sub": int(m.group(2)),
        "pop": int(m.group(3)),
        "open": int(m.group(4)),
        "sw": int(m.group(5)),
        "flk": int(m.group(6)),
        "dis": int(m.group(7)),
        "titles": int(m.group(8)),
    }


def query_ux(guest, timeout=30.0):
    out = guest.run("/usr/local/bin/hb-p7-shell-ux-probe --query-ux", timeout=timeout)
    return parse_ux_line(out)


def poll_ux(guest, pred, timeout=10.0, interval=0.35):
    dl = time.time() + timeout
    last = None
    while time.time() < dl:
        last = query_ux(guest, timeout=30.0)
        if last is not None and pred(last):
            return last
        time.sleep(interval)
    return last


def main():
    arch = sys.argv[1]
    out_dir = sys.argv[2]
    timeout_s = float(sys.argv[3])
    qemu_argv = sys.argv[4:]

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

    try:
        qmp.connect(proc=proc, err_path=os.path.join(out_dir, "qemu.stderr"), timeout=60.0)
        guest.login_root(timeout=min(240.0, timeout_s * 0.65))

        # Bring up clean desktop session with SkyLightServer + SystemUIServer + Dock
        is_tcg = (arch == "amd64")
        ui_wait = 24.0 if is_tcg else 8.0
        cmd_wait = 45.0 if is_tcg else 15.0
        guest.run("touch /etc/eden-autologin; mkdir -p /var/root/Downloads; echo hello > /var/root/Downloads/ux-sample.txt", timeout=cmd_wait)
        guest.run("rm -f /tmp/dock.ready /tmp/systemuiserver.ready /var/root/Library/Preferences/com.apple.dock.plist /var/root/Library/Preferences/.GlobalPreferences.plist", timeout=cmd_wait)
        guest.run("killall loginwindow Dock SystemUIServer 2>/dev/null || true", timeout=cmd_wait)
        time.sleep(6.0 if is_tcg else 3.0)
        guest.run("ps -axo comm | grep -q '[h]idd' || (/usr/libexec/hidd >/tmp/hidd.log 2>&1 </dev/null &)", timeout=cmd_wait)
        guest.run("ps -axo comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 </dev/null &)", timeout=cmd_wait)
        time.sleep(3.0 if is_tcg else 1.5)
        guest.run("ps -axo comm | grep -q '[S]ystemUIServer' || (/System/Library/CoreServices/SystemUIServer >/tmp/sui.log 2>&1 </dev/null &)", timeout=cmd_wait)
        guest.run("ps -axo comm | grep -q '[D]ock' || (/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock >/tmp/dock.log 2>&1 </dev/null &)", timeout=cmd_wait)

        # Wait for both SystemUIServer and Dock ready
        dl = time.time() + (90.0 if is_tcg else 25.0)
        sui_st = None
        while time.time() < dl:
            raw = guest.run("cat /tmp/systemuiserver.ready 2>/dev/null || true", timeout=cmd_wait)
            sui_st = parse_sui_ready(raw)
            if sui_st.get("ready") == 1 and len(sui_st["menubar"]) >= 4 and "sound_cx" in sui_st["builtin"]:
                break
            time.sleep(0.5)
        dock_st = poll_dock(guest, lambda d: d.get("ready") == 1 and len(d["tiles"]) >= 1 and d.get("stack") is not None and d.get("stack_downloads") is not None, timeout=90.0 if is_tcg else 25.0)
        if not sui_st or sui_st.get("ready") != 1:
            raise RuntimeError("SystemUIServer did not become ready:\n" + guest.run("cat /tmp/sui.log 2>/dev/null || true"))
        if not dock_st or dock_st.get("ready") != 1:
            raise RuntimeError("Dock did not become ready:\n" + guest.run("cat /tmp/dock.log 2>/dev/null || true"))

        disp_w, disp_h, _ = qmp.screendump_png(os.path.join(out_dir, "boot.ppm"), None)
        qmp.move_abs(disp_w // 2, disp_h // 2, disp_w, disp_h)

        # 1. IPC Suite (menubar scrub+submenu, popover mutual exclusion, 3x NSStatusItem pack+click, SIGKILL reap+repack, Dock minimized-tile restore+zombie cleanup)
        ipc_out = guest.run("/usr/local/bin/hb-p7-shell-ux-probe --run-ipc-suite", timeout=180.0 if is_tcg else 45.0)
        for ln in ipc_out.splitlines():
            cm_chk = re.search(r"(CHECK_(?:PASS|FAIL)\b.*)", ln)
            if cm_chk:
                print(f"    [{arch}] {cm_chk.group(1)}", flush=True)
        ipc_ok = "IPC_SUITE_DONE FAILS=0" in ipc_out
        report("IPC_SUITE", ipc_ok, "5/5 checks" if ipc_ok else ipc_out.replace("\n", " | "))

        # 2. HID Menu Bar Hover-Scrub & Escape Dismissal
        mb = sui_st["menubar"]
        qmp.click_abs(mb[0]["cx"], mb[0]["cy"], disp_w, disp_h, button="left")
        ux0 = poll_ux(guest, lambda u: u["menu"] == 0 and u["open"] == 1, timeout=ui_wait)
        flk0 = ux0["flk"] if ux0 else -1
        for k in (1, 2, 3):
            qmp.move_abs(mb[k]["cx"], mb[k]["cy"], disp_w, disp_h, delay=0.45 if is_tcg else 0.22)
        ux_scrub = poll_ux(guest, lambda u: u["menu"] == 3 and u["open"] == 1, timeout=ui_wait)
        qmp.send_key("esc")
        ux_esc = poll_ux(guest, lambda u: u["menu"] == -1 and u["open"] == 0, timeout=ui_wait)
        ok_mb_hid = bool(
            ux0 and ux0["menu"] == 0 and ux0["open"] == 1
            and ux_scrub and ux_scrub["menu"] == 3 and ux_scrub["open"] == 1 and ux_scrub["flk"] == flk0
            and ux_esc and ux_esc["menu"] == -1 and ux_esc["open"] == 0
        )
        report("HID_MENUBAR_SCRUB_AND_ESC", ok_mb_hid, f"after_scrub={ux_scrub} after_esc={ux_esc}")

        # 3. HID Popover Mutual Exclusion & Outside-Click Without Eating Dock Click
        bi = sui_st["builtin"]
        qmp.click_abs(bi["sound_cx"], bi["cy"], disp_w, disp_h, button="left")
        ux_p1 = poll_ux(guest, lambda u: u["pop"] == 1 and u["open"] == 1, timeout=ui_wait)
        qmp.click_abs(bi["theme_cx"], bi["cy"], disp_w, disp_h, button="left")
        ux_p2 = poll_ux(guest, lambda u: u["pop"] == 3 and u["open"] == 1, timeout=ui_wait)
        qmp.click_abs(disp_w // 2, disp_h // 2, disp_w, disp_h, button="left")
        ux_p3 = poll_ux(guest, lambda u: u["pop"] == 0 and u["open"] == 0, timeout=ui_wait)
        # Immediately click Dock /Applications stack to prove outside-click didn't eat subsequent Dock click
        stk_apps = dock_st["stack"]
        qmp.click_abs(stk_apps["cx"], stk_apps["cy"], disp_w, disp_h, button="left")
        st_apps_open = poll_dock(guest, lambda d: d.get("stack") and d["stack"]["open"] == 1, timeout=ui_wait)
        qmp.send_key("esc")
        st_apps_closed = poll_dock(guest, lambda d: d.get("stack") and d["stack"]["open"] == 0, timeout=ui_wait)
        ok_pop_hid = bool(
            ux_p1 and ux_p1["pop"] == 1 and ux_p1["open"] == 1
            and ux_p2 and ux_p2["pop"] == 3 and ux_p2["open"] == 1
            and ux_p3 and ux_p3["pop"] == 0 and ux_p3["open"] == 0
            and st_apps_open and st_apps_open["stack"]["open"] == 1
            and st_apps_closed and st_apps_closed["stack"]["open"] == 0
        )
        report("HID_POPOVER_EXCLUSION_AND_DOCK_CLICK", ok_pop_hid, f"p1={ux_p1['pop'] if ux_p1 else -1} p2={ux_p2['pop'] if ux_p2 else -1} p3={ux_p3['pop'] if ux_p3 else -1}")

        # 4. HID Downloads Stack & Right-Click Context-Menu Mutual Exclusion
        stk_dl = dock_st["stack_downloads"]
        qmp.click_abs(stk_dl["cx"], stk_dl["cy"], disp_w, disp_h, button="left")
        st_dl_open = poll_dock(guest, lambda d: d.get("stack_downloads") and d["stack_downloads"]["open"] == 1, timeout=ui_wait)
        qmp.click_abs(disp_w // 2, disp_h // 2, disp_w, disp_h, button="left")
        st_dl_out = poll_dock(guest, lambda d: d.get("stack_downloads") and d["stack_downloads"]["open"] == 0, timeout=ui_wait)
        # Re-open Downloads stack, then right-click tile[0] -> must dismiss stack and open ctx menu
        qmp.click_abs(stk_dl["cx"], stk_dl["cy"], disp_w, disp_h, button="left")
        poll_dock(guest, lambda d: d.get("stack_downloads") and d["stack_downloads"]["open"] == 1, timeout=ui_wait)
        t0 = dock_st["tiles"][0]
        qmp.click_abs(t0["cx"], t0["cy"], disp_w, disp_h, button="right")
        st_ctx_open = poll_dock(
            guest,
            lambda d: d.get("ctx_menu") and d["ctx_menu"]["open"] == 1 and d.get("stack_downloads") and d["stack_downloads"]["open"] == 0,
            timeout=ui_wait,
        )
        qmp.send_key("esc")
        st_ctx_closed = poll_dock(guest, lambda d: not d.get("ctx_menu") or d["ctx_menu"]["open"] == 0, timeout=ui_wait)
        ok_dl_ctx = bool(
            st_dl_open and st_dl_open["stack_downloads"]["open"] == 1 and st_dl_open["stack_downloads"]["items"] >= 1
            and st_dl_out and st_dl_out["stack_downloads"]["open"] == 0
            and st_ctx_open and st_ctx_open["ctx_menu"]["open"] == 1 and st_ctx_open["stack_downloads"]["open"] == 0
            and st_ctx_closed and (not st_ctx_closed.get("ctx_menu") or st_ctx_closed["ctx_menu"]["open"] == 0)
        )
        report("HID_DOCK_DOWNLOADS_STACK_AND_CTX_EXCLUSION", ok_dl_ctx, f"dl_items={st_dl_open['stack_downloads']['items'] if st_dl_open and st_dl_open.get('stack_downloads') else 0}")

        # 5. HID Dock Plist Persistence Across Dock Restart (Remove from Dock -> restart -> zero duplicates)
        st_pre = poll_dock(guest, lambda d: len(d["tiles"]) >= 1, timeout=ui_wait)
        target_tile = st_pre["tiles"][1] if len(st_pre["tiles"]) > 1 else st_pre["tiles"][0]
        target_name = target_tile["name"]
        old_pid = st_pre.get("pid", 0)
        qmp.click_abs(target_tile["cx"], target_tile["cy"], disp_w, disp_h, button="right")
        st_rm_menu = poll_dock(guest, lambda d: d.get("ctx_menu") and d["ctx_menu"]["open"] == 1, timeout=ui_wait)
        rem_item = next((it for it in (st_rm_menu["ctx_items"] if st_rm_menu else []) if it["action"] == 3), None)
        ok_persist = False
        plist_after = ""
        if rem_item:
            qmp.click_abs(rem_item["cx"], rem_item["cy"], disp_w, disp_h, button="left")
            st_removed = poll_dock(guest, lambda d: not any(t["name"] == target_name for t in d["tiles"]), timeout=ui_wait)
            plist_pre = guest.run("/usr/local/bin/hb-p7-shell-ux-probe --check-plist", timeout=cmd_wait)
            # Restart Dock cleanly and wait for new PID
            guest.run("killall Dock 2>/dev/null || true; sleep 2; ps -axo comm | grep -q '[D]ock' || (/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock >/tmp/dock2.log 2>&1 &)", timeout=cmd_wait)
            st_restarted = poll_dock(guest, lambda d: d.get("ready") == 1 and d.get("pid", 0) != 0 and d.get("pid", 0) != old_pid, timeout=45.0 if is_tcg else 15.0)
            plist_after = guest.run("/usr/local/bin/hb-p7-shell-ux-probe --check-plist", timeout=cmd_wait)
            ok_persist = bool(
                st_removed and not any(t["name"] == target_name for t in st_removed["tiles"])
                and "PLIST_OK" in plist_pre and "dups=0" in plist_pre
                and st_restarted and st_restarted.get("pid", 0) != old_pid
                and not any(t["name"] == target_name for t in st_restarted["tiles"])
                and "PLIST_OK" in plist_after and "dups=0" in plist_after
            )
        report("HID_DOCK_PLIST_RESTART_PERSISTENCE", ok_persist, f"removed={target_name} old_pid={old_pid} plist={plist_after.strip()}")

        # 6. Rapid Hover / Magnification Sweep -> Leave Dock -> Zero Stuck Offset or Stale Tooltip
        st_sw = poll_dock(guest, lambda d: len(d["tiles"]) >= 1, timeout=ui_wait)
        for _ in range(2):
            for t in st_sw["tiles"]:
                qmp.move_abs(t["cx"], t["cy"], disp_w, disp_h, delay=0.10 if is_tcg else 0.05)
        qmp.move_abs(disp_w // 2, 120, disp_w, disp_h, delay=1.2 if is_tcg else 0.65)
        st_after_sw = poll_dock(
            guest,
            lambda d: d.get("tooltip") is None and all(t["scale"] <= 1.01 for t in d["tiles"]),
            timeout=ui_wait,
        )
        max_sc = max((t["scale"] for t in st_after_sw["tiles"]), default=1.0) if st_after_sw else 9.9
        ok_sweep = bool(st_after_sw and st_after_sw.get("tooltip") is None and max_sc <= 1.01)
        report("HID_RAPID_HOVER_SWEEP_NO_STUCK_STATE", ok_sweep, f"max_scale={max_sc:.2f} tooltip={st_after_sw.get('tooltip') if st_after_sw else 'none'}")

        # 7. Capture Light & Dark Mode PNG Screenshots for Visual Inspection
        guest.run("/usr/local/bin/hb-p7-shell-ux-probe --set-dark 0", timeout=cmd_wait)
        time.sleep(1.0 if is_tcg else 0.5)
        qmp.screendump_png(os.path.join(out_dir, "light.ppm"), os.path.join(out_dir, f"{arch}-light.png"))
        guest.run("/usr/local/bin/hb-p7-shell-ux-probe --set-dark 1", timeout=cmd_wait)
        time.sleep(1.0 if is_tcg else 0.5)
        qmp.screendump_png(os.path.join(out_dir, "dark.ppm"), os.path.join(out_dir, f"{arch}-dark.png"))
        guest.run("/usr/local/bin/hb-p7-shell-ux-probe --set-dark 0", timeout=cmd_wait)
        ok_shots = os.path.exists(os.path.join(out_dir, f"{arch}-light.png")) and os.path.exists(os.path.join(out_dir, f"{arch}-dark.png"))
        report("LIGHT_DARK_SCREENSHOTS", ok_shots, f"{arch}-light.png + {arch}-dark.png")

        # 8. Zero Panics & Zero ReportCrash Corpses
        crash_out = guest.run(
            "echo CRASH_COUNT=$(find /Library/Logs/DiagnosticReports -maxdepth 1 \\( -name '*.crash' -o -name '*.ips' \\) 2>/dev/null | wc -l | tr -d ' ')",
            timeout=cmd_wait,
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

    print(f"[{arch}] HB-P7-SHELL-UX-REGRESSION-GATE: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'}", flush=True)
    sys.exit(0 if fails == 0 else 1)


if __name__ == "__main__":
    main()
PYEOF
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    build_and_stage arm64 arm64-apple-macos11 "$SDK_ARM64" "$SYSROOT_ARM64" arm64 "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/shell-ux.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage arm64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1; }
    release_buildlock

    acquire_bootslot
    local rc=0
    run_qmp_driver arm64 "$dir" "$ARM64_TIMEOUT" \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -drive "if=none,id=esp,format=raw,file=$dir/shell-ux.esp.img,file.locking=off" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/shell-ux.hfs.img,file.locking=off" \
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
    build_and_stage amd64 x86_64-apple-macos11 "$SDK_AMD64" "$SYSROOT_AMD64" x86_64 "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        -o "$dir/shell-ux.img" --verify > "$dir/mkimage.log" 2>&1 || { echo "FAIL: mkimage amd64" >&2; cat "$dir/mkimage.log" >&2; release_buildlock; return 1; }
    release_buildlock

    mkdir -p "$FLEET_DIR"
    touch "$FLEET_DIR/x86-boot-allowed"
    acquire_bootslot
    local rc=0
    run_qmp_driver amd64 "$dir" "$AMD64_TIMEOUT" \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$dir/shell-ux.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/shell-ux.hfs.img,format=raw,file.locking=off" \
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
    echo "=== HB-P7-shell-ux-regression-gate: ARM64 (HVF) ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-shell-ux-regression-gate: AMD64 (TCG) ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-SHELL-UX-REGRESSION-GATE: PASS (FAILS=0)"
    exit 0
fi
echo "HB-P7-SHELL-UX-REGRESSION-GATE: FAIL (FAILS=$TOTAL_FAILS)"
exit 1
