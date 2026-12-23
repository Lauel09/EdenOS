#!/bin/sh
# Package a built EdenOS toolchain into a redistributable bundle.
#
# The Developer stage compiles a full LLVM fork from vendored source; that
# is a multi-hour toll every fresh machine would otherwise pay.  Once one
# machine has paid it, the installed toolchain tree can be shipped as a
# versioned tarball (the RosBE model LiberNT uses) and fetched by
# tools/fetch-toolchain.sh, after which `bmake world` consumes it through
# the existing MK_TOOLCHAIN=no path and never invokes the LLVM recipe.
#
# This script only archives what the Developer stage installed.  It does
# not build anything, and it refuses to package an incomplete tree (for
# example a toolchain whose LLVM build is still running).
#
# Usage:
#   tools/package-toolchain.sh [--build-dir DIR] [--out-dir DIR] [--force]
#
# Options:
#   --build-dir DIR   build tree holding the installed toolchain
#                     (default: ../build next to the checkout)
#   --out-dir DIR     where the tarball, checksum and manifest are written
#                     (default: <build-dir>/dist)
#   --force           overwrite an existing archive of the same name
#   -q                quiet
#
# Outputs (in --out-dir):
#   eden-toolchain-<rev7>-<host>.tar.xz   (or .tar.gz without xz)
#   eden-toolchain-<rev7>-<host>.tar.xz.sha256
#   eden-toolchain-<rev7>-<host>.manifest.txt
#
# Exit status: 0 = packaged, 1 = incomplete tree or packaging failure,
# 2 = usage error.

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$SCRIPT_DIR/lib/common.sh"

BUILD_DIR=
OUT_DIR=
FORCE=0
QUIET=${QUIET:-0}

while [ $# -gt 0 ]; do
    case "$1" in
        --build-dir) BUILD_DIR=$2; shift ;;
        --build-dir=*) BUILD_DIR=${1#--build-dir=} ;;
        --out-dir) OUT_DIR=$2; shift ;;
        --out-dir=*) OUT_DIR=${1#--out-dir=} ;;
        --force) FORCE=1 ;;
        -q|--quiet) QUIET=1 ;;
        -h|--help) sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown option: $1 (try --help)" 2 ;;
    esac
    shift
done

ROOT=$(repo_root)
[ -n "$BUILD_DIR" ] || BUILD_DIR=$ROOT/../build
case $BUILD_DIR in
    /*) ;;
    *) BUILD_DIR=$(pwd)/$BUILD_DIR ;;
esac
[ -n "$OUT_DIR" ] || OUT_DIR=$BUILD_DIR/dist
case $OUT_DIR in
    /*) ;;
    *) OUT_DIR=$(pwd)/$OUT_DIR ;;
esac

TOOLCHAINS_DIR=$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/Toolchains
TOOLCHAIN=$TOOLCHAINS_DIR/Default.xctoolchain

# Host tag: <os>-<arch>, e.g. macos-arm64, linux-x86_64.  The bundle is
# host-specific (it contains host executables) but, with the dual-backend
# LLVM build, target-arch independent.
case $(uname -s) in
    Darwin) _os=macos ;;
    Linux) _os=linux ;;
    *) die "unsupported host OS: $(uname -s)" ;;
esac
_HOST_ARCH=$(uname -m)
case "$_HOST_ARCH" in
    arm64|aarch64) _arch=arm64 ;;
    x86_64|amd64) _arch=x86_64 ;;
    *) die "unsupported host arch: $_HOST_ARCH" ;;
esac
HOST_TAG=$_os-$_arch

[ -d "$TOOLCHAIN" ] || die "no installed toolchain at
  $TOOLCHAIN
Build the Developer stage first: tools/macbuild.sh --stage Developer"

# Refuse to package a half-built tree: every entry below is a file the
# rest of the build either executes or links against.
case $_os in
    macos) _tapi=usr/lib/libtapi.dylib ;;
    *)     _tapi=usr/lib/libtapi.so ;;
esac
missing=
for f in usr/bin/clang usr/bin/clang++ usr/bin/ld64 usr/bin/xcrun \
         usr/libexec/migcom "$_tapi"; do
    [ -e "$TOOLCHAIN/$f" ] || missing="$missing $f"
done
[ -z "$missing" ] || die "toolchain tree is incomplete, missing:$missing
The Developer stage has not finished (or did not install these files)."

REV=$(git_sha 7)
REV_FULL=$(git -C "$ROOT" rev-parse HEAD 2>/dev/null || echo unknown)
if [ -n "$(git -C "$ROOT" status --porcelain 2>/dev/null)" ]; then
    DIRTY=yes
else
    DIRTY=no
fi

if have xz; then
    EXT=tar.xz
    TARFLAGS=-cJf
else
    EXT=tar.gz
    TARFLAGS=-czf
    warn "xz not found; packaging .tar.gz instead"
fi
ARCHIVE=eden-toolchain-$REV-$HOST_TAG.$EXT
mkdir -p "$OUT_DIR"
if [ -e "$OUT_DIR/$ARCHIVE" ] && [ "$FORCE" = 0 ]; then
    die "$OUT_DIR/$ARCHIVE already exists (use --force to overwrite)"
fi

step "packaging $TOOLCHAIN"
log "  archive: $OUT_DIR/$ARCHIVE"
log "  source rev: $REV_FULL (dirty=$DIRTY)"
# COPYFILE_DISABLE keeps bsdtar on macOS from adding ._* AppleDouble files.
COPYFILE_DISABLE=1 tar $TARFLAGS "$OUT_DIR/$ARCHIVE" \
    -C "$TOOLCHAINS_DIR" Default.xctoolchain

if have shasum; then
    SUM=$(shasum -a 256 "$OUT_DIR/$ARCHIVE" | cut -d' ' -f1)
elif have sha256sum; then
    SUM=$(sha256sum "$OUT_DIR/$ARCHIVE" | cut -d' ' -f1)
else
    die "neither shasum nor sha256sum available to checksum the archive"
fi
printf '%s  %s\n' "$SUM" "$ARCHIVE" > "$OUT_DIR/$ARCHIVE.sha256"

CLANG_VERSION=$("$TOOLCHAIN/usr/bin/clang" --version 2>/dev/null | head -1)
CLANG_TARGETS=$("$TOOLCHAIN/usr/bin/clang" -print-targets 2>/dev/null | \
    tr '\n' ' ' || true)
SIZE=$(du -sh "$TOOLCHAIN" 2>/dev/null | cut -f1)
FILES=$(find "$TOOLCHAIN" -type f | wc -l | tr -d ' ')

{
    printf 'bundle_format=1\n'
    printf 'host_tag=%s\n' "$HOST_TAG"
    printf 'host_uname=%s %s\n' "$(uname -s)" "$_HOST_ARCH"
    printf 'source_rev=%s\n' "$REV_FULL"
    printf 'source_dirty=%s\n' "$DIRTY"
    printf 'prod_version=%s\n' "$(prod_version)"
    printf 'clang_version=%s\n' "$CLANG_VERSION"
    printf 'clang_targets=%s\n' "$CLANG_TARGETS"
    printf 'archive=%s\n' "$ARCHIVE"
    printf 'archive_sha256=%s\n' "$SUM"
    printf 'toolchain_files=%s\n' "$FILES"
    printf 'toolchain_size=%s\n' "$SIZE"
} > "$OUT_DIR/eden-toolchain-$REV-$HOST_TAG.manifest.txt"

step "bundle ready"
log "  $OUT_DIR/$ARCHIVE"
log "  $OUT_DIR/$ARCHIVE.sha256"
log "  $OUT_DIR/eden-toolchain-$REV-$HOST_TAG.manifest.txt"
log "  toolchain: $FILES files, $SIZE unpacked"
