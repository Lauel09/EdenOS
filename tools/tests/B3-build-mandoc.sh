#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# B3 helper: build real mandoc 1.14.6 (ISC, LICENSE retained under
# contrib/mandoc) in a private objdir and install it as /usr/bin/mandoc.
set -eu
cd "$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)"
ROOT=$PWD
TARGET_ARCH=${TARGET_ARCH:-x86_64}
case "$TARGET_ARCH" in
  arm64|aarch64)
    ARCH=arm64
    TARGET_FLAG=--target=aarch64-apple-darwin
    ;;
  x86_64|amd64)
    ARCH=amd64
    TARGET_FLAG=--target=x86_64-apple-darwin
    ;;
  *)
    echo "ERROR: unsupported TARGET_ARCH='$TARGET_ARCH' (expected arm64 or x86_64/amd64)" >&2
    exit 2
    ;;
esac
BUILD=${ROOT_BINARY_DIR:-$ROOT/../build}
case "$ARCH" in
  arm64) SDK_DEFAULT=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk ;;
  *)     SDK_DEFAULT=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk ;;
esac
SDK=${EDEN_SDKROOT:-$SDK_DEFAULT}
SYS=${SYSROOT_DIR:-$BUILD/sysroot-$ARCH}
TC=${TOOLCHAIN:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain}

# Resolve an arm64-runnable clang driver using lipo (never execute the
# x86_64 packaged clang).  Every invocation passes an explicit --target.
_lipo=/usr/bin/lipo
[ -x "$_lipo" ] || _lipo=lipo
CC=
for _cand in \
    "${EDEN_NATIVE_CLANG:-}" \
    "$BUILD/llvm-arm64/bin/clang-17" \
    "$TC/usr/bin/clang-17" \
    "$TC/usr/bin/clang"; do
  [ -n "$_cand" ] && [ -x "$_cand" ] && [ ! -d "$_cand" ] || continue
  _archs=$("$_lipo" -archs "$_cand" 2>/dev/null || true)
  case " $_archs " in
    *" arm64 "*|*" arm64e "*) CC=$_cand; break ;;
  esac
done
[ -n "$CC" ] || { echo "ERROR: no arm64-runnable clang driver found in $BUILD/llvm-arm64 or $TC/usr/bin" >&2; exit 2; }
LD=${LD:-$TC/usr/bin/ld64}
AR=$TC/usr/bin/ar
OBJ=$BUILD/b3mandoc

SRC=$ROOT/contrib/mandoc
ARCHFLAG=$TARGET_FLAG
rm -rf "$OBJ" && mkdir -p "$OBJ"
# Copy sources + checked-in config.h; never build in the tracked tree.
( cd "$SRC" && tar cf - . ) | ( cd "$OBJ" && tar xf - )

cat > "$OBJ/Makefile.local" <<EOF
BUILD_TARGETS	=
INSTALL_TARGETS	=
AR		= $AR
CC		= $CC
CFLAGS		= $ARCHFLAG --sysroot=$SDK -mmacos-version-min=10.15 -Wno-everything
LDFLAGS		= $ARCHFLAG --sysroot=$SDK -mmacos-version-min=10.15 -fuse-ld=$LD
LDADD		= -lz
MANDOC_COBJS	= compat_ohash.o compat_reallocarray.o compat_recallocarray.o
SOELIM_COBJS	= compat_reallocarray.o
STATIC		=
PREFIX		= /usr
BINDIR		= /usr/bin
SBINDIR		= /usr/sbin
BIN_FROM_SBIN	= ../bin
INCLUDEDIR	= /usr/include/mandoc
LIBDIR		= /usr/lib/mandoc
MANDIR		= /usr/share/man
WWWPREFIX	= /var/www
HTDOCDIR	= /var/www/htdocs
CGIBINDIR	= /var/www/cgi-bin
BINM_APROPOS	= apropos
BINM_CATMAN	= catman
BINM_MAKEWHATIS	= makewhatis
BINM_MAN	= man
BINM_SOELIM	= soelim
BINM_WHATIS	= whatis
MANM_MAN	= man
MANM_MANCONF	= man.conf
MANM_MDOC	= mdoc
MANM_ROFF	= roff
MANM_EQN	= eqn
MANM_TBL	= tbl
INSTALL		= install
INSTALL_PROGRAM	= install -m 0555
INSTALL_LIB	= install -m 0444
INSTALL_MAN	= install -m 0444
INSTALL_DATA	= install -m 0444
LN		= ln -f
EOF
# mandoc's read.c uses zlib.h; the SDK lacks it, so use the ravyn compat copy.
printf 'CFLAGS\t\t+= -I%s/contrib/libarchive/compat\n' "$ROOT" >> "$OBJ/Makefile.local"

# mandoc's Makefile has "Makefile.local config.h: configure $(TESTSRCS)" with
# a recipe that exits 1.  The tar copy preserves git's checkout timestamps, so
# in a fresh worktree configure can be newer than config.h (checkout order) and
# the staleness check fails ("... is out of date; please run ./configure").
# Both files are generated/checked in here; make them newer than every source
# prerequisite so the check passes deterministically (sprint-10 D5 finding).
touch "$OBJ/Makefile.local" "$OBJ/config.h"
# The checked-in config.h sets HAVE_ENDIAN, so mandoc includes <endian.h>
# expecting be32toh/htobe32 macros there. The ravyn SDK <endian.h> is the
# Carbon header without them; <sys/endian.h> provides them as macros
# (__DARWIN_OSSwapInt*, little-endian targets). Flip the copied config.
sed -i '' -e 's/^#define HAVE_ENDIAN 1$/#undef HAVE_ENDIAN/' "$OBJ/config.h"

# GNU make's built-in COMPILE.c appends $(TARGET_ARCH); bmake exports
# TARGET_ARCH=x86_64, which would become a bare file argument to clang.
# The checked-in Makefile.local supplies every flag we need.  Unsetting
# the shell variables is not enough: bmake also passes command-line
# variables through MAKEFLAGS, which GNU make re-imports, so clear
# MAKEFLAGS and override TARGET_ARCH empty on the command line.
unset TARGET_ARCH MACHINE_ARCH MACHINE MACHINE_CPUARCH CPPFLAGS
MAKEFLAGS= make -C "$OBJ" -j2 TARGET_ARCH= mandoc
mkdir -p "$SYS/usr/bin"
cp -f "$OBJ/mandoc" "$SYS/usr/bin/mandoc"
chmod 755 "$SYS/usr/bin/mandoc"
echo "B3-build-mandoc: installed $SYS/usr/bin/mandoc"
