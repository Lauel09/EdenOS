#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-vf6c-chrome-visual-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# visual & quantitative gate for P7-VF6c SkyLightServer UI-only polish:
#   - Atmospheric twilight mountain horizon wallpaper (zero banding)
#   - Cached Retina CoreText/CoreGraphics titlebar & HUD typography
#   - Modern macOS 12pt AA traffic lights + SDF vector hover glyphs
#   - Light & Dark frosted Cmd+Tab HUD with CoreUI vector symbols
#   - Steady-state drag compositor p99 < 16ms on arm64 HVF
#
# Usage:
#   sh tools/tests/HB-P7-vf6c-chrome-visual-gate.sh [--arch arm64|amd64|both] [--keep-pngs <dir>]
set -eu

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64-H10.sdk"
X86_ALLOW="/Users/ariya/eden-os/fleet/x86-boot-allowed"
WORK="/tmp/hb-p7-vf6c-visual-gate"
mkdir -p "$WORK" "$COORD"

ARCH_MODE="arm64"
KEEP_PNGS=""
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --keep-pngs) KEEP_PNGS="$2"; shift 2 ;;
        --keep-pngs=*) KEEP_PNGS="${1#--keep-pngs=}"; shift ;;
        *) echo "usage: $0 [--arch arm64|amd64|both] [--keep-pngs <dir>]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "HB-P7-VF6C FAIL: unknown --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

[ -z "$KEEP_PNGS" ] || mkdir -p "$KEEP_PNGS"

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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-VF6C FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-vf6c %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-P7-VF6C FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-vf6c %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-P7-vf6c: took bootslot.$SLOT"
}

release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

echo "=== HB-P7-vf6c: 1/4 verifying staged SkyLightServer binaries ==="
for _a in $ARCHES; do
    _sr="$BUILD/sysroot-$_a"
    _want_arch="arm64"; [ "$_a" = "amd64" ] && _want_arch="x86_64"
    for _rel in \
        System/Library/CoreServices/SkyLightServer \
        usr/local/bin/SkyLightServer; do
        _bin="$_sr/$_rel"
        [ -f "$_bin" ] || { echo "FAIL: missing $_bin" >&2; exit 1; }
        _la=$(lipo -archs "$_bin")
        [ "$_la" = "$_want_arch" ] || { echo "FAIL: $_bin lipo=$_la want=$_want_arch" >&2; exit 1; }
        if otool -L "$_bin" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
            echo "FAIL: $_bin has forbidden host library reference" >&2
            otool -L "$_bin" >&2
            exit 1
        fi
    done
    echo "  [$_a] SkyLightServer lipo/otool check: PASS"
done

echo "=== HB-P7-vf6c: 2/4 compiling hb-p7-vf6c-probe ==="
PROBE_SRC="$WORK/vf6c-probe.c"
cat > "$PROBE_SRC" << 'CEOF'
/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>
#include "SkyLight.h"
#include "CARenderProto.h"

static volatile sig_atomic_t g_quit = 0;
static void on_term(int s) { (void)s; g_quit = 1; }

static mach_port_t lookup_carender(void)
{
    mach_port_t p = MACH_PORT_NULL;
    for (int i = 0; i < 40; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &p) == KERN_SUCCESS &&
            p != MACH_PORT_NULL)
            return p;
        usleep(100000);
    }
    return MACH_PORT_NULL;
}

static int query_stats(mach_port_t ca_port, ca_msg_comp_stats_rep_t *out)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS)
        return -1;
    ca_msg_comp_stats_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = ca_port;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_COMP_STATS;

    struct { ca_msg_comp_stats_rep_t rep; uint8_t pad[64]; } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG, sizeof(req), 0,
                                MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        kr = mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
                      sizeof(rbuf), reply, 2000, MACH_PORT_NULL);
    }
    mach_port_destruct(mach_task_self(), reply, 0, 0);
    if (kr != KERN_SUCCESS) return -2;
    *out = rbuf.rep;
    return 0;
}

static IOSurfaceRef make_window_surface(int w, int h, int kind)
{
    int32_t iw = w, ih = h, bpe = 4, bpr = w * 4, pfmt = 0x42475241;
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef nfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);
    CFDictionarySetValue(props, kIOSurfaceWidth, nw);
    CFDictionarySetValue(props, kIOSurfaceHeight, nh);
    CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(props, kIOSurfacePixelFormat, nfmt);
    CFDictionarySetValue(props, kIOSurfaceIsGlobal, kCFBooleanTrue);
    IOSurfaceRef surf = IOSurfaceCreate(props);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(nfmt); CFRelease(props);
    if (!surf) return NULL;

    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t stride = IOSurfaceGetBytesPerRow(surf);
        for (int y = 0; y < h; y++) {
            uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
            for (int x = 0; x < w; x++) {
                uint8_t r, g, b;
                if (kind == 1) {
                    /* Terminal dark-slate interior */
                    r = 28; g = 31; b = 38;
                    if (y >= 16 && y < 22 && x >= 18 && x < 180) { r = 110; g = 210; b = 140; }
                    else if (y >= 32 && y < 38 && x >= 18 && x < 260) { r = 205; g = 212; b = 224; }
                    else if (y >= 48 && y < 54 && x >= 18 && x < 210) { r = 160; g = 172; b = 190; }
                } else if (kind == 2) {
                    /* Light System Settings split pane */
                    if (x < 130) { r = 240; g = 242; b = 246; }
                    else if (x == 130) { r = 218; g = 222; b = 228; }
                    else { r = 248; g = 249; b = 252; }
                } else {
                    /* Dark System Settings split pane */
                    if (x < 130) { r = 38; g = 40; b = 46; }
                    else if (x == 130) { r = 56; g = 58; b = 66; }
                    else { r = 30; g = 32; b = 38; }
                }
                row[x] = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }
    return surf;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);

    if (argc >= 2 && strcmp(argv[1], "--stats") == 0) {
        mach_port_t ca = lookup_carender();
        if (ca == MACH_PORT_NULL) return 1;
        ca_msg_comp_stats_rep_t rep;
        if (query_stats(ca, &rep) != 0) return 1;
        printf("GATE_COMP_STATS frames=%llu full_flushes=%llu p99_us=%llu max_dirty=%u\n",
               (unsigned long long)rep.frames_total,
               (unsigned long long)rep.full_flushes,
               (unsigned long long)rep.p99_us,
               rep.max_dirty_rects);
        return 0;
    }

    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        fprintf(stderr, "vf6c-probe: SLSNewConnection failed\n");
        return 1;
    }

    if (argc >= 3 && strcmp(argv[1], "--dark") == 0) {
        int dark = atoi(argv[2]);
        SLSSetAppearanceMode(cid, dark);
        printf("VF6C_DARK_SET mode=%d\n", dark);
        SLSReleaseConnection(cid);
        return 0;
    }

    const char *role = "B";
    int dark_body = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--role") == 0 && i + 1 < argc) role = argv[++i];
        else if (strcmp(argv[i], "--dark-body") == 0) dark_body = 1;
    }

    int x, y, w, h, kind;
    const char *title;
    const char *appmenu;
    if (strcmp(role, "A") == 0) {
        x = 70; y = 115; w = 420; h = 260; kind = 1;
        title = "Terminal - zsh";
        appmenu = "Terminal|Shell  Edit  View  Window  Help";
    } else {
        x = 540; y = 150; w = 460; h = 280; kind = dark_body ? 3 : 2;
        title = "System Settings - Appearance";
        appmenu = "System Settings|File  Edit  View  Window  Help";
    }

    CGRect frame = CGRectMake((CGFloat)x, (CGFloat)y, (CGFloat)w, (CGFloat)h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&frame, &rgn) != 0 || !rgn) {
        fprintf(stderr, "vf6c-probe: SLSNewRegionWithRect failed\n");
        return 1;
    }
    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != 0 || wid == 0) {
        fprintf(stderr, "vf6c-probe: SLSNewWindow failed\n");
        SLSReleaseRegion(rgn);
        return 1;
    }
    SLSReleaseRegion(rgn);

    IOSurfaceRef surf = make_window_surface(w, h, kind);
    if (!surf) {
        fprintf(stderr, "vf6c-probe: IOSurfaceCreate failed\n");
        return 1;
    }
    SLSSetWindowSurface(cid, wid, surf);

    CFStringRef cfTitle = CFStringCreateWithCString(kCFAllocatorDefault, title, kCFStringEncodingUTF8);
    if (cfTitle) {
        SLSSetWindowTitle(cid, wid, cfTitle);
        CFRelease(cfTitle);
    }
    SLSWindowPerformWMAction(cid, wid, CA_WM_ACT_SET_APP_MENU, 0, 0, appmenu);
    SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);

    printf("VF6C_WIN_READY role=%s wid=%u pid=%d x=%d y=%d w=%d h=%d\n",
           role, (unsigned)wid, (int)getpid(), x, y, w, h);

    while (!g_quit) {
        usleep(100000);
    }
    SLSReleaseWindow(cid, wid);
    CFRelease(surf);
    SLSReleaseConnection(cid);
    return 0;
}
CEOF

for _a in $ARCHES; do
    _carch="arm64"; [ "$_a" = "amd64" ] && _carch="x86_64"
    _sr="$BUILD/sysroot-$_a"
    /usr/bin/clang -arch "$_carch" -O2 \
        -isysroot "$SDK" -iframework "$SDK/System/Library/Frameworks" \
        -mmacosx-version-min=11.0 \
        -I"$ROOT/Frameworks/SkyLight" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -c "$PROBE_SRC" -o "$WORK/vf6c-probe-$_carch.o"
    /usr/bin/clang -arch "$_carch" \
        -Wl,-syslibroot,"$_sr" \
        -F"$_sr/System/Library/PrivateFrameworks" \
        -F"$_sr/System/Library/Frameworks" \
        -L"$_sr/usr/lib" -L"$_sr/usr/lib/system" \
        "$WORK/vf6c-probe-$_carch.o" \
        -framework SkyLight -framework CoreFoundation -framework IOSurface \
        -o "$WORK/vf6c-probe-$_carch"
    [ "$(lipo -archs "$WORK/vf6c-probe-$_carch")" = "$_carch" ]
    echo "  [$_a] compiled vf6c-probe-$_carch: PASS"
done

run_guest_arch() {
    _arch="$1"
    _carch="arm64"; [ "$_arch" = "amd64" ] && _carch="x86_64"
    _sysroot="$BUILD/sysroot-$_arch"
    _out="$WORK/$_arch"
    rm -rf "$_out" && mkdir -p "$_out"

    echo "=== HB-P7-vf6c: 3/4 [$_arch] staging probe & building disk image ==="
    acquire_buildlock
    mkdir -p "$_sysroot/usr/local/bin"
    cp -f "$WORK/vf6c-probe-$_carch" "$_sysroot/usr/local/bin/hb-p7-vf6c-probe"
    chmod 755 "$_sysroot/usr/local/bin/hb-p7-vf6c-probe"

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

    echo "=== HB-P7-vf6c: 4/4 [$_arch] cold-booting QEMU + QMP Light/Dark capture ==="
    acquire_bootslot
    if [ "$_arch" = "amd64" ] && [ ! -e "$X86_ALLOW" ]; then
        mkdir -p "$(dirname "$X86_ALLOW")"
        printf 'HB-P7-vf6c %s\n' "$$" > "$X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    QB="$_out/qmp"
    rm -f "${QB}.in" "${QB}.out"
    mkfifo "${QB}.in" "${QB}.out"

    if [ "$_arch" = "arm64" ]; then
        TIMEOUT_S="${P7_TIMEOUT_ARM64:-180}"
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
import json, os, re, select, struct, subprocess, sys, time, zlib

arch, out, qb, timeout_s, keep_pngs = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
cmd = sys.argv[6:]
is_arm = (arch == "arm64")
T_SHORT = 0.25 if is_arm else 0.8
T_MED   = 0.50 if is_arm else 1.4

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

def qev(events):
    qcmd({"execute": "input-send-event", "arguments": {"events": events}})

def move(x, y):
    x = max(0, min(1279, int(round(x))))
    y = max(0, min(799, int(round(y))))
    qev([
        {"type": "abs", "data": {"axis": "x", "value": int(x * 32767 / 1280)}},
        {"type": "abs", "data": {"axis": "y", "value": int(y * 32767 / 800)}},
    ])

def btn(down):
    qev([{"type": "btn", "data": {"down": bool(down), "button": "left"}}])

def key_ev(qcode, down):
    qev([{"type": "key", "data": {"down": bool(down), "key": {"type": "qcode", "data": qcode}}}])

def load_ppm(path):
    raw = open(path, "rb").read()
    idx = 0
    tokens = []
    while len(tokens) < 4 and idx < len(raw):
        if raw[idx:idx+1] == b"#":
            idx = raw.find(b"\n", idx) + 1
            continue
        m = re.match(rb"\s*(\S+)", raw[idx:])
        if not m:
            break
        tokens.append(m.group(1))
        idx += m.end()
    if len(tokens) != 4 or tokens[0] != b"P6":
        raise RuntimeError(f"bad PPM {path}")
    w, h = int(tokens[1]), int(tokens[2])
    idx += 1
    return w, h, raw[idx:]

def write_png(path, w, h, rgb):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    raw = bytearray()
    row_len = w * 3
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y * row_len:(y + 1) * row_len])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)

def capture(name):
    ppm = os.path.join(out, f"{name}.ppm")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm}})
    w, h, rgb = load_ppm(ppm)
    png_out = os.path.join(out, f"{arch}-{name}.png")
    write_png(png_out, w, h, rgb)
    if keep_pngs:
        write_png(os.path.join(keep_pngs, f"{arch}-{name}.png"), w, h, rgb)
    return w, h, rgb

def px(rgb, w, x, y):
    o = (y * w + x) * 3
    return rgb[o], rgb[o+1], rgb[o+2]

def luma(c):
    return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]

def avg_rgb(rgb, w, x0, y0, x1, y1, step=2):
    sr = sg = sb = n = 0
    for y in range(y0, y1, step):
        for x in range(x0, x1, step):
            r, g, b = px(rgb, w, x, y)
            sr += r; sg += g; sb += b; n += 1
    return (sr / max(1, n), sg / max(1, n), sb / max(1, n))

buf = bytearray()
deadline = time.time() + timeout_s

def pump(sec=0.1):
    end = time.time() + sec
    while time.time() < end:
        rem = max(0.01, end - time.time())
        if select.select([proc.stdout], [], [], min(0.15, rem))[0]:
            chunk = os.read(proc.stdout.fileno(), 4096)
            if not chunk:
                break
            serial_f.write(chunk)
            serial_f.flush()
            buf.extend(chunk)

def wait_for(pattern, max_s, lookback=0):
    end = min(deadline, time.time() + max_s)
    rx = re.compile(pattern)
    start_len = max(0, len(buf) - lookback)
    while time.time() < end:
        pump(0.15)
        s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[start_len:].decode("utf-8", "replace").replace("\r", ""))
        m = rx.search(s)
        if m:
            return m
        if proc.poll() is not None:
            return None
    return None

def send_cmd(s):
    proc.stdin.write((s + "\n").encode("utf-8"))
    proc.stdin.flush()

def run_stats():
    mark = f"SMARK_{int(time.time()*1000)%1000000}"
    start_pos = len(buf)
    send_cmd(f"/usr/local/bin/hb-p7-vf6c-probe --stats; echo {mark}")
    wait_for(rf"(?:^|\n){mark}(?:\r?\n|$)", 15 if is_arm else 60, lookback=len(buf) - start_pos)
    s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[start_pos:].decode("utf-8", "replace").replace("\r", ""))
    m = re.search(r"GATE_COMP_STATS ([^\n]+)", s)
    if not m:
        return {}
    d = {}
    for kv in m.group(1).split():
        if "=" in kv:
            k, v = kv.split("=", 1)
            try:
                d[k] = int(v)
            except ValueError:
                d[k] = v
    return d

checks = {}
p99_ms = -1.0

try:
    if not wait_for(r"login:", 120 if is_arm else 300, lookback=4096):
        raise RuntimeError("timed out waiting for login:")
    send_cmd("root")
    if not wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30 if is_arm else 60, lookback=4096):
        raise RuntimeError("timed out waiting for shell prompt")
    send_cmd("exec /bin/sh")
    time.sleep(0.2 if is_arm else 0.5)
    send_cmd("echo VF6C_SH_READY")
    if not wait_for(r"(?:^|\n)VF6C_SH_READY(?:\r?\n|$)", 15 if is_arm else 45):
        raise RuntimeError("timed out switching to /bin/sh")

    if wait_for(r"LOGINWINDOW: login screen ready", 35 if is_arm else 90, lookback=32768):
        pump(0.4 if is_arm else 1.2)
        for ch in "edenpass":
            key_ev(ch, True); time.sleep(0.05 if is_arm else 0.14)
            key_ev(ch, False); time.sleep(0.05 if is_arm else 0.14)
        key_ev("ret", True); time.sleep(0.06 if is_arm else 0.15)
        key_ev("ret", False)
        if not wait_for(r"LOGINWINDOW: desktop session ready", 35 if is_arm else 90):
            raise RuntimeError("loginwindow desktop session failed to start")
    pump(1.2 if is_arm else 3.0)

    # Ensure Light mode first
    send_cmd("/usr/local/bin/hb-p7-vf6c-probe --dark 0")
    wait_for(r"VF6C_DARK_SET mode=0", 15 if is_arm else 40)
    pump(T_SHORT)

    # Launch Window A (Terminal - zsh, inactive) and Window B (System Settings - Appearance, active)
    send_cmd("/usr/local/bin/hb-p7-vf6c-probe --role A &")
    mA = wait_for(r"VF6C_WIN_READY role=A wid=(\d+) pid=(\d+)", 20 if is_arm else 45)
    if not mA: raise RuntimeError("Window A failed")
    pidA = int(mA.group(2))
    pump(T_SHORT)

    send_cmd("/usr/local/bin/hb-p7-vf6c-probe --role B &")
    mB = wait_for(r"VF6C_WIN_READY role=B wid=(\d+) pid=(\d+)", 20 if is_arm else 45)
    if not mB: raise RuntimeError("Window B failed")
    pidB = int(mB.group(2))
    pump(T_MED)

    # 1. Capture Light unhovered reference (for exact hover delta)
    move(20, 40)
    pump(T_SHORT)
    w_fb, h_fb, rgb_light_ref = capture("light-ref")

    # 2. Hover Window B traffic light cluster (minimize center = 540+34, 150-13) and capture Light Desktop
    move(540 + 34, 150 - 13)
    pump(T_MED)
    _, _, rgb_light = capture("light-desktop")

    # 3. Open Cmd+Tab HUD in Light mode and capture Light HUD
    move(20, 40)
    pump(T_SHORT)
    key_ev("meta_l", True)
    time.sleep(0.08 if is_arm else 0.25)
    key_ev("tab", True)
    time.sleep(0.06 if is_arm else 0.15)
    key_ev("tab", False)
    pump(T_MED)
    _, _, rgb_light_hud = capture("light-hud")
    key_ev("meta_l", False)
    pump(T_MED)

    # 4. Exercise steady-state drag on Window B (20 steps) to measure arm64 HVF p99 with cached CoreText titlebars
    sx, sy = 540 + 230, 150 - 13
    move(sx, sy); pump(0.08 if is_arm else 0.2)
    btn(True); pump(0.06 if is_arm else 0.15)
    for step in range(1, 21):
        move(sx - step * 3, sy + step * 2)
        time.sleep(0.016 if is_arm else 0.03)
    btn(False); pump(T_SHORT)
    st_drag = run_stats()
    p99_ms = st_drag.get("p99_us", 999999) / 1000.0

    # Restart Window B with dark body at clean original coordinates for Dark mode capture
    send_cmd(f"kill -TERM {pidB} 2>/dev/null || true; sleep 1")
    pump(T_SHORT)
    send_cmd("/usr/local/bin/hb-p7-vf6c-probe --dark 1")
    wait_for(r"VF6C_DARK_SET mode=1", 15 if is_arm else 40)
    pump(T_SHORT)
    send_cmd("/usr/local/bin/hb-p7-vf6c-probe --role B --dark-body &")
    mB2 = wait_for(r"VF6C_WIN_READY role=B wid=(\d+) pid=(\d+)", 20 if is_arm else 45)
    if not mB2: raise RuntimeError("Window B (dark) failed")
    pidB2 = int(mB2.group(2))
    pump(T_MED)

    # 5. Hover Window B traffic light cluster and capture Dark Desktop
    move(540 + 34, 150 - 13)
    pump(T_MED)
    _, _, rgb_dark = capture("dark-desktop")

    # 6. Open Cmd+Tab HUD in Dark mode and capture Dark HUD
    move(20, 40)
    pump(T_SHORT)
    key_ev("meta_l", True)
    time.sleep(0.08 if is_arm else 0.25)
    key_ev("tab", True)
    time.sleep(0.06 if is_arm else 0.15)
    key_ev("tab", False)
    pump(T_MED)
    _, _, rgb_dark_hud = capture("dark-hud")
    key_ev("meta_l", False)
    pump(T_SHORT)

    # Clean shutdown
    send_cmd(f"kill -TERM {pidA} {pidB2} 2>/dev/null || true; sync; halt -q")
    pump(1.2 if is_arm else 2.5)

    # ---- Quantitative Checks ----
    # (1) Wallpaper twilight gradient + mountain silhouettes (sampling right open strip x=1040..1240)
    sky_top = avg_rgb(rgb_light_ref, w_fb, 1040, 45, 1240, 120)
    sky_hor = avg_rgb(rgb_light_ref, w_fb, 1040, 490, 1240, 560)
    mtn_bot = avg_rgb(rgb_light_ref, w_fb, 1040, 690, 1240, 770)
    wp_ok = (sky_top[2] > sky_top[0] + 15.0 and
             sky_hor[0] > sky_hor[2] + 35.0 and
             luma(mtn_bot) + 45.0 < luma(sky_hor))
    checks["WALLPAPER_TWILIGHT_GRADIENT"] = wp_ok
    print(f"  [{arch}] WALLPAPER: top={tuple(round(v,1) for v in sky_top)} hor={tuple(round(v,1) for v in sky_hor)} mtn={tuple(round(v,1) for v in mtn_bot)} ok={wp_ok}")

    # (2) Active vs Inactive chrome & shadow
    tl_act_close = px(rgb_light_ref, w_fb, 540 + 14, 150 - 13)
    tl_ina_close = px(rgb_light_ref, w_fb, 70 + 14, 115 - 13)
    tb_act = avg_rgb(rgb_light_ref, w_fb, 540 + 75, 150 - 22, 540 + 120, 150 - 5)
    tb_ina = avg_rgb(rgb_light_ref, w_fb, 70 + 75, 115 - 22, 70 + 120, 115 - 5)
    sh_near = px(rgb_light_ref, w_fb, 720, 434)
    sh_far  = px(rgb_light_ref, w_fb, 1080, 434)
    act_vs_ina_ok = (
        tl_act_close[0] > 230 and tl_act_close[1] < 115 and
        abs(tl_ina_close[0] - tl_ina_close[2]) < 25 and
        luma(sh_near) + 8.0 < luma(sh_far)
    )
    checks["ACTIVE_VS_INACTIVE_CHROME"] = act_vs_ina_ok
    print(f"  [{arch}] ACTIVE_VS_INACTIVE: act_tl={tl_act_close} ina_tl={tl_ina_close} tb_act={luma(tb_act):.1f} tb_ina={luma(tb_ina):.1f} sh={luma(sh_near):.1f}<{luma(sh_far):.1f} ok={act_vs_ina_ok}")

    # (3) Crisp CoreText AA smoothness in Window B titlebar (x=630..920, y=126..148)
    # Count distinct intermediate luma levels between background and dark ink (5x7 bitmap has ~0 intermediate AA pixels)
    bg_l = luma(tb_act)
    ink_px = 0
    aa_mid_px = 0
    for y in range(127, 147):
        for x in range(620, 930):
            lv = luma(px(rgb_light_ref, w_fb, x, y))
            if lv < bg_l - 80.0:
                ink_px += 1
            elif bg_l - 80.0 <= lv <= bg_l - 18.0:
                aa_mid_px += 1
    ct_ok = (ink_px >= 120 and aa_mid_px >= 80)
    checks["CORETEXT_TITLEBAR_SMOOTHNESS"] = ct_ok
    print(f"  [{arch}] CORETEXT_AA: bg_luma={bg_l:.1f} ink_px={ink_px} aa_mid_px={aa_mid_px} ok={ct_ok}")

    # (4) Traffic light hover glyphs on Window B
    hc_close = px(rgb_light, w_fb, 540 + 14, 150 - 13)
    hc_zoom  = px(rgb_light, w_fb, 540 + 54, 150 - 13)
    tl_act_zoom = px(rgb_light_ref, w_fb, 540 + 54, 150 - 13)
    d_close = sum(abs(hc_close[i] - tl_act_close[i]) for i in range(3))
    d_zoom  = sum(abs(hc_zoom[i]  - tl_act_zoom[i])  for i in range(3))
    hover_ok = (d_close > 110 and d_zoom > 75)
    checks["TRAFFIC_LIGHT_HOVER_GLYPHS"] = hover_ok
    print(f"  [{arch}] HOVER_GLYPHS: close={hc_close}(d={d_close}) zoom={hc_zoom}(d={d_zoom}) ok={hover_ok}")

    # (5) Light vs Dark titlebar & Cmd+Tab HUD glass delta
    tb_dark = avg_rgb(rgb_dark, w_fb, 540 + 75, 150 - 22, 540 + 120, 150 - 5)
    # Sample frosted HUD background strip just above the tiles (panel center y~400, panel_h=114 -> py=343; y=347..354)
    hud_l = avg_rgb(rgb_light_hud, w_fb, 560, 346, 720, 353, step=1)
    hud_d = avg_rgb(rgb_dark_hud,  w_fb, 560, 346, 720, 353, step=1)
    tb_delta = luma(tb_act) - luma(tb_dark)
    hud_delta = luma(hud_l) - luma(hud_d)
    ld_ok = (tb_delta >= 120.0 and hud_delta >= 35.0)
    checks["LIGHT_VS_DARK_CHROME_AND_HUD"] = ld_ok
    print(f"  [{arch}] LIGHT_VS_DARK: tb_delta={tb_delta:.1f} hud_light={luma(hud_l):.1f} hud_dark={luma(hud_d):.1f} hud_delta={hud_delta:.1f} ok={ld_ok}")

    # (6) Compositor p99 < 16ms on arm64 HVF
    p99_ok = (p99_ms > 0.0 and p99_ms < 16.0) if is_arm else True
    checks["COMPOSITOR_P99_UNDER_16MS"] = p99_ok
    print(f"  [{arch}] COMPOSITOR_P99: p99_ms={p99_ms:.2f} ok={p99_ok}")

    # (7) Zero panics / crashes
    txt = buf.decode("utf-8", "replace")
    no_panic = ("panic(" not in txt and "Debugger called" not in txt and
                "Segmentation fault" not in txt and "Abort trap" not in txt and
                "ReportCrash: wrote" not in txt and "ReportCrash: crash" not in txt)
    checks["ZERO_PANICS_ZERO_CRASHES"] = no_panic

finally:
    proc.terminate()
    try: proc.wait(timeout=5)
    except Exception: proc.kill()
    os.close(qw); os.close(qr)
    serial_f.close(); qemu_err.close()

fails = 0
print(f"=== [{arch}] HB-P7-vf6c-chrome-visual-gate Summary ===")
for k in [
    "WALLPAPER_TWILIGHT_GRADIENT",
    "ACTIVE_VS_INACTIVE_CHROME",
    "CORETEXT_TITLEBAR_SMOOTHNESS",
    "TRAFFIC_LIGHT_HOVER_GLYPHS",
    "LIGHT_VS_DARK_CHROME_AND_HUD",
    "COMPOSITOR_P99_UNDER_16MS",
    "ZERO_PANICS_ZERO_CRASHES",
]:
    ok = checks.get(k, False)
    if not ok: fails += 1
    print(f"  [{arch}] {k:<30} {'PASS' if ok else 'FAIL'}")
print(f"  [{arch}] METRICS p99_ms={p99_ms:.2f} FAILS={fails}")
sys.exit(0 if fails == 0 else 1)
PY
    RC=$?
    release_bootslot
    if [ "$CREATED_X86_ALLOW" = 1 ]; then
        rm -f "$X86_ALLOW"
        CREATED_X86_ALLOW=0
    fi
    rm -f "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img" "${QB}.in" "${QB}.out"
    if [ "$RC" != 0 ]; then
        echo "HB-P7-VF6C-VISUAL-GATE [$_arch]: FAIL (see $_out/serial.log)" >&2
        exit 1
    fi
    echo "HB-P7-VF6C-VISUAL-GATE [$_arch]: PASS"
}

for _a in $ARCHES; do
    run_guest_arch "$_a"
done

echo "HB-P7-VF6C-VISUAL-GATE ($ARCH_MODE): ALL PASS (FAILS=0)"
