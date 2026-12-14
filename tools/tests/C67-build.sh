#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../../build/Developer" ]; then
    BASE=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
else
    BASE=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
fi
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
cd "$ROOT"
export TARGET_ARCH=arm64
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C67"
export SYSROOT_DIR="$BASE/sysroot-C67"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools"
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
export ROOT_SOURCE_DIR="$ROOT" SRCTOP="$ROOT" SRCROOT="$ROOT"
export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export SYSROOT_DIR="$BASE/sysroot-C67"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C67"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C67-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C67 %s C67-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
T="$ROOT/Libraries/Libsystem/libsystem_trace"
cd "$T"
OBJS="log.o signpost.o init.o d7_trace.o os_activity.o trace_stubs.o"
env -u SUBDIR bmake $BM_ARGS $OBJS
OBJ_T=$(env -u SUBDIR bmake $BM_ARGS -V .OBJDIR)
rm -f "$OBJ_T/libsystem_trace.a"
ar -r "$OBJ_T/libsystem_trace.a" $(for o in $OBJS; do echo "$OBJ_T/$o"; done)
"$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_T/libsystem_trace.dylib" \
  -Wl,-force_load,"$OBJ_T/libsystem_trace.a" \
  --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
  -Wl,-install_name,/usr/lib/system/libsystem_trace.dylib \
  -Wl,-current_version,1815.80.2 -Wl,-compatibility_version,1 \
  -L"$RAVYN_SDKROOT/usr/lib/system" -L"$RAVYN_SDKROOT/usr/lib" \
  -umbrella System -Wl,-upward-lobjc -lsystem_c -lsystem_platform -ldispatch -ldyld
mkdir -p "$SYSROOT_DIR/usr/lib/system"
cp -f "$OBJ_T/libsystem_trace.dylib" "$SYSROOT_DIR/usr/lib/system/libsystem_trace.dylib"
mkdir -p "$SYSROOT_DIR/usr/local/share/C67" "$SYSROOT_DIR/usr/local/bin"
cc -arch arm64 -fblocks -Wno-deprecated-declarations -o "$SYSROOT_DIR/usr/local/share/C67/C67probe" "$ROOT/tools/tests/C67-probe.c" -framework CoreFoundation
cp -f "$ROOT/tools/tests/C67-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C67/"
cat > "$SYSROOT_DIR/usr/local/bin/C67-gate" <<'GATEEOF'
#!/bin/sh
OUT=/tmp/c67probe.out
/usr/local/share/C67/C67probe > "$OUT" 2>&1
cat "$OUT"
MISS=0
while IFS= read -r line; do
  case "$line" in
    "create-bothnull status=139")
      if grep -Fqx "create-bothnull status=0" "$OUT"; then echo "C67-VARIANT create-bothnull host-traps guest-permissive"; continue; fi ;;
    "activity ifnone-none status=133")
      if grep -Fqx "activity ifnone-none status=0" "$OUT"; then echo "C67-VARIANT ifnone-none host-traps guest-creates"; continue; fi ;;
    "activity getactive-nullcount status=139")
      if grep -Fqx "activity getactive-nullcount status=0" "$OUT"; then echo "C67-VARIANT getactive-nullcount host-traps guest-permissive"; continue; fi ;;
    "activity getactive-nullentries status=139")
      if grep -Fqx "activity getactive-nullentries status=0" "$OUT"; then echo "C67-VARIANT getactive-nullentries host-traps guest-permissive"; continue; fi ;;
    "activity scope-nullstate status=139")
      if grep -Fqx "activity scope-nullstate status=0" "$OUT"; then echo "C67-VARIANT scope-nullstate host-traps guest-permissive"; continue; fi ;;
    "activity scope-leavenull status=139")
      if grep -Fqx "activity scope-leavenull status=0" "$OUT"; then echo "C67-VARIANT scope-leavenull host-traps guest-permissive"; continue; fi ;;
    "activity scope-entercurrent status=133")
      if grep -Fqx "activity scope-entercurrent status=0" "$OUT"; then echo "C67-VARIANT scope-entercurrent host-traps guest-permissive"; continue; fi ;;
  esac
  if ! grep -Fqx "$line" "$OUT"; then
    echo "C67-DIFF missing: $line"
    MISS=1
  fi
done < /usr/local/share/C67/C67-probe.host.txt
if grep -q "\[EDEN-UNIMPL\]" "$OUT"; then
  echo "C67-DIFF EDEN-UNIMPL present:"
  grep "\[EDEN-UNIMPL\]" "$OUT"
  MISS=1
fi
if grep -Fqx "C67-END" "$OUT" && [ "$MISS" = 0 ]; then
  echo "C67-GATE PASS"
else
  echo "C67-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C67-gate"
for f in usr/lib/system/libsystem_trace.dylib usr/local/share/C67/C67probe usr/local/share/C67/C67-probe.host.txt usr/local/bin/C67-gate; do
  printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
nm -g --defined-only "$SYSROOT_DIR/usr/lib/system/libsystem_trace.dylib" | awk '{print $NF}' | sort -u > "$BASE/../out/C67/exports.txt" || true
echo "C67 exports defined=$(wc -l < "$BASE/../out/C67/exports.txt" | tr -d ' ')"
shasum -a 256 "$SYSROOT_DIR/usr/lib/system/libsystem_trace.dylib"
