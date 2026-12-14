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
LANE=C85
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
SDKLIB="$RAVYN_SDKROOT/usr/lib/system/libsystem_m.dylib"
if [ -f "$SDKLIB" ]; then cp -f "$SDKLIB" "$OUT/sdk-snap/"; fi
rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
K="$ROOT/Libraries/Libsystem/libsystem_m"
OBJ="$MAKEOBJDIRPREFIX$K"
rm -f "$OBJ/libsystem_m.dylib"
for o in e_scalb e_j0 e_j1 e_jn b_tgamma s_llrint s_lrint s_llround s_lround s_llrintf s_lrintf s_llroundf s_lroundf s_csqrt s_csqrtf s_nextafter s_nextafterf c85_libm apple_ld_alias c61_libm s_fdim catrig catrigf s_ccosh s_csinh s_csinhf s_ctanh s_ctanhf s_cexp s_cpow s_cpowf s_fma s_fmaf e_scalb; do rm -f "$OBJ/$o.o"; done
(cd "$K" && env -u SUBDIR bmake $BM_ARGS -j4 "$OBJ/libsystem_m.dylib")
if [ -f "$OUT/sdk-snap/libsystem_m.dylib" ]; then
    cp -f "$OUT/sdk-snap/libsystem_m.dylib" "$SDKLIB"
fi
mkdir -p "$OUT/host"
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter -Wno-unused-variable -fno-builtin -ffp-contract=off -o "$OUT/host/C85probe" "$ROOT/tools/tests/C85-probe.c" -lm || { echo "C85-build: FAIL host probe build"; exit 1; }
timeout 120 "$OUT/host/C85probe" > "$OUT/host/run1.txt" 2>/dev/null || { echo "C85-build: FAIL host run1"; tail -5 "$OUT/host/run1.txt"; exit 1; }
timeout 120 "$OUT/host/C85probe" > "$OUT/host/run2.txt" 2>/dev/null || { echo "C85-build: FAIL host run2"; exit 1; }
diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null || { echo "C85-build: FAIL nondeterministic"; diff "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20; exit 1; }
grep -q '^c85.end=1$' "$OUT/host/run1.txt" || { echo "C85-build: FAIL no end"; tail -5 "$OUT/host/run1.txt"; exit 1; }
if ! diff -q "$ROOT/tools/tests/C85-probe.host.txt" "$OUT/host/run1.txt" >/dev/null; then echo "C85-build: FAIL golden differs"; diff "$ROOT/tools/tests/C85-probe.host.txt" "$OUT/host/run1.txt" | head -30; exit 1; fi
timeout 120 "$OUT/host/C85probe" --check "$ROOT/tools/tests/C85-probe.host.txt" "$ROOT/tools/tests/C85-probe.variants.txt" > "$OUT/host/selfcheck.txt" 2>/dev/null
grep -q '^C85-CHECK PASS' "$OUT/host/selfcheck.txt" || { echo "C85-build: FAIL selfcheck"; tail -30 "$OUT/host/selfcheck.txt"; exit 1; }
echo "C85-build: host golden PASS ($(wc -l < "$ROOT/tools/tests/C85-probe.host.txt" | tr -d ' ') lines)"
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter -fno-builtin -ffp-contract=off -o "$OUT/host/C85check" "$ROOT/tools/tests/C85-check.c" -lm || { echo "C85-build: FAIL host checker build"; exit 1; }
timeout 60 "$OUT/host/C85check" "$ROOT/tools/tests/C85-probe.host.txt" "$OUT/host/run1.txt" > "$OUT/host/checkself.txt" 2>&1
grep -q '^C85-CHECK PASS' "$OUT/host/checkself.txt" || { echo "C85-build: FAIL checker self-check"; cat "$OUT/host/checkself.txt"; exit 1; }
mkdir -p "$SYSROOT_DIR/usr/local/share/C85" "$SYSROOT_DIR/usr/local/bin"
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter -Wno-unused-variable -fno-builtin -ffp-contract=off -arch arm64 -mmacosx-version-min=11.0 -o "$SYSROOT_DIR/usr/local/share/C85/C85probe" "$ROOT/tools/tests/C85-probe.c" -lm || { echo "C85-build: FAIL guest probe build"; exit 1; }
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter -fno-builtin -ffp-contract=off -arch arm64 -mmacosx-version-min=11.0 -o "$SYSROOT_DIR/usr/local/share/C85/C85check" "$ROOT/tools/tests/C85-check.c" -lm || { echo "C85-build: FAIL guest checker build"; exit 1; }
cp -f "$ROOT/tools/tests/C85-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C85/C85-golden.txt"
cp -f "$ROOT/tools/tests/C85-probe.variants.txt" "$SYSROOT_DIR/usr/local/share/C85/C85-variants.txt"
cat > "$SYSROOT_DIR/usr/local/bin/C85-gate" <<'GATEEOF'
#!/bin/sh
/usr/local/share/C85/C85probe > /tmp/c85.raw 2>&1
/usr/local/share/C85/C85check /usr/local/share/C85/C85-golden.txt /tmp/c85.raw /usr/local/share/C85/C85-variants.txt > /tmp/c85.out 2>&1
cat /tmp/c85.out
if grep -q "^C85-CHECK PASS" /tmp/c85.out; then
  echo "C85-GATE PASS"
else
  echo "C85-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C85-gate"
for f in usr/lib/system/libsystem_m.dylib usr/local/share/C85/C85probe usr/local/share/C85/C85check usr/local/share/C85/C85-golden.txt usr/local/share/C85/C85-variants.txt usr/local/bin/C85-gate; do
  printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
printf 'libsystem_m ours_exports=%s install_name=%s\n' "$(nm -g --defined-only "$SYSROOT_DIR/usr/lib/system/libsystem_m.dylib" 2>/dev/null | wc -l | tr -d ' ')" "$(otool -D "$SYSROOT_DIR/usr/lib/system/libsystem_m.dylib" | tail -1)"
file "$SYSROOT_DIR/usr/lib/system/libsystem_m.dylib"
echo "C85-build: PASS"
