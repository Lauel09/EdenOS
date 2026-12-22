#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Upload verified archives from the prebuilt cache to the GitHub release that
# tools/lib/prebuilt-cache.sh downloads from.
#
# Usage: tools/publish-prebuilt-cache.sh [--dry-run] [--clobber]
#   --dry-run   verify and list what would happen; change nothing on GitHub
#   --clobber   replace assets that are already on the release
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=${BUILD_ROOT:-$(CDPATH= cd -- "$ROOT/.." && pwd -P)/build}
. "$ROOT/tools/lib/prebuilt-cache.sh"

REPO="Lauel09/EdenOS"
TAG="prebuilt-deps"
DRY_RUN=0
CLOBBER=0

for arg in "$@"; do
    case $arg in
        --dry-run) DRY_RUN=1 ;;
        --clobber) CLOBBER=1 ;;
        -h|--help) sed -n '3,9p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "error: unknown argument '$arg' (try --help)" >&2; exit 2 ;;
    esac
done

command -v gh >/dev/null 2>&1 || { echo "error: gh not found in PATH" >&2; exit 1; }

# Only "release not found" may lead to creating one; any other failure is fatal.
have_release=1
if ! assets=$(gh release view "$TAG" --repo "$REPO" --json assets --jq '.assets[].name' 2>&1); then
    case $assets in
        *"release not found"*) have_release=0; assets= ;;
        *) echo "error: cannot read release $TAG on $REPO: $assets" >&2; exit 1 ;;
    esac
fi

on_release() { printf '%s\n' "$assets" | grep -Fxq -- "$1"; }

uploaded=0 skipped=0 bad=0
for archive in "$PREBUILT_DIR"/*.tar.zst; do
    [ -f "$archive" ] || continue
    name=${archive##*/}
    if [ ! -f "$archive.sha256" ]; then
        echo "BAD   $name (no .sha256)" >&2
        bad=$((bad + 1))
        continue
    fi
    if ! prebuilt_verify "$archive" "$archive.sha256"; then
        echo "BAD   $name (SHA-256 mismatch)" >&2
        bad=$((bad + 1))
        continue
    fi
    # Half a pair on the release (an interrupted upload) is uploaded again.
    clobber=$CLOBBER
    if on_release "$name" && on_release "$name.sha256"; then
        if [ "$CLOBBER" -eq 0 ]; then
            echo "SKIP  $name (already on the release)"
            skipped=$((skipped + 1))
            continue
        fi
    elif on_release "$name" || on_release "$name.sha256"; then
        clobber=1
    fi
    if [ "$DRY_RUN" -eq 1 ]; then
        echo "WOULD UPLOAD  $name"
    else
        if [ "$have_release" -eq 0 ]; then
            gh release create "$TAG" --repo "$REPO" --latest=false --title "Prebuilt dependencies" \
                --notes "Binary cache used by tools/lib/prebuilt-cache.sh."
            have_release=1
        fi
        echo "UPLOAD  $name"
        if [ "$clobber" -eq 1 ]; then
            gh release upload "$TAG" "$archive" "$archive.sha256" --repo "$REPO" --clobber
        else
            gh release upload "$TAG" "$archive" "$archive.sha256" --repo "$REPO"
        fi
    fi
    uploaded=$((uploaded + 1))
done

[ "$DRY_RUN" -eq 0 ] || echo "(dry run: nothing uploaded$([ "$have_release" -eq 1 ] || echo "; release $TAG would be created"))"
echo "publish-prebuilt-cache: upload=$uploaded skipped=$skipped bad=$bad"
[ "$bad" -eq 0 ]
