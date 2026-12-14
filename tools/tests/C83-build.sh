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
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C83"
export SYSROOT_DIR="$BASE/sysroot-C83"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$BASE/../out/C83/host"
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
export SYSROOT_DIR="$BASE/sysroot-C83"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C83"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C83-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C83 %s C83-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM

xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -o "$BASE/../out/C83/host/C83probe" "$ROOT/tools/tests/C83-probe.c"
timeout 120 "$BASE/../out/C83/host/C83probe" > "$BASE/../out/C83/host/run1.txt" 2>/dev/null
timeout 120 "$BASE/../out/C83/host/C83probe" > "$BASE/../out/C83/host/run2.txt" 2>/dev/null
if ! diff -q "$BASE/../out/C83/host/run1.txt" "$BASE/../out/C83/host/run2.txt" >/dev/null; then
    echo "C83-build: FAIL nondeterministic host output"
    diff "$BASE/../out/C83/host/run1.txt" "$BASE/../out/C83/host/run2.txt" | head -20
    exit 1
fi
grep -q '^c83.end=1$' "$BASE/../out/C83/host/run1.txt" || {
    echo "C83-build: FAIL host run did not reach c83.end"
    tail -5 "$BASE/../out/C83/host/run1.txt"
    exit 1
}
if ! diff -q "$ROOT/tools/tests/C83-probe.host.txt" "$BASE/../out/C83/host/run1.txt" >/dev/null; then
    echo "C83-build: FAIL host output differs from golden"
    diff "$ROOT/tools/tests/C83-probe.host.txt" "$BASE/../out/C83/host/run1.txt" | head -20
    exit 1
fi
timeout 120 "$BASE/../out/C83/host/C83probe" --check "$ROOT/tools/tests/C83-probe.host.txt" "$ROOT/tools/tests/C83-probe.variants.txt" > "$BASE/../out/C83/host/selfcheck.txt" 2>/dev/null
grep -q '^C83-CHECK PASS' "$BASE/../out/C83/host/selfcheck.txt" || {
    echo "C83-build: FAIL host self-check"
    tail -20 "$BASE/../out/C83/host/selfcheck.txt"
    exit 1
}
echo "C83-build: host golden PASS ($(wc -l < "$ROOT/tools/tests/C83-probe.host.txt" | tr -d ' ') lines)"

rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
mkdir -p "$SYSROOT_DIR/usr/lib/system" "$SYSROOT_DIR/etc"
printf 'nameserver 1.1.1.1\nnameserver 8.8.8.8\n' > "$SYSROOT_DIR/etc/resolv.conf"

JOBS=${JOBS:-4}

(cd "$ROOT/Libraries/Libsystem/libsystem_c" && timeout 2400 env -u SUBDIR bmake $BM_ARGS -j$JOBS libsystem_c.dylib) > "$BASE/../out/C83/libsysc.log" 2>&1 || {
    echo "C83-build: FAIL libsystem_c build"
    tail -20 "$BASE/../out/C83/libsysc.log"
    exit 1
}
echo "built libsystem_c.dylib"

build_notify() {
    T="$ROOT/Libraries/Libsystem/libsystem_notify"
    cd "$T"
    env -u SUBDIR bmake $BM_ARGS -j$JOBS libnotify.o notify_client.o table.o notify_ipcUser.o > "$BASE/../out/C83/notify-bmake.log" 2>&1 || { tail -30 "$BASE/../out/C83/notify-bmake.log"; exit 1; }
    OBJ_T=$(env -u SUBDIR bmake $BM_ARGS -V .OBJDIR)
    rm -f "$OBJ_T/libsystem_notify.a"
    ar -r "$OBJ_T/libsystem_notify.a" "$OBJ_T/libnotify.o" "$OBJ_T/notify_client.o" "$OBJ_T/table.o" "$OBJ_T/notify_ipcUser.o"
    "$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_T/libsystem_notify.dylib" \
      -Wl,-force_load,"$OBJ_T/libsystem_notify.a" \
      --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
      -Wl,-syslibroot,"$RAVYN_SDKROOT/usr/lib" -umbrella System \
      -L"$RAVYN_SDKROOT/usr/lib" -L"$RAVYN_SDKROOT/usr/lib/system" \
      -Wl,-current_version,241 -Wl,-compatibility_version,1 \
      -Wl,-install_name,/usr/lib/system/libsystem_notify.dylib \
      -llaunch -lxpc -lsystem_blocks -lsystem_c -lsystem_kernel \
      -lsystem_platform -lsystem_asl -lsystem_malloc -ldispatch -ldyld
    cp -f "$OBJ_T/libsystem_notify.dylib" "$SYSROOT_DIR/usr/lib/system/libsystem_notify.dylib"
    echo "built libsystem_notify.dylib"
}

build_conf() {
    T="$ROOT/Libraries/Libsystem/libsystem_configuration"
    cd "$T"
    env -u SUBDIR bmake $BM_ARGS -j$JOBS configagent.o dnsinfo.o > "$BASE/../out/C83/conf-bmake.log" 2>&1 || { tail -40 "$BASE/../out/C83/conf-bmake.log"; exit 1; }
    OBJ_T=$(env -u SUBDIR bmake $BM_ARGS -V .OBJDIR)
    rm -f "$OBJ_T/libsystem_configuration.a"
    ar -r "$OBJ_T/libsystem_configuration.a" "$OBJ_T/configagent.o" "$OBJ_T/dnsinfo.o"
    "$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_T/libsystem_configuration.dylib" \
      -Wl,-force_load,"$OBJ_T/libsystem_configuration.a" \
      --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
      -Wl,-syslibroot,"$RAVYN_SDKROOT/usr/lib" \
      -L"$RAVYN_SDKROOT/usr/lib" -L"$RAVYN_SDKROOT/usr/lib/system" \
      -Wl,-current_version,1385.60.3 -Wl,-compatibility_version,1.0.0 \
      -umbrella System \
      -Wl,-install_name,/usr/lib/system/libsystem_configuration.dylib \
      -lxpc -ldispatch
    cp -f "$OBJ_T/libsystem_configuration.dylib" "$SYSROOT_DIR/usr/lib/system/libsystem_configuration.dylib"
    echo "built libsystem_configuration.dylib"
}

build_notify
build_conf

mkdir -p "$SYSROOT_DIR/usr/local/share/C83" "$SYSROOT_DIR/usr/local/bin"
xcrun clang -O1 -Wall -Wno-deprecated-declarations -Wno-unused-parameter \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$SYSROOT_DIR/usr/local/share/C83/C83probe" "$ROOT/tools/tests/C83-probe.c"
cp -f "$ROOT/tools/tests/C83-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C83/C83-golden.txt"
cp -f "$ROOT/tools/tests/C83-probe.variants.txt" "$SYSROOT_DIR/usr/local/share/C83/C83-variants.txt"
cat > "$SYSROOT_DIR/usr/local/bin/C83-gate" <<'GATEEOF'
#!/bin/sh
/usr/local/share/C83/C83probe --check /usr/local/share/C83/C83-golden.txt /usr/local/share/C83/C83-variants.txt > /tmp/c83.out 2>&1
cat /tmp/c83.out
if grep -q "^C83-CHECK PASS" /tmp/c83.out; then
  echo "C83-GATE PASS"
else
  echo "C83-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C83-gate"
for f in usr/lib/system/libsystem_notify.dylib usr/lib/system/libsystem_configuration.dylib usr/lib/system/libsystem_c.dylib usr/local/share/C83/C83probe usr/local/share/C83/C83-golden.txt usr/local/share/C83/C83-variants.txt usr/local/bin/C83-gate etc/resolv.conf; do
  printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
{
  printf 'libsystem_notify ours_exports=%s install_name=%s\n' "$(nm -g --defined-only "$SYSROOT_DIR/usr/lib/system/libsystem_notify.dylib" 2>/dev/null | wc -l | tr -d ' ')" "$(otool -D "$SYSROOT_DIR/usr/lib/system/libsystem_notify.dylib" | tail -1)"
  printf 'libsystem_configuration ours_exports=%s install_name=%s\n' "$(nm -g --defined-only "$SYSROOT_DIR/usr/lib/system/libsystem_configuration.dylib" 2>/dev/null | wc -l | tr -d ' ')" "$(otool -D "$SYSROOT_DIR/usr/lib/system/libsystem_configuration.dylib" | tail -1)"
} > "$BASE/../out/C83/exports-check.txt" 2>&1 || true
cat "$BASE/../out/C83/exports-check.txt"
echo "C83-build: PASS"
