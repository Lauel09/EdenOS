#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# HB-P8-PERF-3-compositor-idle-gate.sh — Dual-arch (arm64 HVF + amd64 TCG) +
# macOS host parity gate for Stage 40 (P8-PERF-3):
#   - Per-rect Pass-4 Vulkan readback, single-copy direct /dev/fb present,
#     double-buffered Vulkan command buffers/fences (0 vkDeviceWaitIdle in steady state)
#   - Idle-zero wakeups (< 10 wakeups/s, 0 frames over 30 s idle soak, blur OFF default)
#   - Lazy comp_surface capture client mirror (attach/detach)
#   - Vblank-synced CADisplayLink
#   - Bounded 4 MiB LRU FreeType glyph atlas in AppKit (>= 5x speedup, >= 95% hit rate,
#     <= 4 MiB cap, memory-pressure purge -> 0 bytes)
#
# Usage:
#   sh tools/tests/HB-P8-PERF-3-compositor-idle-gate.sh [arm64|amd64|both]
#   SKIP_BUILD=1   Skip bmake build + probe compilation
#   BUILD_ONLY=1   Only build + hygiene check + host ref (no QEMU)
#   SOAK_SEC=30    Override idle soak duration (default 30)

set -eu

ARCH_MODE="${1:-both}"
SOAK_SEC="${SOAK_SEC:-30}"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD="$ROOT/../coord"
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
LOCK="$COORD/buildlock"
OUT_BASE="/tmp/p8-perf3-gate"
mkdir -p "$COORD" "$OUT_BASE"

TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -d "$TC" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
CCACHE_BIN=$(command -v ccache || true)

acquire_lock() {
    while ! mkdir "$LOCK" 2>/dev/null; do sleep 1; done
    trap 'release_lock' INT TERM EXIT
}
release_lock() {
    rmdir "$LOCK" 2>/dev/null || true
    trap - INT TERM EXIT
}

run_host_reference() {
    echo "=== [host] Building and running macOS reference probe ==="
    _hbin="$OUT_BASE/HB-P8-PERF-3-probe-host"
    /usr/bin/clang -O2 -Wall -Wextra -DP8_PERF3_HOST_MODE \
        -o "$_hbin" \
        "$ROOT/tools/tests/HB-P8-PERF-3-compositor-idle-probe.m" \
        -framework Foundation -framework QuartzCore -framework AppKit \
        -framework CoreText -framework CoreVideo
    "$_hbin" | tee "$ROOT/tools/tests/HB-P8-PERF-3-host-ref.txt"
    echo "=== [host] Saved tools/tests/HB-P8-PERF-3-host-ref.txt ==="
}

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="arm64-apple-darwin"; _lipo_want="arm64"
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

    _log="$OUT_BASE/build-$_arch.log"
    echo "=== [$_arch] Building SkyLightServer, QuartzCore, AppKit, and P8-PERF-3 probe ==="
    if ! (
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
            bmake -C "$ROOT/Frameworks/QuartzCore" "$@" -j4 all
            bmake -C "$ROOT/Frameworks/QuartzCore" "$@" fmwk-install-hook
            bmake -C "$ROOT/Frameworks/AppKit" "$@" -j4 all
            bmake -C "$ROOT/Frameworks/AppKit" "$@" fmwk-install-hook
        else
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                -j4 TOP_SUBDIR="CoreServices/SkyLightServer" all
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                -j4 TOP_SUBDIR="Frameworks/QuartzCore" all
            bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                -j4 TOP_SUBDIR="Frameworks/AppKit" all
        fi
    ) > "$_log" 2>&1; then
        echo "FAIL [$_arch] bmake failed; errors:" >&2
        grep -E "error:|Stop\." "$_log" | head -n 40 >&2
        exit 1
    fi

    mkdir -p "$_sys/usr/local/bin"
    _extra_flags=""
    [ "$_arch" = "amd64" ] && _extra_flags="-mno-avx -mno-avx2"
    "$_wd/clang-$_arch" -O2 -Wall -Wextra $_extra_flags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -I"$ROOT/CoreServices/SkyLightServer" \
        -I"$_sys/usr/include" \
        -Wno-nullability-completeness -Wno-missing-method-return-type \
        --ld-path="$TC/usr/bin/ld64" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -o "$_sys/usr/local/bin/HB-P8-PERF-3-probe" \
        "$ROOT/tools/tests/HB-P8-PERF-3-compositor-idle-probe.m" \
        -framework Foundation -framework QuartzCore -framework AppKit \
        -framework Onyx2D -framework SkyLight -framework IOSurface \
        -framework CoreFoundation -lobjc -lSystem
    chmod 755 "$_sys/usr/local/bin/HB-P8-PERF-3-probe" \
              "$_sys/usr/local/bin/SkyLightServer" \
              "$_sys/System/Library/CoreServices/SkyLightServer"

    echo "=== [$_arch] Binary hygiene check ==="
    for f in \
        "$_sys/usr/local/bin/SkyLightServer" \
        "$_sys/System/Library/CoreServices/SkyLightServer" \
        "$_sys/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore" \
        "$_sys/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit" \
        "$_sys/usr/local/bin/HB-P8-PERF-3-probe"; do
        _la=$(lipo -archs "$f")
        if [ "$_la" != "$_lipo_want" ]; then
            echo "FAIL [$_arch] lipo -archs $f = $_la (want $_lipo_want)" >&2
            exit 1
        fi
        if otool -L "$f" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath"; then
            echo "FAIL [$_arch] host/rpath leak in $f:" >&2
            otool -L "$f" >&2
            exit 1
        fi
    done
    _qc_id=$(otool -D "$_sys/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore" | tail -n 1 | tr -d ' \r')
    _ak_id=$(otool -D "$_sys/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit" | tail -n 1 | tr -d ' \r')
    [ "$_qc_id" = "/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore" ] || { echo "FAIL otool -D QuartzCore=$_qc_id" >&2; exit 1; }
    [ "$_ak_id" = "/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" ] || [ "$_ak_id" = "/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit" ] || { echo "FAIL otool -D AppKit=$_ak_id" >&2; exit 1; }
    if [ "$_arch" = "amd64" ]; then
        for f in \
            "$_sys/System/Library/CoreServices/SkyLightServer" \
            "$_sys/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore" \
            "$_sys/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit" \
            "$_sys/usr/local/bin/HB-P8-PERF-3-probe"; do
            _avx=$(otool -tvV "$f" | grep -cE $'\tv(mov|add|sub|mul|div|xor|and|or|broadcast|gather|fmadd|zero|perm|pshuf|punpck|padd|psub|pmul|pxor|pand|por)' || true)
            if [ "$_avx" != "0" ]; then
                echo "FAIL [amd64] AVX/AVX2 instructions ($_avx) found in $f" >&2
                exit 1
            fi
        done
    fi
    echo "OK [$_arch] binary hygiene clean (lipo=$_lipo_want, 0 host/@rpath leaks, 0 AVX on amd64)"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << GUEST
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-PERF3-GUEST: Waiting for SkyLightServer ==="
sleep 2
launchctl unload /System/Library/LaunchDaemons/com.apple.loginwindow.plist 2>/dev/null || true
pkill -x loginwindow 2>/dev/null || true
sleep 1

PID_BEFORE=\$(pgrep -x SkyLightServer | head -n 1 || true)
echo "P8-PERF3-GUEST skylight_pid_before=\${PID_BEFORE:-none}"
if [ -z "\$PID_BEFORE" ]; then
    echo "P8-PERF3 FAIL skylight_not_running"
    FAILS=\$((FAILS + 1))
fi

/usr/local/bin/HB-P8-PERF-3-probe --soak-sec ${SOAK_SEC} --sls-pid "\${PID_BEFORE:-0}"
PROBE_RC=\$?
echo "P8-PERF3-GUEST probe_rc=\$PROBE_RC"
[ "\$PROBE_RC" -eq 0 ] || FAILS=\$((FAILS + 1))

PID_AFTER=\$(pgrep -x SkyLightServer | head -n 1 || true)
echo "P8-PERF3-GUEST skylight_pid_after=\${PID_AFTER:-none}"
if [ -n "\$PID_BEFORE" ] && [ "\$PID_BEFORE" = "\$PID_AFTER" ]; then
    echo "P8-PERF3 OK skylight_no_restart"
else
    echo "P8-PERF3 FAIL skylight_no_restart (before=\$PID_BEFORE after=\$PID_AFTER)"
    FAILS=\$((FAILS + 1))
fi

CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-PERF3-GUEST crash_corpses=\$CORPSES"
[ "\$CORPSES" = "0" ] || FAILS=\$((FAILS + 1))

echo "P8-PERF3-GUEST FAILS=\$FAILS"
if [ "\$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-PERF3-GUEST FAILS=\$FAILS"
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

    if [ "$_arch" = "arm64" ]; then
        _qemu_bin=$(command -v qemu-system-aarch64 || printf '%s/bin/qemu-system-aarch64' "${BREW_PREFIX:-/opt/homebrew}")
        _qemu_fw="${LADDER_FW:-${BREW_PREFIX:-/opt/homebrew}/share/qemu/edk2-aarch64-code.fd}"
    else
        _qemu_bin=$(command -v qemu-system-x86_64 || printf '%s/bin/qemu-system-x86_64' "${BREW_PREFIX:-/opt/homebrew}")
        _qemu_fw="${OVMF_CODE:-${BREW_PREFIX:-/opt/homebrew}/share/qemu/edk2-x86_64-code.fd}"
    fi

    echo "=== [$_arch] Cold-booting QEMU ==="
    python3 - "$_arch" "$_out" "$_qemu_bin" "$_qemu_fw" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out, qemu_bin, qemu_fw = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        qemu_bin, "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", qemu_fw,
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        qemu_bin, "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={qemu_fw}",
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
timeout_s = 240 if arch == "arm64" else 540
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
            if "GATE-OK" in txt or "FAIL: P8-PERF3-GUEST" in txt or "panic(" in txt:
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
    grep "P8-PERF3" "$_out/serial.log" || true
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-PERF-3-COMPOSITOR-IDLE-GATE PASS ==="
}

run_host_reference

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_arch amd64
    release_lock
fi

if [ "${BUILD_ONLY:-0}" = "1" ]; then
    echo "HB-P8-PERF3-BUILD-PASS"
    exit 0
fi

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "=== ALL REQUESTED ARCHES PASSED HB-P8-PERF-3 ==="
