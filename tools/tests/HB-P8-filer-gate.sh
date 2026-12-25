#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P8-filer-gate.sh -- Dual-arch (arm64 HVF 2x Retina + amd64 TCG)
# functional + live Light/Dark visual verification gate for P8-T1: Filer.app.
#
# Usage:
#   bash tools/tests/HB-P8-filer-gate.sh [--arch arm64|amd64|both] [--keep-pngs DIR] [--out DIR]

set -euo pipefail

for _p in /usr/local/bin /opt/homebrew/bin; do
    [ -d "$_p" ] && PATH="$_p:$PATH"
done
export PATH
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
cd "$ROOT"

ARCH="both"
OUT="$ROOT/out/hb-p8-filer-gate"
KEEP_PNGS=""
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

BUILD="$(CDPATH= cd -- "$ROOT/../build" && pwd -P)"
COORD="$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)"
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
APPLE_SDK="$(xcrun --sdk macosx --show-sdk-path)"
find_edk2() {
    local qbin="$1" fname="$2" override="${3:-}"
    if [ -n "$override" ] && [ -r "$override" ]; then
        echo "$override"
        return 0
    fi
    local qdir=""
    [ -n "$qbin" ] && qdir="$(dirname -- "$qbin")"
    local cand
    for cand in \
        "${qdir:+$qdir/../share/qemu/$fname}" \
        "/usr/local/share/qemu/$fname" \
        "/usr/share/qemu/$fname" \
        "/usr/share/edk2/aarch64/$fname" \
        "/usr/share/edk2/ovmf/$fname"; do
        if [ -n "$cand" ] && [ -r "$cand" ]; then
            echo "$cand"
            return 0
        fi
    done
    return 1
}

SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
QEMU_ARM64="$(command -v qemu-system-aarch64 2>/dev/null || true)"
QEMU_AMD64="$(command -v qemu-system-x86_64 2>/dev/null || true)"
FW_ARM64="$(find_edk2 "$QEMU_ARM64" edk2-aarch64-code.fd "${LADDER_FW:-}" || true)"
FW_AMD64="$(find_edk2 "$QEMU_AMD64" edk2-x86_64-code.fd "${OVMF_CODE:-}" || true)"
ARM64_TIMEOUT="${FILER_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${FILER_AMD64_TIMEOUT:-600}"
FILER_DIR="$ROOT/CoreServices/Filer"

mkdir -p "$OUT"
OUT="$(CDPATH= cd -- "$OUT" && pwd -P)"
if [ -n "$KEEP_PNGS" ]; then
    mkdir -p "$KEEP_PNGS"
    KEEP_PNGS="$(CDPATH= cd -- "$KEEP_PNGS" && pwd -P)"
fi

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o
        o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P8-filer %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2 3 4 5 6 7 8}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P8-filer %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

verify_arch_and_otool() {
    local bin="$1" arch_tag="$2"
    sh "$ROOT/tools/fleet/verify-bin.sh" "$arch_tag" "$bin"
}

write_driver_source() {
    local src="$1"
    cat > "$src" <<'OBJC'
// SPDX-License-Identifier: MPL-2.0
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef int (*SLSMainConnectionIDFn)(void);
typedef int (*SLSSetAppearanceModeFn)(int, int);
typedef int (*SLSSetDisplayBackingScaleFactorFn)(unsigned int, double);

static void *resolve_sl(const char *name) {
    void *h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight", RTLD_LAZY);
    if (!h) h = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    if (!h) h = dlopen("/System/Library/Frameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
    return h ? dlsym(h, name) : NULL;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--scale2x") == 0) {
                SLSSetDisplayBackingScaleFactorFn fn = (SLSSetDisplayBackingScaleFactorFn)resolve_sl("SLSSetDisplayBackingScaleFactor");
                if (fn) {
                    int rc = fn(0, 2.0);
                    printf("FILER_DRIVER_SCALE2X rc=%d\n", rc);
                }
            } else if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) {
                const char *mode = argv[++i];
                BOOL dark = (strcasecmp(mode, "dark") == 0);
                CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"),
                                      dark ? CFSTR("Dark") : NULL,
                                      kCFPreferencesAnyApplication,
                                      kCFPreferencesCurrentUser,
                                      kCFPreferencesAnyHost);
                CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                                         kCFPreferencesCurrentUser,
                                         kCFPreferencesAnyHost);
                SLSMainConnectionIDFn mainFn = (SLSMainConnectionIDFn)resolve_sl("SLSMainConnectionID");
                SLSSetAppearanceModeFn appFn = (SLSSetAppearanceModeFn)resolve_sl("SLSSetAppearanceMode");
                if (mainFn && appFn) {
                    int cid = mainFn();
                    if (cid != 0) appFn(cid, dark ? 1 : 0);
                }
                [[NSDistributedNotificationCenter defaultCenter]
                    postNotificationName:@"AppleInterfaceThemeChangedNotification"
                                  object:nil
                                userInfo:@{ @"AppleInterfaceStyle": dark ? @"Dark" : @"Light" }
                      deliverImmediately:YES];
                printf("FILER_DRIVER_THEME=%s\n", dark ? "dark" : "light");
            } else if (strcmp(argv[i], "--ctl") == 0 && i + 1 < argc) {
                NSString *action = [NSString stringWithUTF8String:argv[++i]];
                NSString *arg = @"";
                if (i + 1 < argc && strncmp(argv[i + 1], "--", 2) != 0) {
                    arg = [NSString stringWithUTF8String:argv[++i]];
                }
                [[NSDistributedNotificationCenter defaultCenter]
                    postNotificationName:@"com.edenos.Filer.Control"
                                  object:nil
                                userInfo:@{ @"action": action, @"arg": arg }
                      deliverImmediately:YES];
                printf("FILER_DRIVER_CTL=%s:%s\n", action.UTF8String, arg.UTF8String);
            }
        }
        fflush(stdout);
        usleep(250000);
    }
    return 0;
}
OBJC
}

stage_for_arch() {
    local arch_tag="$1" clang_arch="$2" sysroot="$3" dir="$4"
    make -C "$FILER_DIR" "BUILD_ROOT=$BUILD" "ARCH=$arch_tag" "SYSROOT_DIR=$sysroot" stage-arch > "$dir/stage.log" 2>&1

    local driver_src="$dir/HB-P8-filer-driver.m"
    write_driver_source "$driver_src"
    mkdir -p "$sysroot/usr/local/bin"
    local driver_bin="$sysroot/usr/local/bin/HB-P8-filer-driver"
    local extra_flags=()
    if [ "$arch_tag" = "amd64" ]; then
        extra_flags=(-march=penryn -mno-avx -mno-avx2 -mno-fma)
    fi
    /usr/bin/clang -arch "$clang_arch" "${extra_flags[@]}" -O2 -fobjc-arc -Wall -Wextra \
        -mmacosx-version-min=11.0 -isysroot "$APPLE_SDK" \
        "$driver_src" -framework Foundation -framework CoreFoundation \
        -o "$driver_bin" > "$dir/build-driver.log" 2>&1
    chmod 755 "$driver_bin"

    local staged_app="$sysroot/System/Library/CoreServices/Filer.app/Contents/MacOS/Filer"
    verify_arch_and_otool "$staged_app" "$arch_tag"
    verify_arch_and_otool "$driver_bin" "$arch_tag"
}

run_qemu_gate() {
    local arch_tag="$1" dir="$2" timeout_s="$3" use_scale2x="$4"
    shift 4
    local qb="$dir/qmp"
    rm -f "${qb}.in" "${qb}.out"
    mkfifo "${qb}.in" "${qb}.out"

    local py_rc=0
    /usr/bin/python3 -u - "$arch_tag" "$dir" "$qb" "$timeout_s" "$use_scale2x" "$@" <<'PY' || py_rc=$?
import json, math, os, re, select, struct, subprocess, sys, time, zlib

arch, out, qb, timeout_s, use_scale2x = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), (sys.argv[5] == "1")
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

def send_text(text):
    delay = 0.08 if is_arm else 0.18
    for ch in text:
        qcmd({"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": ch}]}})
        time.sleep(delay)
    qcmd({"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": "ret"}]}})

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

def run_cmd(sh_cmd, tag, max_s=60):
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
    assert tokens[0] == "P6", f"Unsupported PPM magic: {tokens[0]}"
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
    ppm = os.path.join(out, f"filer-{tag}.ppm")
    png = os.path.join(out, f"filer-{tag}.png")
    qcmd({"execute": "screendump", "arguments": {"filename": ppm}})
    for _ in range(40):
        if os.path.exists(ppm) and os.path.getsize(ppm) > 64:
            break
        time.sleep(0.1)
    w, h, rgb = load_ppm(ppm)
    save_png(png, w, h, rgb)
    try:
        os.unlink(ppm)
    except OSError:
        pass
    return w, h, rgb, png

def rect_stats(rgb, w, h, x0f, y0f, x1f, y1f, step=2):
    x0 = max(0, min(w - 1, int(w * x0f)))
    x1 = max(x0 + 1, min(w, int(w * x1f)))
    y0 = max(0, min(h - 1, int(h * y0f)))
    y1 = max(y0 + 1, min(h, int(h * y1f)))
    lumas = []
    chromas = []
    buckets = set()
    for y in range(y0, y1, step):
        row_off = y * w * 3
        for x in range(x0, x1, step):
            o = row_off + x * 3
            r, g, b = rgb[o], rgb[o+1], rgb[o+2]
            l = 0.2126 * r + 0.7152 * g + 0.0722 * b
            lumas.append(l)
            chromas.append(max(r, g, b) - min(r, g, b))
            buckets.add((r >> 3, g >> 3, b >> 3))
    n = max(1, len(lumas))
    mean_l = sum(lumas) / n
    std_l = math.sqrt(sum((v - mean_l) ** 2 for v in lumas) / n)
    mean_ch = sum(chromas) / n
    return mean_l, std_l, mean_ch, len(buckets)

def rect_diff_ratio(rgb1, rgb2, w, h, x0f, y0f, x1f, y1f, step=3):
    x0 = max(0, min(w - 1, int(w * x0f)))
    x1 = max(x0 + 1, min(w, int(w * x1f)))
    y0 = max(0, min(h - 1, int(h * y0f)))
    y1 = max(y0 + 1, min(h, int(h * y1f)))
    total = 0
    diff = 0
    for y in range(y0, y1, step):
        row_off = y * w * 3
        for x in range(x0, x1, step):
            o = row_off + x * 3
            total += 1
            if (abs(rgb1[o] - rgb2[o]) + abs(rgb1[o+1] - rgb2[o+1]) + abs(rgb1[o+2] - rgb2[o+2])) > 24:
                diff += 1
    return diff / max(1, total)

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}] {status} {name}: {detail}")

try:
    boot_dl = time.monotonic() + (100 if is_arm else 300)
    ok = wait_for("login:", boot_dl) or wait_for("sh-", time.monotonic() + 10)
    check("BOOT_TO_SHELL", ok, "reached login/shell prompt")
    if not ok:
        raise RuntimeError("Failed to boot to login/shell")

    if b"login:" in sbuf:
        proc.stdin.write(b"root\n")
        proc.stdin.flush()
        wait_for("# ", time.monotonic() + 25)
    proc.stdin.write(b"exec /bin/sh\nexport HOME=/var/root\n")
    proc.stdin.flush()
    pump(0.5 if is_arm else 1.2)

    cmd_tmo = 45 if is_arm else 120
    # Wait for desktop session ready; log in as eden/edenpass if login screen appears
    login_dl = time.monotonic() + (35 if is_arm else 240)
    while time.monotonic() < login_dl:
        if b"LOGINWINDOW: desktop session ready" in sbuf:
            break
        if b"LOGINWINDOW: login screen ready" in sbuf:
            for attempt in range(3):
                pump(1.2 if is_arm else 4.0)
                send_text("edenpass")
                if wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + (25 if is_arm else 90)):
                    break
                pump(1.5 if is_arm else 4.0)
            break
        pump(0.25)

    run_cmd(
        "export HOME=/var/root; "
        "i=0; while [ $i -lt 30 ] && [ ! -f /tmp/systemuiserver.ready ]; do sleep 0.5 2>/dev/null || sleep 1; i=$((i+1)); done; "
        "ps -axo pid,comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 & sleep 2); "
        "rm -rf /var/root/Downloads; " \
        "mkdir -p /var/root/Desktop /var/root/Documents /var/root/.Trash; "
        "mkdir -p /var/root/Documents/EdenOS /var/root/Documents/Projects /var/root/Documents/Design; "
        "printf 'EdenOS Native File Manager\\n' > /var/root/Documents/README.md; "
        "printf 'Phase 8 architecture notes\\n' > /var/root/Documents/Architecture.txt; "
        "dd if=/dev/zero of=/var/root/Documents/EdenInstaller.pkg bs=1024 count=64 2>/dev/null; "
        "dd if=/dev/zero of=/var/root/Documents/ReleaseImage.dmg bs=1024 count=128 2>/dev/null; "
        "dd if=/dev/zero of=/var/root/Documents/Backup.zip bs=1024 count=32 2>/dev/null; "
        "sleep 1",
        "wait_desktop_and_seed", cmd_tmo)

    # 1. Automated File Operations & UI Invariants Self-Test
    selftest_tmo = 60 if is_arm else 360
    rc_st, st_out = run_cmd(
        "export HOME=/var/root; "
        "/System/Library/CoreServices/Filer.app/Contents/MacOS/Filer --self-test 2>/tmp/filer-selftest.err",
        "filer_selftest", selftest_tmo)
    check("FILE_OPS_SELFTEST",
          rc_st == 0 and "FILER_SELFTEST_RESULT=PASS FAILS=0" in st_out,
          f"rc={rc_st} " + ("all selftests PASS" if "FILER_SELFTEST_RESULT=PASS FAILS=0" in st_out else st_out[-320:].replace("\n", " ")))
    for marker in (
        "FILER_SELFTEST_ZOOM_WORKAREA=PASS",
        "FILER_SELFTEST_FILTER_CLEAR=PASS",
        "FILER_SELFTEST_NEW_WINDOW_ROWS=PASS",
        "FILER_SELFTEST_TOOLBAR_LAYOUT=PASS",
        "FILER_SELFTEST_DARK_GRID_LIST_USR=PASS",
        "FILER_SELFTEST_GRID_LABEL_CLIP=PASS",
        "FILER_SELFTEST_UNFOCUSED_LIGHT_CONTRAST=PASS",
        "FILER_SELFTEST_NEW_WINDOW_CASCADE=PASS",
        "FILER_SELFTEST_CASCADE_OFFSET=PASS",
        "FILER_SELFTEST_CONTEXT_MENU=PASS",
        "FILER_SELFTEST_INSPECTOR_KEYS=PASS",
        "FILER_SELFTEST_ZOOM_REPAINT=PASS",
        "FILER_SELFTEST_LIST_HEADER_AND_NAV=PASS",
        "FILER_SELFTEST_LIVE_THEME_SYNC=PASS",
        "FILER_SELFTEST_DARK_INIT_AND_FOCUS=PASS",
        "FILER_SELFTEST_SIDEBAR_RATIO_1X=PASS",
        "FILER_SELFTEST_IDLE_CLICK_FLUSH=PASS",
        "FILER_SELFTEST_ACCEPT_FIRST_MOUSE=PASS",
        "FILER_SELFTEST_UNFOCUSED_THEME_REPAINT=PASS",
        "FILER_SELFTEST_POST_DRAG_SIDEBAR_NAV=PASS",
        "FILER_SELFTEST_THEME_FOCUS_SOAK=PASS",
    ):
        check(marker.split("=")[0], marker in st_out, f"{marker} in selftest output")

    if use_scale2x and (b"fb=2560x" in sbuf):
        run_cmd("/usr/local/bin/HB-P8-filer-driver --scale2x", "scale2x", cmd_tmo)
        pump(0.8)

    # 2. Launch Filer.app in Light Mode on /var/root/Documents
    poll_s     = 1 if is_arm else 3
    launch_max = 45 if is_arm else 140
    launch_tmo = 65 if is_arm else 460
    step_max   = 35 if is_arm else 130
    step_tmo   = 55 if is_arm else 420

    run_cmd("/usr/local/bin/HB-P8-filer-driver --theme light", "theme_light", step_tmo)
    run_cmd(
        "export HOME=/var/root FILER_GATE_READY_MARKER=1; rm -f /tmp/filer-gate.log; "
        "/System/Library/CoreServices/Filer.app/Contents/MacOS/Filer --path /var/root/Documents >/tmp/filer-gate.log 2>&1 & "
        f"i=0; while [ $i -lt {launch_max} ] && ! grep -q 'FILER_LAUNCH_READY=' /tmp/filer-gate.log 2>/dev/null; do sleep {poll_s}; i=$((i+1)); done; "
        "grep 'FILER_LAUNCH_READY=' /tmp/filer-gate.log 2>/dev/null || echo FILER_LAUNCH_TIMEOUT",
        "launch_filer", launch_tmo)

    settle = 2.0 if is_arm else 10.0
    pump(settle + (0.0 if is_arm else 4.0))
    w1, h1, rgb_ll, png_ll = screendump_png("light-list")

    # 3. Toggle to Icon Grid View (Light Mode)
    run_cmd(
        "/usr/local/bin/HB-P8-filer-driver --ctl view grid; "
        f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -c 'FILER_VIEW_READY=grid' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 1 ]; do sleep {poll_s}; i=$((i+1)); done",
        "light_grid", step_tmo)
    pump(settle)
    w2, h2, rgb_lg, png_lg = screendump_png("light-grid")

    # 4. Back to List View + Open Get Info Inspector Panel (Light Mode)
    run_cmd(
        "/usr/local/bin/HB-P8-filer-driver --ctl view list; "
        f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -c 'FILER_VIEW_READY=list' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 1 ]; do sleep {poll_s}; i=$((i+1)); done; "
        "/usr/local/bin/HB-P8-filer-driver --ctl info; "
        f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -c 'FILER_INFO_READY=' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 1 ]; do sleep {poll_s}; i=$((i+1)); done",
        "light_info", step_tmo)
    pump(settle)
    w3, h3, rgb_li, png_li = screendump_png("light-info")

    # 5. Close Get Info, live-toggle Dark Mode, capture Dark List View
    theme_max = 45 if is_arm else 160
    theme_tmo = 65 if is_arm else 520
    run_cmd(
        "/usr/local/bin/HB-P8-filer-driver --ctl close_info; "
        f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -c 'FILER_INFO_CLOSED=1' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 1 ]; do sleep {poll_s}; i=$((i+1)); done",
        "close_info", step_tmo)
    run_cmd(
        "/usr/local/bin/HB-P8-filer-driver --theme dark; "
        f"i=0; while [ $i -lt {theme_max} ] && [ \"$(grep -c 'FILER_THEME_READY=1' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 1 ]; do sleep {poll_s}; i=$((i+1)); done",
        "dark_list", theme_tmo)
    pump(settle + (0.8 if is_arm else 8.0))
    w4, h4, rgb_dl, png_dl = screendump_png("dark-list")

    # 6. Toggle to Icon Grid View (Dark Mode)
    run_cmd(
        "/usr/local/bin/HB-P8-filer-driver --ctl view grid; "
        f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -c 'FILER_VIEW_READY=grid' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 2 ]; do sleep {poll_s}; i=$((i+1)); done",
        "dark_grid", step_tmo)
    pump(settle)
    w5, h5, rgb_dg, png_dg = screendump_png("dark-grid")

    # 7. Back to List View + Open Get Info Inspector Panel (Dark Mode)
    run_cmd(
        "/usr/local/bin/HB-P8-filer-driver --ctl view list; "
        f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -c 'FILER_VIEW_READY=list' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 2 ]; do sleep {poll_s}; i=$((i+1)); done; "
        "/usr/local/bin/HB-P8-filer-driver --ctl info; "
        f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -c 'FILER_INFO_READY=' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 2 ]; do sleep {poll_s}; i=$((i+1)); done",
        "dark_info", step_tmo)
    pump(settle)
    w6, h6, rgb_di, png_di = screendump_png("dark-info")

    # 8. Live P0-LIVE-16 (Dark Grid->List->/->/usr), Filter->Clear, Zoom, New Window & Light Unfocused (arm64 HVF)
    if is_arm:
        run_cmd(
            "/usr/local/bin/HB-P8-filer-driver --ctl close_info; "
            f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -ac 'FILER_INFO_CLOSED=1' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 2 ]; do sleep {poll_s}; i=$((i+1)); done; "
            "/usr/local/bin/HB-P8-filer-driver --ctl navigate /; "
            f"i=0; while [ $i -lt {step_max} ] && ! grep -aq 'FILER_NAV_READY=/$' /tmp/filer-gate.log 2>/dev/null; do sleep {poll_s}; i=$((i+1)); done; "
            "/usr/local/bin/HB-P8-filer-driver --ctl navigate /usr; "
            f"i=0; while [ $i -lt {step_max} ] && ! grep -aq 'FILER_NAV_READY=/usr$' /tmp/filer-gate.log 2>/dev/null; do sleep {poll_s}; i=$((i+1)); done",
            "live_dark_root_usr", step_tmo)
        pump(settle)
        _, _, _, png_usr = screendump_png("dark-usr")

        run_cmd(
            "/usr/local/bin/HB-P8-filer-driver --ctl navigate /var/root/Documents; "
            f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -ac 'FILER_NAV_READY=/var/root/Documents' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 2 ]; do sleep {poll_s}; i=$((i+1)); done; "
            "/usr/local/bin/HB-P8-filer-driver --ctl search Architecture; "
            f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -ac 'FILER_SEARCH_READY=' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 1 ]; do sleep {poll_s}; i=$((i+1)); done; "
            "/usr/local/bin/HB-P8-filer-driver --ctl search ''; "
            f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -ac 'FILER_SEARCH_READY=' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 2 ]; do sleep {poll_s}; i=$((i+1)); done",
            "live_filter_clear", step_tmo)
        pump(settle)
        _, _, _, png_fc = screendump_png("dark-filter-cleared")

        run_cmd(
            "/usr/local/bin/HB-P8-filer-driver --ctl zoom; "
            f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -ac 'FILER_ZOOM_READY=' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 1 ]; do sleep {poll_s}; i=$((i+1)); done",
            "live_zoom", step_tmo)
        pump(settle)
        w_zm, h_zm, rgb_zm, png_zm = screendump_png("dark-zoomed")

        run_cmd(
            "/usr/local/bin/HB-P8-filer-driver --ctl new_window; "
            f"i=0; while [ $i -lt {step_max} ] && [ \"$(grep -ac 'FILER_NEW_WINDOW_READY=' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 1 ]; do sleep {poll_s}; i=$((i+1)); done",
            "live_new_window", step_tmo)
        pump(settle)
        _, _, _, png_nw = screendump_png("dark-new-window")

        # Switch back to Light Mode with two windows open to verify same-transition Dark->Light sync (P1-LIVE-29) & unfocused Light contrast (P2-LIVE-10)
        run_cmd(
            "/usr/local/bin/HB-P8-filer-driver --theme light; "
            f"i=0; while [ $i -lt {theme_max} ] && [ \"$(grep -ac 'FILER_THEME_READY=0' /tmp/filer-gate.log 2>/dev/null || true)\" -lt 2 ]; do sleep {poll_s}; i=$((i+1)); done",
            "light_unfocused", theme_tmo)
        pump(settle)
        w_lu, h_lu, rgb_lu, png_lu = screendump_png("light-unfocused")

        # Fresh Dark-Mode Atlas open without clicking sidebar (P2-LIVE-13)
        run_cmd(
            "for p in $(ps -axo pid,comm | awk '/Filer|Atlas/{print $1}'); do kill -TERM $p 2>/dev/null || true; done; "
            "sleep 1; "
            "/usr/local/bin/HB-P8-filer-driver --theme dark; "
            "export HOME=/var/root FILER_GATE_READY_MARKER=1; rm -f /tmp/filer-fresh-dark.log; "
            "/System/Library/CoreServices/Filer.app/Contents/MacOS/Filer --path /var/root/Documents >/tmp/filer-fresh-dark.log 2>&1 & "
            f"i=0; while [ $i -lt {launch_max} ] && ! grep -q 'FILER_LAUNCH_READY=' /tmp/filer-fresh-dark.log 2>/dev/null; do sleep {poll_s}; i=$((i+1)); done; "
            "grep 'FILER_LAUNCH_READY=' /tmp/filer-fresh-dark.log 2>/dev/null || echo FILER_FRESH_DARK_TIMEOUT",
            "fresh_dark_open", launch_tmo)
        pump(settle)
        w_fd, h_fd, rgb_fd, png_fd = screendump_png("dark-fresh-open")

        # P1-LIVE-59: 5-cycle zoomed Light<->Dark live soak with 0 crashes
        rc_soak, soak_out = run_cmd(
            "/usr/local/bin/HB-P8-filer-driver --ctl zoom; "
            "i=0; while [ $i -lt 5 ]; do "
            "  /usr/local/bin/HB-P8-filer-driver --theme light >/dev/null 2>&1; "
            "  notifyutil -p org.edenos.harmony.themeChanged 2>/dev/null || true; "
            "  sleep 0.4; "
            "  /usr/local/bin/HB-P8-filer-driver --theme dark >/dev/null 2>&1; "
            "  notifyutil -p org.edenos.harmony.themeChanged 2>/dev/null || true; "
            "  sleep 0.4; "
            "  i=$((i+1)); "
            "done; "
            "ps -axo pid,comm | grep -q '[F]iler' && echo SOAK_FILER_ALIVE=1 || echo SOAK_FILER_ALIVE=0",
            "live_theme_soak", step_tmo)
        pump(settle)
        check("LIVE_THEME_FOCUS_SOAK_5CYCLES",
              rc_soak == 0 and "SOAK_FILER_ALIVE=1" in soak_out,
              f"rc={rc_soak} alive={'SOAK_FILER_ALIVE=1' in soak_out}")

    # Clean shutdown + log & crash checks
    rc_log, log_txt = run_cmd(
        "/usr/local/bin/HB-P8-filer-driver --ctl close_info; "
        "/usr/local/bin/HB-P8-filer-driver --theme light; "
        "for p in $(ps -axo pid,comm | awk '/Filer/{print $1}'); do kill -TERM $p 2>/dev/null || true; done; "
        "sleep 1; "
        "echo === FILER_LOG ===; "
        "grep -aE '^(FILER_|[d]yld:|SIGSEGV|EXC_)' /tmp/filer-gate.log 2>/dev/null || true",
        "cleanup_filer", cmd_tmo)
    rc_cr, crash_txt = run_cmd(
        "N=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); "
        "printf '\\nCRASH_COUNT=%s\\n' \"$N\"; "
        "if [ \"$N\" != 0 ]; then "
        "  for f in /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips; do "
        "    [ -f \"$f\" ] && echo === CRASH $f === && head -n 55 \"$f\"; "
        "  done; "
        "fi",
        "crashes", cmd_tmo)

    print(f"  [{arch}] Captured 6 PNGs ({w1}x{h1}):")
    for p in (png_ll, png_lg, png_li, png_dl, png_dg, png_di):
        print(f"    -> {p}")

    # --- Quantitative Checks ---
    for tag, (w, h, rgb) in [
        ("LIGHT_LIST", (w1, h1, rgb_ll)),
        ("LIGHT_GRID", (w2, h2, rgb_lg)),
        ("LIGHT_INFO", (w3, h3, rgb_li)),
        ("DARK_LIST",  (w4, h4, rgb_dl)),
        ("DARK_GRID",  (w5, h5, rgb_dg)),
        ("DARK_INFO",  (w6, h6, rgb_di)),
    ]:
        ml, sl, mc, bk = rect_stats(rgb, w, h, 0.14, 0.12, 0.86, 0.88, step=3)
        check(f"PNG_NONBLANK_{tag}", bk >= 20, f"{w}x{h} mean_luma={ml:.1f} std={sl:.1f} buckets={bk}")

    # Frosted sidebar region (left slice of centered 960x620 window inside 1280x800: x=0.14..0.28, y=0.18..0.82)
    sb_l_luma, sb_l_std, sb_l_ch, _ = rect_stats(rgb_ll, w1, h1, 0.14, 0.18, 0.28, 0.82, step=2)
    sb_d_luma, sb_d_std, sb_d_ch, _ = rect_stats(rgb_dl, w4, h4, 0.14, 0.18, 0.28, 0.82, step=2)
    check("FROSTED_SIDEBAR_TRANSLUCENCY",
          (sb_l_std >= 10.0 or sb_l_ch >= 6.0) and (sb_d_std >= 8.0 or sb_d_ch >= 6.0) and (sb_l_luma > sb_d_luma + 35.0),
          f"light=(L={sb_l_luma:.1f} std={sb_l_std:.1f} ch={sb_l_ch:.1f}) dark=(L={sb_d_luma:.1f} std={sb_d_std:.1f} ch={sb_d_ch:.1f})")

    # Main content area Light vs Dark luminance delta
    dt_l_luma, _, _, _ = rect_stats(rgb_ll, w1, h1, 0.32, 0.22, 0.85, 0.80, step=2)
    dt_d_luma, _, _, _ = rect_stats(rgb_dl, w4, h4, 0.32, 0.22, 0.85, 0.80, step=2)
    check("LIGHT_VS_DARK_LUMINANCE_DELTA",
          dt_l_luma > dt_d_luma + 50.0,
          f"light_luma={dt_l_luma:.1f} dark_luma={dt_d_luma:.1f} delta={dt_l_luma - dt_d_luma:.1f}")

    # List View vs Icon Grid View visual delta
    lg_diff = rect_diff_ratio(rgb_ll, rgb_lg, w1, h1, 0.31, 0.20, 0.86, 0.80, step=3)
    dg_diff = rect_diff_ratio(rgb_dl, rgb_dg, w4, h4, 0.31, 0.20, 0.86, 0.80, step=3)
    check("LIST_VS_GRID_VIEW_TOGGLE",
          lg_diff >= 0.03 and dg_diff >= 0.03,
          f"light_diff={lg_diff*100:.1f}% dark_diff={dg_diff*100:.1f}%")

    # Get Info panel open/close delta
    li_diff = rect_diff_ratio(rgb_ll, rgb_li, w1, h1, 0.50, 0.20, 0.86, 0.78, step=3)
    info_closed = ("FILER_INFO_CLOSED=1" in log_txt)
    check("GET_INFO_OPEN_CLOSE",
          li_diff >= 0.03 and info_closed,
          f"panel_delta={li_diff*100:.1f}% closed_marker={info_closed}")

    if is_arm:
        check("LIVE_DARK_USR_NAV", "FILER_NAV_READY=/usr" in log_txt, "FILER_NAV_READY=/usr logged")
        zm_ml, zm_sl, zm_mc, zm_bk = rect_stats(rgb_zm, w_zm, h_zm, 0.14, 0.14, 0.86, 0.78, step=3)
        zm_vs_dl = rect_diff_ratio(rgb_zm, rgb_dl, w_zm, h_zm, 0.02, 0.10, 0.98, 0.78, step=3)
        check("LIVE_ZOOM_NONBLANK", zm_bk >= 20 and zm_ml < 65.0 and zm_vs_dl >= 0.05,
              f"zoom mean_luma={zm_ml:.1f} std={zm_sl:.1f} buckets={zm_bk} diff_vs_unzoomed={zm_vs_dl*100:.1f}%")
        lu_luma, _, _, lu_bk = rect_stats(rgb_lu, w_lu, h_lu, 0.32, 0.22, 0.85, 0.80, step=2)
        check("LIVE_DARK_TO_LIGHT_SYNC",
              lu_luma > dt_d_luma + 45.0 and lu_bk >= 12,
              f"dark_luma={dt_d_luma:.1f} -> light_luma={lu_luma:.1f} buckets={lu_bk}")
        fd_luma, fd_std, _, fd_bk = rect_stats(rgb_fd, w_fd, h_fd, 0.32, 0.22, 0.85, 0.80, step=2)
        check("LIVE_DARK_FRESH_OPEN_NONBLANK",
              fd_luma < 65.0 and fd_std >= 12.0 and fd_bk >= 12,
              f"fresh_dark mean_luma={fd_luma:.1f} std={fd_std:.1f} buckets={fd_bk}")

    has_dyld = ("dyld:" in log_txt) or ("Symbol not found" in log_txt) or ("Library not loaded" in log_txt)
    has_panic = (b"panic(" in sbuf) or (b"Kernel Panic" in sbuf) or (b"Kernel panic" in sbuf)
    m_cr = re.search(r"CRASH_COUNT=(\d+)", crash_txt)
    crash_n = int(m_cr.group(1)) if m_cr else -1
    check("ZERO_DYLD_ERRORS", not has_dyld, "0 dyld errors")
    check("ZERO_PANICS", not has_panic, "0 kernel panics")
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

print(f"=== HB-P8-filer [{arch}]: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'} ===")
sys.exit(0 if fails == 0 else 1)
PY
    rm -f "${qb}.in" "${qb}.out"
    return "$py_rc"
}

copy_kept_pngs() {
    local arch_tag="$1" dir="$2"
    [ -n "$KEEP_PNGS" ] || return 0
    mkdir -p "$KEEP_PNGS/$arch_tag"
    cp -f "$dir"/filer-*.png "$KEEP_PNGS/$arch_tag/" 2>/dev/null || true
    if [ "$arch_tag" = "arm64" ]; then
        cp -f "$dir"/filer-*.png "$KEEP_PNGS/" 2>/dev/null || true
    fi
}

run_arm64() {
    local dir="$OUT/arm64"; mkdir -p "$dir"
    acquire_buildlock
    stage_for_arch arm64 arm64 "$SYSROOT_ARM64" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$SYSROOT_ARM64" \
        --boot-args "serial=3" -o "$dir/p8-filer.img" --verify > "$dir/mkimage.log" 2>&1 || {
        echo "FAIL: mkimage arm64 (see $dir/mkimage.log)" >&2
        tail -n 25 "$dir/mkimage.log" >&2
        release_buildlock
        return 1
    }
    release_buildlock

    acquire_bootslot
    run_qemu_gate arm64 "$dir" "$ARM64_TIMEOUT" 1 \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -device virtio-gpu-pci,xres=2560,yres=1600 \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-rng-device \
        -chardev "pipe,id=qmp0,path=$dir/qmp" -mon chardev=qmp0,mode=control \
        -drive "if=none,id=esp,format=raw,file=$dir/p8-filer.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/p8-filer.hfs.img" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -snapshot -display none -monitor none -no-reboot -serial stdio
    local rc=$?
    release_bootslot
    copy_kept_pngs arm64 "$dir"
    return "$rc"
}

run_amd64() {
    local dir="$OUT/amd64"; mkdir -p "$dir"
    if [ ! -f "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    acquire_buildlock
    stage_for_arch amd64 x86_64 "$SYSROOT_AMD64" "$dir" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$SYSROOT_AMD64" \
        --boot-args "eden.autologin=1" -o "$dir/p8-filer.img" --verify > "$dir/mkimage.log" 2>&1 || {
        echo "FAIL: mkimage amd64 (see $dir/mkimage.log)" >&2
        tail -n 25 "$dir/mkimage.log" >&2
        release_buildlock
        return 1
    }
    release_buildlock

    acquire_bootslot
    run_qemu_gate amd64 "$dir" "$AMD64_TIMEOUT" 0 \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -vga none -device VGA,xres=1280,yres=800 \
        -device virtio-rng-pci \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-tablet-pci,id=vtab \
        -device virtio-mouse-pci,id=vmouse \
        -chardev "pipe,id=qmp0,path=$dir/qmp" -mon chardev=qmp0,mode=control \
        -drive "file=$dir/p8-filer.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/p8-filer.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    local rc=$?
    release_bootslot
    copy_kept_pngs amd64 "$dir"
    return "$rc"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P8-filer-gate: ARM64 (2x Retina) ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P8-filer-gate: AMD64 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P8-FILER-GATE: PASS ($ARCH, FAILS=0)"
    exit 0
fi
echo "HB-P8-FILER-GATE: FAIL ($ARCH, failed_lanes=$TOTAL_FAILS)"
exit 1
