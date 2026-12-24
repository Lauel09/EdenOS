#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-GUI-interact-gate.sh -- Builds every UI program from the working tree, boots the real
# desktop at 1x and 2x together, and fails on slow or wrong responses to a real pointer.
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
# A guest that panics is stopped, and its serial log and all-CPU backtrace are saved under
# ../build/evidence/gui-panic-*. Environment:
#   EDEN_KEEP_PANIC_VM=1  hold that VM (and its boot slot) for up to 30 min for a debugger
#   EDEN_GUI_MACREF=1     also compare NSWindow mouse events with macOS, check by check
#   EDEN_GUI_BREAK=LIST   break an input on purpose to show that a check fails (popover,
#                         cost, settle, hid, panic); never records a pass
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
[ -z "${EDEN_GUI_BREAK:-}" ] || FORCE=1
[ "${EDEN_GUI_MACREF:-0}" = 0 ] || FORCE=1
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

if [ -n "$GIVEN" ]; then
    SYS="$T/sysroot" IMG="$T/img2" IREF="$T/img.ref"
    cp -cR "$GIVEN" "$SYS"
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
        # The kernel and kexts are also on the boot volume, so they need a new image.
        if grep -qE '^(System/Library/(Extensions|Kernels|KernelCollections)|EFI|BOOT)/' "$T/sys.list"; then
            rm -f "${W:?}/img.ref"
        fi
    fi
    mv -f "$T/sync.ref" "$W/sync.ref"
    # Keep isolated $SYS/Applications deterministic (stock Alacritty.app + Beacon.app only)
    # so third-party or test .app bundles copied from $CSYS/Applications cannot shift Dock
    # tile geometry away from the 6-tile layout expected by gui_interact_driver.py.
    if [ -d "$SYS/Applications" ]; then
        APPS_CHANGED=0
        for app in "$SYS/Applications"/*.app; do
            [ -e "$app" ] || [ -L "$app" ] || continue
            case "$(basename -- "$app")" in
                Alacritty.app|Beacon.app) ;;
                *)
                    rm -rf "${app:?}"
                    APPS_CHANGED=1
                    ;;
            esac
        done
        if [ ! -d "$SYS/Applications/Beacon.app" ] && [ -d "$SYS/System/Applications/Beacon.app" ]; then
            cp -cR "$SYS/System/Applications/Beacon.app" "$SYS/Applications/Beacon.app"
            APPS_CHANGED=1
        fi
        if [ "$APPS_CHANGED" = 1 ]; then
            rm -f "${IREF:?}"
        fi
    fi
    assert_current System/Library/Frameworks/IOKit.framework/Versions/A/IOKit Kernel/IOKitUser/hid.subproj
    KX=$(cd "$CSYS" && find System/Library/Extensions/EdenVirtIOHID.kext -type f -name EdenVirtIOHID | head -1)
    assert_current "${KX:-EdenVirtIOHID.kext}" Kernel/Extensions/EdenVirtIOHID
    KX_GPU=$(cd "$CSYS" && find System/Library/Extensions/IOVirtIOGPU.kext -type f -name IOVirtIOGPU | head -1)
    assert_current "${KX_GPU:-IOVirtIOGPU.kext}" Kernel/Extensions/IOVirtIOGPU
    KX_HDA=$(cd "$CSYS" && find System/Library/Extensions/EdenIntelHDA.kext -type f -name EdenIntelHDA | head -1)
    assert_current "${KX_HDA:-EdenIntelHDA.kext}" Kernel/Extensions/EdenIntelHDA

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
                "$CC" --sysroot="$SDK" -mmacos-version-min=10.15 -w -O2 -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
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

# A deliberate panic is asked for in the guest's start script. It must not stay in the cached
# sysroot or image, where it would panic a later run or anyone who boots them.
case ",${EDEN_GUI_BREAK:-}," in
    *,panic,*)
        if [ -z "$GIVEN" ]; then
            cp -cR "$SYS" "$T/sysroot"
            SYS="$T/sysroot" IMG="$T/img2" IREF="$T/img.ref"
        fi ;;
esac

# The guest agent runs the input test and reads the compositor's counters (gui_probes.py).
step "Build guest test programs"
mkdir -p "$SYS/usr/local/bin"
PSDK=$SDK
[ -d "$PSDK" ] || PSDK=$CSDK
PROBES=agent
[ "${EDEN_GUI_MACREF:-0}" = 0 ] || PROBES="agent nsevent"
# shellcheck disable=SC2086
sh "$ROOT/tools/tests/desktop-e2e/build-gui-probes.sh" arm64 "$PSDK" "$SYS" "$T/probes" $PROBES \
    > "$T/probes.log" 2>&1 || {
    grep -aE 'error:|Undefined|FAIL' "$T/probes.log" | head -8 || true
    die "a guest test program does not build"
}
# Unchanged programs keep their date, so that the disk image is not rewritten for nothing.
for f in "$T"/probes/*; do
    cmp -s "$f" "$SYS/usr/local/bin/$(basename "$f")" || cp -f "$f" "$SYS/usr/local/bin/"
done

# The guest reports its own process list; that is how the test knows whether an app quit.
cat > "$T/ps.sh" <<'PS'
#!/bin/sh
/usr/local/bin/guigate-agent &
while :; do echo "GUIGATE-PS BEGIN"; ps -axo command; echo "GUIGATE-PS END"; sleep 1; done
PS
cat > "$T/ps.plist" <<'PL'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>org.edenos.guigate-ps</string>
<key>ProgramArguments</key><array><string>/bin/sh</string><string>/usr/local/bin/guigate-ps</string></array>
<key>RunAtLoad</key><true/>
<key>StandardOutPath</key><string>/dev/console</string>
</dict></plist>
PL
case ",${EDEN_GUI_BREAK:-}," in
    *,panic,*) # a real kernel panic once the test is under way
        sed 's|guigate-agent &|guigate-agent --panic-after 45 \&|' "$T/ps.sh" > "$T/ps.panic"
        mv -f "$T/ps.panic" "$T/ps.sh" ;;
esac
cp "$T/ps.sh" "$SYS/usr/local/bin/guigate-ps"
chmod 755 "$SYS/usr/local/bin/guigate-ps"
cp "$T/ps.plist" "$SYS/System/Library/LaunchDaemons/org.edenos.guigate-ps.plist"

# Replaces the calling subshell, so that $! is the launcher, which stops QEMU when killed.
desktop() { # SCALE [args...]
    trap - EXIT
    s=$1
    shift
    r=2560x1600
    [ "$s" = 2 ] || r=1280x800
    export EDEN_SYSROOT_ARM64="$SYS" EDEN_QEMU_REL_MOUSE=1 EDEN_QEMU_HOLD_ON_RESET=1
    exec sh "$ROOT/tools/qemu/eden-desktop.sh" --arch arm64 --autologin --headless \
        --reuse-img --preset "$r" --hidpi "$s" "$@"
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

touch "$T/img.new"
FULL=1
if [ -f "$IREF" ] && [ -f "$IMG/desktop.hfs.img" ]; then
    step "Update disk image"
    newer "$IREF" "$SYS" |
        grep -vE '\.(h|swiftinterface|swiftmodule|swiftdoc|tbd|a)$|^System/Library/LaunchDaemons/com\.apple\.WindowServer|^etc/' > "$T/img.list" || true
    rm -f "${IREF:?}" # an interrupted update must not look complete
    if update_img; then FULL=0; fi
fi
if [ $FULL = 1 ]; then
    step "Build disk image (once; later runs only update it)"
    rm -rf "${IMG:?}"
    (desktop 2 --img-dir "$IMG" --prepare-img) > "$T/image.log" 2>&1 || {
        tail -5 "$T/image.log"
        die "disk image"
    }
    rm -f "${IMG:?}/desktop.img"
fi
mv -f "$T/img.new" "$IREF"
mkdir -p "$T/img1"
cp -c "$IMG/desktop.hfs.img" "$IMG/desktop.esp.img" "$T/img1/"
if mount_img "$T/img1/desktop.hfs.img"; then
    plutil -replace EnvironmentVariables.EDEN_HIDPI -string 1 "$MNT/System/Library/LaunchDaemons/com.apple.WindowServer.plist"
    echo 1280x800@1x > "$MNT/private/etc/eden-display-mode"
    echo 1280x800@1x > "$T/img1/.display-mode"
    unmount_img
else
    step "Build 1x disk image (no hdiutil)"
    rm -rf "${T:?}/img1"
    (desktop 1 --img-dir "$T/img1" --prepare-img) > "$T/image1.log" 2>&1 || {
        tail -5 "$T/image1.log"
        die "1x disk image"
    }
    rm -f "$T/img1/desktop.img"
fi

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
step "Boot 1x and 2x, then test"
desktop 2 --img-dir "$IMG" --qmp "$T/q2" --serial-log "$T/serial2.log" > "$T/qemu2.log" 2>&1 </dev/null &
VM2=$!
QPIDS="$VM2"
desktop 1 --img-dir "$T/img1" --qmp "$T/q1" --serial-log "$T/serial1.log" > "$T/qemu1.log" 2>&1 </dev/null &
VM1=$!
QPIDS="$QPIDS $VM1"
drive() { # SCALE [args...]
    s=$1
    shift
    timeout 400 python3 "$ROOT/tools/tests/desktop-e2e/gui_interact_driver.py" --scale "$s" --qmp "$T/q$s" \
        --serial "$T/serial$s.log" --shots "$T" "$@" > "$T/result$s" 2>&1
}
rc=0
drive 2 --speed-done "$T/speed" & P2=$!
MACREF=""
[ "${EDEN_GUI_MACREF:-0}" = 0 ] || MACREF="--nsevent $T/nsevent-eden.log"
# shellcheck disable=SC2086
drive 1 --wait-for "$T/speed" $MACREF & P1=$!
wait $P2 || rc=1
wait $P1 || rc=1
cat "$T/result2" "$T/result1"

# A panicked guest is still there: save what it knows before it is stopped.
PANICKED=""
for s in 2 1; do
    crc=0
    timeout 300 python3 "$ROOT/tools/tests/desktop-e2e/panic_capture.py" --serial "$T/serial$s.log" \
        --qmp "$T/q$s" --kernel "$SYS/System/Library/Kernels/kernel" \
        --kexts "$SYS/System/Library/Extensions" --log "$T/qemu$s.log" --log "$T/result$s" \
        --out "$BUILD/evidence/gui-panic-$(date +%Y%m%d-%H%M%S)-$$-${s}x" || crc=$?
    [ $crc = 1 ] || { rc=1 PANICKED="$PANICKED $s"; echo "CHECK no-panic@${s}x: FAIL"; }
done
if [ -n "$PANICKED" ] && [ "${EDEN_KEEP_PANIC_VM:-0}" != 0 ]; then
    held=""
    for s in 2 1; do
        p=$VM1
        [ $s = 1 ] || p=$VM2
        case " $PANICKED " in
            *" $s "*)
                held="$held $p"
                echo "Held ${s}x VM, launcher pid $p (kill it when done). Attach with:"
                echo "  sh tools/qemu/eden-debug.sh attach --socket $T/q$s.gdb --kernel $SYS/System/Library/Kernels/kernel" ;;
            *) kill "$p" 2>/dev/null || true ;;
        esac
    done
    end=$(($(date +%s) + 1800))
    for p in $held; do
        while kill -0 "$p" 2>/dev/null && [ "$(date +%s)" -lt $end ]; do sleep 2; done
    done
fi

if [ "${EDEN_GUI_MACREF:-0}" != 0 ]; then
    step "Compare NSWindow mouse events with macOS"
    sh "$ROOT/tools/tests/diff-oracle.sh" run-host \
        "$ROOT/tools/tests/apitests/appkit/mouse_event_order_test.m" "$T/nsevent-host.log" \
        -- -fobjc-arc -Wno-unused-parameter -framework AppKit || die "the macOS reference does not run"
    sh "$ROOT/tools/tests/diff-oracle.sh" compare "$T/nsevent-host.log" "$T/nsevent-eden.log" eden || rc=1
    echo "Not covered by this comparison: hardware to application event queue (HID, window server,"
    echo "coalescing), choosing among windows, activation and first-mouse clicks, +mouseLocation,"
    echo "+pressedMouseButtons, and visible windows."
fi

if [ $rc != 0 ]; then
    stop_vms
    KEEP=1
    rm -rf "${T:?}/img1" "${T:?}/img2" "${T:?}/sysroot"
    rm -f "${T:?}/frame1.ppm" "${T:?}/frame2.ppm"
    die "see the FAIL lines above; screenshots and serial logs: $T"
fi
if [ -z "$GIVEN" ] && [ -z "${EDEN_GUI_BREAK:-}" ]; then
    sh "$EV" record gui "$T/tested"
    { sh "$PROGRAMS" save "$T/tested" "$SYS" && sh "$PROGRAMS" promote; } ||
        echo "warning: shared sysroot not updated" >&2
fi
step "PASS"
echo "HB-GUI-interact: PASS"
