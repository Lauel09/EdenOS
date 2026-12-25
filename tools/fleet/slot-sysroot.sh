#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# slot-sysroot.sh -- Instant APFS copy-on-write (CoW) per-slot sysroot isolation.
#
# Prevents parallel fleet slots from polluting ../build/sysroot-{arm64,amd64}
# mid-flight. Each slot gets an instant CoW clone (~0 extra disk blocks until
# modified) and promotes verified binaries back to the canonical sysroot ONLY
# when a commit lands on main.
#
# Usage:
#   sh tools/fleet/slot-sysroot.sh create <slot-id> [arm64|amd64|both]
#   sh tools/fleet/slot-sysroot.sh path <slot-id> <arm64|amd64>
#   sh tools/fleet/slot-sysroot.sh diff <slot-id> <arm64|amd64>
#   sh tools/fleet/slot-sysroot.sh promote <slot-id> <arm64|amd64> <rel-path> [more-rel-paths...]
#   sh tools/fleet/slot-sysroot.sh clean <slot-id> [arm64|amd64|both]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
_BUILD_RAW="${EDEN_BUILD_DIR:-$REPO/../build}"
BUILD=$(CDPATH= cd -- "$_BUILD_RAW" 2>/dev/null && pwd -P || printf '%s' "$_BUILD_RAW")
SLOT_ROOT="${EDEN_SLOT_SYSROOT_DIR:-/tmp/eden-slot-sysroots}"

usage() {
    cat <<'EOF'
Usage:
  sh tools/fleet/slot-sysroot.sh create|snapshot <slot-id> [arm64|amd64|both]
  sh tools/fleet/slot-sysroot.sh path <slot-id> <arm64|amd64>
  sh tools/fleet/slot-sysroot.sh diff <slot-id> <arm64|amd64>
  sh tools/fleet/slot-sysroot.sh promote <slot-id> <arm64|amd64> <rel-path> [more...]
  sh tools/fleet/slot-sysroot.sh clean <slot-id> [arm64|amd64|both]

Creates instant APFS copy-on-write clones of ../build/sysroot-{arm64,amd64}
under /tmp/eden-slot-sysroots/slot-<id>/sysroot-<arch> (or <id> directly for
nightly-* / slot-* IDs, or $EDEN_SLOT_SYSROOT_DIR).
EOF
}

[ $# -ge 2 ] || { usage >&2; exit 2; }
CMD="$1"
SLOT_ID="$2"
shift 2

slot_base_dir() {
    case "$SLOT_ID" in
        nightly-*|slot-*) printf '%s/%s' "$SLOT_ROOT" "$SLOT_ID" ;;
        *)                printf '%s/slot-%s' "$SLOT_ROOT" "$SLOT_ID" ;;
    esac
}

slot_dir() {
    printf '%s/sysroot-%s' "$(slot_base_dir)" "$1"
}

canon_dir() {
    printf '%s/sysroot-%s' "$BUILD" "$1"
}

arches_for() {
    case "${1:-both}" in
        both)  printf 'arm64 amd64' ;;
        arm64) printf 'arm64' ;;
        amd64) printf 'amd64' ;;
        *) echo "slot-sysroot: invalid arch '$1' (expected arm64, amd64, or both)" >&2; exit 2 ;;
    esac
}

case "$CMD" in
    create|snapshot)
        ARCH_ARG="${1:-both}"
        for A in $(arches_for "$ARCH_ARG"); do
            SRC=$(canon_dir "$A")
            DST=$(slot_dir "$A")
            [ -d "$SRC" ] || { echo "slot-sysroot: canonical sysroot missing: $SRC" >&2; exit 1; }
            mkdir -p "$(dirname "$DST")"
            rm -rf "$DST"
            # macOS APFS instant copy-on-write clone (-c); fallback to standard -a if cross-volume
            if ! cp -cR "$SRC" "$DST" 2>/dev/null; then
                cp -a "$SRC" "$DST"
            fi
            echo "SLOT-SYSROOT [slot=$SLOT_ID arch=$A]: created $DST"
        done
        ;;
    path)
        [ $# -ge 1 ] || { usage >&2; exit 2; }
        slot_dir "$1"
        printf '\n'
        ;;
    diff)
        [ $# -ge 1 ] || { usage >&2; exit 2; }
        A="$1"
        SRC=$(canon_dir "$A")
        DST=$(slot_dir "$A")
        [ -d "$DST" ] || { echo "slot-sysroot: slot sysroot not found: $DST" >&2; exit 1; }
        # List files newer or added in slot sysroot relative to canonical
        /usr/bin/python3 - "$SRC" "$DST" <<'PY'
import os, sys
src, dst = sys.argv[1], sys.argv[2]
changed = []
for root, _, files in os.walk(dst):
    rel_root = os.path.relpath(root, dst)
    for f in files:
        dp = os.path.join(root, f)
        rel = f if rel_root == "." else os.path.join(rel_root, f)
        sp = os.path.join(src, rel)
        if not os.path.lexists(sp):
            changed.append(("ADDED", rel))
        else:
            try:
                ds, ss = os.lstat(dp), os.lstat(sp)
                if ds.st_size != ss.st_size or int(ds.st_mtime) != int(ss.st_mtime):
                    changed.append(("MODIFIED", rel))
            except OSError:
                pass
for kind, rel in sorted(changed):
    print(f"{kind:8s} {rel}")
print(f"TOTAL_CHANGED={len(changed)}")
PY
        ;;
    promote)
        [ $# -ge 2 ] || { echo "slot-sysroot: promote requires <arch> <rel-path> [more...]" >&2; exit 2; }
        A="$1"
        shift
        SRC=$(canon_dir "$A")
        DST=$(slot_dir "$A")
        [ -d "$DST" ] || { echo "slot-sysroot: slot sysroot not found: $DST" >&2; exit 1; }
        for REL in "$@"; do
            CLEAN_REL=$(printf '%s' "$REL" | sed 's|^/||')
            FROM="$DST/$CLEAN_REL"
            TO="$SRC/$CLEAN_REL"
            [ -e "$FROM" ] || [ -L "$FROM" ] || { echo "slot-sysroot: missing in slot: $FROM" >&2; exit 1; }
            mkdir -p "$(dirname "$TO")"
            rm -rf "$TO"
            if ! cp -cR "$FROM" "$TO" 2>/dev/null; then
                cp -a "$FROM" "$TO"
            fi
            echo "PROMOTED [slot=$SLOT_ID arch=$A]: $CLEAN_REL"
        done
        ;;
    clean)
        ARCH_ARG="${1:-both}"
        for A in $(arches_for "$ARCH_ARG"); do
            DST=$(slot_dir "$A")
            rm -rf "$DST"
            echo "CLEANED [slot=$SLOT_ID arch=$A]: $DST"
        done
        rmdir "$(slot_base_dir)" 2>/dev/null || true
        ;;
    *)
        echo "slot-sysroot: unknown command '$CMD'" >&2
        usage >&2
        exit 2
        ;;
esac
