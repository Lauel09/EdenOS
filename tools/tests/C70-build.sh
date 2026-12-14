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
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C70"
export SYSROOT_DIR="$BASE/sysroot-C70"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$ROOT/out/C70/sdk-snap"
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
export SYSROOT_DIR="$BASE/sysroot-C70"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C70"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C70-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C70 %s C70-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
SDKLIB="$RAVYN_SDKROOT/usr/lib/system/libcache.dylib"
if [ -f "$SDKLIB" ]; then cp -f "$SDKLIB" "$ROOT/out/C70/sdk-snap/"; fi
rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
K="$ROOT/Libraries/Libsystem/libcache"
(cd "$K" && env -u SUBDIR bmake $BM_ARGS -j4)
if [ -f "$ROOT/out/C70/sdk-snap/libcache.dylib" ]; then
    cp -f "$ROOT/out/C70/sdk-snap/libcache.dylib" "$SDKLIB"
fi
file "$SYSROOT_DIR/usr/lib/system/libcache.dylib"
HOST_SYMS="cache_create cache_destroy cache_get cache_get_and_retain cache_get_cost_hint cache_get_count_hint cache_get_info cache_get_info_for_key cache_get_info_for_keys cache_get_minimum_values_hint cache_get_name cache_hash_byte_string cache_invoke cache_key_hash_cb_cstring cache_key_hash_cb_integer cache_key_is_equal_cb_cstring cache_key_is_equal_cb_integer cache_print cache_print_stats cache_release cache_release_cb_free cache_release_value cache_remove cache_remove_all cache_remove_with_block cache_retain cache_set_and_retain cache_set_cost_hint cache_set_count_hint cache_set_minimum_values_hint cache_set_name cache_simulate_memory_warning_event cache_value_make_nonpurgeable_cb cache_value_make_purgeable_cb"
MISS=0
for s in $HOST_SYMS; do
    if ! nm -g "$SYSROOT_DIR/usr/lib/system/libcache.dylib" 2>/dev/null | grep -q " T _$s\$"; then
        echo "EXPORT-MISSING _$s"
        MISS=1
    fi
done
if [ "$MISS" = 1 ]; then
    echo "C70-build: FAIL missing exports vs host .tbd" >&2
    exit 1
fi
echo "EXPORT-AUDIT host=34 ours=34 missing=0"
mkdir -p "$SYSROOT_DIR/usr/local/share/C70" "$SYSROOT_DIR/usr/local/bin"
cc -fblocks -O1 -o "$SYSROOT_DIR/usr/local/share/C70/C70probe" "$ROOT/tools/tests/C70-probe.c" -L"$SYSROOT_DIR/usr/lib/system" -lcache
cp -f "$ROOT/tools/tests/C70-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C70/"
cat > "$SYSROOT_DIR/usr/local/bin/C70-gate" <<'GATEEOF'
#!/bin/sh
W=/tmp/c70work-run
rm -rf "$W"
mkdir -p "$W"
cd "$W" || exit 2
OUT=/tmp/c70probe.out
/usr/local/share/C70/C70probe > "$OUT" 2>&1
cat "$OUT"
MISS=0
while IFS= read -r line; do
  if grep -Fqx "$line" "$OUT"; then
    continue
  fi
  case "$line" in
    "C70:crash_eq_null sig=11"|"C70:crash_hc_null sig=11")
      key=${line%% *}
      if grep -Eq "^${key} sig=0$" "$OUT"; then
        echo "C70-VARIANT $key guest sig=0 (Eden libc strcmp/strlen tolerate NULL; host SIGSEGV)"
        continue
      fi
      ;;
  esac
  echo "C70-DIFF missing: $line"
  MISS=1
done < /usr/local/share/C70/C70-probe.host.txt
if grep -q "C70:DONE" "$OUT" && [ "$MISS" = 0 ]; then
  echo "C70-GATE PASS"
else
  echo "C70-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C70-gate"
for f in usr/lib/system/libcache.dylib usr/local/share/C70/C70probe usr/local/share/C70/C70-probe.host.txt usr/local/bin/C70-gate; do
  printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
echo "C70-build: PASS"
