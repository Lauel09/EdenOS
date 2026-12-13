#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../build" ]; then
    EDEN=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
else
    EDEN=$(CDPATH= cd -- "$ROOT/../.." && pwd -P)
fi
BUILD=$EDEN/build
SYSROOT=${SYSROOT:-$BUILD/sysroot-W8}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$EDEN/coord
KDIR=$ROOT/Kernel/Extensions/IOSurface
OUT=$ROOT/out/W8
LOG=$OUT/build.log
mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "W8-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
LOCKED=0
lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "W8-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'W8 %s W8-build\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "${LOCKED:-0}" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM
clean_kext_products() {
    find "$KDIR" \( -name '*.o' -o -name '.depend*' \) -type f -delete 2>/dev/null || true
    rm -f "$KDIR/kmod_info.c"
    rm -rf "$KDIR/IOSurfaceRoot.kext"
}
lock_acquire
: > "$LOG"
export ROOT_SOURCE_DIR="$ROOT" SRCROOT="$ROOT" SRCTOP="$ROOT"
export ROOT_BINARY_DIR="$BUILD"
export RAVYN_SDKROOT="$SDK" SYSROOT_DIR="$SYSROOT"
export TOOLCHAIN="$TC" TOOLS="$TC/usr/bin"
_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
if [ ! -x "$_wrapdir/clang-arm64" ]; then
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
    chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
fi
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export AR="$TC/usr/bin/ar" NM="$TC/usr/bin/nm" LD="$TC/usr/bin/ld64"
export MIGCOM="$TC/usr/libexec/migcom" MIG="$TC/usr/bin/mig" IIG="$TC/usr/bin/iig"
export UNIFDEF="$TC/usr/bin/unifdef"
export MACOS_VERSION_MIN=10.15 KERNEL_CONFIGS=RELEASE ARCH_CONFIGS=ARM64
export TARGET_ARCH=arm64 MAKEOBJDIRPREFIX="${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-W8}"
echo "W8-build: framework IOSurface (arm64)" | tee -a "$LOG"
rm -rf "$MAKEOBJDIRPREFIX$ROOT/Frameworks/IOSurface" "$ROOT/Frameworks/IOSurface/IOSurface.framework"
bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Frameworks/IOSurface" \
    CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64" HOST_CC=/usr/bin/clang \
    HOST_CXX=/usr/bin/clang++ MAKEOBJDIRPREFIX="${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-W8}" all >>"$LOG" 2>&1 || {
    echo "W8-build: FAIL framework bmake (log $LOG)" >&2; exit 1; }
FWBIN="$SYSROOT/System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface"
[ -f "$FWBIN" ] || { echo "W8-build: FAIL no framework binary" >&2; exit 1; }
file "$FWBIN" | grep -q arm64 || { echo "W8-build: FAIL framework not arm64: $(file "$FWBIN")" >&2; exit 1; }
echo "W8-build: framework staged sha256 $(shasum -a 256 "$FWBIN" | cut -d' ' -f1)" | tee -a "$LOG"
rm -rf "$ROOT/Frameworks/IOSurface/IOSurface.framework"
find "$ROOT/Frameworks/IOSurface" -maxdepth 1 \( -name '*.o' -o -name 'libIOSurface.a' -o -name '.depend*' \) -type f -delete
echo "W8-build: kext IOSurfaceRoot (arm64)" | tee -a "$LOG"
clean_kext_products
mkdir -p "$KDIR/IOSurfaceRoot.kext/Contents/MacOS"
bmake -m "$ROOT/BSD/share/mk" -j2 -C "$KDIR" \
    CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64" HOST_CC=/usr/bin/clang \
    HOST_CXX=/usr/bin/clang++ MAKEOBJDIRPREFIX="${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-W8}" all >>"$LOG" 2>&1 || {
    echo "W8-build: FAIL kext bmake (log $LOG)" >&2; clean_kext_products; exit 1; }
KEXT="$MAKEOBJDIRPREFIX$ROOT/Kernel/Extensions/IOSurface/IOSurfaceRoot.kext"
[ -d "$KEXT" ] || KEXT="$KDIR/IOSurfaceRoot.kext"
KBIN="$KEXT/Contents/MacOS/IOSurfaceRoot"
[ -f "$KBIN" ] || { echo "W8-build: FAIL no kext binary" >&2; clean_kext_products; exit 1; }
file "$KBIN" | grep -q arm64 || { echo "W8-build: FAIL kext not arm64: $(file "$KBIN")" >&2; clean_kext_products; exit 1; }
mkdir -p "$SYSROOT/System/Library/Extensions"
rm -rf "$SYSROOT/System/Library/Extensions/IOSurfaceRoot.kext"
cp -Rf "$KEXT" "$SYSROOT/System/Library/Extensions/"
echo "W8-build: kext staged sha256 $(shasum -a 256 "$KBIN" | cut -d' ' -f1)" | tee -a "$LOG"
clean_kext_products
echo "W8-build: kernelcache regen (kcgen.py, baseline kernel, out only)" | tee -a "$LOG"
GOOD="$BUILD/sysroot-arm64-good"
[ -d "$GOOD" ] || GOOD="$SYSROOT"
KCDIR="$OUT/kexts-for-kcgen"
rm -rf "$KCDIR"; mkdir -p "$KCDIR"
cp -Rf "$GOOD/System/Library/Extensions/." "$KCDIR/" || cp -Rf "$SYSROOT/System/Library/Extensions/." "$KCDIR/"
rm -rf "$KCDIR/System.kext" "$KCDIR/IOSurfaceRoot.kext"
cp -Rf "$SYSROOT/System/Library/Extensions/IOSurfaceRoot.kext" "$KCDIR/"
python3 "$ROOT/tools/image/kcgen.py" \
    --kernel "$GOOD/System/Library/Kernels/kernel" \
    --kext-dir "$KCDIR" \
    --out "$OUT/kernelcache" \
    --manifest "$OUT/kcgen-manifest.json" >>"$LOG" 2>&1 || {
    echo "W8-build: FAIL kcgen (log $LOG)" >&2; exit 1; }
grep -q "IOSurfaceRoot" "$OUT/kcgen-manifest.json" || {
    echo "W8-build: FAIL IOSurfaceRoot not in kernelcache manifest" >&2; exit 1; }
echo "W8-build: kernelcache (out/W8/kernelcache) sha256 $(shasum -a 256 "$OUT/kernelcache" | cut -d' ' -f1)" | tee -a "$LOG"
echo "W8-build: probe W8-iosurface (arm64)" | tee -a "$LOG"
mkdir -p "$SYSROOT/usr/local/bin"
"$TC/usr/bin/clang" -arch arm64 -O0 -g -Wno-deprecated-declarations \
    --sysroot="$SDK" -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/W8-iosurface" "$ROOT/tools/tests/W8-iosurface.c" \
    -framework IOSurface -framework CoreFoundation -framework System -lobjc -lSystem >>"$LOG" 2>&1 || {
    echo "W8-build: FAIL probe clang (log $LOG)" >&2; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/W8-iosurface"
echo "W8-build: probe staged sha256 $(shasum -a 256 "$SYSROOT/usr/local/bin/W8-iosurface" | cut -d' ' -f1)" | tee -a "$LOG"
{
    echo "STAGED System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface $(shasum -a 256 "$FWBIN" | cut -d' ' -f1)"
    echo "STAGED System/Library/Extensions/IOSurfaceRoot.kext/Contents/MacOS/IOSurfaceRoot $(shasum -a 256 "$SYSROOT/System/Library/Extensions/IOSurfaceRoot.kext/Contents/MacOS/IOSurfaceRoot" | cut -d' ' -f1)"
    echo "STAGED System/Library/Extensions/IOSurfaceRoot.kext/Contents/Info.plist $(shasum -a 256 "$SYSROOT/System/Library/Extensions/IOSurfaceRoot.kext/Contents/Info.plist" | cut -d' ' -f1)"
    echo "STAGED System/Library/Kernels/kernelcache $(shasum -a 256 "$OUT/kernelcache" | cut -d' ' -f1) (source out/W8/kernelcache)"
    echo "STAGED usr/local/bin/W8-iosurface $(shasum -a 256 "$SYSROOT/usr/local/bin/W8-iosurface" | cut -d' ' -f1)"
} | tee -a "$LOG"
for a in "System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface" "System/Library/Extensions/IOSurfaceRoot.kext/Contents/MacOS/IOSurfaceRoot" "System/Library/Extensions/IOSurfaceRoot.kext/Contents/Info.plist" "usr/local/bin/W8-iosurface"; do
    mkdir -p "$OUT/staged/$(dirname "$a")"
    cp -pf "$SYSROOT/$a" "$OUT/staged/$a"
done
echo "W8-build: artifacts mirrored to out/W8/staged + out/W8/kernelcache" | tee -a "$LOG"
echo "W8-build: PASS"
