#!/bin/sh
# A11: build the DarwinBoot D9a/D9b/D10/D11 arm64 products into
# ../build/sysroot-arm64 (never the x86_64 sysroot):
#   usr/local/bin/cftest   (D9a: CoreFoundation plist parse, tools/tests)
#   usr/local/bin/rngtest  (D10: getentropy/arc4random, tools/tests)
#   usr/local/bin/xpctest  (D11: XPC client/server, tools/tests)
#   usr/sbin/syslogd       (D10: BSD/usr.sbin/syslogd, installs its plist
#                           + /private/etc/{asl.conf,syslog.conf} itself)
#   usr/sbin/notifyd       (D10: BSD/usr.sbin/notifyd, installs its plist
#                           + /private/etc/notify.conf itself)
#   usr/lib/libbsm.0.dylib (dependency of both daemons, -lbsm;
#                           Libraries/openbsm/libbsm installs to SDK+sysroot)
# ICU, CoreFoundation and /bin/launchctl are already staged arm64
# (lane A3; tools/tests/wA3-build-arm64.sh verifies them).
#
# Recipes mirror: top Makefile:205-230 (test tools, arm64 SDK/sysroot and
# --target=aarch64-apple-darwin substituted), BSD/usr.sbin/{syslogd,
# notifyd}/Makefile to-sysroot targets, and the macbuild.sh --target-arch
# arm64 variable set (macbuild.sh:289-298, a3-scoped.sh env pattern).
# Takes coord/buildlock (bounded 600s), -j2. Usage:
#   tools/tests/A11-build-d9d11.sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
cd "$ROOT" || exit 1

[ -d "$SDK" ] || { echo "A11-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -f "$SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" ] \
    || { echo "A11-build: SKIP arm64 CoreFoundation not staged (lane A3 product missing)" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "A11-build: SKIP toolchain clang missing" >&2; exit 2; }

# --- build lock (bounded) ---------------------------------------------------
_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "A11-build: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'A11 %s A11-build-d9d11\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

# --- arm64 compiler wrappers (macbuild.sh:114-116 generation) ---------------
_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
# mig preprocesses .defs with clang; the launchd rule passes no --sysroot, so
# <mach/*.defs> would not resolve, and the SDK's mach_types.defs lacks the
# kernel port types (mach_port_move_send_t). Wrap mig with the arm64 SDK
# sysroot and the kernel .defs dir (the liblaunch rule gets these via its own
# MIG_FLAGS).
printf '#!/bin/sh\nexec "%s/usr/bin/mig" --sysroot="%s" -I"%s/Kernel/xnu/osfmk" "$@"\n' "$TC" "$SDK" "$ROOT" > "$_wrapdir/mig"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64" "$_wrapdir/mig"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export PATH="$_wrapdir:$PATH"
export MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
# CFLAGS from the environment only (a3-scoped.sh): a cmdline CFLAGS would
# override every component Makefile's own CFLAGS assignment.
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
command -v bison >/dev/null && export YACC="$(command -v bison) -y"
command -v flex >/dev/null && export LEX="$(command -v flex)"

# Top-Makefile plumbing vars (A7-build-libxpc.sh capture pattern), arm64
# overrides applied after capture.
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
# Values may contain spaces (PROD_FAMILY=Pre Alpha): accumulate as quoted
# positional params, never a word-split string (a3-scoped.sh pattern).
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

# bmake does not rebuild on CFLAGS/header changes (AGENTS.md): stale
# objects from earlier flag sets (e.g. $INODE64-suffixed references) would
# survive into the link. Delete this component's objdir first.
rm -rf "$BUILD/out/arm64-obj$ROOT/Libraries/openbsm/libbsm" \
    "$BUILD/out/arm64-obj$ROOT/BSD/usr.sbin/syslogd" \
    "$BUILD/out/arm64-obj$ROOT/BSD/usr.sbin/notifyd"
# The MIG stubs are regenerated by the Makefile rules (which now initialize
# the OOL-ports copy field); drop them so the rule runs again.
rm -f "$BUILD/out/arm64-obj$ROOT/Libraries/Libsystem/liblaunch/jobUser.c" \
    "$BUILD/out/arm64-obj$ROOT/Libraries/Libsystem/liblaunch/jobUser.o" \
    "$BUILD/out/arm64-obj$ROOT/BSD/sbin/launchd/jobServer.c" \
    "$BUILD/out/arm64-obj$ROOT/BSD/sbin/launchd/jobServer.o"

# arm64 SDK still carries seeded MacOSX.sdk .tbd stubs that the x86_64 SDK
# build removed (Libraries/Libsystem/Makefile:132 rm libSystem.tbd +
# libSystem.B.tbd; libsystem_notify/Makefile:54 rm its .tbd). Under bmake's
# --ld-path, ld64 is strict: it takes exports from libSystem.tbd (which
# lacks the private __notify_lib_* symbols notifyd needs) and rejects
# direct -lsystem_notify (umbrella-only lib). Removing the stubs makes
# ld64 fall back to the real dylibs, whose libSystem.B re-export chain
# resolves notifyd's symbols exactly as on x86_64. Idempotent.
rm -f "$SDK/usr/lib/libSystem.tbd" "$SDK/usr/lib/libSystem.B.tbd" \
    "$SDK/usr/lib/system/libsystem_notify.tbd"

echo "A11-build: libbsm (arm64 SDK+sysroot)"
bmake -C "$ROOT/Libraries/openbsm/libbsm" "$@" -j2 all
echo "A11-build: syslogd -> sysroot-arm64/usr/sbin + plist + etc confs"
bmake -C "$ROOT/BSD/usr.sbin/syslogd" "$@" -j2 all
echo "A11-build: notifyd -> sysroot-arm64/usr/sbin + plist + etc conf"
bmake -C "$ROOT/BSD/usr.sbin/notifyd" "$@" -j2 all
echo "A11-build: liblaunch (legacy-IPC fd send) -> SDK+sysroot"
bmake -C "$ROOT/Libraries/Libsystem/liblaunch" "$@" -j2 all
echo "A11-build: launchd (legacy-IPC fd receive/reply) -> sysroot-arm64/sbin"
bmake -C "$ROOT/BSD/sbin/launchd" "$@" -j2 all

# The daemons' Makefiles install the plists into LaunchDaemons, where the
# multi-user bootstrap starts them before login:. BULKTEST cycle320
# bisect: com.apple.syslogd.plist there hangs the arm64 boot (launchd
# stalls after its first launchctl checkin; notifyd alone and the
# frameworks are fine). The x86_64 D10 gate loaded the same plists only
# after the single-user shell exited, so stage them in a non-autoloaded
# dir and have the d9d11 driver load them after login (same launchd
# path, after bootstrap). Binaries/confs stay staged normally.
PLISTDIR=$SYSROOT/usr/local/share/A11/LaunchDaemons
mkdir -p "$PLISTDIR"
for pl in com.apple.syslogd.plist com.apple.notifyd.plist; do
    mv -f "$SYSROOT/System/Library/LaunchDaemons/$pl" "$PLISTDIR/$pl"
done

echo "A11-build: cftest/rngtest/xpctest/sctest (direct clang, arm64)"
TMP=$(mktemp -d "${TMPDIR:-/tmp}/A11build.XXXXXX")
trap 'rm -rf "$COORD/buildlock" "$TMP"' EXIT INT TERM
mkdir -p "$SYSROOT/usr/local/bin"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -fconstant-cfstrings \
    -mmacos-version-min=10.15 --sysroot="$SDK" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$TMP/cftest" "$ROOT/tools/tests/cftest.c" -framework CoreFoundation
"$TC/usr/bin/clang" --target=aarch64-apple-darwin \
    -mmacos-version-min=10.15 --sysroot="$SDK" \
    -o "$TMP/rngtest" "$ROOT/tools/tests/rngtest.c"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -fblocks \
    -mmacos-version-min=10.15 --sysroot="$SDK" \
    -o "$TMP/xpctest" "$ROOT/tools/tests/xpctest.c"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin \
    -mmacos-version-min=10.15 --sysroot="$SDK" \
    -o "$TMP/sctest" "$ROOT/tools/tests/sctest.c"
# ltest: diagnostics for the legacy-IPC fd-passing failure. Links the MIG
# user stub of job.defs (vproc_mig_ipc_request) so it can report the
# kern_return_t and the OOL-ports count that launch_msg() hides; everything
# else comes from libSystem like launchctl.
JOBDIR=$TMP
"$TC/usr/bin/mig" --sysroot="$SDK" -I"$ROOT/Kernel/xnu/osfmk" \
    -user "$TMP/jobUser.c" -server "$TMP/jobServer.c" \
    -header "$TMP/job.h" "$ROOT/Libraries/Libsystem/liblaunch/job.defs"
# Same OOL-ports copy initialization as the liblaunch Makefile rule.
sed -e 's|\(InP->request_fds.type = MACH_MSG_OOL_PORTS_DESCRIPTOR;\)|\1 InP->request_fds.copy = MACH_MSG_PHYSICAL_COPY;|' \
    "$TMP/jobUser.c" > "$TMP/jobUser.c.new" && mv "$TMP/jobUser.c.new" "$TMP/jobUser.c"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin \
    -mmacos-version-min=10.15 --sysroot="$SDK" \
    -Wno-deprecated-declarations -Wno-incompatible-sysroot \
    -I"$ROOT/Libraries/Libsystem/liblaunch" -I"$JOBDIR" \
    -I"$ROOT/Libraries/openbsm" -I"$ROOT/BSD/sbin/launchd" \
    -o "$TMP/ltest" "$ROOT/tools/tests/ltest.c" "$JOBDIR/jobUser.c" \
    -lSystem -Wl,-flat_namespace -undefined dynamic_lookup
for f in cftest rngtest xpctest sctest ltest; do
    cp -f "$TMP/$f" "$SYSROOT/usr/local/bin/$f"
    chmod 755 "$SYSROOT/usr/local/bin/$f"
done

echo "A11-build: staged products (expect Mach-O arm64):"
for p in usr/local/bin/cftest usr/local/bin/rngtest usr/local/bin/xpctest \
         usr/local/bin/sctest usr/local/bin/ltest \
         usr/sbin/syslogd usr/sbin/notifyd usr/lib/libbsm.0.dylib \
         usr/lib/system/liblaunch.dylib sbin/launchd \
         usr/local/share/A11/LaunchDaemons/com.apple.syslogd.plist \
         usr/local/share/A11/LaunchDaemons/com.apple.notifyd.plist \
         private/etc/notify.conf private/etc/syslog.conf private/etc/asl.conf; do
    if [ -e "$SYSROOT/$p" ]; then
        printf '  %-58s %s\n' "$p" "$(file -b "$SYSROOT/$p" 2>/dev/null | cut -c1-60)"
    else
        echo "A11-build: FAIL missing staged $SYSROOT/$p" >&2; exit 1
    fi
done
for p in usr/local/bin/cftest usr/local/bin/xpctest usr/local/bin/sctest \
         usr/local/bin/ltest usr/sbin/syslogd usr/sbin/notifyd \
         usr/lib/system/liblaunch.dylib sbin/launchd; do
    case "$(file -b "$SYSROOT/$p")" in
        *arm64*) ;;
        *) echo "A11-build: FAIL $p is not arm64: $(file -b "$SYSROOT/$p")" >&2; exit 1 ;;
    esac
done
echo "A11-build: PASS"
