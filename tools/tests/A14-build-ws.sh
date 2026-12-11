#!/bin/sh
# A14: build WindowServer for arm64 into ../build/sysroot-arm64.
#
# WindowServer links AppKit, which needs the framework chain that A12 did not
# stage: OpenGL -> CoreText -> CoreData -> QuartzCore -> AppKit.  Each is
# built with the A12 arm64 bmake environment (same top-Makefile variable
# capture, MAKEOBJDIRPREFIX=out/arm64-obj, -j2, per-component build lock so
# BULKTEST and other lanes can interleave).  Then the seven WindowServer
# sources are compiled with the top-Makefile recipe adapted to arm64, and the
# binary is staged both as /usr/local/bin/WindowServer and as the
# WindowServer.app bundle the D16 plist expects.
#
# Usage: tools/tests/A14-build-ws.sh
# Exit: 0 = PASS (binary + app staged arm64), 2 = prerequisites missing,
#       1 = a build step failed.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
cd "$ROOT" || exit 1

[ -d "$SDK" ] || { echo "A14-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -f "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" ] \
    || { echo "A14-build: SKIP arm64 Foundation not staged (run A12 build)" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "A14-build: SKIP toolchain clang missing" >&2; exit 2; }

# --- build lock (bounded, per step) ----------------------------------------
lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "A14-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'A14 %s %s\n' "$$" "$1" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() {
    [ "${LOCKED:-0}" = 1 ] && rm -rf "$COORD/buildlock"
    LOCKED=0
}
trap 'lock_release' EXIT INT TERM

# --- arm64 compiler wrappers (A12-build-d12d14.sh pattern) -----------------
_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
command -v bison >/dev/null && export YACC="$(command -v bison) -y"
command -v flex >/dev/null && export LEX="$(command -v flex)"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK \
    MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang \
    HOST_CXX=/usr/bin/clang++

# MAKEOBJDIR mk dirs: with MAKEOBJDIRPREFIX the objdir is prefix + source dir.
OBJROOT="$BUILD/out/arm64-obj$ROOT"
FWONLY=${A14_FWONLY:-0}

fw_built() { # $1=fw
    [ -f "$SYSROOT/System/Library/Frameworks/$1.framework/Versions/A/$1" ]
}

# --- missing framework chain ------------------------------------------------
# Order and dependencies: Frameworks/Makefile SUBDIR + SUBDIR_DEPEND_*.
for fw in OpenGL CoreText CoreData QuartzCore AppKit; do
    if fw_built "$fw"; then
        echo "A14-build: $fw already staged arm64, skipping"
        continue
    fi
    echo "A14-build: $fw (arm64)"
    lock_acquire "bmake Frameworks/$fw"
    bmake -C "$ROOT/Frameworks/$fw" "$@" -j2 all || {
        lock_release
        echo "A14-build: FAIL $fw arm64 build" >&2
        exit 1
    }
    lock_release
    if [ "$fw" = CoreText ]; then
        # Font resources: AppKit asks CoreText for Inter/Nimbus; stage the
        # config + fonts the recipe's installresources target prepares.
        lock_acquire "bmake Frameworks/CoreText installresources"
        bmake -C "$ROOT/Frameworks/CoreText" "$@" -j2 installresources || \
            echo "A14-build: WARN CoreText installresources failed (fonts may not render)" >&2
        lock_release
    fi
    fw_built "$fw" || { echo "A14-build: FAIL $fw binary not staged" >&2; exit 1; }
done

if [ "$FWONLY" = 1 ]; then
    echo "A14-build: FWONLY pass done"
    exit 0
fi

# --- WindowServer helper libraries (already arm64; bmake is incremental) ----
echo "A14-build: helper libs (libevdev, mtdev, libinput, MiscLibs)"
lock_acquire "bmake WindowServer helper libs"
bmake -C "$ROOT/CoreServices/WindowServer/libevdev" "$@" -j2 all || { lock_release; echo "A14-build: FAIL libevdev" >&2; exit 1; }
bmake -C "$ROOT/CoreServices/WindowServer/mtdev" "$@" -j2 all || { lock_release; echo "A14-build: FAIL mtdev" >&2; exit 1; }
bmake -C "$ROOT/CoreServices/WindowServer/libinput" "$@" -j2 all || { lock_release; echo "A14-build: FAIL libinput" >&2; exit 1; }
bmake -C "$ROOT/Libraries/MiscLibs" "$@" -j2 all || { lock_release; echo "A14-build: FAIL MiscLibs" >&2; exit 1; }
# SkyLight: client lookup order now tries Apple's com.apple.windowserver
# first (Docs/arm64/A14.md 11.1), ravyn name second.
bmake -C "$ROOT/Frameworks/SkyLight" "$@" -j2 all || { lock_release; echo "A14-build: FAIL SkyLight" >&2; exit 1; }
lock_release

WS_SRC="$ROOT/CoreServices/WindowServer"
WS_OBJ="$OBJROOT/CoreServices/WindowServer"
WS_MISC="$OBJROOT/Libraries/MiscLibs"
WS_FILES="main WindowServer WSInput WSDisplay BSDFramebuffer WSAppRecord WSWindowRecord"
CLANG="$TC/usr/bin/clang"
mkdir -p "$WS_OBJ/ws.obj"

WS_CFLAGS="--target=aarch64-apple-darwin -c -fobjc-arc -fobjc-exceptions -g \
-D__WSRPC -D__ravynos__ -pthread -mmacos-version-min=10.15 --sysroot=$SDK \
-I$WS_SRC -I$WS_SRC/libinput/src -I$WS_SRC/libinput/include \
-I$ROOT/Frameworks -I$WS_SRC/libxkbcommon/include \
-I$ROOT/CoreServices -I$ROOT/Frameworks/Foundation/Headers \
-I$OBJROOT/Frameworks/AppKit/hdr -Wno-nullability-completeness"

echo "A14-build: compiling WindowServer sources (arm64)"
for f in $WS_FILES; do
    # shellcheck disable=SC2086
    "$CLANG" $WS_CFLAGS -o "$WS_OBJ/ws.obj/$f.o" "$WS_SRC/$f.m" || {
        echo "A14-build: FAIL compile $f.m" >&2
        exit 1
    }
done

echo "A14-build: linking WindowServer (arm64)"
# shellcheck disable=SC2086
"$CLANG" --target=aarch64-apple-darwin -mmacos-version-min=10.15 --sysroot="$SDK" \
    --ld-path="$TC/usr/bin/ld64" -pthread \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$WS_OBJ/WindowServer" \
    "$WS_OBJ/ws.obj/main.o" "$WS_OBJ/ws.obj/WindowServer.o" \
    "$WS_OBJ/ws.obj/WSInput.o" "$WS_OBJ/ws.obj/WSDisplay.o" \
    "$WS_OBJ/ws.obj/BSDFramebuffer.o" "$WS_OBJ/ws.obj/WSAppRecord.o" \
    "$WS_OBJ/ws.obj/WSWindowRecord.o" \
    "$WS_OBJ/libinput/libinput.a" "$WS_OBJ/libinput/libquirks.a" \
    "$WS_OBJ/libinput/libinput-util.a" "$WS_OBJ/libinput/libfilter.a" \
    "$WS_OBJ/libevdev/libevdev.a" "$WS_OBJ/mtdev/libmtdev.a" \
    "$WS_MISC/libepoll.a" "$WS_MISC/libudev.a" "$WS_MISC/libxkbcommon-stub.a" \
    -framework AppKit -framework Foundation -framework CoreGraphics \
    -framework Onyx2D -framework CoreFoundation -lobjc -lSystem -lm || {
    echo "A14-build: FAIL WindowServer link" >&2
    exit 1
}

# --- stage ------------------------------------------------------------------
echo "A14-build: staging WindowServer + app bundle"
mkdir -p "$SYSROOT/usr/local/bin" \
         "$SYSROOT/System/Library/CoreServices/WindowServer.app/Contents/MacOS" \
         "$SYSROOT/System/Library/CoreServices/WindowServer.app/Contents/Resources" \
         "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework/Resources" \
         "$SYSROOT/System/Library/LaunchDaemons"
cp -f "$WS_OBJ/WindowServer" "$SYSROOT/usr/local/bin/WindowServer"
cp -f "$WS_OBJ/WindowServer" \
    "$SYSROOT/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"
# Apple's job runs the server out of SkyLight.framework/Resources (11.1).
cp -f "$WS_OBJ/WindowServer" \
    "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework/Resources/WindowServer"
cp -f "$WS_SRC/Info.plist" \
    "$SYSROOT/System/Library/CoreServices/WindowServer.app/Contents/Info.plist"
cp -f "$WS_SRC/Icon.png" "$WS_SRC"/*.quirks "$WS_SRC"/Cursors/*.png "$WS_SRC"/Decorations/*.png \
    "$SYSROOT/System/Library/CoreServices/WindowServer.app/Contents/Resources/"
chmod 755 "$SYSROOT/usr/local/bin/WindowServer" \
    "$SYSROOT/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer" \
    "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework/Resources/WindowServer"

# Apple job identity (host: /System/Library/LaunchDaemons/com.apple.WindowServer.plist,
# label + ProgramArguments + MachServices + POSIXSpawnType, Docs/arm64/A14.md 11.1).
# No RunAtLoad: the draw gates and login stay in control of when it starts.
cat > "$SYSROOT/System/Library/LaunchDaemons/com.apple.WindowServer.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>com.apple.WindowServer</string>
	<key>ProgramArguments</key>
	<array>
		<string>/System/Library/PrivateFrameworks/SkyLight.framework/Resources/WindowServer</string>
		<string>-daemon</string>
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
		<key>com.apple.iohideventsystem</key><true/>
		<key>com.apple.backboard.hid-services.xpc</key><true/>
		<key>com.apple.SpatialConnect.host</key><true/>
		<key>com.apple.VirtualDisplay</key><true/>
	</dict>
	<!-- A14 draw gate: the proof marker/pixels need these two bring-up
	     variables.  Apple's plist has no EnvironmentVariables; this is gate
	     configuration, not a protocol claim (Docs/arm64/A14.md 17). -->
	<key>EnvironmentVariables</key>
	<dict>
		<key>RV_DRAW_PROOF</key>
		<string>1</string>
		<key>LIBINPUT_QUIRKS_DIR</key>
		<string>/System/Library/CoreServices/WindowServer.app/Contents/Resources</string>
	</dict>
	<!-- Gate-only console capture: launchd gives a job /dev/null when these
	     are absent, so the A14WS markers (check-in, draw OK) would not reach
	     the serial log the gate reads.  Apple's plist has neither key; this
	     changes only where our bring-up diagnostics are written. -->
	<key>StandardErrorPath</key>
	<string>/dev/console</string>
	<key>StandardOutPath</key>
	<string>/dev/console</string>
</dict>
</plist>
PLIST

# Draw-proof job: manual load (no RunAtLoad) so other gates' boots are
# unaffected; RV_DRAW_PROOF paints the magenta proof rect + D16WS-DRAW-OK.
cat > "$SYSROOT/System/Library/LaunchDaemons/org.ravyn.wsdraw.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>com.ravynos.WindowServer</string>
	<key>ProgramArguments</key>
	<array>
		<string>/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer</string>
		<string>-x</string>
		<string>-v</string>
	</array>
	<key>EnvironmentVariables</key>
	<dict>
		<key>LIBINPUT_QUIRKS_DIR</key>
		<string>/System/Library/CoreServices/WindowServer.app/Contents/Resources</string>
		<key>RV_DRAW_PROOF</key>
		<string>1</string>
	</dict>
	<key>MachServices</key>
	<dict>
		<key>com.ravynos.WindowServer</key>
		<true/>
	</dict>
	<key>StandardErrorPath</key>
	<string>/dev/console</string>
	<key>StandardOutPath</key>
	<string>/dev/console</string>
</dict>
</plist>
PLIST

# --- client probes: arm64 AppKit load + a tiny WindowServer client ---------
# Both are guest probes, installed under /usr/local/bin only (never Apple
# paths).  d16appkit pins that the freshly staged AppKit links and runs;
# a14wsclient exercises the real client connection: bootstrap_look_up of
# com.ravynos.WindowServer, app registration, kWSWindowCreate + client shm
# surface, and a window the compositor must paint.
echo "A14-build: client probes (d16appkit, a14wsclient arm64)"
CLIENT_FLAGS="--target=aarch64-apple-darwin -fobjc-arc -fobjc-exceptions -g \
-mmacos-version-min=10.15 --sysroot=$SDK -I$ROOT/Frameworks \
-I$ROOT/Frameworks/AppKit/Headers -I$ROOT/Frameworks/Foundation/Headers"
for c in d16appkit:tools/tests/d16appkit.m a14wsclient:tools/tests/a14wsclient.m \
         a14o2probe:tools/tests/a14o2probe.m \
         a14-nslogprobe:tools/tests/a14-nslogprobe.m; do
    name=${c%%:*}; src=${c#*:}
    # shellcheck disable=SC2086
    "$CLANG" $CLIENT_FLAGS -o "$WS_OBJ/$name" "$ROOT/$src" \
        --ld-path="$TC/usr/bin/ld64" -pthread \
        -F"$SYSROOT/System/Library/Frameworks" \
        -framework AppKit -framework Foundation -framework CoreGraphics \
        -framework Onyx2D -framework CoreFoundation -lobjc -lSystem -lm || {
        echo "A14-build: FAIL client $name" >&2
        exit 1
    }
    cp -f "$WS_OBJ/$name" "$SYSROOT/usr/local/bin/$name"
    chmod 755 "$SYSROOT/usr/local/bin/$name"
done

echo "A14-build: staged products (expect Mach-O arm64):"
for p in usr/local/bin/WindowServer usr/local/bin/d16appkit \
         usr/local/bin/a14wsclient usr/local/bin/a14o2probe \
         usr/local/bin/a14-nslogprobe \
         System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer \
         System/Library/Frameworks/AppKit.framework/Versions/A/AppKit \
         System/Library/Frameworks/CoreText.framework/Versions/A/CoreText \
         System/Library/Frameworks/CoreData.framework/Versions/A/CoreData \
         System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore \
         System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL; do
    if [ -e "$SYSROOT/$p" ]; then
        printf '  %-64s %s\n' "$p" "$(file -b "$SYSROOT/$p" 2>/dev/null | cut -c1-56)"
    else
        echo "A14-build: FAIL missing staged $SYSROOT/$p" >&2; exit 1
    fi
done
case "$(file -b "$SYSROOT/usr/local/bin/WindowServer")" in
    *arm64*) ;;
    *) echo "A14-build: FAIL WindowServer not arm64" >&2; exit 1 ;;
esac
echo "A14-build: WindowServer depends on:"
"$TC/usr/bin/otool" -L "$SYSROOT/usr/local/bin/WindowServer" 2>/dev/null | sed -n '2,12p' | sed 's/^/    /'
echo "A14-build: PASS"
