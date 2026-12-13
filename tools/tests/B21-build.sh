#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
SDK=${RAVYN_SDKROOT:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
SYSROOT=${SYSROOT_DIR:-$BUILD/sysroot-B21}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/B21
LIBS="libsystem_containermanager libsystem_collections libsystem_configuration libsystem_networkextension libsystem_eligibility libsystem_symptoms libsystem_secinit libsystem_extension libsystem_kmod libsystem_mach libsystem_network"
mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B21-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "B21-build: SKIP toolchain clang missing" >&2; exit 2; }
_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "B21-build: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'B21 %s B21-build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
_wrapdir="$BUILD/out/arm64-obj-B21/tools"
mkdir -p "$_wrapdir" "$SYSROOT/usr/lib/system" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B21"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj-B21"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj-B21" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ ROOT_BINARY_DIR="$BUILD" TOOLCHAIN="$TC" TOOLS="$TC/usr/bin"
for lib in $LIBS; do
    echo "B21-build: $lib (arm64) -> $SYSROOT"
    bmake -C "$ROOT/Libraries/Libsystem/$lib" "$@" -j2 all
    [ -f "$SYSROOT/usr/lib/system/$lib.dylib" ] || { echo "B21-build: FAIL $lib.dylib not staged" >&2; exit 1; }
done
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -mmacos-version-min=10.15 -o "$SYSROOT/usr/local/bin/B21-probe" "$ROOT/tools/tests/B21-probe.c"
cp -f "$ROOT/tools/tests/B21-probe.host.txt" "$SYSROOT/usr/local/share/B21/B21-golden.txt"
cp -f "$ROOT/tools/tests/B21-probe.variants.txt" "$SYSROOT/usr/local/share/B21/B21-variants.txt"
rm -rf "$COORD/buildlock"
trap - EXIT INT TERM
if [ "${B21_GOLDEN:-0}" = 1 ]; then
    /usr/bin/clang -o "$OUT/B21-probe-host" "$ROOT/tools/tests/B21-probe.c"
    : > "$OUT/B21-list.txt"
    for l in containermanager collections configuration networkextension eligibility symptoms secinit; do
        echo "LOAD libsystem_$l" >> "$OUT/B21-list.txt"
        dyld_info -exports "/usr/lib/system/libsystem_$l.dylib" | awk -v l="libsystem_$l" '/^[[:space:]]+0x[0-9A-Fa-f]+[[:space:]]+/ {print "SYM " l " " $2}' | sed 's/^SYM \(libsystem_[a-z]*\) _/SYM \1 /' >> "$OUT/B21-list.txt"
    done
    for l in extension kmod mach network; do echo "LOAD libsystem_$l" >> "$OUT/B21-list.txt"; done
    printf 'CALL libsystem_collections os_map_32_count\nCALL libsystem_configuration nwi_state_get_generation\nCALL libsystem_eligibility os_eligibility_domain_for_name\nCALL libsystem_symptoms symptom_new\nCALL libsystem_secinit libsecinit_fileoperation_save\nCALL libsystem_networkextension NEHelperGetPid\nCALL libsystem_containermanager _container_init\n' >> "$OUT/B21-list.txt"
    "$OUT/B21-probe-host" --emit "$OUT/B21-list.txt" > "$OUT/B21-probe.host.new.txt"
    diff -u "$ROOT/tools/tests/B21-probe.host.txt" "$OUT/B21-probe.host.new.txt" || true
fi
for f in "$SYSROOT"/usr/lib/system/libsystem_*.dylib "$SYSROOT/usr/local/bin/B21-probe" "$SYSROOT/usr/local/share/B21/B21-golden.txt" "$SYSROOT/usr/local/share/B21/B21-variants.txt"; do
    [ -f "$f" ] && shasum -a 256 "$f"
done
echo "B21-build: PASS"
