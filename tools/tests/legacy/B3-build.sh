#!/bin/bash
# B3 helper: build the ported Apple libarchive (libarchive.2.dylib) and bsdtar
# (/usr/bin/tar) in the PRIVATE build tree only.  Modeled on A9-build.sh.
# Usage: sh tools/tests/B3-build.sh [libarchive|tar|all]
set -eu
cd "${ROOT_SOURCE_DIR:-$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)}"
ROOT=$PWD
BUILD=${ROOT_BINARY_DIR:-$ROOT/../build}
SDK=${EDEN_SDKROOT:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk}
SYS=${SYSROOT_DIR:-$BUILD/sysroot}
TC=${TOOLCHAIN:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain}
CC=${TC}/usr/bin/clang
LD=${TC}/usr/bin/ld64
OBJ=$BUILD/b3obj
WHAT=${1:-all}

# arm64 (lane A3): the in-tree clang's default target is x86_64-apple-darwin;
# a TARGET_ARCH=arm64 build must pass the target explicitly.  x86_64 adds none.
ARCHFLAG=
case "${TARGET_ARCH:-x86_64}" in
  arm64|aarch64) ARCHFLAG=--target=aarch64-apple-darwin ;;
esac

: "$CC" || { echo "B3-build: no clang at $CC" >&2; exit 2; }
[ -x "$CC" ] || { echo "B3-build: no clang at $CC" >&2; exit 2; }

CFLAGS_COMMON=(
  $ARCHFLAG --sysroot="$SDK" -mmacos-version-min=10.15 -DHAVE_CONFIG_H
  -include contrib/libarchive/compat/apple_flags.h
  -Icontrib/libarchive -Icontrib/libarchive/libarchive
  -Icontrib/libarchive/compat -Icontrib/libarchive/libarchive_fe
  -Icontrib/libarchive/tar -Wno-everything
)
LDFLAGS_COMMON=($ARCHFLAG --sysroot="$SDK" -mmacos-version-min=10.15 -fuse-ld="$LD")

# Components derived from Apple open source (apple-oss-distributions/libarchive,
# main branch; BSD-2 / Apple copyright headers retained in each file).
LIB_SRCS=()
for f in contrib/libarchive/libarchive/*.c; do
  [ "$(basename "$f")" = archive_check_entitlement.c ] && continue
  LIB_SRCS+=("$f")
done
LIB_SRCS+=(
  contrib/libarchive/compat/archive_check_entitlement.c
  contrib/libarchive/compat/b3_bzversion.c
  contrib/libarchive/compat/missing.c
)
TAR_SRCS=(
  contrib/libarchive/tar/bsdtar.c
  contrib/libarchive/tar/cmdline.c
  contrib/libarchive/tar/creation_set.c
  contrib/libarchive/tar/read.c
  contrib/libarchive/tar/subst.c
  contrib/libarchive/tar/util.c
  contrib/libarchive/tar/write.c
  contrib/libarchive/libarchive_fe/err.c
  contrib/libarchive/libarchive_fe/line_reader.c
  contrib/libarchive/libarchive_fe/passphrase.c
)

rm -rf "$OBJ" && mkdir -p "$OBJ/lib" "$OBJ/tarobj"

if [ "$WHAT" = libarchive ] || [ "$WHAT" = all ]; then
  echo "B3-build: compiling libarchive sources (${#LIB_SRCS[@]} files)"
  LIB_OBJS=()
  for f in "${LIB_SRCS[@]}"; do
    o="$OBJ/lib/$(basename "$f" .c).o"
    "$CC" "${CFLAGS_COMMON[@]}" -c "$f" -o "$o"
    LIB_OBJS+=("$o")
  done
  "$CC" -dynamiclib -o "$OBJ/libarchive.2.dylib" "${LIB_OBJS[@]}" \
    "${LDFLAGS_COMMON[@]}" \
    -install_name /usr/lib/libarchive.2.dylib \
    -compatibility_version 9.0.0 -current_version 9.2.0 \
    "$SYS/usr/lib/libz.1.dylib" "$SYS/usr/lib/libbz2.dylib" \
    "$SYS/usr/lib/liblzma.5.dylib"
  mkdir -p "$SYS/usr/lib"
  cp -f "$OBJ/libarchive.2.dylib" "$SYS/usr/lib/libarchive.2.dylib"
  chmod 755 "$SYS/usr/lib/libarchive.2.dylib"
  ln -sf libarchive.2.dylib "$SYS/usr/lib/libarchive.dylib"
  echo "B3-build: installed $SYS/usr/lib/libarchive.2.dylib"
  nm -gU "$SYS/usr/lib/libarchive.2.dylib" | grep -q ' _archive_read_new' || {
    echo "B3-build: libarchive exports missing" >&2; exit 1; }
fi

if [ "$WHAT" = tar ] || [ "$WHAT" = all ]; then
  echo "B3-build: compiling bsdtar sources (${#TAR_SRCS[@]} files)"
  TAR_OBJS=()
  for f in "${TAR_SRCS[@]}"; do
    o="$OBJ/tarobj/$(basename "$f" .c).o"
    "$CC" "${CFLAGS_COMMON[@]}" -c "$f" -o "$o"
    TAR_OBJS+=("$o")
  done
  "$CC" -o "$OBJ/tar" "${TAR_OBJS[@]}" "${LDFLAGS_COMMON[@]}" \
    "$SYS/usr/lib/libarchive.2.dylib" -Wl,-rpath,/usr/lib
  mkdir -p "$SYS/usr/bin"
  cp -f "$OBJ/tar" "$SYS/usr/bin/tar"
  chmod 755 "$SYS/usr/bin/tar"
  echo "B3-build: installed $SYS/usr/bin/tar"
fi

echo "B3-build: OK ($WHAT)"
