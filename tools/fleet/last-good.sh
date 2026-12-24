#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# last-good.sh -- Atomic APFS copy-on-write (CoW) last-known-good sysroot snapshot.
#
# Keeps an immutable, known-working snapshot of ../build/sysroot-{arm64,amd64}
# under ../build/last-good/<arch>/ so interactive tools/qemu/eden-desktop.sh runs
# never race with live fleet builds mutating ../build/sysroot-<arch> in place.
#
# Usage:
#   sh tools/fleet/last-good.sh promote [arm64|amd64] [--sysroot DIR] [--commit SHA] [--note TEXT]
#   sh tools/fleet/last-good.sh path <arm64|amd64>
#   sh tools/fleet/last-good.sh status [arm64|amd64|both]
#   sh tools/fleet/last-good.sh clean [arm64|amd64|both]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$REPO/../build" 2>/dev/null && pwd -P || printf '%s' "$REPO/../build")
LAST_GOOD_ROOT="${EDEN_LAST_GOOD_DIR:-$BUILD/last-good}"

usage() {
    cat <<'EOF'
Usage:
  sh tools/fleet/last-good.sh promote [arm64|amd64] [--sysroot DIR] [--commit SHA] [--note TEXT]
  sh tools/fleet/last-good.sh path <arm64|amd64>
  sh tools/fleet/last-good.sh status [arm64|amd64|both]
  sh tools/fleet/last-good.sh clean [arm64|amd64|both]

Manages atomic APFS copy-on-write snapshots of known-good EdenOS sysroots
under ../build/last-good/<arch>/ (or $EDEN_LAST_GOOD_DIR).
EOF
}

die() {
    printf 'last-good: error: %s\n' "$*" >&2
    exit 1
}

default_arch() {
    case "${TARGET_ARCH:-${EDEN_ARCH:-}}" in
        arm64|aarch64) printf 'arm64'; return 0 ;;
        amd64|x86_64)  printf 'amd64'; return 0 ;;
    esac
    _HOST_ARCH=$(uname -m 2>/dev/null || echo x86_64)
    case "$_HOST_ARCH" in
        arm64|aarch64) printf 'arm64' ;;
        *)             printf 'amd64' ;;
    esac
}

validate_arch() {
    case "$1" in
        arm64|amd64) ;;
        *) die "invalid arch '$1' (expected arm64 or amd64)" ;;
    esac
}

arches_for() {
    case "${1:-both}" in
        both)  printf 'arm64 amd64' ;;
        arm64) printf 'arm64' ;;
        amd64) printf 'amd64' ;;
        *) die "invalid arch '$1' (expected arm64, amd64, or both)" ;;
    esac
}

[ $# -ge 1 ] || { usage >&2; exit 2; }
CMD="$1"
shift

case "$CMD" in
    promote)
        ARCH=""
        SRC_SYSROOT=""
        COMMIT=""
        NOTE=""
        while [ $# -gt 0 ]; do
            case "$1" in
                arm64|amd64)
                    [ -z "$ARCH" ] || die "duplicate arch argument: $1"
                    ARCH="$1"; shift ;;
                --sysroot)   [ $# -ge 2 ] || die "--sysroot requires a path"; SRC_SYSROOT="$2"; shift 2 ;;
                --sysroot=*) SRC_SYSROOT="${1#*=}"; shift ;;
                --commit)    [ $# -ge 2 ] || die "--commit requires a SHA"; COMMIT="$2"; shift 2 ;;
                --commit=*)  COMMIT="${1#*=}"; shift ;;
                --note)      [ $# -ge 2 ] || die "--note requires text"; NOTE="$2"; shift 2 ;;
                --note=*)    NOTE="${1#*=}"; shift ;;
                -h|--help)   usage; exit 0 ;;
                *)           die "unknown argument: $1" ;;
            esac
        done
        [ -n "$ARCH" ] || ARCH=$(default_arch)
        validate_arch "$ARCH"
        [ -n "$SRC_SYSROOT" ] || SRC_SYSROOT="$BUILD/sysroot-$ARCH"
        [ -d "$SRC_SYSROOT" ] || die "source sysroot not found: $SRC_SYSROOT"
        [ -f "$SRC_SYSROOT/sbin/launchd" ] || die "source sysroot looks incomplete (missing /sbin/launchd): $SRC_SYSROOT"
        [ -f "$SRC_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" ] || \
            die "source sysroot looks incomplete (missing Foundation.framework): $SRC_SYSROOT"

        if [ -z "$COMMIT" ]; then
            COMMIT=$(git -C "$REPO" rev-parse --short=9 HEAD 2>/dev/null || printf 'unknown')
        fi
        STAMP=$(date -u "+%Y-%m-%dT%H:%M:%SZ")
        GEN="gen-$(date -u "+%Y%m%d-%H%M%S")-$$"

        ARCH_DIR="$LAST_GOOD_ROOT/$ARCH"
        mkdir -p "$ARCH_DIR"
        STAGE_DIR="$ARCH_DIR/.$GEN"
        FINAL_GEN="$ARCH_DIR/$GEN"
        PREV_TARGET=""
        if [ -L "$ARCH_DIR/current" ]; then
            PREV_TARGET=$(readlink "$ARCH_DIR/current" 2>/dev/null || true)
        fi

        cleanup_stage() {
            rm -rf "$STAGE_DIR" 2>/dev/null || true
        }
        trap cleanup_stage EXIT INT TERM

        mkdir -p "$STAGE_DIR"
        if ! cp -cR "$SRC_SYSROOT" "$STAGE_DIR/sysroot" 2>/dev/null; then
            rm -rf "$STAGE_DIR/sysroot"
            cp -a "$SRC_SYSROOT" "$STAGE_DIR/sysroot"
        fi

        # Write compact metadata (shell-readable + JSON)
        printf '%s\n' "$COMMIT" > "$STAGE_DIR/commit.txt"
        printf '%s\n' "$STAMP" > "$STAGE_DIR/timestamp.txt"
        /usr/bin/python3 - "$STAGE_DIR/meta.json" "$ARCH" "$COMMIT" "$STAMP" "$SRC_SYSROOT" "$NOTE" <<'PY'
import json, sys
out, arch, commit, stamp, src, note = sys.argv[1:7]
with open(out, "w", encoding="utf-8") as f:
    json.dump({
        "arch": arch,
        "commit": commit,
        "timestamp": stamp,
        "source_sysroot": src,
        "note": note,
    }, f, indent=2, sort_keys=True)
    f.write("\n")
PY

        # Atomic publish: move staged dir into place, swap symlink via rename(2)
        mv "$STAGE_DIR" "$FINAL_GEN"
        trap - EXIT INT TERM

        TMP_LINK="$ARCH_DIR/.current.$$"
        ln -s "$GEN" "$TMP_LINK"
        mv -f "$TMP_LINK" "$ARCH_DIR/current"

        # Prune older generations (keep only the active one)
        if [ -n "$PREV_TARGET" ] && [ "$PREV_TARGET" != "$GEN" ]; then
            rm -rf "$ARCH_DIR/$PREV_TARGET" 2>/dev/null || true
        fi
        for old in "$ARCH_DIR"/gen-*; do
            [ -e "$old" ] || continue
            base=$(basename "$old")
            if [ "$base" != "$GEN" ]; then
                rm -rf "$old" 2>/dev/null || true
            fi
        done

        printf 'LAST-GOOD [%s]: promoted commit=%s at=%s -> %s/current/sysroot\n' \
            "$ARCH" "$COMMIT" "$STAMP" "$ARCH_DIR"
        ;;

    path)
        ARCH="${1:-$(default_arch)}"
        validate_arch "$ARCH"
        TARGET="$LAST_GOOD_ROOT/$ARCH/current/sysroot"
        [ -d "$TARGET" ] || exit 1
        printf '%s\n' "$TARGET"
        ;;

    status)
        ARCH_ARG="${1:-both}"
        for A in $(arches_for "$ARCH_ARG"); do
            CUR="$LAST_GOOD_ROOT/$A/current"
            if [ -d "$CUR/sysroot" ]; then
                C=$(tr -d '\r\n' < "$CUR/commit.txt" 2>/dev/null || printf 'unknown')
                T=$(tr -d '\r\n' < "$CUR/timestamp.txt" 2>/dev/null || printf 'unknown')
                printf 'LAST-GOOD [%s]: ready commit=%s promoted=%s path=%s/sysroot\n' \
                    "$A" "$C" "$T" "$CUR"
            else
                printf 'LAST-GOOD [%s]: none (run: sh tools/fleet/last-good.sh promote %s)\n' "$A" "$A"
            fi
        done
        ;;

    clean)
        ARCH_ARG="${1:-both}"
        for A in $(arches_for "$ARCH_ARG"); do
            rm -rf "$LAST_GOOD_ROOT/$A"
            printf 'LAST-GOOD [%s]: cleaned %s/%s\n' "$A" "$LAST_GOOD_ROOT" "$A"
        done
        rmdir "$LAST_GOOD_ROOT" 2>/dev/null || true
        ;;

    -h|--help)
        usage
        ;;

    *)
        die "unknown command '$CMD' (try --help)"
        ;;
esac
