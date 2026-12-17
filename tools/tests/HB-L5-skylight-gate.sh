#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L5-skylight-gate.sh -- Cold-boot gate for HB-L5-skylight-damage-modeset:
#   - Builds & promotes CoreServices/SkyLightServer + Frameworks/QuartzCore
#     + tools/tests/HB-L5-skylight-probe under ../coord/buildlock
#   - Boots cold arm64 guest with ramfb + virtio-hid + QMP
#   - Verifies (a) 0 frames presented during 3s idle window, (b) dynamic
#     resolution + 2x HiDPI backingScaleFactor negotiation, (c) two concurrent
#     clients with overlapping alpha surfaces, QMP click-to-raise z-order +
#     active-app menu bar switch, and (d) SIGKILL client 1 clean teardown with
#     client 2 pixel restoration and 0 leaked surfaces/ports.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
OBJDIR="$BUILD/out/arm64-obj"
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L5-skylight}"

mkdir -p "$OUT" "$COORD" "$OBJDIR/tools"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$LOCK"
            continue
        fi
        sleep 2
    done
    printf 'HB-L5-skylight %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}

release_lock() {
    rm -rf "$LOCK"
    trap - EXIT
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    [ -d "$SDK" ] || { echo "HB-L5-skylight-gate: missing SDK $SDK" >&2; exit 2; }
    [ -d "$SYSROOT" ] || { echo "HB-L5-skylight-gate: missing sysroot $SYSROOT" >&2; exit 2; }
    [ -x "$TC/usr/bin/clang" ] || { echo "HB-L5-skylight-gate: missing clang" >&2; exit 2; }

    acquire_lock

    _wrapdir="$OBJDIR/tools"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
    chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"

    VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
    PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
    LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
    PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
    RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
    XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
    RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
    TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
    MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"

    set --
    export SUBDIR=""
    for v in $VARS; do
        val=$(cd "$ROOT" && env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
        [ -n "$val" ] && set -- "$@" "$v=$val"
    done
    unset SUBDIR

    set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
        MAKEOBJDIRPREFIX="$OBJDIR" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++

    export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
    export MAKEOBJDIRPREFIX="$OBJDIR"
    export MAKESYSPATH="$ROOT/BSD/share/mk"
    export SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" TARGET_ARCH=arm64
    export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
    export CFLAGS="-Wno-incompatible-sysroot"
    unset MACOSX_DEPLOYMENT_TARGET

    echo "HB-L5-skylight-gate: 1/3 bmake CoreServices/SkyLightServer"
    bmake -C "$ROOT/CoreServices/SkyLightServer" "$@" -j4 all

    echo "HB-L5-skylight-gate: 2/3 bmake Frameworks/QuartzCore"
    bmake -C "$ROOT/Frameworks/QuartzCore" "$@" -j4 all
    bmake -C "$ROOT/Frameworks/QuartzCore" "$@" fmwk-install-hook

    echo "HB-L5-skylight-gate: 3/3 compile HB-L5-skylight-probe"
    mkdir -p "$SYSROOT/usr/local/bin"
    "$_wrapdir/clang-arm64" -O2 -Wall -Wextra \
        --sysroot="$SDK" -mmacos-version-min=11.0 \
        -I"$ROOT/Frameworks" -Wno-nullability-completeness \
        -fuse-ld="$TC/usr/bin/ld64.lld" \
        -L"$SDK/usr/lib/system" \
        -F"$SYSROOT/System/Library/Frameworks" \
        -F"$SYSROOT/System/Library/PrivateFrameworks" \
        -o "$SYSROOT/usr/local/bin/HB-L5-skylight-probe" \
        "$ROOT/tools/tests/HB-L5-skylight-probe.c" \
        -framework SkyLight -framework IOSurface \
        -framework CoreFoundation -lSystem
    chmod 755 "$SYSROOT/usr/local/bin/HB-L5-skylight-probe" \
              "$SYSROOT/usr/local/bin/SkyLightServer"

    echo "HB-L5-skylight-gate: promoted binary SHA-256s:"
    for p in \
        usr/local/bin/SkyLightServer \
        System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore \
        usr/local/bin/HB-L5-skylight-probe; do
        [ -e "$SYSROOT/$p" ] || { echo "MISSING $SYSROOT/$p" >&2; exit 1; }
        sha=$(shasum -a 256 "$SYSROOT/$p" | awk '{print $1}')
        printf '  %s %s\n' "$p" "$sha"
    done
    release_lock
fi

# Stage guest command script under buildlock
acquire_lock
mkdir -p "$SYSROOT/usr/local/share"
cat > "$SYSROOT/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
echo "HB-L5-GATE: checking live daemons"
launchctl list | grep -E "WindowServer|hidd|loginwindow" || true
if [ ! -x /usr/local/bin/HB-L5-skylight-probe ]; then
    echo "HB-L5-GATE-FAIL: missing probe"
    exit 1
fi
/usr/local/bin/HB-L5-skylight-probe
RC=$?
if [ "$RC" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "HB-L5-GATE-FAIL rc=$RC"
exit "$RC"
GUEST
chmod 755 "$SYSROOT/usr/local/share/gate-cmds.sh"
release_lock

echo "HB-L5-skylight-gate: booting cold QEMU guest (ramfb + virtio-hid + QMP)"
GATE_MODE=serial \
GATE_OUT="$OUT" \
GATE_QMP_SCRIPT="$ROOT/tools/tests/HB-L5-skylight-qmp.py" \
GATE_EXTRA_QEMU="-device ramfb -device virtio-keyboard-pci,id=vkbd -device virtio-tablet-pci,id=vtab -device virtio-mouse-pci,id=vmouse -qmp unix:$OUT/qmp.sock,server,nowait" \
GATE_CMD_TIMEOUT_S=180 \
GATE_TIMEOUT_S=600 \
sh "$ROOT/tools/tests/A64-gate-boot.sh"

QMP_RC=$(cat "$OUT/qmp.exit" 2>/dev/null || echo "missing")
if [ "$QMP_RC" != "0" ]; then
    echo "HB-L5-skylight-gate: FAIL qmp.exit=$QMP_RC (see $OUT/qmp.log)" >&2
    cat "$OUT/qmp.log" >&2 || true
    exit 1
fi
for png in "$OUT/stage1.png" "$OUT/stage2.png" "$OUT/stage3.png"; do
    [ -s "$png" ] || { echo "HB-L5-skylight-gate: FAIL missing $png" >&2; exit 1; }
done
for marker in "HB-L5-IDLE-PASS" "HB-L5-SKYLIGHT-PASS"; do
    if ! grep -q "$marker" "$OUT/serial.log" 2>/dev/null; then
        echo "HB-L5-skylight-gate: FAIL missing $marker in $OUT/serial.log" >&2
        exit 1
    fi
done

echo "HB-L5-skylight-gate: screenshots:"
echo "  stage1: $OUT/stage1.png"
echo "  stage2: $OUT/stage2.png"
echo "  stage3: $OUT/stage3.png"
echo "HB-L5-SKYLIGHT-GATE-PASS"
