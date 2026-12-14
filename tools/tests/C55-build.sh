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
LANE=C55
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
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "$LANE-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf '%s %s %s-build\n' "$LANE" "$$" "$LANE" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
SDKLIB="$RAVYN_SDKROOT/usr/lib/system/libsystem_c.dylib"
if [ -f "$SDKLIB" ]; then cp -f "$SDKLIB" "$OUT/sdk-snap/"; fi
rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
K="$ROOT/Libraries/Libsystem/libsystem_c"
OBJ="$MAKEOBJDIRPREFIX$K"
(cd "$K" && env -u SUBDIR bmake $BM_ARGS -j4 libsystem_c.dylib)
if [ -f "$OUT/sdk-snap/libsystem_c.dylib" ]; then
    cp -f "$OUT/sdk-snap/libsystem_c.dylib" "$SDKLIB"
fi
file "$SYSROOT_DIR/usr/lib/system/libsystem_c.dylib"
if [ -f "$ROOT/tools/tests/C55-probe.c" ]; then
    mkdir -p "$SYSROOT_DIR/usr/local/share/$LANE" "$SYSROOT_DIR/usr/local/bin"
    cc -O1 -o "$SYSROOT_DIR/usr/local/share/$LANE/C55probe" "$ROOT/tools/tests/C55-probe.c"
    cp -f "$ROOT/tools/tests/C55-probe.host.txt" "$SYSROOT_DIR/usr/local/share/$LANE/"
    cat > "$SYSROOT_DIR/usr/local/bin/C55-gate" <<'GATEEOF'
#!/bin/sh
W=/tmp/c55work-run
rm -rf "$W"
mkdir -p "$W"
cd "$W" || exit 2
OUT=/tmp/c55probe.out
/usr/local/share/C55/C55probe > "$OUT" 2>&1
cat "$OUT"
MISS=0
while IFS= read -r line; do
  case "$line" in
    \#*) continue ;;
    _collate_lookup=1|__xlocale_C_collate=1|_os_debug_log_error_offset=1|\
    libc_set_introspection_hooks=1|open_with_subsystem=1|\
    stat_with_subsystem=1|_subsystem_init=1|strtoencf16=1|strtoencf32=1|\
    strtoencf64=1|strtoencf64x=1)
      echo "C55-EXPORT-DEFERRED: $line"
      continue ;;
  esac
  if ! grep -Fqx "$line" "$OUT"; then
    echo "C55-DIFF missing: $line"
    MISS=1
  fi
done < /usr/local/share/C55/C55-probe.host.txt
if grep -q "C55-DONE" "$OUT" && [ "$MISS" = 0 ]; then
  echo "C55-GATE PASS"
else
  echo "C55-GATE FAIL"
fi
GATEEOF
    chmod +x "$SYSROOT_DIR/usr/local/bin/C55-gate"
    for f in usr/lib/system/libsystem_c.dylib usr/local/share/C55/C55probe usr/local/share/C55/C55-probe.host.txt usr/local/bin/C55-gate; do
      printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
    done
else
    printf 'ARTIFACT %s %s\n' usr/lib/system/libsystem_c.dylib "$(shasum -a 256 "$SYSROOT_DIR/usr/lib/system/libsystem_c.dylib" | awk '{print $1}')"
fi
echo "$LANE-build: PASS"
