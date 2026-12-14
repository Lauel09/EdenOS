#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# C88: rebuild the four residual districts + libSystem.B, stage probe/gate.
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
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C88"
export SYSROOT_DIR="$BASE/sysroot-C88"
export RAVYN_SDKROOT="$ROOT/out/C88/sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$ROOT/out/C88"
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
    if [ "$SECONDS" -ge "$deadline" ]; then echo "C88-build: FAIL buildlock busy >1800s" >&2; exit 1; fi
    sleep 3
done
printf 'C88 %s C88-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM

rm -rf "$RAVYN_SDKROOT"
cp -cR "$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk" "$RAVYN_SDKROOT"
rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
# bmake objdirs persist across runs and up-to-date targets skip their install
# step into the fresh sysroot; rebuild this lane's tree from scratch.
rm -rf "$MAKEOBJDIRPREFIX$ROOT"
for d in usr/lib usr/lib/system; do
    for l in "$SYSROOT_DIR/$d"/*.dylib; do
        b=$(basename "$l")
        [ -L "$RAVYN_SDKROOT/$d/$b" ] && continue
        cp -c "$l" "$RAVYN_SDKROOT/$d/$b"
    done
done
OBJ="$MAKEOBJDIRPREFIX$ROOT/Libraries"
mkdir -p "$OBJ"
LLVM_TARGET=$(find "$BASE/out/arm64-obj" -maxdepth 9 -type d -name llvm_target -path '*/Libraries/llvm_target' 2>/dev/null | head -1)
if [ -n "$LLVM_TARGET" ]; then ln -sfn "$LLVM_TARGET" "$OBJ/llvm_target"; fi

for d in libcache libsystem_coreservices libsystem_oslog; do
    (cd "$ROOT/Libraries/Libsystem/$d" && env -u SUBDIR bmake $BM_ARGS -j4)
done
(cd "$ROOT/Libraries/Libsystem" && env -u SUBDIR bmake $BM_ARGS -j4 libSystem.B.dylib)

UMB="$SYSROOT_DIR/usr/lib/libSystem.B.dylib"
[ -f "$UMB" ] || { echo "C88-build: FAIL no umbrella"; exit 1; }
for l in libcache libsystem_coreservices libsystem_sandbox libsystem_oslog; do
    if ! otool -L "$UMB" | grep -q "reexport.*$l.dylib\|$l.dylib.*reexport"; then
        echo "C88-build: FAIL umbrella does not reexport $l" >&2; exit 1
    fi
done
echo "UMBRELLA-REEXPORT cache+coreservices+sandbox+oslog present"
for l in libcache libsystem_coreservices libsystem_oslog; do
    [ -f "$SYSROOT_DIR/usr/lib/system/$l.dylib" ] || { echo "C88-build: FAIL $l not staged" >&2; exit 1; }
done

mkdir -p "$ROOT/out/C88/host" "$SYSROOT_DIR/usr/local/share/C88" "$SYSROOT_DIR/usr/local/bin"
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter -fblocks \
    -o "$ROOT/out/C88/host/C88probe" "$ROOT/tools/tests/C88-probe.c"
"$ROOT/out/C88/host/C88probe" > "$ROOT/out/C88/host/run1.txt" 2>&1
"$ROOT/out/C88/host/C88probe" > "$ROOT/out/C88/host/run2.txt" 2>&1
if ! diff -q "$ROOT/out/C88/host/run1.txt" "$ROOT/out/C88/host/run2.txt" >/dev/null; then
    echo "C88-build: FAIL nondeterministic host output" >&2; diff "$ROOT/out/C88/host/run1.txt" "$ROOT/out/C88/host/run2.txt" | head -20; exit 1
fi
if ! diff -q "$ROOT/tools/tests/C88-probe.host.txt" "$ROOT/out/C88/host/run1.txt" >/dev/null; then
    echo "C88-build: FAIL host output differs from golden" >&2; diff "$ROOT/tools/tests/C88-probe.host.txt" "$ROOT/out/C88/host/run1.txt" | head -20; exit 1
fi
"$ROOT/out/C88/host/C88probe" --check "$ROOT/tools/tests/C88-probe.host.txt" "$ROOT/tools/tests/C88-probe.variants.txt" > "$ROOT/out/C88/host/selfcheck.txt" 2>&1
grep -q '^C88-CHECK PASS' "$ROOT/out/C88/host/selfcheck.txt" || {
    echo "C88-build: FAIL host self-check" >&2; tail -20 "$ROOT/out/C88/host/selfcheck.txt"; exit 1; }
echo "HOST-GOLDEN PASS"

xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter -fblocks \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$SYSROOT_DIR/usr/local/share/C88/C88probe" "$ROOT/tools/tests/C88-probe.c"
PROBE_DEPS=$(otool -L "$SYSROOT_DIR/usr/local/share/C88/C88probe" | awk 'NR>1 {print $1}' | grep -v '^/usr/lib/libSystem.B.dylib$' || true)
if [ -n "$PROBE_DEPS" ]; then echo "C88-build: FAIL guest probe extra deps: $PROBE_DEPS" >&2; exit 1; fi
echo "PROBE-DEPS only /usr/lib/libSystem.B.dylib"
cp -f "$ROOT/tools/tests/C88-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C88/"
cp -f "$ROOT/tools/tests/C88-probe.variants.txt" "$SYSROOT_DIR/usr/local/share/C88/"
cat > "$SYSROOT_DIR/usr/local/bin/C88-gate" <<'GATEEOF'
#!/bin/sh
OUT=/tmp/c88probe.out
/usr/local/share/C88/C88probe --check /usr/local/share/C88/C88-probe.host.txt /usr/local/share/C88/C88-probe.variants.txt > "$OUT" 2>&1
cat "$OUT"
if grep -q '^C88-CHECK PASS' "$OUT"; then
  echo "C88-GATE PASS"
else
  echo "C88-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C88-gate"
for f in usr/lib/libSystem.B.dylib usr/lib/system/libcache.dylib \
    usr/lib/system/libsystem_coreservices.dylib usr/lib/system/libsystem_oslog.dylib \
    usr/local/share/C88/C88probe usr/local/share/C88/C88-probe.host.txt \
    usr/local/share/C88/C88-probe.variants.txt usr/local/bin/C88-gate; do
    printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
echo "C88-build: PASS"
