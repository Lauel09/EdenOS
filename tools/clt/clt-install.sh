#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# clt-install.sh - stage the Command Line Tools payload and the /usr/bin
# developer-tool proxies into a ravynOS root (sysroot or image root).
#
#   clt-install.sh <root> [--toolchain DIR] [--sdk DIR] [--host-sdk DIR]
#                  [--gmake FILE] [--install FILE] [--no-denim]
#
# The CLT tree lives at /Library/Developer/CommandLineTools like on macOS:
# clang, ld, ar, ranlib, nm, strip, dsymutil and an SDK whose headers are the
# live /usr/include.  /usr/bin/xcrun and /usr/bin/xcode-select are the Denim
# implementations when the Denim compiler is available; --no-denim (or no
# compiler) stages the shell proxies instead.  The other /usr/bin developer
# tools (clang, ld, ar, ranlib, nm, strip, dsymutil) are xcrun-style proxies
# into the tree, and make/install are staged when their built binaries are
# given.  Host-pinned by tools/tests/B63-probe.sh and D4-probe.sh.
set -eu

die() { echo "clt-install: FAIL $*" >&2; exit 1; }
log() { echo "clt-install: $*"; }

[ $# -ge 1 ] || die "usage: clt-install.sh <root> [options]"
ROOT=$1
shift
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SELF_DIR/../.." && pwd -P)
PARENT=$(dirname "$REPO")
if [ -d "$PARENT/build/Developer" ]; then BUILD=$PARENT/build
else BUILD=$PARENT/../build; fi

ARCH=arm64
TOOLCHAIN=
SDK=
HOST_SDK=${HOST_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
GMAKE=
INSTALL=
NO_DENIM=0
while [ $# -gt 0 ]; do
	case $1 in
	--arch) ARCH=$2; shift 2 ;;
	--toolchain) TOOLCHAIN=$2; shift 2 ;;
	--sdk) SDK=$2; shift 2 ;;
	--host-sdk) HOST_SDK=$2; shift 2 ;;
	--gmake) GMAKE=$2; shift 2 ;;
	--install) INSTALL=$2; shift 2 ;;
	--no-denim) NO_DENIM=1; shift ;;
	*) die "unknown option $1" ;;
	esac
done
[ "$ARCH" = amd64 ] && ARCH=x86_64
[ "$ARCH" = arm64 ] || [ "$ARCH" = x86_64 ] || die "unsupported --arch $ARCH"

if [ -z "$TOOLCHAIN" ]; then
	if [ "$ARCH" = x86_64 ]; then
		TOOLCHAIN=$BUILD/Developer/Toolchains/Default-x86_64.xctoolchain
	else
		TOOLCHAIN=$BUILD/Developer/Toolchains/Default.xctoolchain
	fi
fi
if [ -z "$SDK" ]; then
	if [ "$ARCH" = x86_64 ]; then
		SDK=$REPO/out/amd64-sdk
	else
		SDK=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk
	fi
fi

TCBIN=$TOOLCHAIN/usr/bin
[ -d "$TCBIN" ] || die "no toolchain bin at $TCBIN"
[ -d "$SDK/usr/include" ] || die "no SDK include at $SDK/usr/include"

CLT=$ROOT/Library/Developer/CommandLineTools
rm -rf "$CLT"
CBIN=$CLT/usr/bin
SDKDIR=$CLT/SDKs/MacOSX.sdk
mkdir -p "$CBIN" "$CLT/usr/lib/clang/17" "$SDKDIR/usr/include" "$SDKDIR/usr/lib" "$ROOT/usr/bin"
chmod 755 "$ROOT/Library" "$ROOT/Library/Developer" "$CLT" "$CLT/usr" \
	"$CLT/usr/bin" "$CLT/SDKs" "$SDKDIR" "$SDKDIR/usr" "$SDKDIR/usr/lib" 2>/dev/null || true

log "clang and friends ($ARCH) from $TCBIN"
cp -f "$TCBIN/clang-17" "$CBIN/clang-17"
if [ -e "$TCBIN/ld64" ]; then
	cp -f "$TCBIN/ld64" "$CBIN/ld64"
	ln -sf ld64 "$CBIN/ld"
elif [ -e "$TCBIN/ld64.lld" ]; then
	cp -f "$TCBIN/ld64.lld" "$CBIN/ld64"
	cat > "$CBIN/ld" <<'LDWRAP'
#!/bin/sh
case "$0" in
*/*) exec "${0%/*}/ld64" "$@" ;;
*) exec /Library/Developer/CommandLineTools/usr/bin/ld64 "$@" ;;
esac
LDWRAP
	chmod 755 "$CBIN/ld"
else
	die "no ld64 or ld64.lld in $TCBIN"
fi
for t in ar ranlib nm strip dsymutil; do cp -f "$TCBIN/$t" "$CBIN/$t"; done
rm -rf "$CLT/usr/lib/clang/17/include"
cp -R "$TOOLCHAIN/usr/lib/clang/17/include" "$CLT/usr/lib/clang/17/include"
if [ -e "$TOOLCHAIN/usr/lib/libtapi.dylib" ]; then
	cp -f "$TOOLCHAIN/usr/lib/libtapi.dylib" "$CLT/usr/lib/libtapi.dylib"
fi
# Rewrite any Homebrew load commands (arm64 toolchain may link Homebrew zstd/openssl)
fix_deps() {
	for m in "$@"; do
		[ -e "$m" ] || continue
		for dep in $(otool -L "$m" 2>/dev/null | awk 'NR>1 {print $1}'); do
			case $dep in
			/opt/homebrew/*)
				mkdir -p "$ROOT/usr/local/lib"
				[ -e "$ROOT/usr/local/lib/${dep##*/}" ] || cp -f "$dep" "$ROOT/usr/local/lib/${dep##*/}"
				install_name_tool -change "$dep" "/usr/local/lib/${dep##*/}" "$m" \
				    || die "cannot rewrite $dep in $m" ;;
			esac
		done
	done
}
fix_deps "$CBIN/clang-17" "$CBIN/ld64" "$CBIN/ar" "$CBIN/ranlib" \
	"$CBIN/nm" "$CBIN/strip" "$CBIN/dsymutil" "$CLT/usr/lib/libtapi.dylib"
[ -d "$ROOT/usr/local/lib" ] && fix_deps "$ROOT/usr/local/lib/libzstd.1.dylib" \
	"$ROOT/usr/local/lib/libssl.3.dylib" "$ROOT/usr/local/lib/libcrypto.3.dylib" || true

log "clang wrapper"
cat > "$CBIN/clang" <<'WRAP'
#!/bin/sh
# The ravynOS clang defaults to the build triple and derives a deployment
# target from the kernel release; a CLT always has a native arch and a
# valid default, and the Darwin driver reads MACOSX_DEPLOYMENT_TARGET twice
# (MacOS + ravynOS platforms), which errors when the variable is set.
prog=${0##*/}
case "$0" in
*/*) d=$(CDPATH= cd -- "${0%/*}" && pwd -P) ;;
*) d=/Library/Developer/CommandLineTools/usr/bin ;;
esac
_mode=
case "$prog" in
clang++|c++) _mode="--driver-mode=g++" ;;
esac
case "${1:-}" in
--version) "$d/clang-17" $_mode --version | sed '1s/$/ (clang-1700.0.0)/'; exit 0 ;;
-dumpmachine|-print-target-triple|--print-target-triple) exec "$d/clang-17" $_mode "$@" ;;
esac
_arch=
_min=
_sdk=
for a in "$@"; do
	[ "$a" = -arch ] && _arch=1
	case "$a" in
	-mmacosx-version-min=*|-macosx-version-min=*|-m*-version-min=*) _min=1 ;;
	-isysroot|-sysroot|--sysroot|-isysroot=*|-sysroot=*|--sysroot=*) _sdk=1 ;;
	esac
done
_extra="$_mode"
if [ -z "$_arch" ]; then
	_unm=$(uname -m)
	case "$_unm" in
	x86|i386|amd64|x86_64) _unm=x86_64 ;;
	arm64|aarch64) _unm=arm64 ;;
	esac
	_extra="$_extra -arch $_unm"
fi
if [ -z "$_min" ]; then
	_extra="$_extra -mmacosx-version-min=${MACOSX_DEPLOYMENT_TARGET:-11.0}"
fi
[ -n "$_sdk" ] || _extra="$_extra -isysroot $d/../../SDKs/MacOSX.sdk"
unset MACOSX_DEPLOYMENT_TARGET
exec "$d/clang-17" $_extra "$@"
WRAP
chmod 755 "$CBIN/clang"
ln -sfn clang "$CBIN/cc"
ln -sfn clang "$CBIN/clang++"
ln -sfn clang "$CBIN/c++"

log "SDK ($ARCH)"
python3 "$SELF_DIR/gen-guest-sdk.py" \
	--sysroot "$ROOT" \
	--dev-sdk "$SDK" \
	--repo "$REPO" \
	--arch "$ARCH" \
	--host-sdk "$HOST_SDK" || die "gen-guest-sdk.py failed"

log "xcrun, xcode-select and the /usr/bin proxies ($ARCH)"
DENIM=${DENIM:-$HOME/denim/lang/target/release/denim}
[ -x "$DENIM" ] || DENIM=$HOME/.local/bin/denim
DENIM_TMP=
cleanup_denim() { [ -z "$DENIM_TMP" ] || rm -rf "$DENIM_TMP"; }
trap cleanup_denim EXIT
denim_tool() {
	[ "$NO_DENIM" = 0 ] && [ -x "$DENIM" ] || return 1
	[ -n "$DENIM_TMP" ] || DENIM_TMP=$(mktemp -d "${TMPDIR:-/tmp}/clt-denim.XXXXXX") || return 1
	DENIM=$DENIM DENIM_ARCH=$ARCH sh "$SELF_DIR/denim-$1.sh" "$DENIM_TMP/$1" >"$DENIM_TMP/$1.log" 2>&1 || {
		tail -3 "$DENIM_TMP/$1.log" >&2
		return 1
	}
	[ -x "$DENIM_TMP/$1/$1" ] || return 1
	printf '%s\n' "$DENIM_TMP/$1/$1"
}
is_macho() {
	[ -f "$1" ] && [ ! -L "$1" ] || return 1
	case "$(LC_ALL=C od -An -tx1 -N4 "$1" 2>/dev/null | tr -d ' \n')" in
	cffaedfe|feedfacf|cafebabe|bebafeca) return 0 ;;
	*) return 1 ;;
	esac
}
if _tool=$(denim_tool xcrun); then
	cp -f "$_tool" "$ROOT/usr/bin/xcrun"
	log "xcrun: Denim"
elif [ "$NO_DENIM" = 0 ] && is_macho "$ROOT/usr/bin/xcrun"; then
	log "xcrun: kept existing Denim binary"
else
	cp -f "$SELF_DIR/xcrun.sh" "$ROOT/usr/bin/xcrun"
	log "xcrun: shell proxy"
fi
chmod 755 "$ROOT/usr/bin/xcrun"
if _tool=$(denim_tool xcode-select); then
	cp -f "$_tool" "$ROOT/usr/bin/xcode-select"
	log "xcode-select: Denim"
elif [ "$NO_DENIM" = 0 ] && is_macho "$ROOT/usr/bin/xcode-select"; then
	log "xcode-select: kept existing Denim binary"
else
	cp -f "$SELF_DIR/xcode-select.sh" "$ROOT/usr/bin/xcode-select"
	log "xcode-select: shell proxy"
fi
chmod 755 "$ROOT/usr/bin/xcode-select"
for t in clang cc clang++ c++ ld ar ranlib nm strip dsymutil; do
	cp -f "$SELF_DIR/tool-proxy.sh" "$ROOT/usr/bin/$t"
	chmod 755 "$ROOT/usr/bin/$t"
done

if [ -n "$GMAKE" ]; then
	[ -x "$GMAKE" ] || die "gmake $GMAKE is not executable"
	cp -f "$GMAKE" "$ROOT/usr/bin/gmake"
	cp -f "$GMAKE" "$ROOT/usr/bin/make"
	cp -f "$GMAKE" "$CBIN/make"
	chmod 755 "$ROOT/usr/bin/gmake" "$ROOT/usr/bin/make" "$CBIN/make"
elif [ -x "$ROOT/usr/bin/make" ]; then
	cp -f "$ROOT/usr/bin/make" "$CBIN/make"
	chmod 755 "$CBIN/make"
fi
if [ -n "$INSTALL" ]; then
	[ -x "$INSTALL" ] || die "install $INSTALL is not executable"
	cp -f "$INSTALL" "$ROOT/usr/bin/install"
	chmod 755 "$ROOT/usr/bin/install"
fi

log "PASS $ROOT"
