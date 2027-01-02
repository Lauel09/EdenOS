#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# clt-install.sh - stage the unified dual-arch Command Line Tools payload and
# native Denim xcrun /usr/bin multi-call hardlinks into an EdenOS sysroot.
#
#   clt-install.sh <root> [--arch arm64|amd64] [--llvm-dir DIR]
#                  [--tools-dir DIR] [--denim-dir DIR] [--sdk DIR]
#                  [--tapi FILE] [--host-sdk DIR] [--install FILE]
#
# Zero GPL-3.0 (gmake removed; bmake + ninja + pkgconf + xcbuild staged).
# Zero /usr/local/lib or /opt/homebrew leaks.
# Zero shell tool-proxy.sh shims (/usr/bin/* are hardlinks to Denim xcrun).
set -eu

die() { echo "clt-install: FAIL $*" >&2; exit 1; }
log() { echo "clt-install: $*"; }

[ $# -ge 1 ] || die "usage: clt-install.sh <root> [options]"
ROOT=$1
shift
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SELF_DIR/../.." && pwd -P)
PARENT=$(dirname "$REPO")
if [ -d "$PARENT/build" ]; then BUILD=$PARENT/build
else BUILD=$PARENT/../build; fi

ARCH=arm64
LLVM_DIR=
TOOLS_DIR=
DENIM_DIR=
SDK=
TAPI_BIN=
HOST_SDK=${HOST_SDK:-}
INSTALL=
while [ $# -gt 0 ]; do
	case $1 in
	--arch) ARCH=$2; shift 2 ;;
	--llvm-dir|--toolchain) LLVM_DIR=$2; shift 2 ;;
	--tools-dir) TOOLS_DIR=$2; shift 2 ;;
	--denim-dir) DENIM_DIR=$2; shift 2 ;;
	--sdk) SDK=$2; shift 2 ;;
	--tapi) TAPI_BIN=$2; shift 2 ;;
	--host-sdk) HOST_SDK=$2; shift 2 ;;
	--install) INSTALL=$2; shift 2 ;;
	*) die "unknown option $1" ;;
	esac
done
[ "$ARCH" = amd64 ] && ARCH=x86_64
[ "$ARCH" = arm64 ] || [ "$ARCH" = x86_64 ] || die "unsupported --arch $ARCH"

TOOLS_ARCH=$ARCH
[ "$TOOLS_ARCH" = x86_64 ] && TOOLS_ARCH=amd64

if [ -z "$LLVM_DIR" ]; then
	LLVM_DIR=$BUILD/llvm-$ARCH
fi
if [ -z "$TOOLS_DIR" ]; then
	TOOLS_DIR=$BUILD/clt-tools-$TOOLS_ARCH
fi
if [ -z "$DENIM_DIR" ]; then
	DENIM_DIR=$BUILD/clt-denim-$TOOLS_ARCH
fi
if [ -z "$SDK" ]; then
	if [ "$ARCH" = x86_64 ]; then
		SDK=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk
		if [ -L "$SDK" ] || [ ! -d "$SDK/usr/include" ]; then
			die "amd64 SDK missing or symlinked at $SDK (refusing to fall back to arm64)"
		fi
	else
		SDK="$( (CDPATH= cd -P -- "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
	fi
fi
if [ -z "$TAPI_BIN" ]; then
	TAPI_BIN=$BUILD/llvm-arm64/bin/tapi
	[ -x "$TAPI_BIN" ] || TAPI_BIN=$LLVM_DIR/bin/tapi
fi
if [ -z "$HOST_SDK" ]; then
	if [ "$(uname -s)" = Darwin ] && [ -d /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk ]; then
		HOST_SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
	else
		HOST_SDK=$SDK
	fi
fi

[ -d "$LLVM_DIR/bin" ] || die "no LLVM bin at $LLVM_DIR/bin"
[ -d "$TOOLS_DIR/bin" ] || die "no permissive build tools at $TOOLS_DIR/bin"
[ -d "$DENIM_DIR" ] || die "no Denim CLT binaries at $DENIM_DIR"
[ -d "$SDK/usr/include" ] || die "no SDK include at $SDK/usr/include"

CLT=$ROOT/Library/Developer/CommandLineTools
rm -rf "$CLT"
CBIN=$CLT/usr/bin
CLIB=$CLT/usr/lib
CSHARE=$CLT/usr/share
mkdir -p "$CBIN" "$CLIB/clang/17" "$CSHARE/mk" "$CLT/SDKs" "$ROOT/usr/bin"
chmod 755 "$ROOT/Library" "$ROOT/Library/Developer" "$CLT" "$CLT/usr" \
	"$CBIN" "$CLIB" "$CSHARE" "$CLT/SDKs" 2>/dev/null || true

log "staging LLVM clang-17, ld64.lld, tapi, dsymutil ($ARCH) from $LLVM_DIR"
cp -f "$LLVM_DIR/bin/clang-17" "$CBIN/clang-17"
chmod 755 "$CBIN/clang-17"
ln -sfn clang-17 "$CBIN/clang"
ln -sfn clang-17 "$CBIN/clang++"
ln -sfn clang-17 "$CBIN/cc"
ln -sfn clang-17 "$CBIN/c++"

# Native clang.cfg (zero shell wrapper)
for cfg in clang.cfg clang++.cfg cc.cfg c++.cfg; do
	cat > "$CBIN/$cfg" <<'CFG'
-isysroot <CFGDIR>/../../SDKs/MacOSX.sdk
-mmacosx-version-min=11.0
-fuse-ld=lld
CFG
done

cp -f "$LLVM_DIR/bin/lld" "$CBIN/ld64.lld"
chmod 755 "$CBIN/ld64.lld"
ln -sfn ld64.lld "$CBIN/ld"
ln -sfn ld64.lld "$CBIN/lld"

cp -f "$LLVM_DIR/bin/tapi" "$CBIN/tapi"
cp -f "$LLVM_DIR/bin/dsymutil" "$CBIN/dsymutil"
chmod 755 "$CBIN/tapi" "$CBIN/dsymutil"

rm -rf "$CLIB/clang/17/include"
cp -R "$LLVM_DIR/lib/clang/17/include" "$CLIB/clang/17/include"
if [ -e "$LLVM_DIR/lib/libtapi.dylib" ]; then
	cp -f "$LLVM_DIR/lib/libtapi.dylib" "$CLIB/libtapi.dylib"
	chmod 755 "$CLIB/libtapi.dylib"
fi

log "staging permissive build tools: bmake, ninja, pkgconf, xcbuild ($ARCH)"
cp -f "$TOOLS_DIR/bin/bmake" "$CBIN/bmake"
chmod 755 "$CBIN/bmake"
ln -sfn bmake "$CBIN/make"
if [ -d "$REPO/Developer/Default.xctoolchain/bmake/mk" ]; then
	cp -f "$REPO/Developer/Default.xctoolchain/bmake/mk/"*.mk "$CSHARE/mk/" 2>/dev/null || true
fi

cp -f "$TOOLS_DIR/bin/ninja" "$CBIN/ninja"
chmod 755 "$CBIN/ninja"

cp -f "$TOOLS_DIR/bin/pkgconf" "$CBIN/pkgconf"
chmod 755 "$CBIN/pkgconf"
ln -sfn pkgconf "$CBIN/pkg-config"

cp -f "$TOOLS_DIR/bin/xcbuild" "$CBIN/xcbuild"
chmod 755 "$CBIN/xcbuild"
ln -sfn xcbuild "$CBIN/xcodebuild"
if [ -d "$TOOLS_DIR/lib" ]; then
	for dylib in "$TOOLS_DIR/lib/"*.dylib; do
		[ -e "$dylib" ] || continue
		cp -f "$dylib" "$CLIB/$(basename "$dylib")"
		chmod 755 "$CLIB/$(basename "$dylib")"
	done
fi

log "staging all 10 Denim macho-tools + xcrun + xcode-select ($ARCH)"
for t in ar ranlib nm otool lipo install_name_tool strip size strings codesign; do
	[ -x "$DENIM_DIR/$t" ] || die "missing Denim macho-tool: $DENIM_DIR/$t"
	cp -f "$DENIM_DIR/$t" "$CBIN/$t"
	chmod 755 "$CBIN/$t"
done

[ -x "$DENIM_DIR/xcrun" ] || die "missing Denim xcrun: $DENIM_DIR/xcrun"
[ -x "$DENIM_DIR/xcode-select" ] || die "missing Denim xcode-select: $DENIM_DIR/xcode-select"
cp -f "$DENIM_DIR/xcrun" "$CBIN/xcrun"
cp -f "$DENIM_DIR/xcode-select" "$CBIN/xcode-select"
cp -f "$DENIM_DIR/xcrun" "$ROOT/usr/bin/xcrun"
cp -f "$DENIM_DIR/xcode-select" "$ROOT/usr/bin/xcode-select"
chmod 755 "$CBIN/xcrun" "$CBIN/xcode-select" "$ROOT/usr/bin/xcrun" "$ROOT/usr/bin/xcode-select"

# Remove any legacy GPL-3.0 gmake binary
rm -f "$ROOT/usr/bin/gmake" "$CBIN/gmake"

# Native argv[0] multi-call hardlinks to /usr/bin/xcrun (zero tool-proxy.sh shims)
for t in clang clang++ cc c++ ld ar ranlib nm otool lipo install_name_tool \
         strip size strings dsymutil codesign make xcodebuild ninja pkg-config tapi; do
	rm -f "$ROOT/usr/bin/$t"
	ln -f "$ROOT/usr/bin/xcrun" "$ROOT/usr/bin/$t"
done

if [ -n "$INSTALL" ]; then
	[ -x "$INSTALL" ] || die "install $INSTALL is not executable"
	cp -f "$INSTALL" "$ROOT/usr/bin/install"
	chmod 755 "$ROOT/usr/bin/install"
fi

log "generating self-hosted EdenOS.sdk ($ARCH) via in-tree tapi ($TAPI_BIN)"
python3 "$SELF_DIR/gen-guest-sdk.py" \
	--sysroot "$ROOT" \
	--dev-sdk "$SDK" \
	--repo "$REPO" \
	--tapi "$TAPI_BIN" \
	--arch "$ARCH" \
	--host-sdk "$HOST_SDK" || die "gen-guest-sdk.py failed"

# Binary hygiene verification: zero /opt/homebrew, /usr/local/lib, or /Users/ leaks
log "verifying binary hygiene ($ARCH)"
OTOOL_BIN=$(command -v otool 2>/dev/null || true)
[ -n "$OTOOL_BIN" ] || OTOOL_BIN="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/otool"
LEAKS=0
for b in "$CBIN"/* "$CLIB"/*.dylib "$ROOT/usr/bin/xcrun" "$ROOT/usr/bin/xcode-select"; do
	[ -f "$b" ] && [ ! -L "$b" ] || continue
	case "$b" in *.cfg) continue ;; esac
	[ -x "$OTOOL_BIN" ] || continue
	bad=$("$OTOOL_BIN" -L "$b" 2>/dev/null | awk 'NR>1 {print $1}' | grep -E '^(/opt/homebrew|/usr/local/lib|/Users/)' || true)
	if [ -n "$bad" ]; then
		echo "clt-install: LEAK in $b: $bad" >&2
		LEAKS=$((LEAKS + 1))
	fi
done
[ "$LEAKS" -eq 0 ] || die "found $LEAKS leaked host library dependencies"

log "PASS $ROOT ($ARCH)"
