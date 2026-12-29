#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-vf6a-menubar-visual-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# visual & functional verification gate for Phase 7 P7-VF6a:
# Top Menu Bar, Dropdown Menus & Status Popovers UI Polish (SystemUIServer).
#
# Usage:
#   sh tools/tests/HB-P7-vf6a-menubar-visual-gate.sh [--arch arm64|amd64|both] [--keep-pngs DIR]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
[ -d "$SDK_ARM64/usr/include" ] || SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$ROOT/out/amd64-sdk"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p7-vf6a-menubar-visual-gate"
mkdir -p "$WORK" "$COORD"

ARCH_MODE="both"
KEEP_PNGS=""
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --keep-pngs) KEEP_PNGS="$2"; shift 2 ;;
        --keep-pngs=*) KEEP_PNGS="${1#--keep-pngs=}"; shift ;;
        *) echo "usage: $0 [--arch arm64|amd64|both] [--keep-pngs DIR]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "HB-P7-VF6A FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
    [ "$CREATED_X86_ALLOW" = 0 ] || { rm -f "$X86_ALLOW"; CREATED_X86_ALLOW=0; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"; continue
        fi
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-VF6A FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-vf6a %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

release_buildlock() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-VF6A FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-vf6a %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-vf6a: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

# Write tiny temporary guest controller source (talks to com.apple.systemuiserver)
CTL_SRC="$WORK/vf6a-ctl.c"
cat > "$CTL_SRC" << 'EOF'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include "StatusBarIPC.h"

static mach_port_t lookup_sui(void) {
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 40; i++) {
        if (bootstrap_look_up(bootstrap_port, EDEN_SUI_SERVICE_NAME, &p) == KERN_SUCCESS && p != MACH_PORT_NULL)
            return p;
        usleep(150000);
    }
    return MACH_PORT_NULL;
}

static int query_ex(mach_port_t svc, sui_msg_query_ex_rep_t *out) {
    mach_port_t rp = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp) != KERN_SUCCESS) return -1;
    sui_msg_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = svc;
    req.header.msgh_local_port = rp;
    req.header.msgh_id = SUI_MSG_QUERY_EX;
    union { sui_msg_query_ex_rep_t rep; unsigned char raw[4096]; } rb;
    memset(&rb, 0, sizeof(rb));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS)
        kr = mach_msg(&rb.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(rb), rp, 2000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), rp);
    if (kr != KERN_SUCCESS) return -1;
    *out = rb.rep;
    return 0;
}

static int query_ux(mach_port_t svc, sui_msg_query_ux_rep_t *out) {
    mach_port_t rp = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp) != KERN_SUCCESS) return -1;
    sui_msg_query_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = svc;
    req.header.msgh_local_port = rp;
    req.header.msgh_id = SUI_MSG_QUERY_UX;
    union { sui_msg_query_ux_rep_t rep; unsigned char raw[4096]; } rb;
    memset(&rb, 0, sizeof(rb));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS)
        kr = mach_msg(&rb.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(rb), rp, 2000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), rp);
    if (kr != KERN_SUCCESS) return -1;
    *out = rb.rep;
    return 0;
}

static int send_act(mach_port_t svc, uint32_t act, uint32_t a1, float fv) {
    mach_port_t rp = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp) != KERN_SUCCESS) return -1;
    sui_msg_action_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = svc;
    req.header.msgh_local_port = rp;
    req.header.msgh_id = SUI_MSG_DISPATCH_ACTION;
    req.action = act;
    req.arg1 = a1;
    req.fval = fv;
    union { sui_msg_action_rep_t rep; unsigned char raw[256]; } rb;
    memset(&rb, 0, sizeof(rb));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS)
        kr = mach_msg(&rb.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, sizeof(rb), rp, 2000, MACH_PORT_NULL);
    mach_port_destroy(mach_task_self(), rp);
    return (kr == KERN_SUCCESS) ? rb.rep.status : -1;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    mach_port_t svc = lookup_sui();
    if (svc == MACH_PORT_NULL) { fprintf(stderr, "vf6a-ctl: no SUI service\n"); return 1; }
    if (strcmp(argv[1], "theme") == 0 && argc >= 3) {
        int want = (strcmp(argv[2], "dark") == 0) ? 1 : 0;
        sui_msg_query_ex_rep_t ex;
        if (query_ex(svc, &ex) != 0) return 1;
        if ((int)ex.dark_mode != want) {
            if (send_act(svc, SUI_ACT_TOGGLE_APPEARANCE, 0, 0.0f) != 0) return 1;
            usleep(250000);
        }
        return 0;
    } else if (strcmp(argv[1], "open-menu") == 0 && argc >= 3) {
        return send_act(svc, SUI_ACT_OPEN_MENU, (uint32_t)atoi(argv[2]), 0.0f);
    } else if (strcmp(argv[1], "open-popover") == 0 && argc >= 3) {
        return send_act(svc, SUI_ACT_OPEN_POPOVER, (uint32_t)atoi(argv[2]), 0.0f);
    } else if (strcmp(argv[1], "dismiss") == 0) {
        return send_act(svc, SUI_ACT_DISMISS_ALL, 0, 0.0f);
    } else if (strcmp(argv[1], "status") == 0) {
        sui_msg_query_ex_rep_t ex;
        sui_msg_query_ux_rep_t ux;
        if (query_ex(svc, &ex) != 0 || query_ux(svc, &ux) != 0) return 1;
        printf("SUI_STATUS dark=%d strip_x=%d strip_w=%d pop=%u menu_idx=%d menu_rect=%d,%d,%d,%d\n",
               ex.dark_mode, ex.strip_x, ex.strip_w, ex.active_popover,
               ux.active_menu_idx, ux.menu_popup_x, ux.menu_popup_y, ux.menu_popup_w, ux.menu_popup_h);
        return 0;
    }
    return 2;
}
EOF

echo "=== HB-P7-vf6a: 1/3 building & staging SystemUIServer + vf6a-ctl ==="
for _a in $ARCHES; do
    _carch="arm64"; _sdk="$SDK_ARM64"
    if [ "$_a" = "amd64" ]; then _carch="x86_64"; _sdk="$SDK_AMD64"; fi
    _sr="$BUILD/sysroot-$_a"

    /usr/bin/clang -x objective-c -arch "$_carch" -O2 \
        -Wall -Wextra -Wno-nullability-completeness -Wno-four-char-constants -Wno-deprecated-declarations \
        -isysroot "$_sdk" -mmacosx-version-min=11.0 \
        -I"$ROOT/CoreServices/SystemUIServer" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -I"$ROOT/Frameworks" \
        -iframework "$_sdk/System/Library/Frameworks" \
        -iframework "$_sr/System/Library/Frameworks" \
        -iframework "$_sr/System/Library/PrivateFrameworks" \
        -c "$ROOT/CoreServices/SystemUIServer/SystemUIServer.m" \
        -o "$WORK/SystemUIServer-$_carch.o"

    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/SystemUIServer-$_carch.o" \
        -lSystem -lobjc -lpthread \
        -framework Foundation -framework CoreFoundation \
        -framework IOSurface -framework IOKit -framework SkyLight \
        -framework SystemConfiguration -framework CoreWLAN -framework CoreAudio \
        -framework CoreGraphics -framework CoreText -framework CoreUI \
        -o "$WORK/SystemUIServer-$_carch"

    /usr/bin/clang -x c -arch "$_carch" -O2 \
        -isysroot "$_sdk" -mmacosx-version-min=11.0 \
        -I"$ROOT/CoreServices/SystemUIServer" \
        -c "$CTL_SRC" -o "$WORK/vf6a-ctl-$_carch.o"

    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/vf6a-ctl-$_carch.o" -lSystem \
        -o "$WORK/vf6a-ctl-$_carch"

    # Verify lipo -archs & otool -L
    _la=$(lipo -archs "$WORK/SystemUIServer-$_carch")
    [ "$_la" = "$_carch" ] || { echo "FAIL: SystemUIServer arch=$_la want=$_carch" >&2; exit 1; }
    if otool -L "$WORK/SystemUIServer-$_carch" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: forbidden host link in SystemUIServer-$_carch" >&2
        otool -L "$WORK/SystemUIServer-$_carch" >&2
        exit 1
    fi
    for _fw in CoreUI CoreText CoreGraphics SkyLight; do
        if ! otool -L "$WORK/SystemUIServer-$_carch" | grep -q "$_fw.framework"; then
            echo "FAIL: SystemUIServer-$_carch missing required framework $_fw" >&2
            exit 1
        fi
    done

    acquire_buildlock
    mkdir -p "$_sr/System/Library/CoreServices" "$_sr/System/Library/LaunchAgents" "$_sr/usr/local/bin"
    cp -f "$WORK/SystemUIServer-$_carch" "$_sr/System/Library/CoreServices/SystemUIServer"
    chmod 755 "$_sr/System/Library/CoreServices/SystemUIServer"
    cp -f "$ROOT/CoreServices/SystemUIServer/com.apple.SystemUIServer.plist" \
          "$_sr/System/Library/LaunchAgents/com.apple.SystemUIServer.plist"
    cp -f "$WORK/vf6a-ctl-$_carch" "$_sr/usr/local/bin/vf6a-ctl"
    chmod 755 "$_sr/usr/local/bin/vf6a-ctl"
    release_buildlock

    echo "  [$_a] staged SystemUIServer (lipo=$_la, CoreUI+CoreText+CoreGraphics+SkyLight linked, clean otool): PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P7-vf6a: 2/3 [$_arch] building disk image ==="
    acquire_buildlock
    RAW_IMG="$_out/gate.img"
    sh "$ROOT/tools/mkimage.sh" \
        --arch "$_carch" --format real --root "$_sysroot" \
        --boot-args "serial=3" -o "$RAW_IMG" --verify \
        > "$_out/mkimage.log" 2>&1 || {
        echo "FAIL: [$_arch] mkimage failed (see $_out/mkimage.log)" >&2
        tail -n 30 "$_out/mkimage.log" >&2
        exit 1
    }
    release_buildlock

    echo "=== HB-P7-vf6a: 3/3 [$_arch] cold-booting QEMU + QMP Light/Dark Menu Bar & Popover verification ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-vf6a %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P7_TIMEOUT_ARM64:-200}"
        eden_qemu_select arm64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
            -bios "$EDEN_QEMU_FW" \
            -device virtio-gpu-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "if=none,id=esp,format=raw,file=$_out/gate.esp.img" \
            -device virtio-blk-device,drive=esp \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$_out/gate.hfs.img" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -display none -monitor none -no-reboot -serial stdio
    else
        TIMEOUT_S="${P7_TIMEOUT_AMD64:-420}"
        eden_qemu_select amd64 --firmware
        set -- "$EDEN_QEMU_BIN" \
            -M q35 -cpu Penryn -m 2G -accel tcg \
            -vga none -device VGA,xres=1280,yres=800 \
            -device virtio-rng-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$QB" -mon chardev=qmp0,mode=control \
            -drive "file=$_out/gate.esp.img,format=raw,file.locking=off" \
            -drive "file=$_out/gate.hfs.img,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$EDEN_QEMU_FW" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    fi

    /usr/bin/python3 -u - "$_arch" "$_out" "$QB" "$TIMEOUT_S" "${KEEP_PNGS:-}" "$@" << 'PY'
import json, math, os, re, select, struct, subprocess, sys, time, zlib

arch, out, qb, timeout_s, keep_pngs = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
cmd = sys.argv[6:]
is_arm = (arch == "arm64")

serial_f = open(os.path.join(out, "serial.log"), "wb")
qemu_err = open(os.path.join(out, "qemu.err"), "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qemu_err)

qw = os.open(qb + ".in", os.O_RDWR)
qr = os.open(qb + ".out", os.O_RDWR)
qbuf = b""

def qrl():
    global qbuf
    while b"\n" not in qbuf:
        chunk = os.read(qr, 4096)
        if not chunk:
            raise RuntimeError("QMP EOF")
        qbuf += chunk
    line, qbuf = qbuf.split(b"\n", 1)
    return json.loads(line.decode("utf-8", "replace"))

def qcmd(obj):
    os.write(qw, (json.dumps(obj) + "\n").encode("utf-8"))
    while True:
        m = qrl()
        if "return" in m:
            return m["return"]
        if "error" in m:
            raise RuntimeError(f"QMP error: {m['error']}")

qrl()
qcmd({"execute": "qmp_capabilities"})

sbuf = bytearray()
def pump(sec):
    end = time.monotonic() + sec
    while time.monotonic() < end:
        rem = max(0.01, min(0.1, end - time.monotonic()))
        r, _, _ = select.select([proc.stdout], [], [], rem)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            serial_f.write(chunk)
            serial_f.flush()
            sbuf.extend(chunk)

def wait_for(marker, deadline):
    m = marker.encode("utf-8") if isinstance(marker, str) else marker
    while time.monotonic() < deadline:
        if m in sbuf:
            return True
        if proc.poll() is not None:
            return False
        pump(0.15)
    return m in sbuf

def run_cmd(sh_cmd, tag, max_s=45):
    token = f"__DONE_{tag}__"
    pat = re.compile(rf"(?m)^{re.escape(token)}:(\d+)\r*$")
    start = len(sbuf)
    proc.stdin.write(("\x15" + sh_cmd + f"; echo {token}:$?\n").encode("utf-8"))
    proc.stdin.flush()
    dl = time.monotonic() + max_s
    while time.monotonic() < dl:
        tail_s = sbuf[start:].decode("utf-8", "replace")
        m = pat.search(tail_s)
        if m:
            return int(m.group(1)), tail_s
        if proc.poll() is not None:
            return -1, tail_s
        pump(0.15)
    return -2, sbuf[start:].decode("utf-8", "replace")

def load_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    i = 0
    tokens = []
    while len(tokens) < 4:
        while i < len(data) and data[i] in b" \t\r\n":
            i += 1
        if data[i:i+1] == b"#":
            while i < len(data) and data[i:i+1] != b"\n":
                i += 1
            continue
        j = i
        while j < len(data) and data[j] not in b" \t\r\n":
            j += 1
        tokens.append(data[i:j].decode("ascii"))
        i = j
    if tokens[0] != "P6":
        raise RuntimeError(f"Unsupported PPM magic: {tokens[0]}")
    w, h, _ = int(tokens[1]), int(tokens[2]), int(tokens[3])
    i += 1
    rgb = data[i:i + w * h * 3]
    return w, h, rgb

def save_png(path, w, h, rgb):
    def chunk(tag, payload):
        c = tag + payload
        return struct.pack(">I", len(payload)) + c + struct.pack(">I", zlib.crc32(c) & 0xffffffff)
    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y*stride:(y+1)*stride])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)

def screendump_png(tag):
    ppm = os.path.join(out, f"vf6a-{tag}.ppm")
    png = os.path.join(out, f"vf6a-{tag}.png")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm}})
    w, h, rgb = load_ppm(ppm)
    save_png(png, w, h, rgb)
    if keep_pngs:
        os.makedirs(keep_pngs, exist_ok=True)
        save_png(os.path.join(keep_pngs, f"vf6a-{arch}-{tag}.png"), w, h, rgb)
    try:
        os.unlink(ppm)
    except OSError:
        pass
    return w, h, rgb, png

def px_at(rgb, w, x, y):
    o = (y * w + x) * 3
    return rgb[o], rgb[o+1], rgb[o+2]

def region_stats(rgb, w, h, x0, y0, x1, y1):
    x0 = max(0, min(w - 1, x0)); x1 = max(x0 + 1, min(w, x1))
    y0 = max(0, min(h - 1, y0)); y1 = max(y0 + 1, min(h, y1))
    lumas = []
    chromas = []
    bright_cnt = 0
    dark_cnt = 0
    blue_cnt = 0
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = px_at(rgb, w, x, y)
            l = 0.2126 * r + 0.7152 * g + 0.0722 * b
            lumas.append(l)
            chromas.append(max(r, g, b) - min(r, g, b))
            if l >= 170.0: bright_cnt += 1
            if l <= 95.0:  dark_cnt += 1
            if b >= 180 and b > r + 60: blue_cnt += 1
    n = max(1, len(lumas))
    mean_l = sum(lumas) / n
    var_l = sum((v - mean_l) ** 2 for v in lumas) / n
    mean_c = sum(chromas) / n
    return mean_l, math.sqrt(var_l), mean_c, bright_cnt, dark_cnt, blue_cnt

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}] {status} {name}: {detail}")

def qmp_tap(key):
    qcmd({"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": key}]}})
    time.sleep(0.06 if is_arm else 0.14)

try:
    boot_dl = time.monotonic() + (90 if is_arm else 260)
    ok = wait_for("login:", boot_dl) or wait_for("sh-", time.monotonic() + 10)
    check("BOOT_TO_SHELL", ok, "reached login/shell prompt")
    if not ok:
        raise RuntimeError("Failed to boot to login/shell")

    if b"login:" in sbuf:
        proc.stdin.write(b"root\n")
        proc.stdin.flush()
        wait_for("# ", time.monotonic() + 25)
    proc.stdin.write(b"exec /bin/sh\n")
    proc.stdin.flush()
    pump(0.4 if is_arm else 1.0)

    # Dismiss loginwindow so desktop session & Menu Bar are active
    if wait_for("LOGINWINDOW: login screen ready", time.monotonic() + (25 if is_arm else 80)):
        if b"LOGINWINDOW: desktop session ready" not in sbuf:
            pump(0.4 if is_arm else 1.2)
            for ch in "edenpass":
                qmp_tap(ch)
            pump(0.3 if is_arm else 0.8)
            qmp_tap("ret")
            if not wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + (12 if is_arm else 25)):
                qmp_tap("ret")
                wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + (20 if is_arm else 65))
            pump(1.2 if is_arm else 3.0)

    # Ensure SkyLightServer & SystemUIServer are live
    cmd_tmo = 35 if is_arm else 90
    rc, txt = run_cmd(
        "ps -axo pid,comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/sky.log 2>&1 & sleep 2); "
        "ps -axo pid,comm | grep -q '[S]ystemUIServer' || (/System/Library/CoreServices/SystemUIServer >/tmp/sui.log 2>&1 & sleep 2); "
        "i=0; while [ $i -lt 30 ] && [ ! -f /tmp/systemuiserver.ready ]; do sleep 1; i=$((i+1)); done; "
        "cat /tmp/systemuiserver.ready 2>/dev/null || true",
        "wait_sui", cmd_tmo)
    check("SYSTEMUISERVER_LIVE", rc == 0 and "ready=1" in txt, f"rc={rc}")

    # Log gfx init status (has_ct, has_cui) from /tmp/sui.log if present
    _, sui_log = run_cmd("cat /tmp/sui.log 2>/dev/null | head -n 10 || true", "sui_log", 15 if is_arm else 45)
    if "gfx init" in sui_log:
        for line in sui_log.splitlines():
            if "gfx init" in line or "ready pid=" in line:
                print(f"  [{arch}] INFO {line.strip()}")

    settle = 0.6 if is_arm else 2.0

    # 1. Light mode + open Edit dropdown menu (idx 3 = Edit, fallback to 2 = File)
    run_cmd("/usr/local/bin/vf6a-ctl theme light && /usr/local/bin/vf6a-ctl open-menu 3 || /usr/local/bin/vf6a-ctl open-menu 2", "light_dd", cmd_tmo)
    rc_st, st_ld = run_cmd("/usr/local/bin/vf6a-ctl status", "st_ld", cmd_tmo)
    pump(settle)
    w_ld, h_ld, rgb_ld, png_ld = screendump_png("light-dropdown")

    # Parse menu rect & strip_x
    m_st = re.search(r"SUI_STATUS dark=(\d+) strip_x=(\d+) strip_w=(\d+) pop=(\d+) menu_idx=(-?\d+) menu_rect=(\d+),(\d+),(\d+),(\d+)", st_ld)
    strip_x = int(m_st.group(2)) if m_st else max(0, w_ld - 540)
    strip_w = int(m_st.group(3)) if m_st else 540
    mx = int(m_st.group(6)) if m_st else 80
    my = int(m_st.group(7)) if m_st else 28
    mw = int(m_st.group(8)) if m_st else 228
    mh = int(m_st.group(9)) if m_st else 160

    # 2. Light mode + open Sound popover (kind=1)
    run_cmd("/usr/local/bin/vf6a-ctl open-popover 1", "light_pop", cmd_tmo)
    pump(settle)
    w_lp, h_lp, rgb_lp, png_lp = screendump_png("light-popover")

    # 3. Dark mode + open Edit dropdown menu
    run_cmd("/usr/local/bin/vf6a-ctl dismiss; /usr/local/bin/vf6a-ctl theme dark", "dark_theme", cmd_tmo)
    pump(settle)
    run_cmd("/usr/local/bin/vf6a-ctl open-menu 3 || /usr/local/bin/vf6a-ctl open-menu 2", "dark_dd", cmd_tmo)
    pump(settle)
    w_dd, h_dd, rgb_dd, png_dd = screendump_png("dark-dropdown")

    # 4. Dark mode + open Sound popover
    run_cmd("/usr/local/bin/vf6a-ctl open-popover 1", "dark_pop", cmd_tmo)
    pump(settle)
    w_dp, h_dp, rgb_dp, png_dp = screendump_png("dark-popover")

    # Restore Light mode and dismiss cleanly
    run_cmd("/usr/local/bin/vf6a-ctl dismiss && /usr/local/bin/vf6a-ctl theme light", "restore", cmd_tmo)

    print(f"  [{arch}] Captured 4 PNGs ({w_ld}x{h_ld}): {png_ld}, {png_lp}, {png_dd}, {png_dp}")

    # --- Quantitative Checks ---
    # 1. Menu Bar Light vs Dark luma delta + translucent backdrop chroma/variance
    mb_l_luma, mb_l_std, mb_l_ch, _, _, _ = region_stats(rgb_ld, w_ld, h_ld, 420, 4, 680, 21)
    mb_d_luma, mb_d_std, mb_d_ch, _, _, _ = region_stats(rgb_dd, w_dd, h_dd, 420, 4, 680, 21)
    check("MENUBAR_LIGHT_VS_DARK_LUMA_DELTA",
          (mb_l_luma - mb_d_luma) >= 45.0 and mb_l_luma >= 120.0 and mb_d_luma <= 110.0,
          f"light={mb_l_luma:.1f} dark={mb_d_luma:.1f} delta={mb_l_luma - mb_d_luma:.1f}")
    check("MENUBAR_TRANSLUCENT_BACKDROP",
          mb_l_ch >= 5.0 or mb_l_std >= 1.5,
          f"light_chroma={mb_l_ch:.1f} light_std={mb_l_std:.2f} dark_chroma={mb_d_ch:.1f}")

    # 2. Right-side status icons AND clock legibility independently in Dark & Light modes
    sx0 = max(0, strip_x + strip_w - 230)
    clock_x0 = max(sx0 + 60, strip_x + strip_w - 115)
    sx1 = min(w_dd, strip_x + strip_w - 6)
    _, _, _, d_bright, _, _       = region_stats(rgb_dd, w_dd, h_dd, sx0, 3, sx1, 23)
    _, _, _, _, l_dark, _         = region_stats(rgb_ld, w_ld, h_ld, sx0, 3, sx1, 23)
    _, _, _, d_icon_bright, _, _  = region_stats(rgb_dd, w_dd, h_dd, sx0, 3, clock_x0, 23)
    _, _, _, d_clock_bright, _, _ = region_stats(rgb_dd, w_dd, h_dd, clock_x0, 3, sx1, 23)
    _, _, _, _, l_icon_dark, _    = region_stats(rgb_ld, w_ld, h_ld, sx0, 3, clock_x0, 23)
    _, _, _, _, l_clock_dark, _   = region_stats(rgb_ld, w_ld, h_ld, clock_x0, 3, sx1, 23)
    check("DARK_STATUS_ICONS_LEGIBLE", d_bright >= 120 and d_icon_bright >= 45,
          f"total_bright={d_bright} icons_bright={d_icon_bright} in [{sx0}..{clock_x0}, 3..23]")
    check("DARK_CLOCK_TEXT_LEGIBLE", d_clock_bright >= 45,
          f"clock_bright(luma>=170)={d_clock_bright} in [{clock_x0}..{sx1}, 3..23]")
    check("LIGHT_STATUS_ICONS_LEGIBLE", l_dark >= 120 and l_icon_dark >= 45 and l_clock_dark >= 45,
          f"total_dark={l_dark} icons_dark={l_icon_dark} clock_dark={l_clock_dark}")

    # 3. Dropdown menu Light vs Dark frosted glass delta, vibrancy, and macOS blue highlight pill
    dd_l_luma, dd_l_std, dd_l_ch, _, _, dd_l_blue = region_stats(rgb_ld, w_ld, h_ld, mx + 12, my + 8, mx + mw - 12, my + mh - 8)
    dd_d_luma, dd_d_std, dd_d_ch, _, _, dd_d_blue = region_stats(rgb_dd, w_dd, h_dd, mx + 12, my + 8, mx + mw - 12, my + mh - 8)
    check("DROPDOWN_LIGHT_VS_DARK_GLASS",
          (dd_l_luma - dd_d_luma) >= 40.0 and (dd_l_ch >= 4.0 or dd_l_std >= 3.0),
          f"light={dd_l_luma:.1f} dark={dd_d_luma:.1f} delta={dd_l_luma - dd_d_luma:.1f} ch={dd_l_ch:.1f}")
    check("DROPDOWN_BLUE_HIGHLIGHT_PILL",
          dd_l_blue >= 100 and dd_d_blue >= 100,
          f"light_blue_px={dd_l_blue} dark_blue_px={dd_d_blue}")

    # 4. Sound popover Light vs Dark frosted glass delta & blue slider accent
    px0 = max(0, w_lp - 268 - 30)
    px1 = min(w_lp, w_lp - 12)
    py0, py1 = 36, 208
    pop_l_luma, _, pop_l_ch, _, _, pop_l_blue = region_stats(rgb_lp, w_lp, h_lp, px0, py0, px1, py1)
    pop_d_luma, _, pop_d_ch, _, _, pop_d_blue = region_stats(rgb_dp, w_dp, h_dp, px0, py0, px1, py1)
    check("POPOVER_LIGHT_VS_DARK_GLASS",
          (pop_l_luma - pop_d_luma) >= 40.0,
          f"light={pop_l_luma:.1f} dark={pop_d_luma:.1f} delta={pop_l_luma - pop_d_luma:.1f}")
    check("POPOVER_BLUE_SLIDER_ACCENT",
          pop_l_blue >= 80 and pop_d_blue >= 80,
          f"light_blue_px={pop_l_blue} dark_blue_px={pop_d_blue}")

    # 5. Zero panics & zero ReportCrash corpses
    rc, crash_txt = run_cmd("N=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -iE 'SystemUIServer|SkyLight|vf6a' | wc -l | tr -d ' '); printf '\\nCRASH_COUNT=%s\\n' \"$N\"", "crashes", 30 if is_arm else 60)
    has_panic = (b"panic(" in sbuf) or (b"Kernel Panic" in sbuf) or (b"Kernel panic" in sbuf)
    m_cr = re.search(r"CRASH_COUNT=(\d+)", crash_txt)
    crash_n = int(m_cr.group(1)) if m_cr else -1
    check("ZERO_PANICS", not has_panic, "0 kernel panics in serial log")
    check("ZERO_CRASHES", crash_n == 0, f"crash_count={crash_n}")

finally:
    try:
        qcmd({"execute": "quit"})
    except Exception:
        pass
    try:
        proc.wait(timeout=5)
    except Exception:
        proc.kill()
    os.close(qw)
    os.close(qr)
    serial_f.close()
    qemu_err.close()

print(f"=== HB-P7-vf6a [{arch}]: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'} ===")
sys.exit(0 if fails == 0 else 1)
PY
    release_bootslot
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "=== HB-P7-vf6a-menubar-visual-gate ($ARCH_MODE): FAILS=0 PASS ==="
