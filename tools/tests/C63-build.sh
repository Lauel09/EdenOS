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
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C63"
export SYSROOT_DIR="$BASE/sysroot-C63"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$BASE/../out/C63/host"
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
export SYSROOT_DIR="$BASE/sysroot-C63"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C63"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C63-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C63 %s C63-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM

xcrun clang -O1 -fblocks -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -o "$BASE/../out/C63/host/C63probe" "$ROOT/tools/tests/C63-probe.c"
timeout 120 "$BASE/../out/C63/host/C63probe" > "$BASE/../out/C63/host/run1.txt" 2>/dev/null
timeout 120 "$BASE/../out/C63/host/C63probe" > "$BASE/../out/C63/host/run2.txt" 2>/dev/null
if ! diff -q "$BASE/../out/C63/host/run1.txt" "$BASE/../out/C63/host/run2.txt" >/dev/null; then
    echo "C63-build: FAIL nondeterministic host output"
    diff "$BASE/../out/C63/host/run1.txt" "$BASE/../out/C63/host/run2.txt" | head -20
    exit 1
fi
grep -q '^c63.end=1$' "$BASE/../out/C63/host/run1.txt" || {
    echo "C63-build: FAIL host run did not reach c63.end"
    tail -5 "$BASE/../out/C63/host/run1.txt"
    exit 1
}
if ! diff -q "$ROOT/tools/tests/C63-probe.host.txt" "$BASE/../out/C63/host/run1.txt" >/dev/null; then
    echo "C63-build: FAIL host output differs from golden"
    diff "$ROOT/tools/tests/C63-probe.host.txt" "$BASE/../out/C63/host/run1.txt" | head -30
    exit 1
fi
timeout 120 "$BASE/../out/C63/host/C63probe" --check "$ROOT/tools/tests/C63-probe.host.txt" "$ROOT/tools/tests/C63-probe.variants.txt" > "$BASE/../out/C63/host/selfcheck.txt" 2>/dev/null
grep -q '^C63-CHECK PASS' "$BASE/../out/C63/host/selfcheck.txt" || {
    echo "C63-build: FAIL host self-check"
    tail -20 "$BASE/../out/C63/host/selfcheck.txt"
    exit 1
}
echo "C63-build: host golden PASS ($(wc -l < "$ROOT/tools/tests/C63-probe.host.txt" | tr -d ' ') lines)"

rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
mkdir -p "$SYSROOT_DIR/usr/lib/system"

rm -rf "$MAKEOBJDIRPREFIX/$ROOT/Libraries/Libsystem/libsystem_platform" \
       "$MAKEOBJDIRPREFIX/$ROOT/Libraries/Libsystem/libsystem_darwin" \
       "$MAKEOBJDIRPREFIX/$ROOT/Libraries/Libsystem/libsystem_malloc" \
       "$MAKEOBJDIRPREFIX/$ROOT/Libraries/Libsystem/libsystem_coreservices"

EHDRSRC=$(ls -d "$BASE"/xnu-*/obj3/EXPORT_HDRS/libkern 2>/dev/null | head -1)
if [ -n "$EHDRSRC" ]; then
    mkdir -p "$BASE$ROOT/Kernel/xnu/EXPORT_HDRS"
    ln -sfn "$EHDRSRC" "$BASE$ROOT/Kernel/xnu/EXPORT_HDRS/libkern"
fi

for d in libsystem_platform/dylib libsystem_malloc libsystem_coreservices; do
    echo "building $d"
    (cd "$ROOT/Libraries/Libsystem/$d" && timeout 600 env -u SUBDIR bmake $BM_ARGS > "$BASE/../out/C63/build-$(basename $d).log" 2>&1) || {
        echo "C63-build: FAIL bmake $d"
        tail -30 "$BASE/../out/C63/build-$(basename $d).log"
        exit 1
    }
done

echo "building libsystem_darwin (surgical: baseline archive + c63_darwin.o)"
(
    cd "$ROOT/Libraries/Libsystem/libsystem_darwin"
    timeout 300 env -u SUBDIR bmake $BM_ARGS c63_darwin.o > "$BASE/../out/C63/build-darwin-obj.log" 2>&1
) || { echo "C63-build: FAIL darwin c63_darwin.o"; tail -20 "$BASE/../out/C63/build-darwin-obj.log"; exit 1; }
DARWIN_A=$(find "$BASE/out/arm64-obj" -path "*libsystem_darwin/libsystem_darwin.a" 2>/dev/null | head -1)
[ -n "$DARWIN_A" ] || { echo "C63-build: FAIL baseline libsystem_darwin.a not found"; exit 1; }
DARWIN_O=$(find "$MAKEOBJDIRPREFIX" -name "c63_darwin.o" -path "*libsystem_darwin*" 2>/dev/null | head -1)
[ -n "$DARWIN_O" ] || { echo "C63-build: FAIL c63_darwin.o not found"; exit 1; }
cp "$DARWIN_A" "$BASE/../out/C63/libsystem_darwin.a"
ar r "$BASE/../out/C63/libsystem_darwin.a" "$DARWIN_O"
"$CC" -fuse-ld="$LD" -shared -dylib -o "$SYSROOT_DIR/usr/lib/system/libsystem_darwin.dylib" \
    --target=${CpuArch}-apple-darwin -Wl,-syslibroot,"$RAVYN_SDKROOT" \
    -mmacos-version-min="$MACOS_VERSION_MIN" -nostdlib -nodefaultlibs \
    -Wl,-current_version,10.15.0 -Wl,-compatibility_version,1.0.0 \
    -Wl,-search_paths_first -umbrella System \
    -Wl,-install_name,/usr/lib/system/libsystem_darwin.dylib \
    -Wl,-force_load,"$BASE/../out/C63/libsystem_darwin.a" \
    -L"$RAVYN_SDKROOT/usr/lib/system" -lsystem_kernel -ldyld -lsystem_malloc \
    -lsystem_platform -lsystem_pthread -lsystem_c -lunwind -lsystem_m \
    -lsystem_trace -llaunch -ldispatch -lxpc || { echo "C63-build: FAIL darwin link"; exit 1; }

mkdir -p "$SYSROOT_DIR/usr/local/share/C63" "$SYSROOT_DIR/usr/local/bin"
xcrun clang -O1 -fblocks -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$SYSROOT_DIR/usr/local/share/C63/C63probe" "$ROOT/tools/tests/C63-probe.c"
cp -f "$ROOT/tools/tests/C63-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C63/C63-golden.txt"
cp -f "$ROOT/tools/tests/C63-probe.variants.txt" "$SYSROOT_DIR/usr/local/share/C63/C63-variants.txt"
cat > "$SYSROOT_DIR/usr/local/bin/C63-gate" <<'GATEEOF'
#!/bin/sh
/usr/local/share/C63/C63probe --check /usr/local/share/C63/C63-golden.txt /usr/local/share/C63/C63-variants.txt > /tmp/c63.out 2>&1
cat /tmp/c63.out
if grep -q "^C63-CHECK PASS" /tmp/c63.out; then
  echo "C63-GATE PASS"
else
  echo "C63-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C63-gate"
for f in usr/lib/system/libsystem_platform.dylib usr/lib/system/libsystem_darwin.dylib usr/lib/system/libsystem_malloc.dylib usr/lib/system/libsystem_coreservices.dylib usr/local/share/C63/C63probe usr/local/share/C63/C63-golden.txt usr/local/share/C63/C63-variants.txt usr/local/bin/C63-gate; do
  printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
{
  for f in libsystem_platform libsystem_darwin libsystem_malloc libsystem_coreservices; do
    printf '%s ours=%s\n' "$f" "$(nm -g --defined-only "$SYSROOT_DIR/usr/lib/system/$f.dylib" | awk '{print $NF}' | sort -u | wc -l | tr -d ' ')"
    nm -g --defined-only "$SYSROOT_DIR/usr/lib/system/$f.dylib" | awk '{print $NF}' | LC_ALL=C sort -u > "$BASE/../out/C63/$f.ours2.syms"
    LC_ALL=C sort -u "$ROOT/../out/C63/audit/$f.arm64.syms" > "$BASE/../out/C63/$f.host.sorted"
    comm -23 "$BASE/../out/C63/$f.host.sorted" "$BASE/../out/C63/$f.ours2.syms" | sed "s/^/$f MISSING /"
    comm -13 "$BASE/../out/C63/$f.host.sorted" "$BASE/../out/C63/$f.ours2.syms" | sed "s/^/$f EXTRA /"
  done
} > "$BASE/../out/C63/exports-check.txt" 2>&1 || true
cat "$BASE/../out/C63/exports-check.txt"
echo "C63-build: PASS"
