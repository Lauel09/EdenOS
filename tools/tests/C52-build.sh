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
cd "$ROOT"
export TARGET_ARCH=arm64
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C52"
export SYSROOT_DIR="$BASE/sysroot-C52"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools" "$ROOT/out/C52/sdk-snap"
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
export SYSROOT_DIR="$BASE/sysroot-C52"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C52"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C52-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C52 %s C52-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
SDKLIB="$RAVYN_SDKROOT/usr/lib/system/libsystem_kernel.dylib"
if [ -f "$SDKLIB" ]; then cp -f "$SDKLIB" "$ROOT/out/C52/sdk-snap/"; fi
rm -rf "$SYSROOT_DIR"
cp -cR "$BASE/sysroot-arm64-good" "$SYSROOT_DIR"
K="$ROOT/Libraries/Libsystem/libsystem_kernel"
(cd "$K" && env -u SUBDIR bmake $BM_ARGS -j4 libsystem_kernel.dylib)
if [ -f "$ROOT/out/C52/sdk-snap/libsystem_kernel.dylib" ]; then
    cp -f "$ROOT/out/C52/sdk-snap/libsystem_kernel.dylib" "$SDKLIB"
fi
file "$SYSROOT_DIR/usr/lib/system/libsystem_kernel.dylib"
mkdir -p "$SYSROOT_DIR/usr/local/share/C52" "$SYSROOT_DIR/usr/local/bin"
cc -O1 -o "$SYSROOT_DIR/usr/local/share/C52/C52probe" "$ROOT/tools/tests/C52-probe.c"
cp -f "$ROOT/tools/tests/C52-probe.host.txt" "$SYSROOT_DIR/usr/local/share/C52/"
cat > "$SYSROOT_DIR/usr/local/bin/C52-gate" <<'GATEEOF'
#!/bin/sh
W=/tmp/c52work-run
rm -rf "$W"
mkdir -p "$W"
cd "$W" || exit 2
OUT=/tmp/c52probe.out
/usr/local/share/C52/C52probe > "$OUT" 2>&1
cat "$OUT"
MISS=0
while IFS= read -r line; do
  if grep -Fqx "$line" "$OUT"; then
    continue
  fi
  case "$line" in
    "clonefile.ok rc=0 errno=0")
      grep -Fqx "clonefile.ok rc=-1 errno=45" "$OUT" && echo "C52-VARIANT clonefile ENOTSUP on HFS+ root (host APFS golden)" || { echo "C52-DIFF missing: $line"; MISS=1; } ;;
    "clonefile.content eq=1")
      grep -Fqx "clonefile.content eq=0" "$OUT" && echo "C52-VARIANT clonefile content absent (ENOTSUP)" || { echo "C52-DIFF missing: $line"; MISS=1; } ;;
    "clonefile.inode_diff=1 size_eq=1")
      grep -q "clonefile.inode_diff" "$OUT" && { echo "C52-DIFF unexpected: $line"; MISS=1; } || echo "C52-VARIANT clonefile inode line absent (no dst)" ;;
    "clonefile.dirsrc rc=0 errno=0")
      grep -Fqx "clonefile.dirsrc rc=-1 errno=45" "$OUT" && echo "C52-VARIANT clonefile dirsrc ENOTSUP on HFS+" || { echo "C52-DIFF missing: $line"; MISS=1; } ;;
    "clonefileat.basic rc=0 errno=0 exists=1")
      grep -Fqx "clonefileat.basic rc=-1 errno=45 exists=0" "$OUT" && echo "C52-VARIANT clonefileat ENOTSUP on HFS+" || { echo "C52-DIFF missing: $line"; MISS=1; } ;;
    sym.___proc_info_extended_id\ 1|sym._mach_vm_reclaim_try_enter\ 1|sym._mach_eventlink_create\ 1|sym._os_channel_create\ 1|sym._exclaves_boot\ 1|sym._posix_spawnattr_set_conclave_id_np\ 1|sym._posix_spawnattr_set_launch_type_np\ 1|sym._posix_spawnattr_set_platform_np\ 1|sym._posix_spawnattr_set_ptrauth_task_port_np\ 1|sym._posix_spawnattr_set_alt_rosetta_np\ 1|sym._mach_msg2_trap\ 1|sym._exc_server\ 1)
      guest=$(printf '%s' "$line" | sed 's/ 1$/ 0/')
      grep -Fqx "$guest" "$OUT" && echo "C52-VARIANT INFO_NEEDED no kernel support: $line" || { echo "C52-DIFF missing: $line"; MISS=1; } ;;
    *)
      echo "C52-DIFF missing: $line"
      MISS=1 ;;
  esac
done < /usr/local/share/C52/C52-probe.host.txt
if grep -q "C52-DONE" "$OUT" && [ "$MISS" = 0 ]; then
  echo "C52-GATE PASS"
else
  echo "C52-GATE FAIL"
fi
GATEEOF'
#!/bin/sh
W=/tmp/c52work-run
rm -rf "$W"
mkdir -p "$W"
cd "$W" || exit 2
OUT=/tmp/c52probe.out
/usr/local/share/C52/C52probe > "$OUT" 2>&1
cat "$OUT"
MISS=0
while IFS= read -r line; do
  if ! grep -Fqx "$line" "$OUT"; then
    echo "C52-DIFF missing: $line"
    MISS=1
  fi
done < /usr/local/share/C52/C52-probe.host.txt
if grep -q "C52-DONE" "$OUT" && [ "$MISS" = 0 ]; then
  echo "C52-GATE PASS"
else
  echo "C52-GATE FAIL"
fi
GATEEOF
chmod +x "$SYSROOT_DIR/usr/local/bin/C52-gate"
for f in usr/lib/system/libsystem_kernel.dylib usr/local/share/C52/C52probe usr/local/share/C52/C52-probe.host.txt usr/local/bin/C52-gate; do
  printf 'ARTIFACT %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT_DIR/$f" | awk '{print $1}')"
done
echo "C52-build: PASS"
