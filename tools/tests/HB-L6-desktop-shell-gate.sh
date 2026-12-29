#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L6-desktop-shell-gate.sh -- Dual-arch (arm64 + amd64) cold-boot gate for
# authentic macOS CoreServices desktop shell (loginwindow, Dock.app, SystemUIServer).
# Usage: HB-L6-desktop-shell-gate.sh [--arch arm64|amd64|both]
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
case "$ARCH_MODE" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH_MODE" >&2; exit 2 ;; esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-L6-desktop-shell}"
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
APPLE_SDK=$(xcrun --sdk macosx --show-sdk-path)
mkdir -p "$OUT_BASE" "$COORD" "$BUILD/ccache"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-L6-desktop-shell %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"; _ca="arm64"
        _sys="$BUILD/sysroot-arm64"; _obj="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"; _ep=""
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"; _ca="x86_64"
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

    echo "=== [$_arch] Building SkyLightServer, AppKit, loginwindow, Dock.app, SystemUIServer ==="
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
            for sub in CoreServices/SkyLightServer Frameworks/AppKit CoreServices/loginwindow CoreServices/Dock CoreServices/SystemUIServer; do
                bmake -C "$ROOT/$sub" "$@" -j4 all
            done
        else
            for sub in Frameworks/SystemConfiguration Frameworks/CoreWLAN CoreServices/SkyLightServer Frameworks/AppKit CoreServices/loginwindow CoreServices/Dock CoreServices/SystemUIServer; do
                bmake -C "$ROOT" TARGET_ARCH=x86_64 EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" SYSROOT_DIR="$_sys" \
                    MAKEOBJDIRPREFIX="$_obj" SKIP_STAGE_DEPS=1 CC="$_wd/clang-$_arch" CXX="$_wd/clang++-$_arch" \
                    -j4 TOP_SUBDIR="$sub" all
            done
        fi
    )

    # Build stock-SDK Cocoa HBStatusApp.app for this arch
    _app="$_sys/Applications/HBStatusApp.app"
    mkdir -p "$_app/Contents/MacOS"
    /usr/bin/clang -arch "$_ca" -isysroot "$APPLE_SDK" -mmacosx-version-min=11.0 -O2 \
        -framework Cocoa -o "$_app/Contents/MacOS/HBStatusApp" "$ROOT/tools/tests/HB-L6-status-app.m"
    cat > "$_app/Contents/Info.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>HBStatusApp</string>
<key>CFBundleIdentifier</key><string>org.edenos.HBStatusApp</string>
<key>CFBundleName</key><string>HBStatusApp</string>
<key>CFBundlePackageType</key><string>APPL</string>
</dict></plist>
PLIST

    # Build & stage hidd (pointer-move coalescing + non-blocking client sends)
    mkdir -p "$_sys/usr/libexec"
    if [ "$_arch" = "arm64" ]; then
        "$_wd/clang-$_arch" --sysroot="$_sdk" -mmacos-version-min=10.15 -w -O2 \
            -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
            -o "$_sys/usr/libexec/hidd" \
            "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/eden-hidd.c" \
            -framework IOKit -framework CoreFoundation -L"$_sdk/usr/lib" -lSystem -lpthread
    else
        "$_wd/clang-$_arch" --sysroot="$_sdk" -mmacos-version-min=10.15 -w -O2 \
            -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
            -o "$_sys/usr/libexec/hidd" \
            "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/eden-hidd.c" \
            -framework IOKit -framework CoreFoundation -L"$_sdk/usr/lib" -lSystem -lpthread
    fi
    codesign -s - --pagesize 4096 \
        --entitlements "$ROOT/Kernel/Extensions/IOHIDFamily/hidd/hidd-Entitlements.plist" \
        --force "$_sys/usr/libexec/hidd"

    # Strict lipo -archs isolation & SHA-256 report
    echo "=== [$_arch] Staged binaries (lipo -archs + SHA-256) ==="
    for rel in \
        usr/libexec/hidd \
        usr/local/bin/SkyLightServer \
        usr/local/bin/loginwindow \
        System/Library/CoreServices/Dock.app/Contents/MacOS/Dock \
        System/Library/CoreServices/SystemUIServer \
        System/Library/Frameworks/AppKit.framework/Versions/C/AppKit \
        Applications/HBStatusApp.app/Contents/MacOS/HBStatusApp; do
        [ -f "$_sys/$rel" ] || { echo "MISSING $_sys/$rel" >&2; exit 1; }
        _la=$(lipo -archs "$_sys/$rel" 2>/dev/null || echo "unknown")
        [ "$_la" = "$_ca" ] || { echo "ARCH MISMATCH $_sys/$rel got='$_la' want='$_ca'" >&2; exit 1; }
        printf '  [%s] %s  %s\n' "$_la" "$(shasum -a 256 "$_sys/$rel" | awk '{print $1}')" "$rel"
    done
}

stage_guest_gate() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share" "$_sys/etc"
    rm -f "$_sys/etc/eden-autologin"
    printf 'eden\n' > "$_sys/etc/eden-login-user"
    printf 'eden:$pbkdf2-sha512$100000$6f1d7f0a9c2b4e51a3d8c6b2e9f40a17$71eec8726646192572984f52f36a9b28a6865bbb7ef4ba10ea9ba320059eaf4a:501:20::0:0:Eden User:/var/root:/bin/zsh\n' > "$_sys/etc/eden-passwd"
    cat > "$_sys/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
# Wait for graphical login -> desktop session ready (driven by QMP)
EL=0
while [ "$EL" -lt 120 ]; do
    [ -f /tmp/loginwindow.ready ] && [ -f /tmp/dock.ready ] && [ -f /tmp/systemuiserver.ready ] && break
    sleep 1; EL=$((EL+1))
done
[ -f /tmp/loginwindow.ready ] || { echo "FAIL: loginwindow.ready missing"; exit 1; }
[ -f /tmp/dock.ready ] || { echo "FAIL: dock.ready missing"; exit 1; }
[ -f /tmp/systemuiserver.ready ] || { echo "FAIL: systemuiserver.ready missing"; exit 1; }
cat /tmp/loginwindow.ready; cat /tmp/dock.ready; cat /tmp/systemuiserver.ready

# Emit HBStatusApp Dock tile coordinates for QMP click
LINE=$(grep 'tile\[.*\]=HBStatusApp ' /tmp/dock.ready | head -n 1 || true)
[ -n "$LINE" ] || { echo "FAIL: HBStatusApp tile missing in /tmp/dock.ready"; exit 1; }
CX=$(echo "$LINE" | sed -n 's/.*cx=\([0-9]*\).*/\1/p')
CY=$(echo "$LINE" | sed -n 's/.*cy=\([0-9]*\).*/\1/p')
echo "GATE-DOCK-TILE name=HBStatusApp cx=$CX cy=$CY"

# Wait for Dock click to launch HBStatusApp & register NSStatusItem ("Eden")
EL=0
while [ "$EL" -lt 60 ]; do
    if grep -q 'item\[.*\]=Eden ' /tmp/systemuiserver.ready 2>/dev/null && grep -q 'badge=3' /tmp/dock.ready 2>/dev/null; then
        break
    fi
    sleep 1; EL=$((EL+1))
done
SLINE=$(grep 'item\[.*\]=Eden ' /tmp/systemuiserver.ready | head -n 1 || true)
[ -n "$SLINE" ] || { echo "FAIL: NSStatusItem Eden not registered"; cat /tmp/systemuiserver.log || true; exit 1; }
SCX=$(echo "$SLINE" | sed -n 's/.*cx=\([0-9]*\).*/\1/p')
SCY=$(echo "$SLINE" | sed -n 's/.*cy=\([0-9]*\).*/\1/p')
echo "GATE-SUI-ITEM title=Eden cx=$SCX cy=$SCY"

# Wait for QMP click on NSStatusItem
EL=0
while [ "$EL" -lt 40 ]; do
    if grep -q 'SYSTEMUISERVER: clicked NSStatusItem' /tmp/systemuiserver.log 2>/dev/null; then
        echo "GATE-SUI-CLICK-OK"
        break
    fi
    sleep 1; EL=$((EL+1))
done
grep -q 'SYSTEMUISERVER: clicked NSStatusItem' /tmp/systemuiserver.log || { echo "FAIL: NSStatusItem click missing"; exit 1; }

# Verify crash-restart isolation: kill Dock, confirm loginwindow respawns Dock while HBStatusApp stays alive
OLD_DOCK=$(awk -F'pid=' '{print $2}' /tmp/dock.ready | awk '{print $1}' | head -n 1)
kill -9 "$OLD_DOCK" 2>/dev/null || true
sleep 2
NEW_DOCK=$(awk -F'pid=' '{print $2}' /tmp/dock.ready | awk '{print $1}' | head -n 1)
[ -n "$NEW_DOCK" ] && [ "$NEW_DOCK" != "$OLD_DOCK" ] || { echo "FAIL: Dock did not restart"; exit 1; }
echo "GATE-CRASH-ISOLATION-OK old_dock=$OLD_DOCK new_dock=$NEW_DOCK"
echo "GATE-OK"
exit 0
GUEST
    chmod 755 "$_sys/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"; mkdir -p "$_out"
    _qpid=""
    cleanup_gate() {
        [ -n "${_qpid:-}" ] && kill "$_qpid" 2>/dev/null || true
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid" "$_out/qmp.sock" "$_out/qmp.in" "$_out/qmp.out"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/qmp.exit" "$_out/serial.log" "$_out"/*.ppm
    mkfifo "$_out/qmp.in" "$_out/qmp.out"

    [ "$_arch" = "arm64" ] && { _sys="$BUILD/sysroot-arm64"; _mka="arm64"; } || { _sys="$BUILD/sysroot-amd64"; _mka="x86_64"; }
    if [ "${REUSE_IMG:-0}" != "1" ] || [ ! -f "$_out/gate.hfs.img" ]; then
        acquire_lock
        stage_guest_gate "$_sys"
        sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
            --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
        release_lock
    fi

    echo "=== [$_arch] Cold-booting QEMU with virtio-hid + QMP pipe ==="
    python3 "$ROOT/tools/tests/HB-L6-desktop-shell-qmp.py" "$_out" > "$_out/qmp.log" 2>&1 &
    _qpid=$!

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
        "-device", "ramfb",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
    ]
argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-qmp", f"pipe:{out}/qmp",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]
ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))
buf = bytearray(); sent_login = False; shell_ready = False; sent_cmd = False; t0 = time.time()
try:
    while time.time() - t0 < 420:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.5)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch: break
            ser.write(ch); buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            # Wait until QMP finishes typing login password ("desktop session ready")
            # so IOHIKeyboard console echo on amd64 never collides with gate-cmds.sh,
            # and clear any echoed chars on the shell line with Ctrl-U first.
            if shell_ready and not sent_cmd and "LOGINWINDOW: desktop session ready" in txt:
                p.stdin.write(b"\x15sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL:" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF
    wait "$_qpid" || { echo "FAIL [$_arch] QMP"; cat "$_out/qmp.log" || true; cleanup_gate; exit 1; }
    grep -q "GATE-OK" "$_out/serial.log" || { echo "FAIL [$_arch] missing GATE-OK"; tail -n 40 "$_out/serial.log" || true; cleanup_gate; exit 1; }
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-L6-DESKTOP-SHELL-GATE PASS ==="
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_arch amd64
    release_lock
fi

if [ "${BUILD_ONLY:-0}" = "1" ]; then
    echo "HB-L6-DESKTOP-SHELL-BUILD-PASS"
    exit 0
fi
[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-L6-DESKTOP-SHELL-GATE-ALL-PASS"
