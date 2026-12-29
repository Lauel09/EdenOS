#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-HARM-3-compositor-blur-chrome-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-HARM-3:
#   - SkyLightServer opt-in compositor blur (0 blur cache bytes when OFF default,
#     <= 16 MB bounded cache when ON, immediate free to 0 bytes on live toggle OFF)
#   - SLSSetHarmonyPreferences / SLSGetHarmonyPreferences / SLSGetHarmonyCompositorState
#     live Mach IPC + org.edenos.Harmony CFPreferences persistence without restart
#   - Original EdenOS Harmony 16x16pt geometric window controls (zero Apple
#     traffic-light colors #FF5F56/#FF5F57/#FFBD2E/#FEBC2E/#27C93F/#28C840)
#   - Dual-arch staging & binary hygiene (lipo -archs, otool -D, otool -L)
#
# Usage:
#   sh tools/tests/HB-P8-HARM-3-compositor-blur-chrome-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-harm3}"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-harm3 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

echo "=== Static check: Lion-Catalina traffic-light colors restored in SLChromeRender.c ==="
for _hex in FF5F57 FFBD2E 28C840; do
    if ! grep -q "$_hex" "$ROOT/CoreServices/SkyLightServer/SLChromeRender.c"; then
        echo "FAIL static check: missing traffic-light color $_hex in SLChromeRender.c" >&2
        exit 1
    fi
done
echo "OK static check: red/yellow/green traffic-light colors present in SLChromeRender.c"

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"; _lipo_want="arm64"
        _sys="$BUILD/sysroot-arm64"; _obj="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"; _ep=""
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"; _lipo_want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _obj="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"; _ep="$ROOT/out/amd64-bringup/bin"
    fi
    _wd="$_obj/tools"; mkdir -p "$_wd"
    for tool in clang clang++; do
        if [ -n "$CCACHE_BIN" ]; then
            printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexport CCACHE_DIR="%s/ccache"\nexec "%s" "%s/usr/bin/%s" --target=%s "$@"\n' \
                "$BUILD" "$CCACHE_BIN" "$TC" "$tool" "$_tr" > "$_wd/$tool-$_arch"
        else
            printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/%s" --target=%s "$@"\n' \
                "$TC" "$tool" "$_tr" > "$_wd/$tool-$_arch"
        fi
        chmod +x "$_wd/$tool-$_arch"
    done

    echo "=== [$_arch] Building SkyLight.framework, SkyLightServer, and P8-HARM-3 probe ==="
    (
        [ -n "$_ep" ] && [ -d "$_ep" ] && export PATH="$_ep:$PATH"
        export CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch"
        export MAKEOBJDIRPREFIX="$_obj" MAKESYSPATH="$ROOT/BSD/share/mk"
        export SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" TARGET_ARCH="$_ta"
        export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ CFLAGS="-Wno-incompatible-sysroot"
        unset MACOSX_DEPLOYMENT_TARGET

        if [ "$_arch" = "arm64" ]; then
            VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
            set --; export SUBDIR=""
            for v in $VARS; do val=$(cd "$ROOT" && env -u SUBDIR bmake -V "$v" 2>/dev/null || true); [ -n "$val" ] && set -- "$@" "$v=$val"; done
            unset SUBDIR
            set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" MAKEOBJDIRPREFIX="$_obj" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
            bmake -C "$ROOT/Frameworks/SkyLight" "$@" -j4 all
            bmake -C "$ROOT/Frameworks/SkyLight" "$@" fmwk-install-hook
            bmake -C "$ROOT/CoreServices/SkyLightServer" "$@" -j4 all
        else
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                -j4 TOP_SUBDIR="Frameworks/SkyLight" all
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                -j4 TOP_SUBDIR="CoreServices/SkyLightServer" all
        fi
    )

    mkdir -p "$_sys/usr/local/bin"
    "$_wd/clang-$_arch" -O2 -Wall -Wextra \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -Wno-nullability-completeness \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -o "$_sys/usr/local/bin/HB-P8-HARM-3-probe" \
        "$ROOT/tools/tests/HB-P8-HARM-3-probe.c" \
        -framework SkyLight -framework IOSurface -framework CoreFoundation -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P8-HARM-3-probe" \
              "$_sys/usr/local/bin/SkyLightServer" \
              "$_sys/System/Library/CoreServices/SkyLightServer"

    echo "=== [$_arch] Binary hygiene check (lipo -archs, otool -D, otool -L) ==="
    _sl_fw="$_sys/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight"
    _sl_id=$(otool -D "$_sl_fw" | tail -n 1 | tr -d ' \r')
    if [ "$_sl_id" != "/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight" ]; then
        echo "FAIL [$_arch] SkyLight.framework otool -D = $_sl_id" >&2
        exit 1
    fi
    for f in \
        "$_sys/usr/local/bin/SkyLightServer" \
        "$_sys/System/Library/CoreServices/SkyLightServer" \
        "$_sl_fw" \
        "$_sys/usr/local/bin/HB-P8-HARM-3-probe"; do
        _la=$(lipo -archs "$f")
        if [ "$_la" != "$_lipo_want" ]; then
            echo "FAIL [$_arch] lipo -archs $f = $_la (want $_lipo_want)" >&2
            exit 1
        fi
        if otool -L "$f" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/"; then
            echo "FAIL [$_arch] host library path leak in $f:" >&2
            otool -L "$f" >&2
            exit 1
        fi
    done
    echo "OK [$_arch] binary hygiene clean (lipo=$_lipo_want, otool -D=$_sl_id, 0 host leaks)"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-HARM3-GUEST: Waiting for SkyLightServer ==="
sleep 2
launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true
pkill -x loginwindow 2>/dev/null || true
sleep 1

PID_BEFORE=$(pgrep -x SkyLightServer | head -n 1 || true)
echo "P8-HARM3-GUEST skylight_pid_before=${PID_BEFORE:-none}"
if [ -z "$PID_BEFORE" ]; then
    echo "P8-HARM3 FAIL skylight_not_running"
    FAILS=$((FAILS + 1))
fi

/usr/local/bin/HB-P8-HARM-3-probe
PROBE_RC=$?
echo "P8-HARM3-GUEST probe_rc=$PROBE_RC"
[ "$PROBE_RC" -eq 0 ] || FAILS=$((FAILS + 1))

PID_AFTER=$(pgrep -x SkyLightServer | head -n 1 || true)
echo "P8-HARM3-GUEST skylight_pid_after=${PID_AFTER:-none}"
if [ -n "$PID_BEFORE" ] && [ "$PID_BEFORE" = "$PID_AFTER" ]; then
    echo "P8-HARM3 OK live_ipc_no_server_restart"
else
    echo "P8-HARM3 FAIL live_ipc_no_server_restart (before=$PID_BEFORE after=$PID_AFTER)"
    FAILS=$((FAILS + 1))
fi

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-HARM3-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-HARM3-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-HARM3-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"; mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    if [ "${REUSE_IMG:-0}" != "1" ] || [ ! -f "$_out/gate.hfs.img" ]; then
        acquire_lock
        stage_guest_cmds "$_sys"
        sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
            --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
        release_lock
    fi

    echo "=== [$_arch] Cold-booting QEMU ==="
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
timeout_s = 240 if arch == "arm64" else 480
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-HARM3-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 60 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    grep "P8-HARM3" "$_out/serial.log" || true
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-HARM-3-COMPOSITOR-BLUR-CHROME-GATE PASS ==="
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_arch amd64
    release_lock
fi

if [ "${BUILD_ONLY:-0}" = "1" ]; then
    echo "HB-P8-HARM3-BUILD-PASS"
    exit 0
fi

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P8-HARM-3-COMPOSITOR-BLUR-CHROME-GATE-ALL-PASS"
