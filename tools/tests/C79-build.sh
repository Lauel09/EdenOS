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
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C79"
export SYSROOT_DIR="$BASE/sysroot-C79"
export RAVYN_SDKROOT="$ROOT/out/C79/sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$ROOT/out/C79"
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
    if [ "$SECONDS" -ge "$deadline" ]; then echo "C79-build: FAIL buildlock busy >1800s" >&2; exit 1; fi
    sleep 3
done
printf 'C79 %s C79-build\n' "$$" > "$LOCK/owner"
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
OBJ="$MAKEOBJDIRPREFIX$ROOT/Libraries"
mkdir -p "$OBJ"
LLVM_TARGET=$(find "$BASE/out/arm64-obj" -maxdepth 9 -type d -name llvm_target -path '*/Libraries/llvm_target' 2>/dev/null | head -1)
if [ -n "$LLVM_TARGET" ]; then ln -sfn "$LLVM_TARGET" "$OBJ/llvm_target"; fi
(cd "$ROOT/Libraries/Libsystem" && env -u SUBDIR bmake $BM_ARGS -j4 libSystem.B.dylib)
UMB="$SYSROOT_DIR/usr/lib/libSystem.B.dylib"
[ -f "$UMB" ] || { echo "C79-build: FAIL no umbrella"; exit 1; }

nm -gU -j "$UMB" | sort -u > "$ROOT/out/C79/ours-exports.txt"
dyld_info -exports /usr/lib/libSystem.B.dylib 2>/dev/null | awk 'NF==2 && $1 ~ /^0x/ {print $2}' | sort -u > "$ROOT/out/C79/host-direct.txt"
DIRECT_MISS=$(comm -23 "$ROOT/out/C79/host-direct.txt" "$ROOT/out/C79/ours-exports.txt" | tr '\n' ' ')
if [ -n "$DIRECT_MISS" ]; then echo "C79-build: FAIL host direct export missing: $DIRECT_MISS" >&2; exit 1; fi
echo "DIRECT-AUDIT host=$(wc -l < "$ROOT/out/C79/host-direct.txt" | tr -d ' ') present=all"
SHADOW="___keymgr_initializer __libSC_info_fork_prepare __libSC_info_fork_parent __libSC_info_fork_child __libtrace_init __libxpc_initializer _cc_clear _xpc_atfork_prepare _xpc_atfork_parent _xpc_atfork_child"
for s in $SHADOW; do
    if grep -qx "$s" "$ROOT/out/C79/ours-exports.txt"; then
        echo "C79-build: FAIL umbrella still exports shadowing $s" >&2; exit 1
    fi
done
echo "SHADOW-AUDIT shadows=10 exported=0"
EXTRAS="_libSystem_atfork_prepare _libSystem_atfork_parent _libSystem_atfork_child _cc_atfork_prepare _cc_atfork_parent _cc_atfork_child __libtrace_fork_child _ccdigest_init _ccdigest_update _ccsha1_di _ccsha256_di _ccsha384_di"
for s in $EXTRAS; do
    if ! grep -qx "$s" "$ROOT/out/C79/ours-exports.txt"; then
        echo "C79-build: FAIL documented extra missing: $s" >&2; exit 1
    fi
done
echo "EXTRAS-AUDIT extras=12 present=all exports=$(wc -l < "$ROOT/out/C79/ours-exports.txt" | tr -d ' ')"
if ! otool -L "$UMB" | sed -n '2p' | grep -q 'current version 1356.0.0'; then
    echo "C79-build: FAIL umbrella current version != 1356.0.0" >&2; exit 1
fi
echo "VERSION-AUDIT current=1356.0.0"

mkdir -p "$ROOT/out/C79" "$SYSROOT_DIR/usr/local/share/C79" "$SYSROOT_DIR/usr/local/bin"
cc -O1 -Wall -o "$ROOT/out/C79/probe-host" "$ROOT/tools/tests/C79-probe.c"
"$ROOT/out/C79/probe-host" > "$ROOT/out/C79/probe-host.run.txt" 2>&1 || true
if ! diff -u "$ROOT/tools/tests/C79-probe.host.txt" "$ROOT/out/C79/probe-host.run.txt"; then
    echo "C79-build: FAIL host golden mismatch" >&2; exit 1
fi
echo "HOST-GOLDEN PASS"
cc -O1 -Wall -o "$SYSROOT_DIR/usr/local/share/C79/C79probe" "$ROOT/tools/tests/C79-probe.c" \
    -L"$SYSROOT_DIR/usr/lib" -L"$SYSROOT_DIR/usr/lib/system" -Wl,-search_paths_first -lSystem
PROBE_DEPS=$(otool -L "$SYSROOT_DIR/usr/local/share/C79/C79probe" | awk 'NR>1 {print $1}' | grep -v '^/usr/lib/libSystem.B.dylib$' || true)
if [ -n "$PROBE_DEPS" ]; then echo "C79-build: FAIL guest probe extra deps: $PROBE_DEPS" >&2; exit 1; fi
echo "PROBE-DEPS only /usr/lib/libSystem.B.dylib"
cp -f "$ROOT/tools/tests/C79-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C79/"
cat > "$SYSROOT_DIR/usr/local/bin/C79-gate" <<'GATEEOF'
#!/bin/sh
OUT=/tmp/c79probe.out
/usr/local/share/C79/C79probe > "$OUT" 2>&1
cat "$OUT"
MISS=0
while IFS= read -r line; do
  if grep -Fqx "$line" "$OUT"; then
    continue
  fi
  echo "C79-DIFF missing: $line"
  MISS=1
done < /usr/local/share/C79/C79-probe.host.txt
if grep -q 'C79:DONE failures=0' "$OUT" && [ "$MISS" = 0 ]; then
  echo "C79-GATE PASS"
else
  echo "C79-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C79-gate"
for f in usr/lib/libSystem.B.dylib usr/local/share/C79/C79probe usr/local/share/C79/C79-probe.host.txt usr/local/bin/C79-gate; do
    printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
echo "C79-build: PASS"
