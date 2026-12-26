#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Prebuilt binary cache for heavy upstream dependencies.  POSIX sh; source it
# after setting BUILD_ROOT:
#
#     . "$ROOT/tools/lib/prebuilt-cache.sh"
#     recipe=$(prebuilt_recipe_hash "@$ROOT/tools/build-foo.sh" "@$ROOT/contrib/foo")
#     pkg=$(prebuilt_pkg_name foo 1.2 arm64 "$recipe")
#     prebuilt_try_restore "$pkg" "$BUILD_ROOT" || {
#         build_foo && prebuilt_pack_paths "$pkg" "$BUILD_ROOT" foo-arm64/lib
#     }
#
# Archives are <pkg>-<ver>-<arch>-<recipe_hash>.tar.zst plus a .sha256 file.
#
# Environment:
#   EDEN_PREBUILT_DIR            cache directory (default $BUILD_ROOT/prebuilt-cache)
#   EDEN_PREBUILT_BASE_URL       where missing archives are downloaded from
#   EDEN_PREBUILT_FROM_SOURCE=1  never restore (what --from-source sets)
#   EDEN_PREBUILT_OFFLINE=1      never download

: "${BUILD_ROOT:?set BUILD_ROOT before sourcing prebuilt-cache.sh}"
PREBUILT_DIR=${EDEN_PREBUILT_DIR:-$BUILD_ROOT/prebuilt-cache}
case $PREBUILT_DIR in /*) ;; *) PREBUILT_DIR=$PWD/$PREBUILT_DIR ;; esac
EDEN_PREBUILT_BASE_URL=${EDEN_PREBUILT_BASE_URL:-https://github.com/Lauel09/EdenOS/releases/download/prebuilt-deps}

_prebuilt_warn() { echo "warning: prebuilt-cache: $*" >&2; }

_prebuilt_sha256() {
    if command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$@"
    else
        sha256sum "$@"
    fi | cut -d' ' -f1
}

# prebuilt_tree_rev DIR  git tree id of DIR, plus a digest of uncommitted changes.
prebuilt_tree_rev() (
    cd "$1" || exit 1
    if ! git rev-parse "HEAD:./" 2>/dev/null; then
        find . -type f ! -name .DS_Store -exec cksum {} + | LC_ALL=C sort | _prebuilt_sha256
        exit
    fi
    [ -z "$(git status --porcelain -- .)" ] || {
        git diff --no-ext-diff --no-color HEAD -- .
        git ls-files -o --exclude-standard | while IFS= read -r _f; do
            echo "$_f"
            cat "$_f"
        done
    } | _prebuilt_sha256
)

# prebuilt_recipe_hash ARG...  12-digit digest of everything that shapes a build.
# @FILE and @DIR contribute their contents, any other ARG its literal text.
# Host compiler versions are left out on purpose: they differ between machines,
# so no contributor would ever match a published archive.
prebuilt_recipe_hash() {
    _pb_in=
    for _pb_arg in "$@"; do
        case $_pb_arg in
            @*)
                _pb_path=${_pb_arg#@}
                if [ -d "$_pb_path" ]; then
                    _pb_rev=$(prebuilt_tree_rev "$_pb_path") || return 1
                elif [ -f "$_pb_path" ]; then
                    _pb_rev=$(_prebuilt_sha256 "$_pb_path")
                else
                    echo "error: prebuilt-cache: no such recipe input: $_pb_path" >&2
                    return 1
                fi
                _pb_arg="${_pb_path##*/} $_pb_rev"
                ;;
        esac
        _pb_in="$_pb_in$_pb_arg
"
    done
    printf '%s' "$_pb_in" | _prebuilt_sha256 | cut -c1-12
}

# prebuilt_pkg_name PKG VER ARCH RECIPE_HASH  archive file name.
prebuilt_pkg_name() {
    [ $# -eq 4 ] && [ -n "$1" ] && [ -n "$2" ] && [ -n "$3" ] && [ -n "$4" ] || {
        echo "error: prebuilt_pkg_name: need <pkg> <ver> <arch> <recipe_hash>" >&2
        return 1
    }
    echo "$1-$2-$3-$4.tar.zst"
}

# prebuilt_verify ARCHIVE SHA256_FILE  true when the digest matches.
prebuilt_verify() {
    _pb_want=$(cut -d' ' -f1 "$2" 2>/dev/null)
    [ -n "$_pb_want" ] && [ "$(_prebuilt_sha256 "$1")" = "$_pb_want" ]
}

# _prebuilt_download PKG  fetch and verify PKG; the cache only ever sees whole files.
_prebuilt_download() (
    _part="$PREBUILT_DIR/$1.$$.part"
    trap 'rm -f "$_part" "$_part.sha256"' EXIT
    trap 'exit 130' INT TERM
    mkdir -p "$PREBUILT_DIR" || exit 1
    echo "[prebuilt] Fetching $EDEN_PREBUILT_BASE_URL/$1"
    for _ext in .sha256 ""; do
        curl -fsSL --connect-timeout 20 -o "$_part$_ext" "$EDEN_PREBUILT_BASE_URL/$1$_ext" || {
            _prebuilt_warn "$1$_ext is not available from $EDEN_PREBUILT_BASE_URL"
            exit 1
        }
    done
    prebuilt_verify "$_part" "$_part.sha256" || {
        _prebuilt_warn "SHA-256 mismatch for downloaded $1; discarded"
        exit 1
    }
    mv -f "$_part" "$PREBUILT_DIR/$1" && mv -f "$_part.sha256" "$PREBUILT_DIR/$1.sha256"
)

# _prebuilt_extract PKG DEST  unpack beside DEST's files, then rename each file
# into place, so a bad archive changes nothing and no file is ever half written.
_prebuilt_extract() (
    mkdir -p "$2" || exit 1
    _dest=$(CDPATH= cd -- "$2" && pwd) || exit 1
    _tmp="$_dest/.prebuilt-restore.$$"
    trap 'rm -rf "$_tmp"' EXIT
    trap 'exit 130' INT TERM
    rm -rf "$_tmp"
    mkdir -p "$_tmp/files" || exit 1
    zstd -q -d -f "$PREBUILT_DIR/$1" -o "$_tmp/tar" || exit 1
    # -m: files must be newer than a fresh checkout or make would rebuild them.
    tar -xmf "$_tmp/tar" -C "$_tmp/files" || exit 1
    rm -f "$_tmp/tar"
    cd "$_tmp/files" || exit 1
    find . -type d >"$_tmp/dirs" || exit 1
    while IFS= read -r _d; do
        mkdir -p "$_dest/$_d" || exit 1
        # shellcheck disable=SC2016
        find "$_d" -maxdepth 1 ! -type d -exec sh -c \
            'd=$1; shift; mv -f "$@" "$d/"' sh "$_dest/$_d" {} + || exit 1
    done <"$_tmp/dirs"
)

# Published archives whose recipe hash changed although their output did not.
# The table lives outside every hashed recipe input.
EDEN_PREBUILT_ALIASES=${EDEN_PREBUILT_ALIASES:-${ROOT:-${EDEN_ROOT:-${ROOT_SOURCE_DIR:-}}}/tools/lib/prebuilt-aliases.txt}

_prebuilt_alias() {
    [ -f "$EDEN_PREBUILT_ALIASES" ] || return 0
    awk -v want="$1" '$1 == want { print $2; exit }' "$EDEN_PREBUILT_ALIASES"
}

# _prebuilt_fetch PKG  true once a verified PKG is in the cache.
_prebuilt_fetch() {
    if [ -f "$PREBUILT_DIR/$1" ] && [ -f "$PREBUILT_DIR/$1.sha256" ]; then
        prebuilt_verify "$PREBUILT_DIR/$1" "$PREBUILT_DIR/$1.sha256" && return 0
        _prebuilt_warn "SHA-256 mismatch for cached $1; ignoring it"
    fi
    [ "${EDEN_PREBUILT_OFFLINE:-0}" != 1 ] && _prebuilt_download "$1"
}

# prebuilt_try_restore PKG DEST_DIR  restore PKG into DEST_DIR, downloading it if
# needed.  Non-zero means the caller has to build from source.
prebuilt_try_restore() {
    [ -n "$1" ] && [ -n "$2" ] || return 1
    [ "${EDEN_PREBUILT_FROM_SOURCE:-0}" != 1 ] || return 1
    command -v zstd >/dev/null 2>&1 || {
        _prebuilt_warn "zstd not found; building $1 from source"
        return 1
    }
    _pb_use=$1
    if ! _prebuilt_fetch "$_pb_use"; then
        _pb_use=$(_prebuilt_alias "$1")
        if [ -z "$_pb_use" ] || ! _prebuilt_fetch "$_pb_use"; then
            echo "[prebuilt] No usable $1"
            return 1
        fi
        echo "[prebuilt] $1 is not published; using the equivalent $_pb_use"
    fi
    _prebuilt_extract "$_pb_use" "$2" || {
        _prebuilt_warn "could not extract $_pb_use; building from source"
        return 1
    }
    echo "[prebuilt] Restored $_pb_use"
}

# prebuilt_restore_arches DEST_DIR NAME_FUNCTION ARCH...  restore every arch;
# those that must be built from source are left in $PREBUILT_TODO.
prebuilt_restore_arches() {
    _pb_dest=$1
    _pb_fn=$2
    shift 2
    PREBUILT_TODO=
    for _pb_arch in "$@"; do
        _pb_pkg=$("$_pb_fn" "$_pb_arch") || exit 1
        prebuilt_try_restore "$_pb_pkg" "$_pb_dest" && continue
        # LLVM takes hours to compile, so only --from-source may do it.
        case $_pb_pkg in
            llvm-libs-*)
                if [ "${EDEN_PREBUILT_FROM_SOURCE:-0}" != 1 ]; then
                    echo "error: prebuilt $_pb_pkg is not available from $EDEN_PREBUILT_BASE_URL." >&2
                    echo "error: publish it, or pass --from-source (EDEN_PREBUILT_FROM_SOURCE=1) to compile it." >&2
                    exit 1
                fi
                ;;
        esac
        echo "[prebuilt] Building $_pb_pkg from source"
        PREBUILT_TODO="$PREBUILT_TODO $_pb_arch"
    done
}

# prebuilt_pack PKG STAGE_DIR  archive the contents of STAGE_DIR as PKG.
prebuilt_pack() (
    command -v zstd >/dev/null 2>&1 || {
        _prebuilt_warn "zstd not found; $1 not cached"
        exit 0
    }
    _part="$PREBUILT_DIR/$1.$$.part"
    trap 'rm -f "$_part" "$_part.tar" "$_part.sha256"' EXIT
    trap 'exit 130' INT TERM
    mkdir -p "$PREBUILT_DIR" || exit 1
    # Archives get published: keep the builder's account name out of them.
    if tar --version 2>/dev/null | grep -q bsdtar; then
        set -- "$1" "$2" --uid 0 --gid 0 --uname "" --gname ""
    else
        set -- "$1" "$2" --owner=0 --group=0 --numeric-owner
    fi
    _pkg=$1
    _stage=$2
    shift 2
    COPYFILE_DISABLE=1 tar -cf "$_part.tar" "$@" -C "$_stage" . || exit 1
    zstd -q -f -T4 "$_part.tar" -o "$_part" || exit 1
    echo "$(_prebuilt_sha256 "$_part")  $_pkg" >"$_part.sha256" || exit 1
    mv -f "$_part" "$PREBUILT_DIR/$_pkg" || exit 1
    mv -f "$_part.sha256" "$PREBUILT_DIR/$_pkg.sha256" || exit 1
    echo "[prebuilt] Cached $_pkg"
)

# prebuilt_pack_paths PKG ROOT PATH...  pack PATHs (globs allowed) relative to
# ROOT; prebuilt_try_restore PKG ROOT puts them back.  CMake leftovers are dropped.
prebuilt_pack_paths() (
    _pkg=$1
    _root=$2
    shift 2
    _stage="$PREBUILT_DIR/.stage-$_pkg.$$"
    trap 'rm -rf "$_stage"' EXIT
    trap 'exit 130' INT TERM
    rm -rf "$_stage"
    mkdir -p "$_stage" && cd "$_root" || exit 1
    # shellcheck disable=SC2048
    for _p in $*; do
        mkdir -p "$_stage/$(dirname "$_p")" && cp -RP "$_p" "$_stage/$_p" || exit 1
    done
    find "$_stage" \( -name CMakeFiles -o -name cmake_install.cmake \) -prune -exec rm -rf {} + || exit 1
    prebuilt_pack "$_pkg" "$_stage"
)
