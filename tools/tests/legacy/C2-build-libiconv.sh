#!/bin/bash
# C2 helper: build /usr/lib/libiconv.2.dylib and the Citrus i18n modules/data
# from Apple open-source libiconv (apple-oss-distributions/libiconv, main;
# FreeBSD Citrus import 2022-08-11, BSD licenses retained in LICENSE) into the
# PRIVATE build tree only.  Modeled on B3-build.sh.
set -eu
cd "${ROOT_SOURCE_DIR:-$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)}"
ROOT=$PWD
BUILD=${ROOT_BINARY_DIR:-$ROOT/../build}
SDK=${EDEN_SDKROOT:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk}
SYS=${SYSROOT_DIR:-$BUILD/sysroot}
TC=${TOOLCHAIN:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain}
CC=${TC}/usr/bin/clang
LD=${TC}/usr/bin/ld64
SRC=$ROOT/Libraries/libiconv
OBJ=$BUILD/c2obj/libiconv

# arm64 (lane A3): the in-tree clang's default target is x86_64-apple-darwin;
# a TARGET_ARCH=arm64 build must pass the target explicitly (the wrapper
# used elsewhere does the same).  x86_64 path adds no flag.
ARCHFLAG=
case "${TARGET_ARCH:-x86_64}" in
  arm64|aarch64) ARCHFLAG=--target=aarch64-apple-darwin ;;
esac

[ -x "$CC" ] || { echo "C2-iconv: no clang at $CC" >&2; exit 2; }

# libcharset.1.dylib (libiconv's LC_REEXPORT_DYLIB target) is built
# below from the vendored source and installed to both $SYS and $SDK:
# ld64 resolves the reexport through --sysroot while linking.

CFLAGS_COMMON=(
  $ARCHFLAG --sysroot="$SDK" -mmacos-version-min=10.15 -O2 -std=gnu89 -fPIC
  -DBUILDING_LIBICONV -DBUILDING_DLL -DENABLE_RELOCATABLE -DIN_LIBRARY
  -DNO_XMALLOC -DPIC
  '-Drelocate=libiconv_relocate'
  '-Dset_relocation_prefix=libiconv_set_relocation_prefix'
  '-D_PATH_I18NMODULE=\"/usr/lib/i18n\"'
  '-D_PATH_ESDB=\"/usr/lib/i18n/esdb\"'
  '-D_PATH_CSMAPPER=\"/usr/lib/i18n/csmapper\"'
  -I"$SRC/citrus" -I"$SRC/libcharset" -Wno-everything
)
for d in "$SRC"/libiconv_modules/*; do
  [ -d "$d" ] && CFLAGS_COMMON+=("-I$d")
done
LDFLAGS_COMMON=($ARCHFLAG --sysroot="$SDK" -mmacos-version-min=10.15 -fuse-ld="$LD")

rm -rf "$OBJ" && mkdir -p "$OBJ/core" "$OBJ/mod"

# Versions 1.0/1.0, install name and exports (_locale_charset,
# _libcharset_set_relocation_prefix): host probe
# `dyld_info -load_commands /usr/lib/libcharset.1.dylib` and SDK
# usr/lib/libcharset.1.tbd.  <os/variant_private.h> comes from the
# in-tree libsystem_c copy (not installed in the SDK include path).
echo "C2-iconv: building libcharset.1.dylib"
"$CC" $ARCHFLAG --sysroot="$SDK" -mmacos-version-min=10.15 -O2 -fPIC \
  -I"$SRC/libcharset" -I"$ROOT/Libraries/Libsystem/libsystem_c" \
  -c "$SRC/libcharset/libcharset.c" -o "$OBJ/libcharset.o"
"$CC" -dynamiclib -o "$OBJ/libcharset.1.dylib" "$OBJ/libcharset.o" \
  "${LDFLAGS_COMMON[@]}" \
  -install_name /usr/lib/libcharset.1.dylib \
  -compatibility_version 1 -current_version 1
mkdir -p "$SYS/usr/lib" "$SDK/usr/lib"
cp -f "$OBJ/libcharset.1.dylib" "$SYS/usr/lib/libcharset.1.dylib"
cp -f "$OBJ/libcharset.1.dylib" "$SDK/usr/lib/libcharset.1.dylib"
ln -sf libcharset.1.dylib "$SYS/usr/lib/libcharset.dylib"
ln -sf libcharset.1.dylib "$SDK/usr/lib/libcharset.dylib"
mk_compile() {
  # $1 = output script, $2 = object dir, $3 = include dir extra
  {
    printf '#!/bin/sh\n'
    printf 'exec "%s"' "$CC"
    for flag in "${CFLAGS_COMMON[@]}"; do printf ' "%s"' "$flag"; done
    [ -n "${3:-}" ] && printf ' -I"%s"' "$3"
    printf ' -c "$1" -o "%s/$(basename "$1" .c).o"\n' "$2"
  } > "$1"
  chmod +x "$1"
}
CORECOMP=$OBJ/compile-core.sh
mk_compile "$CORECOMP" "$OBJ/core" ""

echo "C2-iconv: compiling Citrus core ($(ls "$SRC"/citrus/*.c | wc -l | tr -d ' ') sources)"
SRCS=()
for f in "$SRC"/citrus/*.c; do SRCS+=("$f"); done
printf '%s\n' "${SRCS[@]}" | xargs -P2 -I{} "$CORECOMP" {}

echo "C2-iconv: linking libiconv.2.dylib"
"$CC" -dynamiclib -o "$OBJ/libiconv.2.dylib" "$OBJ"/core/*.o \
  "${LDFLAGS_COMMON[@]}" \
  -install_name /usr/lib/libiconv.2.dylib \
  -compatibility_version 7 -current_version 7 \
  -L"$SYS/usr/lib" -Wl,-reexport-lcharset

echo "C2-iconv: building Citrus i18n modules"
for d in "$SRC"/libiconv_modules/*; do
  [ -d "$d" ] || continue
  name=$(basename "$d")
  c=$(ls "$d"/*.c 2>/dev/null | head -1)
  [ -n "$c" ] || continue
  MODCOMP=$OBJ/compile-$name.sh
  mk_compile "$MODCOMP" "$OBJ/mod" "$d"
  "$MODCOMP" "$c"
  "$CC" -dynamiclib -o "$OBJ/mod/lib${name}.dylib" "$OBJ/mod/$(basename "$c" .c).o" \
    "${LDFLAGS_COMMON[@]}" \
    -install_name "/usr/lib/i18n/lib${name}.dylib" \
    "$OBJ/libiconv.2.dylib"
done

mkdir -p "$SYS/usr/lib/i18n" "$SYS/usr/share/i18n" "$SDK/usr/lib"
ln -sf libcharset.1.dylib "$SYS/usr/lib/libcharset.dylib"
cp -f "$OBJ/libiconv.2.dylib" "$SYS/usr/lib/libiconv.2.dylib"
cp -f "$OBJ/libiconv.2.dylib" "$SDK/usr/lib/libiconv.2.dylib"
chmod 755 "$SYS/usr/lib/libiconv.2.dylib" "$SDK/usr/lib/libiconv.2.dylib"
ln -sf libiconv.2.dylib "$SYS/usr/lib/libiconv.dylib"
ln -sf libiconv.2.dylib "$SDK/usr/lib/libiconv.dylib"
cp -f "$OBJ"/mod/*.dylib "$SYS/usr/lib/i18n/"
# Apple's Xcode project builds libmapper_parallel.dylib from the same
# citrus_mapper_serial.c (it defines both getops entry points); expose it under
# both install names so Citrus's dlopen("libmapper_parallel") succeeds.
cp -f "$OBJ/mod/libmapper_serial.dylib" "$OBJ/mod/libmapper_parallel.dylib"
install_name_tool -id /usr/lib/i18n/libmapper_parallel.dylib "$OBJ/mod/libmapper_parallel.dylib"
codesign -f -s - "$OBJ/mod/libmapper_parallel.dylib"
cp -f "$OBJ/mod/libmapper_parallel.dylib" "$SYS/usr/lib/i18n/libmapper_parallel.dylib"
# Apple stages this data at /usr/share/i18n.  ravynOS's xnu-boot.sh only stages
# usr/lib (not usr/share/i18n), so the in-image copy lives under the staged
# usr/lib/i18n tree and the dylib's _PATH_* defines point there.  Keep the
# Apple path in the sysroot too for a future merger that stages usr/share/i18n.
cp -Rf "$SRC/i18n/." "$SYS/usr/lib/i18n/"
cp -Rf "$SRC/i18n/." "$SYS/usr/share/i18n/"

echo "C2-iconv: install name/versions:"
otool -L "$SYS/usr/lib/libiconv.2.dylib" | head -4
echo "C2-iconv: export count $(nm -gU "$SYS/usr/lib/libiconv.2.dylib" | wc -l | tr -d ' ')"
echo "C2-iconv: modules $(ls "$SYS/usr/lib/i18n" | wc -l | tr -d ' ')"
echo "C2-iconv: OK"
