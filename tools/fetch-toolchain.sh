#!/bin/sh
# Fetch a prebuilt EdenOS toolchain bundle instead of compiling LLVM.
#
# This is the user end of tools/package-toolchain.sh (the RosBE model):
# download the tarball for this host, verify its SHA256, install it into
# the build tree, and touch the installed files so bmake sees them as
# newer than the checkout.  Without the touch, a fresh clone's source
# mtimes would be newer than the bundle's and bmake would rerun the LLVM
# recipe -- recompiling the compiler this script exists to avoid.
#
# After a successful fetch, `bmake world` (or tools/macbuild.sh) consumes
# the toolchain through the existing MK_TOOLCHAIN=no path and the
# Developer stage becomes a no-op walk over up-to-date targets.
#
# Usage:
#   tools/fetch-toolchain.sh [options]
#
# Options:
#   --url URL         full URL of the archive (its .sha256 sidecar is
#                     fetched from "<URL>.sha256")
#   --file PATH       local archive file (a PATH.sha256 beside it is
#                     verified when present)
#   --rev REV         bundle revision (default: this checkout's HEAD,
#                     short form; bundles are published per source rev)
#   --build-dir DIR   build tree to install into (default: ../build)
#   --force           replace an existing toolchain tree (discards the
#                     cached build of the compiler -- you almost never
#                     want this; it exists for bundle upgrades)
#   --skip-checksum   do not verify SHA256 (not recommended)
#   -q                quiet
#
# Default download location:
#   $EDEN_TOOLCHAIN_BASE_URL (default
#   https://github.com/Lauel09/EdenOS/releases/download)
#     /toolchain-<rev>/eden-toolchain-<rev>-<host>.tar.xz
#
# Exit status: 0 = installed, 1 = fetch/install failure, 2 = usage error.

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$SCRIPT_DIR/lib/common.sh"

URL=
FILE=
REV=
REV_EXPLICIT=0
BUILD_DIR=
FORCE=0
SKIP_CHECKSUM=0
QUIET=${QUIET:-0}

while [ $# -gt 0 ]; do
    case "$1" in
        --url) URL=$2; shift ;;
        --url=*) URL=${1#--url=} ;;
        --file) FILE=$2; shift ;;
        --file=*) FILE=${1#--file=} ;;
        --rev) REV=$2; REV_EXPLICIT=1; shift ;;
        --rev=*) REV=${1#--rev=}; REV_EXPLICIT=1 ;;
        --build-dir) BUILD_DIR=$2; shift ;;
        --build-dir=*) BUILD_DIR=${1#--build-dir=} ;;
        --force) FORCE=1 ;;
        --skip-checksum) SKIP_CHECKSUM=1 ;;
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
[ -n "$REV" ] || REV=$(git_sha 7)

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

TOOLCHAINS_DIR=$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/Toolchains
DEST=$TOOLCHAINS_DIR/Default.xctoolchain
if [ -e "$DEST/usr/bin/clang" ]; then
    if [ "$FORCE" = 0 ]; then
        die "a toolchain is already installed at
  $DEST
Refusing to replace it (that would discard the cached compiler build).
Use --force if you really mean to install a different bundle."
    fi
    warn "replacing existing toolchain at $DEST (--force)"
    rm -rf "$DEST"
fi

WORK=$(mktempdir Eden-toolchain-fetch)
register_tmpdir "$WORK"

EXPECTED_SUM=
if [ -n "$FILE" ]; then
    [ -f "$FILE" ] || die "no such file: $FILE"
    ARCHIVE_PATH=$FILE
    case $FILE in
        /*) ;;
        *) ARCHIVE_PATH=$(pwd)/$FILE ;;
    esac
    if [ -f "$FILE.sha256" ]; then
        EXPECTED_SUM=$(cut -d' ' -f1 "$FILE.sha256")
    elif [ "$SKIP_CHECKSUM" = 0 ]; then
        warn "no $FILE.sha256 beside the archive; installing unverified"
    fi
else
    need curl
    if have xz; then EXT=tar.xz; else EXT=tar.gz; fi
    ARCHIVE=eden-toolchain-$REV-$HOST_TAG.$EXT
    URL_EXPLICIT=1
    if [ -z "$URL" ]; then
        URL_EXPLICIT=0
        BASE=${EDEN_TOOLCHAIN_BASE_URL:-https://github.com/Lauel09/EdenOS/releases/download}
        URL=$BASE/toolchain-$REV/$ARCHIVE
    fi
    ARCHIVE_PATH=$WORK/$ARCHIVE
    step "downloading toolchain bundle"
    log "  $URL"
    if ! curl -fL --progress-bar -o "$ARCHIVE_PATH" "$URL"; then
        FALLBACK_URL=
        if [ "$URL_EXPLICIT" = 0 ] && [ "$REV_EXPLICIT" = 0 ] && [ -z "${EDEN_TOOLCHAIN_BASE_URL:-}" ]; then
            REPO_SLUG=${EDEN_TOOLCHAIN_REPO:-Lauel09/EdenOS}
            API_URL="https://api.github.com/repos/$REPO_SLUG/releases?per_page=25"
            TOKEN=${GH_TOKEN:-${GITHUB_TOKEN:-}}
            log "  no bundle for $REV; looking up latest toolchain-* release for $HOST_TAG..."
            if [ -n "$TOKEN" ]; then
                REL_JSON=$(curl -fsSL -H "Authorization: Bearer $TOKEN" -H "Accept: application/vnd.github+json" "$API_URL" 2>/dev/null || true)
            else
                REL_JSON=$(curl -fsSL -H "Accept: application/vnd.github+json" "$API_URL" 2>/dev/null || true)
            fi
            FALLBACK_URL=$(printf '%s\n' "$REL_JSON" \
                | grep -o "https://github\\.com/[^\"]*/releases/download/toolchain-[^\"]*/eden-toolchain-[^\"]*-${HOST_TAG}\\.${EXT}" \
                | head -n 1 || true)
        fi
        if [ -n "$FALLBACK_URL" ]; then
            URL=$FALLBACK_URL
            log "  using latest bundle: $URL"
            curl -fL --progress-bar -o "$ARCHIVE_PATH" "$URL" || \
                die "download failed: $URL"
        else
            die "download failed: $URL
Bundles are published per source revision; $REV may have no bundle yet.
Build the toolchain from source instead: tools/macbuild.sh --stage Developer"
        fi
    fi
    if [ "$SKIP_CHECKSUM" = 0 ]; then
        curl -fL -s -o "$ARCHIVE_PATH.sha256" "$URL.sha256" || \
            die "could not download the checksum sidecar: $URL.sha256
Refusing to install an unverified bundle (use --skip-checksum to override)."
        EXPECTED_SUM=$(cut -d' ' -f1 "$ARCHIVE_PATH.sha256")
    fi
fi

if [ "$SKIP_CHECKSUM" = 0 ] && [ -n "$EXPECTED_SUM" ]; then
    if have shasum; then
        ACTUAL=$(shasum -a 256 "$ARCHIVE_PATH" | cut -d' ' -f1)
    elif have sha256sum; then
        ACTUAL=$(sha256sum "$ARCHIVE_PATH" | cut -d' ' -f1)
    else
        die "neither shasum nor sha256sum available to verify the archive"
    fi
    [ "$ACTUAL" = "$EXPECTED_SUM" ] || die "SHA256 mismatch for $ARCHIVE_PATH
  expected: $EXPECTED_SUM
  actual:   $ACTUAL
Refusing to install a corrupted or tampered bundle."
    log "checksum verified: $ACTUAL"
fi

step "installing toolchain bundle"
mkdir -p "$WORK/extract"
tar -xf "$ARCHIVE_PATH" -C "$WORK/extract"
STAGED=$WORK/extract/Default.xctoolchain
[ -e "$STAGED/usr/bin/clang" ] || die "archive layout unexpected: no usr/bin/clang at its top level"
mkdir -p "$TOOLCHAINS_DIR"
rm -rf "$DEST"
mv "$STAGED" "$DEST"

# Touch order matters: make reruns a target when a prerequisite is newer
# than it.  The LLVM recipe depends on migcom and the llvm Makefile, so
# migcom is touched before the recipe targets (clang, libtapi.dylib,
# libLLVM.a), and everything else first of all.  After this, every
# installed file is newer than every source file in a fresh checkout.
find "$DEST" -type f -exec touch {} +
[ -e "$DEST/usr/libexec/migcom" ] && touch "$DEST/usr/libexec/migcom"
for f in usr/bin/clang usr/bin/clang++ usr/lib/libtapi.dylib \
         usr/lib/libtapi.so usr/lib/libLLVM.a; do
    [ -e "$DEST/$f" ] && touch "$DEST/$f"
done

if "$DEST/usr/bin/clang" --version >/dev/null 2>&1; then
    log "bundled clang: $("$DEST/usr/bin/clang" --version 2>/dev/null | head -1)"
else
    warn "bundled clang does not run on this host (wrong host bundle?)"
fi
SIZE=$(du -sh "$DEST" 2>/dev/null | cut -f1)
step "toolchain installed ($SIZE)"
log "  $DEST"
log "Next: tools/macbuild.sh            (full world, toolchain skipped)"
log "  or: tools/macbuild.sh --stage Kernel"
