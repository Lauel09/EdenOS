#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
WRAP=$ROOT/out/C24/tools
mkdir -p "$WRAP"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$WRAP/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$WRAP/clang++-arm64"
chmod +x "$WRAP/clang-arm64" "$WRAP/clang++-arm64"
export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR=$BUILD/sysroot-arm64 \
    RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 \
    MK_SYSROOT=yes SYSROOT=$SDK MK_TESTS=no \
    CFLAGS_LAST="-mmacos-version-min=10.15 -Wno-nullability-completeness \
                 -Wno-incompatible-sysroot" \
    MACHINE=arm64 MACHINE_ARCH=aarch64 MACHINE_CPUARCH=arm64 TARGET_ARCH=arm64 \
    TOOLCHAIN=$TC TOOLS=$TC/usr/bin LD=$TC/usr/bin/ld64 \
    CC="$WRAP/clang-arm64" CXX="$WRAP/clang++-arm64" \
    YACC="/usr/bin/bison -y" LEX=/usr/bin/flex \
    MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj
COORD=$ROOT/../coord
if [ "${C24_LOCKED:-0}" != 1 ]; then
    _deadline=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C24-build: FAIL buildlock busy >600s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2; exit 1; }
        sleep 5
    done
    printf 'C22 %s C24-build\n' "$$" > "$COORD/buildlock/owner"
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
fi
for d in "$@"; do
    case $d in /*) src=$d ;; *) src=$ROOT/$d ;; esac
    echo "C24-build: === $d ==="
    bmake -m "$ROOT/BSD/share/mk" -C "$src" all
done
mkdir -p "$SYSROOT_DIR/usr/local/libexec/C24"
"$WRAP/clang-arm64" --sysroot="$SDK" -mmacos-version-min=10.15 -o "$SYSROOT_DIR/usr/local/libexec/C24/modeprobe" "$ROOT/tools/tests/C24-modeprobe.c"
[ -f "$ROOT/out/C24/host-pax.tar" ] && cp -f "$ROOT/out/C24/host-pax.tar" "$SYSROOT_DIR/usr/local/libexec/C24/host-pax.tar"
echo "C24-build: OK"
