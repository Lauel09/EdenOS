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
OUT=$(CDPATH= cd -- "$BASE/../out" && pwd -P)/C74
mkdir -p "$OUT"
cd "$ROOT"
export TARGET_ARCH=arm64
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C74"
export SYSROOT_DIR="$BASE/sysroot-C74"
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
LLVM_VERSION_MINOR LLVM_VERSION_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH \
MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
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
export SYSROOT_DIR="$BASE/sysroot-C74"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C74"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET

xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -o "$OUT/C74probe-host" "$ROOT/tools/tests/C74-probe.c"
timeout 120 "$OUT/C74probe-host" > "$OUT/host-run1.txt" 2>/dev/null
timeout 120 "$OUT/C74probe-host" > "$OUT/host-run2.txt" 2>/dev/null
if ! diff -q "$OUT/host-run1.txt" "$OUT/host-run2.txt" >/dev/null; then
    echo "C74-build: FAIL nondeterministic host output"
    diff "$OUT/host-run1.txt" "$OUT/host-run2.txt" | head -20
    exit 1
fi
grep -q '^c74.end=1$' "$OUT/host-run1.txt" || {
    echo "C74-build: FAIL host run did not reach c74.end"
    tail -5 "$OUT/host-run1.txt"
    exit 1
}
if ! diff -q "$ROOT/tools/tests/C74-probe.host.txt" "$OUT/host-run1.txt" >/dev/null; then
    echo "C74-build: FAIL host output differs from golden"
    diff "$ROOT/tools/tests/C74-probe.host.txt" "$OUT/host-run1.txt" | head -20
    exit 1
fi
timeout 120 "$OUT/C74probe-host" --check "$ROOT/tools/tests/C74-probe.host.txt" "$ROOT/tools/tests/C74-probe.variants.txt" > "$OUT/host-selfcheck.txt" 2>/dev/null
grep -q '^C74-CHECK PASS' "$OUT/host-selfcheck.txt" || {
    echo "C74-build: FAIL host self-check"
    tail -20 "$OUT/host-selfcheck.txt"
    exit 1
}
echo "C74-build: host golden PASS ($(wc -l < "$ROOT/tools/tests/C74-probe.host.txt" | tr -d ' ') lines)"

LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C74-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C74 %s C74-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM

rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
mkdir -p "$SYSROOT_DIR/usr/lib/system"
# The oslog link records the trace version, so keep the SDK trace identical
# to the baseline (a HEAD trace built here must not leak into other lanes).
cp -f "$SYSROOT_DIR/usr/lib/system/libsystem_trace.dylib" \
    "$RAVYN_SDKROOT/usr/lib/system/libsystem_trace.dylib"

for d in libsystem_oslog libsystem_sysctl; do
    cd "$ROOT/Libraries/Libsystem/$d"
    env -u SUBDIR bmake $BM_ARGS all >/dev/null
    echo "C74-build: built $d"
done
cd "$ROOT"

mkdir -p "$SYSROOT_DIR/usr/local/share/C74" "$SYSROOT_DIR/usr/local/bin"
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$SYSROOT_DIR/usr/local/share/C74/C74probe" "$ROOT/tools/tests/C74-probe.c"
cp -f "$ROOT/tools/tests/C74-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C74/C74-golden.txt"
cp -f "$ROOT/tools/tests/C74-probe.variants.txt" "$SYSROOT_DIR/usr/local/share/C74/C74-variants.txt"
cat > "$SYSROOT_DIR/usr/local/bin/C74-gate" <<'GATEEOF'
#!/bin/sh
P=/usr/local/share/C74/C74probe
G=/usr/local/share/C74/C74-golden.txt
V=/usr/local/share/C74/C74-variants.txt
OUT=/tmp/c74.out
"$P" > "$OUT" 2>&1
cat "$OUT"
if ! grep -q '^oslog.lib=primary$' "$OUT"; then
    echo "C74-GATE FAIL oslog not loaded from libsystem_oslog"
    exit 1
fi
if ! grep -q '^sysctl.lib=primary$' "$OUT"; then
    echo "C74-GATE FAIL sysctl not loaded from libsystem_sysctl"
    exit 1
fi
if "$P" --check "$G" "$V"; then
    echo "C74-GATE PASS"
else
    echo "C74-GATE FAIL"
    exit 1
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C74-gate"

for f in usr/lib/system/libsystem_oslog.dylib usr/lib/system/libsystem_sysctl.dylib \
    usr/local/share/C74/C74probe usr/local/share/C74/C74-golden.txt \
    usr/local/share/C74/C74-variants.txt usr/local/bin/C74-gate; do
    printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
echo "C74-build: PASS"
