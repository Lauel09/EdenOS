#!/bin/bash
# C2 helper: build /usr/lib/libxml2.2.dylib from Apple open-source libxml2 2.9.13
# (apple-oss-distributions/libxml2, main; MIT license in Libraries/libxml2/LICENSE)
# into the PRIVATE build tree only.  Modeled on B3-build.sh.
set -eu
cd "${ROOT_SOURCE_DIR:-$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)}"
ROOT=$PWD
BUILD=${ROOT_BINARY_DIR:-$ROOT/../build}
SDK=${EDEN_SDKROOT:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk}
SYS=${SYSROOT_DIR:-$BUILD/sysroot}
TC=${TOOLCHAIN:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain}
CC=${TC}/usr/bin/clang
LD=${TC}/usr/bin/ld64
SRC=$ROOT/Libraries/libxml2
OBJ=$BUILD/c2obj/libxml2

# arm64 (lane A3): the in-tree clang's default target is x86_64-apple-darwin;
# a TARGET_ARCH=arm64 build must pass the target explicitly.  x86_64 path
# adds no flag.
ARCHFLAG=
case "${TARGET_ARCH:-x86_64}" in
  arm64|aarch64) ARCHFLAG=--target=aarch64-apple-darwin ;;
esac

[ -x "$CC" ] || { echo "C2-libxml2: no clang at $CC" >&2; exit 2; }

CFLAGS_COMMON=(
  $ARCHFLAG --sysroot="$SDK" -mmacos-version-min=10.15 -O2 -DHAVE_CONFIG_H
  -DNO_LARGEFILE_SOURCE -DTRUE=1 -DFALSE=0 -include "$SRC/eden-compat.h"
  -I"$SRC/eden-include" -I"$SRC" -I"$SRC/include" -I"$ROOT/Libraries/zlib" -Wno-everything
)
LDFLAGS_COMMON=($ARCHFLAG --sysroot="$SDK" -mmacos-version-min=10.15 -fuse-ld="$LD")

rm -rf "$OBJ" && mkdir -p "$OBJ"
SRCS=()
for f in "$SRC"/*.c; do
  case "$(basename "$f")" in
    globalsCompat.c|xpathTest.c|test*.c|runsuite.c|runtest.c|runxmlconf.c|xmlcatalog.c|xmllint.c) continue ;;
  esac
  SRCS+=("$f")
done
echo "C2-libxml2: compiling ${#SRCS[@]} sources"

# Compile with -j2 (shared machine).  Use a generated script so no quoting is
# interpreted twice (zsh does not word-split arrays the way bash does).
COMP=$OBJ/compile-one.sh
{
  printf '#!/bin/sh\n'
  printf 'exec "%s"' "$CC"
  for flag in "${CFLAGS_COMMON[@]}"; do printf ' "%s"' "$flag"; done
  printf ' -c "$1" -o "%s/$(basename "$1" .c).o"\n' "$OBJ"
} > "$COMP"
chmod +x "$COMP"
printf '%s\n' "${SRCS[@]}" | xargs -P2 -I{} "$COMP" {}

"$CC" -dynamiclib -o "$OBJ/libxml2.2.dylib" "$OBJ"/*.o \
  "${LDFLAGS_COMMON[@]}" \
  -install_name /usr/lib/libxml2.2.dylib \
  -compatibility_version 10 -current_version 10.9 \
  -Wl,-exported_symbols_list,"$SRC/libxml2.exp" \
  "$SYS/usr/lib/libicucore.A.dylib" "$SYS/usr/lib/libz.1.dylib"

mkdir -p "$SYS/usr/lib" "$SDK/usr/lib"
cp -f "$OBJ/libxml2.2.dylib" "$SYS/usr/lib/libxml2.2.dylib"
cp -f "$OBJ/libxml2.2.dylib" "$SDK/usr/lib/libxml2.2.dylib"
chmod 755 "$SYS/usr/lib/libxml2.2.dylib" "$SDK/usr/lib/libxml2.2.dylib"
ln -sf libxml2.2.dylib "$SYS/usr/lib/libxml2.dylib"
ln -sf libxml2.2.dylib "$SDK/usr/lib/libxml2.dylib"

for dest in "$SYS" "$SDK"; do
  mkdir -p "$dest/usr/include/libxml2/libxml"
  cp -f "$SRC"/include/libxml/*.h "$dest/usr/include/libxml2/libxml/"
done

echo "C2-libxml2: install name/versions:"
otool -L "$SYS/usr/lib/libxml2.2.dylib" | head -3
echo "C2-libxml2: export count $(nm -gU "$SYS/usr/lib/libxml2.2.dylib" | grep -c ' T \| D \| B ' || true)"
echo "C2-libxml2: OK"
