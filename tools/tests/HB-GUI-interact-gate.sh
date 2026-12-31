#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-GUI-interact-gate.sh -- Builds every UI program from the working tree, then boots the real
# desktop once on arm64 and drives it by terminal commands (no mouse, no keyboard, no screenshot
# check). One screenshot is saved to ../build/gui-gate/desktop.png for a person to look at.
#
# Checks, all by terminal: login reaches the desktop, no panic or crash report, the desktop
# programs are running, SkyLightServer returns after `kill -9`, test apps start and stay alive
# 20 s, and idle CPU is within the present limit. The VM is always closed, also after a failure.
# Target: under two minutes after the build.
#
# A pass is recorded by content (tools/fleet/gui-evidence.sh); the git hooks require it.
#
# Everything is built in ../build/gui-gate; the canonical SDKs are only read. After a full pass,
# gui-programs.sh copies the tested programs to sysroot-arm64 once their sources are on main.
#
# Usage: HB-GUI-interact-gate.sh --arch arm64 [--build-only] [--force] [--fresh] [--sysroot DIR]
#   --build-only   only prove that every UI program compiles (enough for header changes)
#   --force        run even if these exact contents already passed
#   --fresh        rebuild the sysroot copy and disk image from scratch (automatic once a week)
#   --sysroot DIR  test DIR's binaries as they are; never records a pass
#
# On a failure the test directory and its serial log stay under /tmp/eden-gui-gate.*. Environment:
#   EDEN_BREAK_SKYLIGHT=1 unload WindowServer so `kill -9` cannot restart it (to show the check)
#   EDEN_BREAK_PANIC=1    make the guest panic once the desktop is up (to show the check)
#   EDEN_PROVE_DOCK=1     also show that the Dock window check fails: take the window off screen
#                         and restore it, then kill the Dock (in the same boot)
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD="$ROOT/../coord"
W="$BUILD/gui-gate"
EV="$ROOT/tools/fleet/gui-evidence.sh"
PROGRAMS="$ROOT/tools/fleet/gui-programs.sh"
BUILD_ONLY=0 FORCE=0 FRESH=0 GIVEN=""
die() { echo "HB-GUI-interact FAIL: $*" >&2; exit 1; }
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) [ "${2:-}" = arm64 ] || die "live gates run on arm64 only (AGENTS.md)"; shift 2 ;;
        --build-only) BUILD_ONLY=1; shift ;;
        --force) FORCE=1; shift ;;
        --fresh) FRESH=1; FORCE=1; shift ;;
        --sysroot) GIVEN=$(CDPATH= cd -- "$2" && pwd -P); shift 2 ;;
        *) die "unknown option $1" ;;
    esac
done
if [ -n "${EDEN_BREAK_SKYLIGHT:-}${EDEN_BREAK_PANIC:-}${EDEN_PROVE_DOCK:-}" ]; then FORCE=1; fi
cd "$ROOT"
mkdir -p "$W" "$COORD"

T=$(mktemp -d /tmp/eden-gui-gate.XXXXXX)
LOCK="$W/lock" SLOT="" MNT="" QPIDS="" KEEP=0
stop_vms() {
    for p in $QPIDS; do kill "$p" 2>/dev/null || true; done
    for p in $QPIDS; do wait "$p" 2>/dev/null || true; done
    QPIDS=""
}
cleanup() {
    stop_vms
    [ -z "$MNT" ] || hdiutil detach -force "$MNT" >/dev/null 2>&1 || true
    [ -z "$SLOT" ] || rm -rf "${COORD:?}/bootslot.${SLOT:?}"
    [ "$(cat "$LOCK/pid" 2>/dev/null)" != "$$" ] || rm -rf "${LOCK:?}"
    [ "$KEEP" = 1 ] || rm -rf "${T:?}"
}
trap cleanup EXIT
trap 'exit 130' INT TERM HUP

exit_if_passed() {
    sh "$EV" snapshot > "$T/snap"
    [ "$FORCE" = 0 ] && [ -z "$GIVEN" ] || return 0
    if sh "$EV" has gui "$T/snap" || { [ "$BUILD_ONLY" = 1 ] && sh "$EV" has build "$T/snap"; }; then
        [ "$BUILD_ONLY" = 1 ] || sh "$PROGRAMS" promote || echo "warning: shared sysroot not updated" >&2
        echo "HB-GUI-interact: PASS (these exact contents already passed)"
        exit 0
    fi
}
exit_if_passed
if ! mkdir "$LOCK" 2>/dev/null; then
    until mkdir "$LOCK" 2>/dev/null; do
        p=$(cat "$LOCK/pid" 2>/dev/null || true)
        if [ -n "$p" ] && ! kill -0 "$p" 2>/dev/null; then rm -rf "${LOCK:?}"; continue; fi
        sleep 1
    done
    echo $$ > "$LOCK/pid"
    exit_if_passed # another slot may just have tested the same contents
fi
echo $$ > "$LOCK/pid"

SYS="$W/sysroot-arm64" SDK="$W/sdk-arm64" OBJ="$W/obj-arm64" IMG="$W/img2" IREF="$W/img.ref"
CSYS="$BUILD/sysroot-arm64"
CSDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
sh "$ROOT/tools/fleet/host-clang.sh" "$BUILD" || true
T0=$(date +%s)
# Updates never delete files, so start over once a week.
[ -z "$(find "$W/created" -mtime +7 2>/dev/null)" ] || FRESH=1
step() { echo "=== [$(($(date +%s) - T0))s] $* ==="; }

# newer REF DIR: files in DIR that changed since REF, relative to DIR
newer() { (cd "$2" && find . \( -type f -o -type l \) \( -newer "$1" -o -cnewer "$1" \) | sed 's|^\./||'); }
# copy_list LIST FROM TO
copy_list() {
    while IFS= read -r f; do
        [ -e "$2/$f" ] || [ -L "$2/$f" ] || continue
        mkdir -p "$3/$(dirname -- "$f")"
        rm -f "${3:?}/${f:?}"
        cp -pP "$2/$f" "$3/$f"
    done < "$1"
}
# The gate cannot rebuild the kext or IOKit quickly, so it insists that they are current.
assert_current() { # BINARY SOURCE-DIR
    bin="$CSYS/$1"
    [ -f "$bin" ] || die "missing $bin"
    built=$(stat -f %m "$bin")
    find "$2" -type f \( -name '*.c' -o -name '*.cpp' -o -name '*.m' -o -name '*.mm' -o -name '*.h' \) \
        -newer "$bin" > "$T/newer"
    while IFS= read -r f; do
        # A checkout touches files without changing them: trust the commit time if it is clean.
        if git diff --quiet HEAD -- "$f" && [ "$(git log -1 --format=%ct -- "$f")" -le "$built" ]; then continue; fi
        die "$f is newer than $1: rebuild it and stage it in sysroot-arm64 first"
    done < "$T/newer"
}
# arm64 boots System/Library/Kernels/kernelcache (copied to EFI/KERNEL on desktop.esp.img),
# which embeds the kernel and every staged kext. Verify it is newer than kernel/kext sources
# and matches the staged kernel and kexts by content (LC_UUID), not just timestamps.
assert_kernelcache_current() { # SYSROOT [CHECK_SOURCES] [KC_FILE] [REBUILD_SYSROOT]
    sr="$1"
    check_src="${2:-1}"
    kc="${3:-$sr/System/Library/Kernels/kernelcache}"
    rsr="${4:-$sr}"
    rebuild="sh tools/tests/B1-kc.sh $rsr (or: sh tools/macbuild.sh --arch arm64 kernelcache)"
    [ -f "$kc" ] || die "missing $kc: rebuild it with: $rebuild"
    if [ "$check_src" = 1 ]; then
        built=$(stat -f %m "$kc")
        find Kernel/xnu Kernel/Extensions -type f \
            -not -path 'Kernel/Extensions/IOHIDFamily/hidd/*' \
            \( -name '*.c' -o -name '*.cpp' -o -name '*.m' -o -name '*.mm' -o -name '*.h' -o -name '*.s' -o -name '*.S' \) \
            -newer "$kc" > "$T/kc.newer"
        while IFS= read -r f; do
            if git diff --quiet HEAD -- "$f"; then
                ct=$(git log -1 --format=%ct -- "$f" 2>/dev/null || true)
                if [ -n "$ct" ] && [ "$ct" -le "$built" ]; then continue; fi
            fi
            die "$f is newer than System/Library/Kernels/kernelcache: rebuild it with: $rebuild"
        done < "$T/kc.newer"
    fi
    python3 -B - "$sr" "$kc" "$rebuild" <<'PY' || exit 1
import struct
import sys
from pathlib import Path

MH_MAGIC_64 = 0xFEEDFACF
LC_UUID = 0x1B
LC_UUID_HDR = struct.pack("<II", LC_UUID, 24)


def read_lc_uuid(path):
    data = path.read_bytes()
    if len(data) < 32:
        return None
    magic, _, _, _, ncmds, _, _, _ = struct.unpack_from("<IIIIIIII", data, 0)
    if magic != MH_MAGIC_64:
        return None
    off = 32
    for _ in range(ncmds):
        if off + 8 > len(data):
            break
        cmd, cmdsize = struct.unpack_from("<II", data, off)
        if cmdsize < 8:
            break
        if cmd == LC_UUID and cmdsize >= 24:
            return data[off + 8:off + 24]
        off += cmdsize
    return None


def fail(msg, rebuild):
    sys.stderr.write(f"HB-GUI-interact FAIL: {msg}; rebuild it with: {rebuild}\n")
    sys.exit(1)


sr, kc_path, rebuild = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
kc_data = kc_path.read_bytes()
if len(kc_data) < 32 or struct.unpack_from("<I", kc_data, 0)[0] != MH_MAGIC_64:
    fail(f"{kc_path} is not a 64-bit Mach-O kernelcache", rebuild)

kern = sr / "System/Library/Kernels/kernel"
if not kern.is_file():
    fail(f"missing staged kernel {kern}", rebuild)
k_uuid = read_lc_uuid(kern)
kc_uuid = read_lc_uuid(kc_path)
if not k_uuid or k_uuid != kc_uuid:
    fail(
        f"staged kernel ({k_uuid.hex() if k_uuid else 'no LC_UUID'}) does not match "
        f"kernelcache ({kc_uuid.hex() if kc_uuid else 'no LC_UUID'})",
        rebuild,
    )

ext_dir = sr / "System/Library/Extensions"
mismatches = []
for kext in sorted(ext_dir.glob("*.kext")):
    macos = kext / "Contents/MacOS"
    if not macos.is_dir():
        continue
    for exe in sorted(p for p in macos.iterdir() if p.is_file() and not p.is_symlink()):
        u = read_lc_uuid(exe)
        if not u:
            continue
        if (LC_UUID_HDR + u) not in kc_data:
            mismatches.append(f"{kext.name}/{exe.name} ({u.hex()})")

if mismatches:
    shown = ", ".join(mismatches[:6])
    extra = f" (+{len(mismatches) - 6} more)" if len(mismatches) > 6 else ""
    fail(
        f"staged kext(s) do not match kernelcache {kc_path} (LC_UUID mismatch): {shown}{extra}",
        rebuild,
    )
PY
}

if [ -n "$GIVEN" ]; then
    SYS="$T/sysroot" IMG="$T/img2" IREF="$T/img.ref"
    cp -cR "$GIVEN" "$SYS"
    assert_kernelcache_current "$SYS" 0 "$SYS/System/Library/Kernels/kernelcache" "$GIVEN"
else
    step "Sync private sysroot"
    touch "$T/sync.ref"
    if [ "$FRESH" = 1 ] || [ ! -f "$W/sync.ref" ]; then
        rm -rf "${W:?}/sysroot-arm64" "${W:?}/sdk-arm64" "${W:?}/obj-arm64" "${W:?}/img2"
        rm -f "${W:?}/sync.ref" "${W:?}/img.ref"
        cp -cR "$CSYS" "$SYS"
        cp -cR "$CSDK" "$SDK"
        touch "$W/created"
    else
        newer "$W/sync.ref" "$CSYS" > "$T/sys.list"
        copy_list "$T/sys.list" "$CSYS" "$SYS"
        newer "$W/sync.ref" "$CSDK" > "$T/sdk.list"
        copy_list "$T/sdk.list" "$CSDK" "$SDK"
        # Copies can preserve old timestamps; sync kernel/kernelcache by content too.
        for kf in System/Library/Kernels/kernel System/Library/Kernels/kernelcache; do
            if [ -f "$CSYS/$kf" ] && ! cmp -s "$CSYS/$kf" "$SYS/$kf"; then
                mkdir -p "$SYS/$(dirname -- "$kf")"
                cp -p "$CSYS/$kf" "$SYS/$kf"
                echo "$kf" >> "$T/sys.list"
            fi
        done
        # The kernel and kexts are also on the boot volume, so they need a new image.
        if grep -qE '^(System/Library/(Extensions|Kernels|KernelCollections)|EFI|BOOT)/' "$T/sys.list"; then
            rm -f "${W:?}/img.ref"
        fi
    fi
    mv -f "$T/sync.ref" "$W/sync.ref"
    assert_current System/Library/Frameworks/IOKit.framework/Versions/A/IOKit Kernel/IOKitUser/hid.subproj
    KX=$(cd "$CSYS" && find System/Library/Extensions/EdenVirtIOHID.kext -type f -name EdenVirtIOHID | head -1)
    assert_current "${KX:-EdenVirtIOHID.kext}" Kernel/Extensions/EdenVirtIOHID
    KX_GPU=$(cd "$CSYS" && find System/Library/Extensions/IOVirtIOGPU.kext -type f -name IOVirtIOGPU | head -1)
    assert_current "${KX_GPU:-IOVirtIOGPU.kext}" Kernel/Extensions/IOVirtIOGPU
    KX_HDA=$(cd "$CSYS" && find System/Library/Extensions/EdenIntelHDA.kext -type f -name EdenIntelHDA | head -1)
    assert_current "${KX_HDA:-EdenIntelHDA.kext}" Kernel/Extensions/EdenIntelHDA
    assert_kernelcache_current "$CSYS" 1

    step "Build UI programs from the working tree"
    mkdir -p "$OBJ/tools" "$BUILD/ccache"
    for t in clang clang++; do
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexport CCACHE_DIR="%s/ccache"\nexec %s "%s/usr/bin/%s" --target=aarch64-apple-darwin "$@"\n' \
            "$BUILD" "$(command -v ccache || true)" "$TC" "$t" > "$T/$t"
        chmod +x "$T/$t"
        cmp -s "$T/$t" "$OBJ/tools/$t-arm64" || cp -p "$T/$t" "$OBJ/tools/$t-arm64"
    done
    # A build of one subdirectory does not see the variables that the top Makefile defines.
    VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR EDEN_SDKROOT_MACOSX RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
    (
        trap - EXIT
        export CC="$OBJ/tools/clang-arm64" CXX="$OBJ/tools/clang++-arm64" MAKEOBJDIRPREFIX="$OBJ" \
            MAKESYSPATH="$ROOT/BSD/share/mk" SYSROOT_DIR="$SYS" EDEN_SDKROOT="$SDK" RAVYN_SDKROOT="$SDK" \
            TARGET_ARCH=arm64 HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ CFLAGS=-Wno-incompatible-sysroot
        unset MACOSX_DEPLOYMENT_TARGET
        set --
        for v in $VARS; do
            val=$(SUBDIR= bmake -V "$v" 2>/dev/null || true)
            [ -z "$val" ] || set -- "$@" "$v=$val"
        done
        set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYS" EDEN_SDKROOT="$SDK" RAVYN_SDKROOT="$SDK" \
            MAKEOBJDIRPREFIX="$OBJ" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
        if [ -f "$ROOT/CoreServices/HarmonyShellUI/Makefile" ]; then
            env -u CC -u CXX -u CFLAGS make -C "$ROOT/CoreServices/HarmonyShellUI" \
                EDEN_ARCH=arm64 EDEN_BUILD_DIR="$BUILD" HSUI_SYSROOT="$SYS" \
                HSUI_SDKROOT="$SDK" HSUI_OBJ_DIR="$OBJ/harmony-shell-ui" \
                install > "$T/build-HarmonyShellUI.log" 2>&1 || touch "$T/build-HarmonyShellUI.fail"
        fi
        bmake -C "$ROOT/Frameworks/Onyx2D" "$@" -j4 all > "$T/build-Onyx2D.log" 2>&1 &&
            bmake -C "$ROOT/Frameworks/Onyx2D" "$@" fmwk-install-hook >> "$T/build-Onyx2D.log" 2>&1 ||
            touch "$T/build-Onyx2D.fail"
        for d in Frameworks/AppKit Frameworks/CoreText CoreServices/SkyLightServer CoreServices/Dock CoreServices/SystemUIServer CoreServices/loginwindow; do
            n=$(basename "$d")
            (bmake -C "$ROOT/$d" "$@" -j4 all > "$T/build-$n.log" 2>&1 || touch "$T/build-$n.fail") &
        done
        (env -u CC -u CXX -u CFLAGS make -C "$ROOT/CoreServices/SystemSettings" BUILD_ROOT="$W" \
            OUT_DIR="$OBJ/system-settings" stage-arm64 > "$T/build-SystemSettings.log" 2>&1 ||
            touch "$T/build-SystemSettings.fail") &
        (
            H="$ROOT/Kernel/Extensions/IOHIDFamily/hidd"
            {
                "$CC" --sysroot="$SDK" -mmacosx-version-min=10.15 -w -O2 -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
                    -o "$T/hidd" "$H/eden-hidd.c" -framework IOKit -framework CoreFoundation \
                    -L"$SDK/usr/lib" -lSystem -lpthread &&
                    codesign -s - --pagesize 4096 --entitlements "$H/hidd-Entitlements.plist" --force "$T/hidd" &&
                    cp -f "$T/hidd" "$SYS/usr/libexec/hidd"
            } > "$T/build-hidd.log" 2>&1 || touch "$T/build-hidd.fail"
        ) &
        wait
    )
    BROKEN=0
    for f in "$T"/build-*.fail; do
        [ -e "$f" ] || continue
        BROKEN=1
        echo "CHECK $(basename "$f" .fail): FAIL"
        sed "s/$(printf '\033')\[[0-9;]*m//g" "${f%.fail}.log" |
            grep -aE '(: |^)(fatal )?error: |[Uu]ndefined symbol|\*\*\*' | head -8 || true
    done
    [ "$BROKEN" = 0 ] || die "a UI program no longer builds"
    echo "CHECK ui-programs-build: PASS"

    # Other slots keep editing: a file that changed during the build is not the one tested.
    sh "$EV" snapshot > "$T/after"
    grep -Fxf "$T/after" "$T/snap" > "$T/tested"
    cmp -s "$T/snap" "$T/after" || echo "note: files that changed during the build are not covered by this run"
    sh "$EV" record build "$T/tested"
    if [ "$BUILD_ONLY" = 1 ]; then
        step "PASS (build only)"
        exit 0
    fi
fi

# Guest test programs: an idle-CPU probe and a stay-alive test app. Both are plain C,
# built for the guest with the canonical SDK, and staged into the private sysroot.
step "Build guest test programs"
mkdir -p "$SYS/usr/local/bin"
PSDK=$SDK
[ -d "$PSDK" ] || PSDK=$CSDK
for p in guigate_idle guigate_app guigate_panic eden_dock_window; do
    src="$ROOT/tools/tests/unittests/gui/$p.c"
    [ "$p" != eden_dock_window ] || src="$ROOT/tools/tests/lib/dock_window.c"
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$PSDK" \
        -mmacosx-version-min=10.15 -O2 -Wno-incompatible-sysroot \
        -I"$ROOT/CoreServices/SkyLightServer" -I"$ROOT/CoreServices/Dock" \
        -o "$T/$p" "$src" -lSystem \
        > "$T/build-$p.log" 2>&1 || {
        grep -aE 'error:|Undefined' "$T/build-$p.log" | head -8 || true
        die "guest test program $p does not build"
    }
    sh "$ROOT/tools/fleet/verify-bin.sh" arm64 "$T/$p" || die "verify-bin failed for $p"
    cmp -s "$T/$p" "$SYS/usr/local/bin/$p" || cp -f "$T/$p" "$SYS/usr/local/bin/$p"
done
echo "CHECK guest-programs-build: PASS"

# Replaces the calling subshell, so that $! is the launcher, which stops QEMU when killed.
desktop() {
    trap - EXIT
    export EDEN_SYSROOT_ARM64="$SYS" EDEN_QEMU_HOLD_ON_RESET=1
    exec sh "$ROOT/tools/qemu/eden-desktop.sh" --arch arm64 --autologin --headless \
        --reuse-img --preset 2560x1600 --hidpi 2 "$@"
}
mount_img() {
    MNT="$T/mnt"
    mkdir -p "$MNT"
    hdiutil attach -imagekey diskimage-class=CRawDiskImage -nobrowse -mountpoint "$MNT" "$1" >/dev/null 2>&1 || {
        MNT=""
        return 1
    }
}
unmount_img() {
    [ -n "$MNT" ] || return 0
    hdiutil detach "$MNT" >/dev/null 2>&1 || hdiutil detach -force "$MNT" >/dev/null 2>&1 || true
    MNT=""
}

# launchd only accepts files owned by root. Writing into an existing file keeps its owner,
# but a new launchd file can only come from a full image build.
update_img() {
    mount_img "$IMG/desktop.hfs.img" || return 1
    ok=0
    while IFS= read -r f; do
        if [ -f "$MNT/$f" ] && [ ! -L "$MNT/$f" ] && [ -f "$SYS/$f" ] && [ ! -L "$SYS/$f" ]; then
            cmp -s "$SYS/$f" "$MNT/$f" || cat "$SYS/$f" > "$MNT/$f" || ok=1
        else
            case "$f" in System/Library/Launch*) ok=1 ;; esac
            echo "$f" >> "$T/img.new.list"
        fi
        [ $ok = 0 ] || break
    done < "$T/img.list"
    [ $ok = 1 ] || [ ! -f "$T/img.new.list" ] || copy_list "$T/img.new.list" "$SYS" "$MNT" || ok=1
    unmount_img
    return $ok
}

esp_kc_matches() {
    [ -f "$IMG/desktop.esp.img" ] && [ -f "$SYS/System/Library/Kernels/kernelcache" ] || return 1
    command -v mcopy >/dev/null 2>&1 || return 1
    rm -f "$T/esp.kc"
    mcopy -i "$IMG/desktop.esp.img" ::/EFI/KERNEL "$T/esp.kc" >/dev/null 2>&1 || return 1
    cmp -s "$SYS/System/Library/Kernels/kernelcache" "$T/esp.kc"
}

touch "$T/img.new"
FULL=1
if [ -f "$IREF" ] && [ -f "$IMG/desktop.hfs.img" ] && esp_kc_matches; then
    step "Update disk image"
    newer "$IREF" "$SYS" |
        grep -vE '\.(h|swiftinterface|swiftmodule|swiftdoc|tbd|a)$|^System/Library/LaunchDaemons/com\.apple\.WindowServer|^etc/' > "$T/img.list" || true
    rm -f "${IREF:?}" # an interrupted update must not look complete
    if update_img; then FULL=0; fi
fi
if [ $FULL = 1 ]; then
    step "Build disk image (once; later runs only update it)"
    rm -rf "${IMG:?}"
    (desktop --img-dir "$IMG" --prepare-img) > "$T/image.log" 2>&1 || {
        tail -5 "$T/image.log"
        die "disk image"
    }
    rm -f "${IMG:?}/desktop.img"
fi
if command -v mcopy >/dev/null 2>&1; then
    rm -f "$T/esp.kc"
    mcopy -i "$IMG/desktop.esp.img" ::/EFI/KERNEL "$T/esp.kc" >/dev/null 2>&1 ||
        die "boot image $IMG/desktop.esp.img is missing EFI/KERNEL"
    cmp -s "$SYS/System/Library/Kernels/kernelcache" "$T/esp.kc" ||
        die "boot image EFI/KERNEL does not match $SYS/System/Library/Kernels/kernelcache"
    assert_kernelcache_current "$SYS" 0 "$T/esp.kc" "${GIVEN:-$CSYS}"
fi
mv -f "$T/img.new" "$IREF"
printf '2560x1600 2\n' > "$IMG/vm-mode"

n=0
while [ -z "$SLOT" ]; do
    for i in ${BOOT_SLOTS:-1 2}; do
        if mkdir "$COORD/bootslot.$i" 2>/dev/null; then
            SLOT=$i
            break
        fi
    done
    [ -z "$SLOT" ] || break
    n=$((n + 1))
    [ $n -lt 300 ] || die "no free boot slot"
    sleep 2
done
echo "gui-interact $$ boot" > "$COORD/bootslot.$SLOT/owner"

step "Boot arm64, then check by terminal commands"
export EDEN_SYSROOT_ARM64="$SYS"
export EDEN_GATE_SHOT="$W/desktop.png"
rm -f "$EDEN_GATE_SHOT"
set +e
/usr/bin/python3 - "$ROOT/tools/tests/lib" "$T" "$IMG" <<'PY'
import os
import re
import shutil
import sys
import time
from pathlib import Path

lib, out, img = sys.argv[1:4]
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

SHELL = ("SkyLightServer", "Dock", "SystemUIServer", "hidd")
BREAK_SKY = os.environ.get("EDEN_BREAK_SKYLIGHT", "") == "1"
BREAK_PANIC = os.environ.get("EDEN_BREAK_PANIC", "") == "1"
PROVE_DOCK = os.environ.get("EDEN_PROVE_DOCK", "") == "1"
DOCK_WINDOW = "/usr/local/bin/eden_dock_window"
DOCK = "/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"


def ps_text(vm, args="command"):
    _, text = vm.run(f"ps -axo {args} 2>/dev/null")
    return text


def dock_edges(image, text):
    """Sharp colour steps along the middle of the Dock shelf. The wallpaper there is smooth, so
    an undrawn Dock gives 0; the shelf border and the tiles give many."""
    m = re.search(r"shelf=(\d+),(\d+),(\d+),(\d+)", text)
    if not m:
        return 0
    x, y, w, h = map(int, m.groups())
    row = [image.pixel(i, y + h // 2) for i in range(max(0, x - 20), min(image.width, x + w + 20))]
    return sum(max(abs(p - q) for p, q in zip(a, b)) >= 16 for a, b in zip(row, row[1:]))


def skylight_pid(vm):
    text = ps_text(vm, "pid,command")
    m = re.search(r"^\s*(\d+)\s+\S*SkyLightServer", text, re.M)
    return int(m.group(1)) if m else None


with EdenVM(img, out) as vm:
    # 1. Login reached the desktop (EdenVM already waited for SystemUIServer and the Dock window).
    rc, ready = vm.run(f"test -f /tmp/systemuiserver.ready && {DOCK_WINDOW}")
    vm.check("login-desktop", rc == 0 and "DOCK-WINDOW OK" in ready, ready)
    if PROVE_DOCK:
        rc, text = vm.run(f"{DOCK_WINDOW} --test-offscreen")
        vm.check("dock-check-fails-offscreen", rc == 0 and "rejected=1 restored=1" in text, text)
    # The window can exist with nothing drawn in it, so look at the picture too.
    drawn = vm.wait_screen("desktop.png", lambda image: dock_edges(image, ready) >= 4)
    vm.check("dock-drawn", drawn, f"edges={dock_edges(vm.screenshot('desktop.png'), ready)} min=4")
    shot = os.environ["EDEN_GATE_SHOT"]
    shutil.copyfile(Path(out) / "pngs" / "desktop.png", shot)
    print(f"screenshot: {shot}", flush=True)
    if PROVE_DOCK:
        # loginwindow restarts a killed Dock at once, so move its program away first.
        try:
            vm.run(f"mv {DOCK} {DOCK}.off && killall -9 Dock")
            vm.wait_until(lambda: "no Dock process" in vm.run(DOCK_WINDOW)[1])
            rc, text = vm.run(DOCK_WINDOW)
            vm.check("dock-check-fails-killed", rc != 0 and "no Dock process" in text, text)
            # The window matched above went away with the Dock, so it was the Dock's.
            vm.check("dock-window-gone-with-dock", "fullscreen_windows=0" in text, text)
            blank = vm.wait_screen("dock-killed.png", lambda image: dock_edges(image, ready) == 0)
            vm.check("dock-drawn-fails-killed", blank)
        finally:
            vm.run(f"mv {DOCK}.off {DOCK}")
        back = vm.wait_until(lambda: vm.run(DOCK_WINDOW)[0] == 0, 60)
        vm.check("dock-returns-after-kill", bool(back), vm.run(DOCK_WINDOW)[1])

    # 2. Desktop programs running.
    procs = ps_text(vm)
    for name in SHELL:
        vm.check(f"running-{name}", name in procs, "" if name in procs else "missing")

    # 3. SkyLightServer returns after kill -9. Its launchd job starts on demand, so starting
    # System Settings below is what asks launchd for a new server (as a user app would).
    old_pid = skylight_pid(vm)
    if BREAK_SKY:
        vm.run("launchctl unload /System/Library/LaunchDaemons/com.apple.WindowServer.plist 2>/dev/null || true")
    if old_pid is not None:
        vm.run(f"kill -9 {old_pid} 2>/dev/null || true")

    # 4. Test apps start and stay alive 20 s.
    apps = [("guigate-app", "/usr/local/bin/guigate_app")]
    if not BREAK_SKY:
        apps.append(("System Settings", "/System/Applications/System Settings.app/Contents/MacOS/System Settings"))
    started = []
    for name, path in apps:
        quoted = f'"{path}"' if " " in path else path
        rc, text = vm.run(f"{quoted} >/tmp/guigate-{name.replace(' ', '-')}.log 2>&1 </dev/null & echo PID=$!")
        m = re.search(r"PID=(\d+)", text)
        if m:
            started.append((name, int(m.group(1))))
        vm.check(f"app-starts-{name}", m is not None, f"pid={m.group(1) if m else None}")

    if old_pid is None:
        vm.check("skylight-recover", False, "no SkyLightServer pid before kill -9")
    else:
        new_pid = None
        deadline = time.monotonic() + 20.0
        while time.monotonic() < deadline:
            vm.serial.pump(0.4)
            cand = skylight_pid(vm)
            if cand and cand != old_pid:
                new_pid = cand
                break
        vm.check("skylight-recover", new_pid is not None, f"old_pid={old_pid} new_pid={new_pid}")

    # Wait 20 s while the serial console keeps being pumped (a panic is still caught).
    vm.run("sleep 20", timeout=30)
    for name, pid in started:
        alive = vm.run(f"kill -0 {pid} 2>/dev/null")[0] == 0
        vm.check(f"app-stays-alive-{name}", alive, f"pid={pid}")
    procs = ps_text(vm)
    missing = [name for name in SHELL if name not in procs]
    vm.check("shell-after-recover", not missing, "missing=" + ",".join(missing))

    # 5. Idle CPU within the present limit (2%, from P2-LIVE-63).
    rc, idle = vm.run("/usr/local/bin/guigate_idle 5 2.0", timeout=20)
    m = re.search(r"GUIGATE-IDLE avg_pct=([\d.-]+) limit=([\d.]+) ticks=(\d+)", idle)
    avg = float(m.group(1)) if m else -1.0
    vm.check("idle-cpu", rc == 0 and m is not None and 0.0 <= avg <= 2.0,
             f"avg_pct={avg} limit=2.0")

    # The desktop after the window server restart, for the log. Not a check: see step 1 for the Dock.
    print(f"Dock window after the server restart: {vm.run(DOCK_WINDOW)[1]}", flush=True)

    # 6. Optional negative check: panic the kernel and let serial_clean catch it.
    if BREAK_PANIC:
        vm.run("/usr/local/bin/guigate_panic 1 >/tmp/guigate-panic.log 2>&1 </dev/null & echo PID=$!")
        deadline = time.monotonic() + 20.0
        while time.monotonic() < deadline:
            vm.serial.pump(0.4)
            if re.search(r"panic\(|Kernel panic", vm.serial.text()):
                break
        time.sleep(0.5)
        vm.serial.pump(0.5)
        vm.check("panic-injected", bool(re.search(r"panic\(|Kernel panic", vm.serial.text())))

    sys.exit(vm.finish())
PY
rc=$?
set -e
# The proof moves the Dock program inside the image: rebuild the image on the next run.
[ -z "${EDEN_PROVE_DOCK:-}" ] || rm -f "${IREF:?}"

if [ $rc != 0 ]; then
    stop_vms
    KEEP=1
    rm -rf "${T:?}/sysroot"
    die "see the FAIL lines above; serial log: $T/serial.log"
fi
if [ -z "$GIVEN" ] && [ -z "${EDEN_BREAK_SKYLIGHT:-}" ] && [ -z "${EDEN_BREAK_PANIC:-}" ]; then
    sh "$EV" record gui "$T/tested"
    { sh "$PROGRAMS" save "$T/tested" "$SYS" && sh "$PROGRAMS" promote; } ||
        echo "warning: shared sysroot not updated" >&2
fi
step "PASS"
echo "HB-GUI-interact: PASS"
