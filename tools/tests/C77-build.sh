#!/bin/bash
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../../build/sysroot-arm64-good" ]; then
    BASE=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
elif [ -d "$ROOT/../build/sysroot-arm64-good" ]; then
    BASE=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
else
    BASE=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
fi
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
LANE=C77
OUT="$BASE/../out/$LANE"
mkdir -p "$OUT"
cd "$ROOT"
export TARGET_ARCH=arm64
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-$LANE"
export SYSROOT_DIR="$BASE/sysroot-$LANE"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$OUT/sdk-snap"
TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang++-arm64"
chmod +x "$MAKEOBJDIRPREFIX/tools/clang-arm64" "$MAKEOBJDIRPREFIX/tools/clang++-arm64"
export CC="$MAKEOBJDIRPREFIX/tools/clang-arm64"
export CXX="$MAKEOBJDIRPREFIX/tools/clang++-arm64"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE \
MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT_DIR MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX RAVYN_SDKROOT=$RAVYN_SDKROOT"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake $BM_ARGS -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
REAL_TOOLS="$TOOLS"
FARM="$MAKEOBJDIRPREFIX/tools-bin"
mkdir -p "$FARM"
for f in "$REAL_TOOLS"/*; do ln -sf "$f" "$FARM/"; done
rm -f "$FARM/xcrun"
cat > "$FARM/xcrun" <<'XEOF'
#!/bin/sh
tool=""
prev=""
for a in "$@"; do
  if [ "$prev" = "-find" ]; then tool="$a"; fi
  prev="$a"
done
if [ -n "$tool" ] && [ -x "__REAL_TOOLS__/$tool" ]; then
  printf '%s\n' "__REAL_TOOLS__/$tool"
  exit 0
fi
exit 1
XEOF
sed -i '' "s|__REAL_TOOLS__|$REAL_TOOLS|g" "$FARM/xcrun"
chmod +x "$FARM/xcrun"
export TOOLS="$FARM"
export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
BM_ARGS="$BM_ARGS TOOLS=$TOOLS"
export ROOT_SOURCE_DIR="$ROOT" SRCTOP="$ROOT" SRCROOT="$ROOT"
export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export SYSROOT_DIR="$BASE/sysroot-$LANE"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-$LANE"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 1800))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "$LANE-build: FAIL buildlock busy >1800s" >&2
        exit 1
    fi
    sleep 5
done
printf '%s %s %s-build\n' "$LANE" "$$" "$LANE" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
DISTS="platform pthread c darwin malloc"
for d in $DISTS; do
    f="$RAVYN_SDKROOT/usr/lib/system/libsystem_$d.dylib"
    if [ -f "$f" ]; then cp -f "$f" "$OUT/sdk-snap/"; fi
done
rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
EXPH="$BASE$ROOT/Kernel/xnu/EXPORT_HDRS"
mkdir -p "$EXPH/libkern/os"
cp -f "$ROOT/Kernel/xnu/libkern/os/log_private.h" "$EXPH/libkern/os/"
JOBS=${JOBS:-4}
for d in platform pthread c malloc; do
    rm -f "$MAKEOBJDIRPREFIX$ROOT/Libraries/Libsystem/libsystem_$d/libsystem_$d.dylib"
done
rm -f "$MAKEOBJDIRPREFIX$ROOT/Libraries/Libsystem/libsystem_platform/dylib/libsystem_platform.dylib"
(cd "$ROOT/Libraries/Libsystem/libsystem_platform/dylib" && env -u SUBDIR bmake $BM_ARGS -j$JOBS libsystem_platform.dylib)
for d in pthread c malloc; do
    (cd "$ROOT/Libraries/Libsystem/libsystem_$d" && env -u SUBDIR bmake $BM_ARGS -j$JOBS libsystem_$d.dylib)
done
for d in $DISTS; do
    f="$RAVYN_SDKROOT/usr/lib/system/libsystem_$d.dylib"
    if [ -f "$OUT/sdk-snap/libsystem_$d.dylib" ]; then cp -f "$OUT/sdk-snap/libsystem_$d.dylib" "$f"; fi
done
SDK_MAC=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
AUD=0
for d in $DISTS; do
    python3 "$ROOT/tools/tests/C77-tbd_exports.py" "$SDK_MAC/usr/lib/system/libsystem_$d.tbd" exports | grep -v '^\$ld\$' | sort -u > "$OUT/tbd-$d.txt"
    dyld_info -exports "$SYSROOT_DIR/usr/lib/system/libsystem_$d.dylib" 2>/dev/null | awk '/^ *0x/ {print $2}' | sort -u > "$OUT/built-$d.txt"
    miss=$(comm -23 "$OUT/tbd-$d.txt" "$OUT/built-$d.txt" | wc -l | tr -d ' ')
    echo "$LANE-AUDIT $d tbd=$(wc -l < "$OUT/tbd-$d.txt" | tr -d ' ') built=$(wc -l < "$OUT/built-$d.txt" | tr -d ' ') missing=$miss"
    [ "$miss" = 0 ] || AUD=1
done
VFA=0
for d in $DISTS; do
    tv=$(grep -m1 "current-version:" "$SDK_MAC/usr/lib/system/libsystem_$d.tbd" 2>/dev/null | awk '{print $2}')
    ov=$(otool -l "$SYSROOT_DIR/usr/lib/system/libsystem_$d.dylib" | awk '/LC_ID_DYLIB/{f=1} f&&/current version/{print $3; exit}')
    echo "$LANE-VERSION $d tbd=${tv:-none} built=$ov"
    ntv=$(printf '%s' "$tv" | awk -F. '{printf "%d.%d.%d", $1, $2+0, $3+0}')
    nov=$(printf '%s' "$ov" | awk -F. '{printf "%d.%d.%d", $1, $2+0, $3+0}')
    case "$d" in darwin) ;; *) [ -z "$tv" ] || [ "$ntv" = "$nov" ] || VFA=1 ;; esac
done
if [ "$VFA" != 0 ]; then echo "$LANE-build: FAIL version audit"; exit 1; fi
if [ "$AUD" != 0 ]; then echo "$LANE-build: FAIL export audit"; exit 1; fi
{
    echo '#ifndef C77_SYMBOLS_H'
    echo '#define C77_SYMBOLS_H'
    for d in $DISTS; do
        echo "static const char *const c77_syms_$d[] = {"
        sed 's/.*/  "&",/' "$OUT/tbd-$d.txt"
        echo '  0 };'
    done
    echo 'struct c77_dist { const char *name; const char *path; const char *const *syms; };'
    echo 'static const struct c77_dist c77_dists[] = {'
    for d in $DISTS; do
        echo "  { \"$d\", \"/usr/lib/system/libsystem_$d.dylib\", c77_syms_$d },"
    done
    echo '  { 0, 0, 0 } };'
    echo '#endif'
} > "$OUT/C77-symbols.h"
cc -O1 -I"$OUT" -o "$OUT/C77probe" "$ROOT/tools/tests/C77-probe.c"
"$OUT/C77probe" > "$OUT/C77-probe.host.txt" 2>&1 || true
if [ -f "$ROOT/tools/tests/C77-probe.host.txt" ] && cmp -s "$ROOT/tools/tests/C77-probe.host.txt" "$OUT/C77-probe.host.txt"; then
    echo "$LANE-GOLDEN PASS"
else
    echo "$LANE-GOLDEN DIFF (fresh host output in $OUT/C77-probe.host.txt)"
fi
mkdir -p "$SYSROOT_DIR/usr/local/share/$LANE" "$SYSROOT_DIR/usr/local/bin"
cp -f "$OUT/C77probe" "$SYSROOT_DIR/usr/local/share/$LANE/C77probe"
cp -f "$ROOT/tools/tests/C77-probe.host.txt" "$SYSROOT_DIR/usr/local/share/$LANE/"
cp -f "$ROOT/tools/tests/C77-probe.variants.sed" "$SYSROOT_DIR/usr/local/share/$LANE/"
cat > "$SYSROOT_DIR/usr/local/bin/C77-gate" <<'GATEEOF'
#!/bin/sh
W=/tmp/c77work-run
rm -rf "$W"
mkdir -p "$W"
cd "$W" || exit 2
OUT=/tmp/c77probe.out
/usr/local/share/C77/C77probe > "$OUT" 2>&1
cat "$OUT"
sed -f /usr/local/share/C77/C77-probe.variants.sed "$OUT" > "$OUT.norm"
sed -f /usr/local/share/C77/C77-probe.variants.sed /usr/local/share/C77/C77-probe.host.txt > /tmp/c77host.norm
if diff -u /tmp/c77host.norm "$OUT.norm" > /tmp/c77probe.diff; then
  echo C77-GATE PASS
else
  echo C77-GATE FAIL
  head -80 /tmp/c77probe.diff
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C77-gate"
echo "$LANE-build: PASS"
for f in usr/lib/system/libsystem_platform.dylib usr/lib/system/libsystem_pthread.dylib usr/lib/system/libsystem_c.dylib usr/lib/system/libsystem_malloc.dylib usr/local/share/C77/C77probe usr/local/share/C77/C77-probe.host.txt usr/local/share/C77/C77-probe.variants.sed usr/local/bin/C77-gate; do
    echo "$LANE-ARTIFACT $f $(shasum -a 256 "$SYSROOT_DIR/$f" | cut -d' ' -f1)"
done
