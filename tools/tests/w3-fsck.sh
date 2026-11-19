#!/bin/sh
# w3-fsck.sh -- build an Apple_HFS root image and judge it with Apple's fsck_hfs.
#
# Gate for W3 backlog item 1.  Builds the full sysroot with
# `mkimage.sh --format hfs`, attaches the raw image read-only with hdiutil,
# and requires fsck_hfs(8) to report "appears to be OK".  No root privileges.
#
# Apple sources: BSD/sbin/fsck_hfs/dfalib/CatalogCheck.c (catalog record
# checks), BSD/sbin/newfs_hfs/makehfs.c (HFS+ layout), TN1150.
#
# Usage: w3-fsck.sh [--root DIR] [--out DIR]
#   --root DIR   sysroot to image (default: ../build/sysroot)
#   --out  DIR   directory for the evidence log (default: a temp dir)
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYSROOT="$ROOT/../build/sysroot"
OUT=
while [ $# -gt 0 ]; do
    case "$1" in
        --root) SYSROOT=$2; shift 2 ;;
        --out)  OUT=$2; shift 2 ;;
        *) printf 'w3-fsck: unknown option: %s\n' "$1" >&2; exit 2 ;;
    esac
done
[ -d "$SYSROOT" ] || { printf 'w3-fsck: no sysroot: %s\n' "$SYSROOT" >&2; exit 2; }

# This is a host-tool gate.  On Linux (no hdiutil/fsck_hfs) skip cleanly so
# the portable CI suite is not broken by a macOS-only fidelity check.
if ! command -v hdiutil >/dev/null 2>&1 || ! command -v fsck_hfs >/dev/null 2>&1; then
    printf 'SKIP: w3-fsck needs hdiutil and fsck_hfs (macOS only)\n'
    exit 0
fi

TMP=${OUT:-$(mktemp -d "${TMPDIR:-/tmp}/w3-fsck.XXXXXX")}
mkdir -p "$TMP"
LOG="$TMP/fsck.log"
IMG="$TMP/root.img"
DEV=

cleanup() {
    [ -z "$DEV" ] || hdiutil detach "$DEV" >/dev/null 2>&1 || true
    # Keep the log as evidence; remove the bulky image (disk is tight).
    rm -f "$IMG" "$IMG.sha256"
}
trap cleanup EXIT HUP INT TERM

printf '==> building Apple_HFS root from %s\n' "$SYSROOT"
sh "$ROOT/tools/mkimage.sh" --root "$SYSROOT" --format hfs --verify \
    -o "$TMP/root" > "$TMP/build.log" 2>&1 || {
        printf 'FAIL: mkimage --format hfs failed\n' >&2
        tail -20 "$TMP/build.log" >&2
        exit 1
    }

printf '==> attaching raw image (nomount)\n'
ATTACH=$(hdiutil attach -nomount -imagekey diskimage-class=CRawDiskImage "$IMG" 2>&1) || {
    printf 'FAIL: hdiutil attach failed\n%s\n' "$ATTACH" >&2
    exit 1
}
# Find the Apple_HFS slice (e.g. /dev/disk4s1); fall back to the whole disk.
DEV=$(printf '%s\n' "$ATTACH" | awk '/Apple_HFS/{print $1; exit}')
[ -n "$DEV" ] || DEV=$(printf '%s\n' "$ATTACH" | awk 'NR==1{print $1}')
[ -n "$DEV" ] || { printf 'FAIL: no device from hdiutil attach\n' >&2; exit 1; }

printf '==> fsck_hfs -fn %s\n' "$DEV"
fsck_hfs -fn "$DEV" > "$LOG" 2>&1 || true
cat "$LOG"
if grep -q 'appears to be OK' "$LOG"; then
    printf 'PASS: w3-fsck (%s)\n' "$LOG"
    exit 0
fi
printf 'FAIL: fsck_hfs did not report "appears to be OK"\n' >&2
exit 1
