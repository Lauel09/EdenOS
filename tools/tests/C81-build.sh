#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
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
cd "$ROOT"
export TARGET_ARCH=arm64
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C81"
export SYSROOT_DIR="$BASE/sysroot-C81"
export RAVYN_SDKROOT="$ROOT/out/C81/sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$ROOT/out/C81"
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
if [ "$1" = "-find" ]; then
  exec "__REAL_TOOLS__/$2"
fi
while [ $# -gt 0 ]; do
  case "$1" in
    -sdk) shift 2 ;;
    *) tool="$1"; shift; break ;;
  esac
done
exec "__REAL_TOOLS__/$tool" "$@"
XEOF
sed -i '' "s|__REAL_TOOLS__|$REAL_TOOLS|g" "$FARM/xcrun"
chmod +x "$FARM/xcrun"
export TOOLS="$FARM"
export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
BM_ARGS="$BM_ARGS TOOLS=$TOOLS"
export ROOT_SOURCE_DIR="$ROOT" SRCTOP="$ROOT" SRCROOT="$ROOT"
export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 1800))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then echo "C81-build: FAIL buildlock busy >1800s" >&2; exit 1; fi
    sleep 3
done
printf 'C81 %s C81-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM

rm -rf "$RAVYN_SDKROOT"
cp -cR "$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk" "$RAVYN_SDKROOT"
rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
for d in usr/lib usr/lib/system; do
    for l in "$SYSROOT_DIR/$d"/*.dylib; do
        b=$(basename "$l")
        [ -L "$RAVYN_SDKROOT/$d/$b" ] && continue
        cp -c "$l" "$RAVYN_SDKROOT/$d/$b"
    done
done
(cd "$ROOT/Libraries/dyld" && env -u SUBDIR bmake $BM_ARGS -j4 mkdirs libdyld.a)
WOBJ="$MAKEOBJDIRPREFIX$ROOT/Libraries/dyld"
[ -f "$WOBJ/libdyld.a" ] || { echo "C81-build: FAIL no libdyld.a in $WOBJ" >&2; exit 1; }
/usr/bin/clang -o "$WOBJ/libdyld.dylib" "-Wl,-force_load,$WOBJ/libdyld.a" \
    --target="${CpuArch:-aarch64}-apple-darwin" --sysroot="$RAVYN_SDKROOT" \
    -L"$RAVYN_SDKROOT/usr/lib/system" -L"$RAVYN_SDKROOT/usr/lib" \
    -Wl,-no_inits -Wl,-no_warn_unused_dylibs -Wl,-undefined,dynamic_lookup \
    -Wl,-not_for_dyld_shared_cache \
    -shared -umbrella System "-Wl,-unexported_symbol,__ZNSt3*" "-Wl,-unexported_symbol,__ZNKSt3*" \
    -mmacos-version-min="${MACOS_VERSION_MIN:-10.15}" \
    -Wl,-install_name,/usr/lib/system/libdyld.dylib -Wl,-current_version,732.2 \
    -Wl,-upward-lsystem_platform -Wl,-upward-lsystem_malloc \
    -Wl,-upward-lsystem_c -Wl,-upward-lsystem_pthread \
    -Wl,-upward-lxpc -Wl,-upward-lc++ \
    -Wl,-upward-lsystem_blocks -Wl,-upward-lsystem_kernel \
    -Wl,-upward-ldispatch -Wl,-upward-lcompiler_rt \
    "$RAVYN_SDKROOT/usr/lib/system/libCrashReporterClient.a"
mkdir -p "$SYSROOT_DIR/usr/lib/system"
cp -f "$WOBJ/libdyld.dylib" "$SYSROOT_DIR/usr/lib/system/"
cp -f "$WOBJ/libdyld.dylib" "$RAVYN_SDKROOT/usr/lib/system/"
cp -f "$WOBJ/libdyld.a" "$SYSROOT_DIR/usr/lib/system/"
cp -f "$WOBJ/libdyld.a" "$RAVYN_SDKROOT/usr/lib/system/"
LIBDYLD="$SYSROOT_DIR/usr/lib/system/libdyld.dylib"
[ -f "$LIBDYLD" ] || { echo "C81-build: FAIL no libdyld" >&2; exit 1; }

dyld_info -exports /usr/lib/system/libdyld.dylib 2>/dev/null | awk '/^ *0x/ {print $2}' | sort -u > "$ROOT/out/C81/host-exports.txt"
dyld_info -exports "$LIBDYLD" 2>/dev/null | awk '/^ *0x/ {print $2}' | sort -u > "$ROOT/out/C81/ours-exports.txt"
MISS=$(comm -23 "$ROOT/out/C81/host-exports.txt" "$ROOT/out/C81/ours-exports.txt" | tr '\n' ' ')
if [ -n "$MISS" ]; then echo "C81-build: FAIL host exports missing: $MISS" >&2; exit 1; fi
echo "EXPORT-AUDIT host=$(wc -l < "$ROOT/out/C81/host-exports.txt" | tr -d ' ') present=all ours=$(wc -l < "$ROOT/out/C81/ours-exports.txt" | tr -d ' ')"

mkdir -p "$ROOT/out/C81" "$SYSROOT_DIR/usr/local/share/C81" "$SYSROOT_DIR/usr/local/bin"
cc -O1 -fblocks -Wall -o "$ROOT/out/C81/probe-host" "$ROOT/tools/tests/C81-probe.c"
"$ROOT/out/C81/probe-host" > "$ROOT/out/C81/probe-host.run.txt" 2>&1 || true
if ! diff -u "$ROOT/tools/tests/C81-probe.host.txt" "$ROOT/out/C81/probe-host.run.txt"; then
    echo "C81-build: FAIL host golden mismatch" >&2; exit 1
fi
echo "HOST-GOLDEN PASS"
cc -O1 -fblocks -Wall -o "$SYSROOT_DIR/usr/local/share/C81/C81probe" "$ROOT/tools/tests/C81-probe.c" \
    -L"$SYSROOT_DIR/usr/lib" -L"$SYSROOT_DIR/usr/lib/system" -Wl,-search_paths_first -lSystem || {
        echo "C81-build: FAIL guest probe link" >&2; exit 1; }
cp -f "$ROOT/tools/tests/C81-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C81/"
cp -f "$ROOT/tools/tests/C81-probe.variants.sed" "$SYSROOT_DIR/usr/local/share/C81/"
cat > "$SYSROOT_DIR/usr/local/bin/C81-gate" <<'GATEEOF'
#!/bin/sh
OUT=/tmp/c81probe.out
/usr/local/share/C81/C81probe > "$OUT" 2>&1
RC=$?
cat "$OUT"
sed -f /usr/local/share/C81/C81-probe.variants.sed "$OUT" > /tmp/c81guest.norm
sed -f /usr/local/share/C81/C81-probe.variants.sed /usr/local/share/C81/C81-probe.host.txt > /tmp/c81gold.norm
if [ "$RC" = 0 ] && grep -q 'C81:DONE failures=0' "$OUT" && diff -q /tmp/c81gold.norm /tmp/c81guest.norm > /dev/null; then
  echo "C81-GATE PASS"
else
  echo "C81-GATE FAIL diff:"
  diff -u /tmp/c81gold.norm /tmp/c81guest.norm || true
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C81-gate"
for f in usr/lib/system/libdyld.dylib usr/local/share/C81/C81probe usr/local/share/C81/C81-probe.host.txt usr/local/share/C81/C81-probe.variants.sed usr/local/bin/C81-gate; do
    printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
echo "C81-build: PASS"
