#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=${EDEN_BUILD:-$ROOT/../../build}
SDK=${EDEN_SDKROOT:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
TC=${TOOLCHAIN:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain}
CC=${CC:-$TC/usr/bin/clang}
OUT=${EDEN_OUT:-$ROOT/out/B126}
SYS=${SYSROOT_DIR:-$BUILD/sysroot-B126}
WHAT=${1:-all}
export CCACHE_DIR=${CCACHE_DIR:-$BUILD/ccache}
export CCACHE_BASEDIR=${CCACHE_BASEDIR:-$(dirname "$BUILD")}
export CCACHE_NOHASHDIR=1

mkdir -p "$OUT/bin" "$OUT/logs"
ARCH=--target=aarch64-apple-darwin
F="$ARCH --sysroot=$SDK -mmacosx-version-min=10.15 -Wno-nullability-completeness"
L="$ARCH --sysroot=$SDK -mmacosx-version-min=10.15"

build_gzip() {
	cd "$ROOT/BSD/lib/gzip/src"
	$CC $F -DGNU_STANDARD=0 -DNO_UTIME -DS_IRWXUGO=ACCESSPERMS -DO_BINARY=0 \
	    -D__GETOPT_PREFIX="" -D__getopt_argv_const="const" -Ilib -I. \
	    -o "$OUT/bin/gzip" \
	    gzip.c bits.c crypt.c deflate.c inflate.c lzw.c trees.c unlzh.c \
	    unlzw.c unpack.c unzip.c util.c zip.c \
	    lib/creat-safer.c lib/dup-safer.c lib/error.c lib/exitfail.c \
	    lib/fd-safer.c lib/getopt.c lib/getopt1.c lib/open-safer.c \
	    lib/pipe-safer.c lib/xmalloc.c lib/yesno.c
	ln -sf gzip "$OUT/bin/gunzip"
	ln -sf gzip "$OUT/bin/zcat"
}

build_bzip2() {
	cd "$ROOT/BSD/lib/bzip2/src"
	$CC $F -I. -o "$OUT/bin/bzip2" \
	    bzip2.c blocksort.c huffman.c crctable.c randtable.c \
	    compress.c decompress.c bzlib.c arm64/crc32vec.s
	ln -sf bzip2 "$OUT/bin/bunzip2"
	ln -sf bzip2 "$OUT/bin/bzcat"
}

build_pboard() {
	$CC $F -o "$OUT/bin/pbcopy" "$ROOT/BSD/usr.bin/pbcopy/pbcopy.c"
	$CC $F -o "$OUT/bin/pbpaste" "$ROOT/BSD/usr.bin/pbpaste/pbpaste.c"
}

build_xz() {
	$CC $F -I"$ROOT/BSD/lib/liblzma/api" -o "$OUT/bin/xz" \
	    "$ROOT/BSD/usr.bin/xz/xz.c" "$SYS/usr/lib/liblzma.5.dylib"
	ln -sf xz "$OUT/bin/unxz"
	ln -sf xz "$OUT/bin/xzcat"
}

build_unzip() {
	$CC $F -I"$ROOT/contrib/libarchive/libarchive" -o "$OUT/bin/unzip" \
	    "$ROOT/BSD/usr.bin/unzip/unzip.c" "$SYS/usr/lib/libarchive.2.dylib"
}

build_file() {
	$CC $F -o "$OUT/bin/file" "$ROOT/BSD/usr.bin/file/file.c"
}

build_vm_stat() {
	$CC $F -o "$OUT/bin/vm_stat" "$ROOT/BSD/usr.bin/vm_stat/vm_stat.c"
}

build_ditto() {
	$CC $F -I"$ROOT/contrib/libarchive/libarchive" -o "$OUT/bin/ditto" \
	    "$ROOT/BSD/usr.bin/ditto/ditto.c" "$SYS/usr/lib/libarchive.2.dylib"
}

build_defaults() {
	$CC $F -o "$OUT/bin/defaults" "$ROOT/BSD/usr.bin/defaults/defaults.c" \
	    -framework CoreFoundation
}

case "$WHAT" in
all) build_gzip; build_bzip2; build_pboard; build_xz; build_unzip; build_file; build_vm_stat; build_ditto; build_defaults ;;
gzip) build_gzip ;;
bzip2) build_bzip2 ;;
pboard) build_pboard ;;
xz) build_xz ;;
unzip) build_unzip ;;
file) build_file ;;
vm_stat) build_vm_stat ;;
ditto) build_ditto ;;
defaults) build_defaults ;;
*) echo "B126-build: unknown target $WHAT" >&2; exit 2 ;;
esac
echo "B126-build: OK ($WHAT)"
