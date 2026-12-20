#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-vf6f-installers-visual-gate.sh -- Dual-arch (arm64 HVF 2x Retina + amd64 TCG)
# visual & live Light/Dark verification gate for P7-VF6f:
# DiskImageMounter.app + Installer.app Visual Overhaul.
#
# Usage:
#   tools/tests/HB-P7-vf6f-installers-visual-gate.sh [--arch arm64|amd64|both] [--out DIR]

set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
cd "$ROOT"

ARCH="both"
OUT="$ROOT/out/hb-p7-vf6f-installers-visual-gate"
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

BUILD="$(CDPATH= cd -- "$ROOT/../build" && pwd -P)"
COORD="$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)"
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
APPLE_SDK="$(xcrun --sdk macosx --show-sdk-path)"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS.sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
ARM64_TIMEOUT="${VF6F_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${VF6F_AMD64_TIMEOUT:-600}"
DMG_DIR="$ROOT/CoreServices/DiskImageMounter"
INST_DIR="$ROOT/CoreServices/Installer"

mkdir -p "$OUT"
OUT="$(CDPATH= cd -- "$OUT" && pwd -P)"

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
    printf 'HB-P7-vf6f-installers %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P7-vf6f-installers %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

verify_arch_and_otool() {
    local bin="$1" want_arch="$2"
    local got_arch
    got_arch="$(lipo -archs "$bin" 2>/dev/null || true)"
    if [ "$got_arch" != "$want_arch" ]; then
        echo "  FAIL  lipo -archs $bin = '$got_arch' (expected '$want_arch')" >&2
        return 1
    fi
    if otool -L "$bin" | tail -n +2 | grep -qE "/opt/homebrew|/usr/local|/Users/"; then
        echo "  FAIL  otool -L $bin references host-local library" >&2
        otool -L "$bin" >&2
        return 1
    fi
    printf "  PASS  lipo/otool %s (%s)\n" "$(basename "$bin")" "$got_arch"
}

write_driver_source() {
    local src="$1"
    cat > "$src" <<'OBJC'
/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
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

static int send_lw_auth(void) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, "/var/run/eden-loginwindow.sock", sizeof(sa.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        close(fd);
        return -1;
    }
    const char *msg = "AUTH edenpass\n";
    ssize_t w = write(fd, msg, strlen(msg));
    (void)w;
    char buf[256];
    ssize_t r = read(fd, buf, sizeof(buf) - 1);
    if (r > 0) {
        buf[r] = '\0';
        printf("VF6F_DRIVER_AUTH=%s", buf);
    }
    close(fd);
    return 0;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--auth") == 0) {
                send_lw_auth();
            } else if (strcmp(argv[i], "--scale2x") == 0) {
                SLSSetDisplayBackingScaleFactorFn fn = (SLSSetDisplayBackingScaleFactorFn)resolve_sl("SLSSetDisplayBackingScaleFactor");
                if (fn) {
                    int rc = fn(0, 2.0);
                    printf("VF6F_DRIVER_SCALE2X rc=%d\n", rc);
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
                printf("VF6F_DRIVER_THEME=%s\n", dark ? "dark" : "light");
            }
        }
        fflush(stdout);
        usleep(250000);
    }
    return 0;
}
OBJC
}

build_fixtures() {
    local arch_tag="$1" fix_dir="$2"
    rm -rf "$fix_dir"
    mkdir -p "$fix_dir/dmg_src/EdenStudio.app/Contents/MacOS" \
             "$fix_dir/dmg_src/EdenStudio.app/Contents/Resources" \
             "$fix_dir/pkg_src/EdenPkgApp.app/Contents/MacOS" \
             "$fix_dir/pkg_src/EdenPkgApp.app/Contents/Resources"

    cat > "$fix_dir/demo.c" <<'EOF'
#include <stdio.h>
int main(void) {
    printf("EDENSTUDIO_OK\n");
    return 0;
}
EOF

    # Build a real Universal (arm64 + x86_64) Mach-O for EdenStudio.app inside the DMG
    "$TC/clang" --target=aarch64-apple-darwin --sysroot="$SDK_ARM64" \
        -mmacos-version-min=10.15 -O2 -fuse-ld="$TC/ld64.lld" \
        "$fix_dir/demo.c" -lSystem -o "$fix_dir/demo_arm64"
    "$TC/clang" --target=x86_64-apple-darwin --sysroot="$SDK_AMD64" \
        -mmacos-version-min=10.15 -O2 -fuse-ld="$TC/ld64.lld" \
        "$fix_dir/demo.c" -lSystem -o "$fix_dir/demo_x86_64"
    /usr/bin/lipo -create "$fix_dir/demo_arm64" "$fix_dir/demo_x86_64" \
        -output "$fix_dir/dmg_src/EdenStudio.app/Contents/MacOS/EdenStudio"
    chmod 0755 "$fix_dir/dmg_src/EdenStudio.app/Contents/MacOS/EdenStudio"

    cat > "$fix_dir/dmg_src/EdenStudio.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key><string>org.edenos.EdenStudio</string>
    <key>CFBundleName</key><string>EdenStudio</string>
    <key>CFBundleExecutable</key><string>EdenStudio</string>
    <key>CFBundleShortVersionString</key><string>2.4.0</string>
    <key>CFBundlePackageType</key><string>APPL</string>
</dict>
</plist>
PLIST

    python3 "$ROOT/tools/image/hfs.py" build \
        --root "$fix_dir/dmg_src" --label "EdenStudio" \
        --partition none --free-mb 1 --hfsplus \
        -o "$fix_dir/EdenStudio.hfs" >/dev/null

    python3 - "$fix_dir/EdenStudio.hfs" "$fix_dir/EdenStudio.dmg" "disk image (Apple_HFS : 1)" <<'PY'
import base64, struct, sys, zlib

hfs_path, dmg_path, part_name = sys.argv[1:4]
raw = open(hfs_path, "rb").read()
rem = len(raw) % 512
if rem:
    raw += b"\x00" * (512 - rem)
total_sectors = len(raw) // 512

chunk_sectors = 256
data_fork = bytearray()
runs = []
sec = 0
while sec < total_sectors:
    cnt = min(chunk_sectors, total_sectors - sec)
    chunk = raw[sec * 512 : (sec + cnt) * 512]
    comp = zlib.compress(chunk, 6)
    runs.append((0x80000005, 0, sec, cnt, len(data_fork), len(comp)))
    data_fork.extend(comp)
    sec += cnt
runs.append((0xFFFFFFFF, 0, total_sectors, 0, len(data_fork), 0))

mish = bytearray(204)
mish[0:4] = b"mish"
struct.pack_into(">I", mish, 4, 1)
struct.pack_into(">Q", mish, 8, 0)
struct.pack_into(">Q", mish, 16, total_sectors)
struct.pack_into(">Q", mish, 24, 0)
struct.pack_into(">I", mish, 32, 0)
struct.pack_into(">I", mish, 36, 0)
struct.pack_into(">I", mish, 200, len(runs))
for rtype, rcomment, s_num, s_cnt, c_off, c_len in runs:
    mish.extend(struct.pack(">IIQQQQ", rtype, rcomment, s_num, s_cnt, c_off, c_len))

b64 = base64.b64encode(bytes(mish)).decode("ascii")
xml = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
    '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n'
    '<plist version="1.0">\n<dict>\n'
    '  <key>resource-fork</key>\n  <dict>\n'
    '    <key>blkx</key>\n    <array>\n      <dict>\n'
    f'        <key>Name</key><string>{part_name}</string>\n'
    '        <key>ID</key><string>0</string>\n'
    f'        <key>Data</key><data>{b64}</data>\n'
    '      </dict>\n    </array>\n  </dict>\n'
    '</dict>\n</plist>\n'
).encode("utf-8")

data_len = len(data_fork)
xml_off = data_len
xml_len = len(xml)

koly = bytearray(512)
koly[0:4] = b"koly"
struct.pack_into(">I", koly, 4, 4)
struct.pack_into(">I", koly, 8, 512)
struct.pack_into(">I", koly, 12, 1)
struct.pack_into(">Q", koly, 24, 0)
struct.pack_into(">Q", koly, 32, data_len)
struct.pack_into(">Q", koly, 216, xml_off)
struct.pack_into(">Q", koly, 224, xml_len)
struct.pack_into(">Q", koly, 492, total_sectors)

with open(dmg_path, "wb") as f:
    f.write(data_fork)
    f.write(xml)
    f.write(koly)
PY

    # Build a real component .pkg fixture via pkgbuild
    if [ "$arch_tag" = "arm64" ]; then
        cp -f "$fix_dir/demo_arm64" "$fix_dir/pkg_src/EdenPkgApp.app/Contents/MacOS/EdenPkgApp"
    else
        cp -f "$fix_dir/demo_x86_64" "$fix_dir/pkg_src/EdenPkgApp.app/Contents/MacOS/EdenPkgApp"
    fi
    chmod 0755 "$fix_dir/pkg_src/EdenPkgApp.app/Contents/MacOS/EdenPkgApp"

    cat > "$fix_dir/pkg_src/EdenPkgApp.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleIdentifier</key><string>org.edenos.EdenPkgApp</string>
    <key>CFBundleName</key><string>EdenPkgApp</string>
    <key>CFBundleExecutable</key><string>EdenPkgApp</string>
    <key>CFBundleShortVersionString</key><string>2.1.0</string>
    <key>CFBundlePackageType</key><string>APPL</string>
</dict>
</plist>
PLIST

    /usr/bin/pkgbuild \
        --root "$fix_dir/pkg_src" \
        --identifier "org.edenos.EdenPkgApp" \
        --version "2.1.0" \
        --install-location "/Applications" \
        "$fix_dir/EdenPkgApp.pkg" >/dev/null
}

stage_for_arch() {
    local arch_tag="$1" clang_arch="$2" sysroot="$3" dir="$4" clone="$5"
    make -C "$DMG_DIR" "stage-$arch_tag" > "$dir/stage-dmg.log" 2>&1
    make -C "$INST_DIR" "stage-$arch_tag" > "$dir/stage-inst.log" 2>&1

    local staged_dmg="$sysroot/System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter"
    local staged_inst="$sysroot/System/Library/CoreServices/Installer.app/Contents/MacOS/Installer"
    verify_arch_and_otool "$staged_dmg" "$clang_arch"
    verify_arch_and_otool "$staged_inst" "$clang_arch"

    local fix_dir="$dir/fixtures"
    build_fixtures "$arch_tag" "$fix_dir"

    rm -rf "$clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"

    local driver_src="$dir/HB-P7-vf6f-driver.m"
    write_driver_source "$driver_src"
    mkdir -p "$clone/usr/local/bin" "$clone/var/tmp/p7-vf6f-fixtures"
    local driver_bin="$clone/usr/local/bin/HB-P7-vf6f-driver"
    /usr/bin/clang -arch "$clang_arch" -O2 -fobjc-arc -Wall -Wextra \
        -mmacosx-version-min=11.0 -isysroot "$APPLE_SDK" \
        "$driver_src" -framework Foundation -framework CoreFoundation \
        -o "$driver_bin" > "$dir/build-driver.log" 2>&1
    chmod 755 "$driver_bin"
    verify_arch_and_otool "$driver_bin" "$clang_arch"

    cp -f "$fix_dir/EdenStudio.dmg" "$clone/var/tmp/p7-vf6f-fixtures/EdenStudio.dmg"
    cp -f "$fix_dir/EdenPkgApp.pkg" "$clone/var/tmp/p7-vf6f-fixtures/EdenPkgApp.pkg"
}

run_qemu_visual() {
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
    for ch in text:
        qcmd({"execute": "send-key", "arguments": {"keys": [{"type": "qcode", "data": ch}]}})
        time.sleep(0.06 if is_arm else 0.14)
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
    ppm = os.path.join(out, f"vf6f-{tag}.ppm")
    png = os.path.join(out, f"vf6f-{tag}.png")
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
    accent_px = 0
    buckets = set()
    for y in range(y0, y1, step):
        row_off = y * w * 3
        for x in range(x0, x1, step):
            o = row_off + x * 3
            r, g, b = rgb[o], rgb[o+1], rgb[o+2]
            l = 0.2126 * r + 0.7152 * g + 0.0722 * b
            lumas.append(l)
            ch = max(r, g, b) - min(r, g, b)
            chromas.append(ch)
            buckets.add((r >> 3, g >> 3, b >> 3))
            if ch >= 45 and (b > r + 25 or r > g + 35 or g > r + 30):
                accent_px += 1
    n = max(1, len(lumas))
    mean_l = sum(lumas) / n
    std_l = math.sqrt(sum((v - mean_l) ** 2 for v in lumas) / n)
    mean_ch = sum(chromas) / n
    return mean_l, std_l, mean_ch, accent_px, len(buckets)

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
    login_dl = time.monotonic() + (35 if is_arm else 110)
    while time.monotonic() < login_dl:
        if b"LOGINWINDOW: desktop session ready" in sbuf:
            break
        if b"LOGINWINDOW: login screen ready" in sbuf:
            pump(0.8 if is_arm else 2.0)
            run_cmd("/usr/local/bin/HB-P7-vf6f-driver --auth", "lw_auth", cmd_tmo)
            if not wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + (25 if is_arm else 90)):
                send_text("edenpass")
                wait_for("LOGINWINDOW: desktop session ready", time.monotonic() + (25 if is_arm else 60))
            break
        pump(0.25)

    run_cmd(
        "export HOME=/var/root; "
        "i=0; while [ $i -lt 30 ] && [ ! -f /tmp/systemuiserver.ready ]; do sleep 0.5 2>/dev/null || sleep 1; i=$((i+1)); done; "
        "ps -axo pid,comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 & sleep 2); "
        "sleep 1",
        "wait_desktop", cmd_tmo)

    if use_scale2x:
        run_cmd("/usr/local/bin/HB-P7-vf6f-driver --scale2x", "scale2x", cmd_tmo)
        pump(0.8)

    def wait_for_window_luma(tag, x0f, y0f, x1f, y1f, want_light, max_s):
        dl = time.monotonic() + max_s
        poll_s = 1.0 if is_arm else 3.0
        settle_s = 1.5 if is_arm else 3.5
        last = None
        while True:
            last = screendump_png(tag)
            w, h, rgb, png = last
            ml, _, _, _, _ = rect_stats(rgb, w, h, x0f, y0f, x1f, y1f, step=4)
            ok_luma = (ml >= 165.0) if want_light else (ml <= 95.0)
            if ok_luma:
                pump(settle_s)
                return screendump_png(tag)
            if time.monotonic() >= dl:
                return last
            pump(poll_s)

    light_wait = 18.0 if is_arm else 90.0
    dark_wait = 15.0 if is_arm else 120.0
    launch_sleep = 4 if is_arm else 8

    # --- 1. DiskImageMounter.app (Light -> live Dark) ---
    run_cmd("/usr/local/bin/HB-P7-vf6f-driver --theme light", "dmg_theme_light", cmd_tmo)
    run_cmd(
        "export HOME=/var/root; "
        "'/System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter' "
        "'/var/tmp/p7-vf6f-fixtures/EdenStudio.dmg' >/tmp/dmg-vf6f.log 2>&1 & "
        f"echo DMGPID=$!; sleep {launch_sleep}",
        "launch_dmg", cmd_tmo)
    w_dl, h_dl, rgb_dmg_l, png_dmg_l = wait_for_window_luma("dmg-light", 0.30, 0.28, 0.70, 0.72, True, light_wait)

    run_cmd("/usr/local/bin/HB-P7-vf6f-driver --theme dark", "dmg_theme_dark", cmd_tmo)
    w_dd, h_dd, rgb_dmg_d, png_dmg_d = wait_for_window_luma("dmg-dark", 0.30, 0.28, 0.70, 0.72, False, dark_wait)
    _, dmg_alive_txt = run_cmd("ps -axo pid,comm | grep -c '[D]iskImageMounter' || true", "dmg_alive_dark", cmd_tmo)
    dmg_alive_dark = any(ln.strip().isdigit() and int(ln.strip()) > 0 for ln in dmg_alive_txt.splitlines())
    check("DMG_ALIVE_IN_DARK", dmg_alive_dark, f"DiskImageMounter running after Dark switch: {dmg_alive_dark}")

    run_cmd(
        "for p in $(ps -axo pid,comm | awk '/DiskImageMounter/{print $1}'); do kill -TERM $p 2>/dev/null || true; done; "
        "sleep 1; rm -rf /Volumes/EdenStudio",
        "stop_dmg", cmd_tmo)

    # --- 2. Installer.app (Light -> live Dark) ---
    run_cmd("/usr/local/bin/HB-P7-vf6f-driver --theme light", "inst_theme_light", cmd_tmo)
    run_cmd(
        "export HOME=/var/root; "
        "'/System/Library/CoreServices/Installer.app/Contents/MacOS/Installer' "
        "'/var/tmp/p7-vf6f-fixtures/EdenPkgApp.pkg' >/tmp/inst-vf6f.log 2>&1 & "
        f"echo INSTPID=$!; sleep {launch_sleep}",
        "launch_inst", cmd_tmo)
    w_il, h_il, rgb_inst_l, png_inst_l = wait_for_window_luma("installer-light", 0.42, 0.25, 0.73, 0.75, True, light_wait)

    run_cmd("/usr/local/bin/HB-P7-vf6f-driver --theme dark", "inst_theme_dark", cmd_tmo)
    w_id, h_id, rgb_inst_d, png_inst_d = wait_for_window_luma("installer-dark", 0.42, 0.25, 0.73, 0.75, False, dark_wait)
    _, inst_alive_txt = run_cmd("ps -axo pid,comm | grep -c '[I]nstaller' || true", "inst_alive_dark", cmd_tmo)
    inst_alive_dark = any(ln.strip().isdigit() and int(ln.strip()) > 0 for ln in inst_alive_txt.splitlines())
    check("INST_ALIVE_IN_DARK", inst_alive_dark, f"Installer running after Dark switch: {inst_alive_dark}")

    run_cmd(
        "/usr/local/bin/HB-P7-vf6f-driver --theme light; "
        "for p in $(ps -axo pid,comm | awk '/Installer/{print $1}'); do kill -TERM $p 2>/dev/null || true; done; "
        "sleep 1",
        "stop_inst", cmd_tmo)

    rc, crash_txt = run_cmd(
        "N=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); "
        "printf '\\nCRASH_COUNT=%s\\n' \"$N\"; "
        "if [ \"$N\" != 0 ]; then "
        "  for f in /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips; do "
        "    [ -f \"$f\" ] && echo === CRASH $f === && head -n 65 \"$f\"; "
        "  done; "
        "  echo === DMG LOG ===; tail -n 30 /tmp/dmg-vf6f.log 2>/dev/null || true; "
        "  echo === INST LOG ===; tail -n 30 /tmp/inst-vf6f.log 2>/dev/null || true; "
        "fi",
        "crashes", cmd_tmo)

    print(f"  [{arch}] Captured 4 PNGs ({w_dl}x{h_dl}):")
    for p in (png_dmg_l, png_dmg_d, png_inst_l, png_inst_d):
        print(f"    -> {p}")

    # --- Quantitative Visual Checks ---
    for tag, (w, h, rgb) in [
        ("DMG_LIGHT",  (w_dl, h_dl, rgb_dmg_l)),
        ("DMG_DARK",   (w_dd, h_dd, rgb_dmg_d)),
        ("INST_LIGHT", (w_il, h_il, rgb_inst_l)),
        ("INST_DARK",  (w_id, h_id, rgb_inst_d)),
    ]:
        ml, sl, mc, acc, bk = rect_stats(rgb, w, h, 0.25, 0.22, 0.75, 0.78, step=3)
        check(f"PNG_NONBLANK_{tag}", bk >= 20, f"{w}x{h} mean_luma={ml:.1f} std={sl:.1f} buckets={bk}")

    # DiskImageMounter centered 560x380 window inside 1280x800 logical frame: x=0.28..0.72, y=0.26..0.74
    dmg_l_luma, dmg_l_std, dmg_l_ch, dmg_l_acc, _ = rect_stats(rgb_dmg_l, w_dl, h_dl, 0.30, 0.28, 0.70, 0.72, step=2)
    dmg_d_luma, dmg_d_std, dmg_d_ch, dmg_d_acc, _ = rect_stats(rgb_dmg_d, w_dd, h_dd, 0.30, 0.28, 0.70, 0.72, step=2)
    check("DMG_FROSTED_AND_THEME_DELTA",
          (dmg_l_std >= 12.0 or dmg_l_ch >= 8.0) and (dmg_d_std >= 10.0 or dmg_d_ch >= 8.0) and (dmg_l_luma > dmg_d_luma + 40.0),
          f"light=(L={dmg_l_luma:.1f} std={dmg_l_std:.1f} ch={dmg_l_ch:.1f}) dark=(L={dmg_d_luma:.1f} std={dmg_d_std:.1f} ch={dmg_d_ch:.1f}) delta={dmg_l_luma - dmg_d_luma:.1f}")

    # Installer centered 620x440 window inside 1280x800 logical frame:
    # Left frosted sidebar: x=0.26..0.39, y=0.24..0.76
    # Right content pane:   x=0.41..0.73, y=0.24..0.76
    isb_l_luma, isb_l_std, isb_l_ch, isb_l_acc, _ = rect_stats(rgb_inst_l, w_il, h_il, 0.27, 0.25, 0.39, 0.75, step=2)
    isb_d_luma, isb_d_std, isb_d_ch, isb_d_acc, _ = rect_stats(rgb_inst_d, w_id, h_id, 0.27, 0.25, 0.39, 0.75, step=2)
    check("INST_FROSTED_SIDEBAR",
          (isb_l_std >= 10.0 or isb_l_ch >= 8.0) and (isb_d_std >= 8.0 or isb_d_ch >= 8.0) and (isb_l_luma > isb_d_luma + 35.0),
          f"light=(L={isb_l_luma:.1f} std={isb_l_std:.1f} ch={isb_l_ch:.1f}) dark=(L={isb_d_luma:.1f} std={isb_d_std:.1f} ch={isb_d_ch:.1f})")

    ict_l_luma, ict_l_std, _, ict_l_acc, _ = rect_stats(rgb_inst_l, w_il, h_il, 0.42, 0.25, 0.73, 0.75, step=2)
    ict_d_luma, ict_d_std, _, ict_d_acc, _ = rect_stats(rgb_inst_d, w_id, h_id, 0.42, 0.25, 0.73, 0.75, step=2)
    check("INST_CONTENT_LIGHT_VS_DARK_DELTA",
          ict_l_luma > ict_d_luma + 50.0,
          f"light_luma={ict_l_luma:.1f} dark_luma={ict_d_luma:.1f} delta={ict_l_luma - ict_d_luma:.1f}")

    check("ACCENT_AND_ICON_CONTRAST",
          dmg_l_acc >= 80 and dmg_d_acc >= 80 and (isb_l_acc + ict_l_acc) >= 80 and (isb_d_acc + ict_d_acc) >= 80,
          f"dmg(L={dmg_l_acc} D={dmg_d_acc}) inst(L={isb_l_acc + ict_l_acc} D={isb_d_acc + ict_d_acc})")

    has_panic = (b"panic(" in sbuf) or (b"Kernel Panic" in sbuf) or (b"Kernel panic" in sbuf)
    m_cr = re.search(r"CRASH_COUNT=(\d+)", crash_txt)
    crash_n = int(m_cr.group(1)) if m_cr else -1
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

print(f"=== HB-P7-vf6f [{arch}]: FAILS={fails} {'PASS' if fails == 0 else 'FAIL'} ===")
sys.exit(0 if fails == 0 else 1)
PY
    rm -f "${qb}.in" "${qb}.out"
    return "$py_rc"
}

run_arm64() {
    local dir="$OUT/arm64"
    local clone="$dir/sysroot-clone"
    mkdir -p "$dir"
    acquire_buildlock
    stage_for_arch arm64 arm64 "$SYSROOT_ARM64" "$dir" "$clone" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --root "$clone" \
        --boot-args "serial=3" -o "$dir/vf6f-installers.img" --verify > "$dir/mkimage.log" 2>&1 || {
        echo "FAIL: mkimage arm64 (see $dir/mkimage.log)" >&2
        tail -n 25 "$dir/mkimage.log" >&2
        release_buildlock
        return 1
    }
    release_buildlock

    acquire_bootslot
    run_qemu_visual arm64 "$dir" "$ARM64_TIMEOUT" 1 \
        qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
        -m 2G -smp 2 -bios "$FW_ARM64" \
        -device virtio-gpu-pci,xres=2560,yres=1600 \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-rng-device \
        -chardev "pipe,id=qmp0,path=$dir/qmp" -mon chardev=qmp0,mode=control \
        -drive "if=none,id=esp,format=raw,file=$dir/vf6f-installers.esp.img" \
        -device virtio-blk-device,drive=esp \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$dir/vf6f-installers.hfs.img" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -snapshot -display none -monitor none -no-reboot -serial stdio
    local rc=$?
    release_bootslot

    rm -rf "$clone" "$dir/vf6f-installers.img" "$dir/vf6f-installers.esp.img" "$dir/vf6f-installers.hfs.img" "$dir/fixtures"
    return "$rc"
}

run_amd64() {
    local dir="$OUT/amd64"
    local clone="$dir/sysroot-clone"
    mkdir -p "$dir"
    if [ ! -f "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    acquire_buildlock
    stage_for_arch amd64 x86_64 "$SYSROOT_AMD64" "$dir" "$clone" || { release_buildlock; return 1; }
    sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --root "$clone" \
        -o "$dir/vf6f-installers.img" --verify > "$dir/mkimage.log" 2>&1 || {
        echo "FAIL: mkimage amd64 (see $dir/mkimage.log)" >&2
        tail -n 25 "$dir/mkimage.log" >&2
        release_buildlock
        return 1
    }
    release_buildlock

    acquire_bootslot
    run_qemu_visual amd64 "$dir" "$AMD64_TIMEOUT" 0 \
        qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -accel tcg \
        -vga none -device VGA,xres=1280,yres=800 \
        -device virtio-rng-pci \
        -device virtio-keyboard-pci,id=vkbd \
        -device virtio-tablet-pci,id=vtab \
        -device virtio-mouse-pci,id=vmouse \
        -chardev "pipe,id=qmp0,path=$dir/qmp" -mon chardev=qmp0,mode=control \
        -drive "file=$dir/vf6f-installers.esp.img,format=raw,file.locking=off" \
        -drive "file=$dir/vf6f-installers.hfs.img,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
        -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    local rc=$?
    release_bootslot

    rm -rf "$clone" "$dir/vf6f-installers.img" "$dir/vf6f-installers.esp.img" "$dir/vf6f-installers.hfs.img" "$dir/fixtures"
    return "$rc"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-vf6f-installers-visual-gate: ARM64 (2x Retina) ==="
    run_arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-P7-vf6f-installers-visual-gate: AMD64 ==="
    run_amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-VF6F-INSTALLERS-VISUAL-GATE: PASS ($ARCH, FAILS=0)"
    exit 0
fi
echo "HB-P7-VF6F-INSTALLERS-VISUAL-GATE: FAIL ($ARCH, failed_lanes=$TOTAL_FAILS)"
exit 1
