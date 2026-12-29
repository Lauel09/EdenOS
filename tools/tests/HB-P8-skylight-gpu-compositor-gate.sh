#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-skylight-gpu-compositor-gate.sh -- Cold-boot dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-GPU-4:
#   - SkyLightServer Vulkan 1.3 GPU Compositor (SLVulkanCompositor + opt-in backdrop blur)
#   - Decoupled VirtIO-GPU Hardware Cursor (0 compositor frames on pure pointer move)
#   - CoreVideo CVDisplayLink VBlank present-fence pacing
#   - Binary hygiene (lipo -archs, otool -D, otool -L — 0 host path leaks)
#   - QMP PNG screenshot capture for Light + Dark (Blur OFF default & Blur ON opt-in)
#
# Usage:
#   sh tools/tests/HB-P8-skylight-gpu-compositor-gate.sh [--arch arm64|amd64|both]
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
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-gpu4}"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-gpu4 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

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

    echo "=== [$_arch] Building SkyLightServer, CoreVideo, and P8-GPU-4 probe ==="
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
            bmake -C "$ROOT/CoreServices/SkyLightServer" "$@" -j4 all
            bmake -C "$ROOT/Frameworks/CoreVideo" "$@" -j4 all
            bmake -C "$ROOT/Frameworks/CoreVideo" "$@" fmwk-install-hook
        else
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                -j4 TOP_SUBDIR="CoreServices/SkyLightServer" all
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                -j4 TOP_SUBDIR="Frameworks/CoreVideo" all
        fi
    )

    mkdir -p "$_sys/usr/local/bin"
    "$_wd/clang-$_arch" -x objective-c -O2 -Wall -Wextra \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -Wno-nullability-completeness \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -o "$_sys/usr/local/bin/HB-P8-skylight-gpu-compositor-probe" \
        "$ROOT/tools/tests/HB-P8-skylight-gpu-compositor-probe.c" \
        -framework SkyLight -framework CoreVideo -framework IOSurface \
        -framework CoreFoundation -lobjc -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P8-skylight-gpu-compositor-probe" \
              "$_sys/usr/local/bin/SkyLightServer" \
              "$_sys/System/Library/CoreServices/SkyLightServer"

    echo "=== [$_arch] Binary hygiene check ==="
    for f in \
        "$_sys/usr/local/bin/SkyLightServer" \
        "$_sys/System/Library/CoreServices/SkyLightServer" \
        "$_sys/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo" \
        "$_sys/usr/local/bin/HB-P8-skylight-gpu-compositor-probe"; do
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
    if ! otool -L "$_sys/usr/local/bin/SkyLightServer" | grep -q "/usr/lib/libvulkan.1.dylib"; then
        echo "FAIL [$_arch] SkyLightServer does not link /usr/lib/libvulkan.1.dylib" >&2
        exit 1
    fi
    echo "OK [$_arch] binary hygiene clean (lipo=$_lipo_want, libvulkan.1.dylib linked, 0 host leaks)"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-GPU4-GUEST: Phase A (Default Boot: Blur OFF, auto backend) ==="
# Give WindowServer a moment to settle and unload+dismiss loginwindow shield so desktop + showcase windows stay clean
sleep 2
launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true
pkill -x loginwindow 2>/dev/null || true
sleep 1
if [ -f /var/log/SkyLightServer.log ]; then
    grep "SLCompositor:" /var/log/SkyLightServer.log | tail -n 3 || true
fi

# Run Phase A probe with QMP screenshot + cursor sweep hooks
/usr/local/bin/HB-P8-skylight-gpu-compositor-probe --phase default --wait-qmp
RC_A=$?
echo "P8-GPU4-GUEST phase_a_rc=$RC_A"
[ "$RC_A" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P8-GPU4-GUEST: Phase B (Vulkan Backend + Opt-In Backdrop Blur ON) ==="
# Helper to generate a launchd plist for WindowServer with custom env vars so
# MachServices bootstrap_check_in() succeeds cleanly under launchd.
write_ws_plist() {
    _plist="$1"
    _env="$2"
    _log="$3"
    cat > "$_plist" << PLISTEOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>com.apple.WindowServer</string>
	<key>ProgramArguments</key>
	<array>
		<string>/bin/sh</string>
		<string>-c</string>
		<string>${_env} exec /usr/local/bin/SkyLightServer -daemon &gt;${_log} 2&gt;&amp;1</string>
	</array>
	<key>POSIXSpawnType</key>
	<string>Interactive</string>
	<key>MachServices</key>
	<dict>
		<key>com.apple.windowserver</key><true/>
		<key>com.apple.windowserver.active</key><true/>
		<key>com.apple.windowserver.watchdog</key><true/>
		<key>com.apple.CARenderServer</key><true/>
		<key>com.apple.CoreDisplay.master</key><true/>
		<key>com.apple.CoreDisplay.Notification</key><true/>
		<key>com.apple.backboard.hid-services.xpc</key><true/>
		<key>com.apple.SpatialConnect.host</key><true/>
		<key>com.apple.VirtualDisplay</key><true/>
	</dict>
	<key>RunAtLoad</key>
	<true/>
</dict>
</plist>
PLISTEOF
}

# Stop running WindowServer cleanly and relaunch via launchd with Vulkan + Blur ON
launchctl unload /System/Library/LaunchDaemons/com.apple.WindowServer.plist 2>/dev/null || true
pkill -x SkyLightServer 2>/dev/null || true
sleep 1
rm -f /tmp/sl-vulkan-blur.log
write_ws_plist /tmp/com.apple.WindowServer.vulkan-blur.plist \
    "EDEN_COMP_BACKEND=vulkan EDEN_BACKDROP_BLUR=1" \
    "/tmp/sl-vulkan-blur.log"
launchctl load /tmp/com.apple.WindowServer.vulkan-blur.plist
_w=0
while [ "$_w" -lt 30 ]; do
    grep -q "SLCompositor:" /tmp/sl-vulkan-blur.log 2>/dev/null && break
    sleep 1
    _w=$((_w + 1))
done
pkill -x loginwindow 2>/dev/null || true
sleep 1

echo "--- sl-vulkan-blur.log startup ---"
grep "SLCompositor:" /tmp/sl-vulkan-blur.log | head -n 3 || cat /tmp/sl-vulkan-blur.log | head -n 25
if grep -q "SLCompositor: backend=vulkan-" /tmp/sl-vulkan-blur.log && \
   grep -q "backdrop_blur=on" /tmp/sl-vulkan-blur.log; then
    echo "P8-GPU4 OK vulkan_blur_startup_line"
else
    echo "P8-GPU4 FAIL vulkan_blur_startup_line"
    FAILS=$((FAILS + 1))
fi

/usr/local/bin/HB-P8-skylight-gpu-compositor-probe --phase vulkan-blur --wait-qmp
RC_B=$?
echo "P8-GPU4-GUEST phase_b_rc=$RC_B"
[ "$RC_B" -eq 0 ] || FAILS=$((FAILS + 1))

echo "--- sl-vulkan-blur.log tail ---"
tail -n 15 /tmp/sl-vulkan-blur.log || true

launchctl unload /tmp/com.apple.WindowServer.vulkan-blur.plist 2>/dev/null || true
pkill -x SkyLightServer 2>/dev/null || true
sleep 1

echo "=== P8-GPU4-GUEST: Phase C (Explicit CPU Fallback Backend) ==="
rm -f /tmp/sl-cpu-fallback.log
write_ws_plist /tmp/com.apple.WindowServer.cpu.plist \
    "EDEN_COMP_BACKEND=cpu EDEN_BACKDROP_BLUR=0" \
    "/tmp/sl-cpu-fallback.log"
launchctl load /tmp/com.apple.WindowServer.cpu.plist
_w=0
while [ "$_w" -lt 25 ]; do
    grep -q "SLCompositor:" /tmp/sl-cpu-fallback.log 2>/dev/null && break
    sleep 1
    _w=$((_w + 1))
done
grep "SLCompositor:" /tmp/sl-cpu-fallback.log | head -n 3 || cat /tmp/sl-cpu-fallback.log | head -n 20
if grep -q "SLCompositor: backend=cpu" /tmp/sl-cpu-fallback.log && \
   grep -q "backdrop_blur=off" /tmp/sl-cpu-fallback.log; then
    echo "P8-GPU4 OK cpu_fallback_startup_line"
else
    echo "P8-GPU4 FAIL cpu_fallback_startup_line"
    FAILS=$((FAILS + 1))
fi
launchctl unload /tmp/com.apple.WindowServer.cpu.plist 2>/dev/null || true

# Check zero ReportCrash corpses
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-GPU4-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-GPU4-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-GPU4-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"; mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid" "$_out/qmp.in" "$_out/qmp.out"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log" "$_out"/*.ppm "$_out"/*.png
    mkfifo "$_out/qmp.in" "$_out/qmp.out"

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

    echo "=== [$_arch] Cold-booting QEMU with virtio-gpu-pci + virtio-hid + QMP pipe ==="
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" << 'PYEOF'
import json, os, select, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
qmp_prefix = os.path.join(out, "qmp")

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
        "-device", "virtio-gpu-pci,xres=2560,yres=1600",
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
    "-qmp", f"pipe:{qmp_prefix}",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

# Open QMP named pipes (QEMU opens .in for reading, .out for writing)
qmp_w = open(qmp_prefix + ".in", "wb", buffering=0)
qmp_r = open(qmp_prefix + ".out", "rb", buffering=0)

def qmp_read_line(timeout=3.0):
    r, _, _ = select.select([qmp_r], [], [], timeout)
    if not r:
        return b""
    return qmp_r.readline()

# Handshake
qmp_read_line(5.0)
qmp_w.write(b'{"execute":"qmp_capabilities"}\n')
qmp_read_line(5.0)

def qmp_cmd(obj):
    qmp_w.write((json.dumps(obj) + "\n").encode("utf-8"))
    qmp_read_line(3.0)

def take_screenshot(name):
    ppm = os.path.join(out, f"{name}.ppm")
    png = os.path.join(out, f"{name}.png")
    qmp_cmd({"execute": "screendump", "arguments": {"filename": ppm}})
    time.sleep(0.3)
    if os.path.exists(ppm) and os.path.getsize(ppm) > 0:
        subprocess.run(["sips", "-s", "format", "png", ppm, "--out", png],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def sweep_cursor():
    # Pure pointer motion across open wallpaper area (top-right quadrant)
    for i in range(12):
        ax = 20000 + i * 700
        ay = 6000 + (i % 3) * 800
        qmp_cmd({
            "execute": "input-send-event",
            "arguments": {
                "events": [
                    {"type": "abs", "data": {"axis": "x", "value": ax}},
                    {"type": "abs", "data": {"axis": "y", "value": ay}},
                ]
            }
        })
        time.sleep(0.06)

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
seen = set()
timeout_s = 300 if arch == "arm64" else 540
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
            for tag, fname in [
                ("P8-GPU4-SCENE-LIGHT-default", "light-blur-off"),
                ("P8-GPU4-SCENE-DARK-default", "dark-blur-off"),
                ("P8-GPU4-SCENE-LIGHT-vulkan-blur", "light-blur-on"),
                ("P8-GPU4-SCENE-DARK-vulkan-blur", "dark-blur-on"),
            ]:
                if tag in txt and tag not in seen:
                    seen.add(tag)
                    time.sleep(0.25)
                    take_screenshot(fname)
            if "P8-GPU4-CURSOR-SWEEP-START" in txt and "sweep" not in seen:
                seen.add("sweep")
                sweep_cursor()
            if "GATE-OK" in txt or "FAIL: P8-GPU4-GUEST" in txt or "panic(" in txt:
                break
finally:
    for f in (qmp_w, qmp_r):
        try: f.close()
        except Exception: pass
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
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-SKYLIGHT-GPU-COMPOSITOR-GATE PASS ==="
    ls -la "$_out"/*.png 2>/dev/null || true
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_arch amd64
    release_lock
fi

if [ "${BUILD_ONLY:-0}" = "1" ]; then
    echo "HB-P8-GPU4-BUILD-PASS"
    exit 0
fi

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P8-SKYLIGHT-GPU-COMPOSITOR-GATE-ALL-PASS"
